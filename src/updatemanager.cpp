#include "updatemanager.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>

#include <algorithm>

namespace {

constexpr auto kLatestReleaseApiUrl = "https://api.github.com/repos/Trikooo/lucid-quran/releases/latest";
constexpr auto kReleasesPageUrl = "https://github.com/Trikooo/lucid-quran/releases/latest";
constexpr int kAutoCheckCooldownHours = 6;

QString shellQuote(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString cleanReleaseNotes(const QString &raw)
{
    QString text = raw;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QRegularExpression(QStringLiteral("<!--.*?-->"), QRegularExpression::DotMatchesEverythingOption),
                 QString());
    // Strip markdown heading hashes and keep clean readable lines.
    const QStringList rawLines = text.split(QLatin1Char('\n'));
    QStringList out;
    for (QString line : rawLines) {
        line = line.trimmed();
        if (line.isEmpty()) {
            if (!out.isEmpty() && !out.last().isEmpty())
                out.append(QString());
            continue;
        }
        line.remove(QRegularExpression(QStringLiteral("^#{1,6}\\s+")));
        if (line.startsWith(QStringLiteral("* ")) || line.startsWith(QStringLiteral("- ")))
            line = QStringLiteral("• ") + line.mid(2).trimmed();
        // Simplify markdown links [label](url) -> label
        line.replace(QRegularExpression(QStringLiteral("\\[([^\\]]+)\\]\\([^\\)]+\\)")), QStringLiteral("\\1"));
        // Drop "Full Changelog: ..." URL footer clutter
        if (line.startsWith(QStringLiteral("**Full Changelog**"), Qt::CaseInsensitive)
            || line.startsWith(QStringLiteral("Full Changelog:"), Qt::CaseInsensitive))
            continue;
        line.remove(QStringLiteral("**"));
        out.append(line);
    }
    while (!out.isEmpty() && out.last().isEmpty())
        out.removeLast();
    return out.join(QLatin1Char('\n'));
}

bool isTrustedDownloadUrl(const QUrl &url)
{
    if (!url.isValid() || url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0)
        return false;
    const QString host = url.host().toLower();
    return host == QStringLiteral("github.com")
        || host.endsWith(QStringLiteral(".github.com"))
        || host.endsWith(QStringLiteral(".githubusercontent.com"));
}

struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;
    QString preRelease;
    bool valid = false;
};

SemVer parseSemVer(const QString &raw)
{
    SemVer v;
    QString s = UpdateManager::normalizeVersion(raw);
    if (s.isEmpty())
        return v;
    const int plusIdx = s.indexOf(QLatin1Char('+'));
    if (plusIdx >= 0)
        s = s.left(plusIdx);
    const int dashIdx = s.indexOf(QLatin1Char('-'));
    if (dashIdx >= 0) {
        v.preRelease = s.mid(dashIdx + 1);
        s = s.left(dashIdx);
    }
    const QStringList parts = s.split(QLatin1Char('.'));
    if (parts.isEmpty())
        return v;
    bool ok0 = false;
    v.major = parts.value(0).toInt(&ok0);
    if (!ok0)
        return v;
    if (parts.size() >= 2) {
        bool ok1 = false;
        v.minor = parts.value(1).toInt(&ok1);
        if (!ok1)
            return v;
    }
    if (parts.size() >= 3) {
        bool ok2 = false;
        v.patch = parts.value(2).toInt(&ok2);
        if (!ok2)
            return v;
    }
    v.valid = true;
    return v;
}

} // namespace

UpdateManager::UpdateManager(const QString &stateDirectory, QObject *parent)
    : QObject(parent)
    , m_stateDirectory(stateDirectory)
{
    m_currentVersion = normalizeVersion(QCoreApplication::applicationVersion());
    if (m_currentVersion.isEmpty())
        m_currentVersion = QStringLiteral("1.0.0");
    detectPlatform();
    loadState();
}

UpdateManager::~UpdateManager()
{
    cancelDownload();
    if (m_checkReply) {
        m_checkReply->abort();
        m_checkReply->deleteLater();
    }
}

bool UpdateManager::bannerVisible() const
{
    if (m_status == QStringLiteral("readyToRestart"))
        return true;
    return m_updateAvailable
        && !m_latestVersion.isEmpty()
        && m_dismissedVersion != m_latestVersion
        && m_status != QStringLiteral("idle");
}

bool UpdateManager::busy() const
{
    return m_status == QStringLiteral("checking")
        || m_status == QStringLiteral("downloading")
        || m_status == QStringLiteral("installing");
}

bool UpdateManager::isMacOS() const
{
#ifdef Q_OS_MACOS
    return true;
#else
    return false;
#endif
}

QString UpdateManager::lastCheckedLabel() const
{
    if (!m_lastCheckedUtc.isValid())
        return tr("Not checked yet");
    const qint64 secs = m_lastCheckedUtc.secsTo(QDateTime::currentDateTimeUtc());
    if (secs < 45)
        return tr("Checked just now");
    if (secs < 3600)
        return tr("Checked %1m ago").arg(std::max<qint64>(1, secs / 60));
    if (secs < 86400)
        return tr("Checked %1h ago").arg(secs / 3600);
    return tr("Checked %1").arg(m_lastCheckedUtc.toLocalTime().toString(QStringLiteral("MMM d")));
}

QString UpdateManager::primaryActionLabel() const
{
    if (!m_updateAvailable)
        return tr("Check for Updates");
    if (m_status == QStringLiteral("downloading"))
        return tr("Downloading…");
    if (m_status == QStringLiteral("readyToRestart"))
        return tr("Relaunch to Update");
    if (m_status == QStringLiteral("installing"))
        return tr("Installing…");
    if (m_canSelfUpdate)
        return tr("Download Update");
    return tr("Open Release Page");
}

void UpdateManager::setAutoCheck(bool enabled)
{
    if (m_autoCheck == enabled)
        return;
    m_autoCheck = enabled;
    saveState();
    emit changed();
}

void UpdateManager::detectPlatform()
{
    const QString cpu = QSysInfo::currentCpuArchitecture().toLower();
    if (cpu == QStringLiteral("arm64") || cpu == QStringLiteral("aarch64"))
        m_archKey = QStringLiteral("arm64");
    else if (cpu == QStringLiteral("x86_64") || cpu == QStringLiteral("amd64"))
        m_archKey = QStringLiteral("x86_64");
    else
        m_archKey = cpu;

#if defined(Q_OS_MACOS)
    m_osKey = QStringLiteral("macos");
    m_platformLabel = (m_archKey == QStringLiteral("arm64"))
        ? QStringLiteral("macOS · Apple Silicon")
        : QStringLiteral("macOS · %1").arg(m_archKey);
#elif defined(Q_OS_WIN)
    m_osKey = QStringLiteral("windows");
    m_platformLabel = (m_archKey == QStringLiteral("x86_64"))
        ? QStringLiteral("Windows · x64")
        : QStringLiteral("Windows · %1").arg(m_archKey);
#else
    m_osKey = QStringLiteral("linux");
    m_isFlatpak = QFileInfo::exists(QStringLiteral("/.flatpak-info"));
    m_isArchLinux = !m_isFlatpak && QFileInfo::exists(QStringLiteral("/etc/arch-release"));
    m_hasFlatpakCli = !m_isFlatpak && !QStandardPaths::findExecutable(QStringLiteral("flatpak")).isEmpty();
    m_hasPkexec = !m_isFlatpak && !QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty();

    if (m_isFlatpak)
        m_platformLabel = QStringLiteral("Linux (Flatpak) · %1").arg(m_archKey);
    else if (m_isArchLinux)
        m_platformLabel = QStringLiteral("Arch Linux · %1").arg(m_archKey);
    else
        m_platformLabel = QStringLiteral("Linux · %1").arg(m_archKey);
#endif
}

QString UpdateManager::stateFilePath() const
{
    QString dir = m_stateDirectory;
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.local/share/quran");
    return dir + QStringLiteral("/updater.json");
}

void UpdateManager::loadState()
{
    QFile f(stateFilePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    if (obj.contains(QStringLiteral("autoCheck")))
        m_autoCheck = obj.value(QStringLiteral("autoCheck")).toBool(true);
    m_dismissedVersion = obj.value(QStringLiteral("dismissedVersion")).toString();
    const QString checkedIso = obj.value(QStringLiteral("lastCheckedUtc")).toString();
    if (!checkedIso.isEmpty())
        m_lastCheckedUtc = QDateTime::fromString(checkedIso, Qt::ISODate);
}

void UpdateManager::saveState() const
{
    const QString path = stateFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject obj;
    obj.insert(QStringLiteral("autoCheck"), m_autoCheck);
    obj.insert(QStringLiteral("dismissedVersion"), m_dismissedVersion);
    if (m_lastCheckedUtc.isValid())
        obj.insert(QStringLiteral("lastCheckedUtc"), m_lastCheckedUtc.toUTC().toString(Qt::ISODate));

    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        out.commit();
    }
}

void UpdateManager::setStatus(const QString &status, const QString &error)
{
    m_status = status;
    m_errorMessage = error;
    emit changed();
}

QString UpdateManager::normalizeVersion(const QString &raw)
{
    QString s = raw.trimmed();
    while (s.startsWith(QLatin1Char('v')) || s.startsWith(QLatin1Char('V')))
        s.remove(0, 1);
    return s;
}

int UpdateManager::compareVersions(const QString &a, const QString &b)
{
    const SemVer va = parseSemVer(a);
    const SemVer vb = parseSemVer(b);
    if (!va.valid || !vb.valid)
        return QString::compare(normalizeVersion(a), normalizeVersion(b), Qt::CaseInsensitive);
    if (va.major != vb.major)
        return va.major < vb.major ? -1 : 1;
    if (va.minor != vb.minor)
        return va.minor < vb.minor ? -1 : 1;
    if (va.patch != vb.patch)
        return va.patch < vb.patch ? -1 : 1;
    // Stable release (no pre-release tag) is newer than pre-release of same x.y.z
    if (va.preRelease.isEmpty() && !vb.preRelease.isEmpty())
        return 1;
    if (!va.preRelease.isEmpty() && vb.preRelease.isEmpty())
        return -1;
    return QString::compare(va.preRelease, vb.preRelease, Qt::CaseInsensitive);
}

QString UpdateManager::formatBytes(qint64 bytes)
{
    if (bytes <= 0)
        return QString();
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = 1024.0 * 1024.0;
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
    if (bytes >= kGiB)
        return QString::number(bytes / kGiB, 'f', 2) + QStringLiteral(" GB");
    if (bytes >= kMiB)
        return QString::number(bytes / kMiB, 'f', 1) + QStringLiteral(" MB");
    if (bytes >= kKiB)
        return QString::number(bytes / kKiB, 'f', 0) + QStringLiteral(" KB");
    return QString::number(bytes) + QStringLiteral(" B");
}

QVariantMap UpdateManager::selectBestAsset(const QJsonArray &assets,
                                           const QString &osKey,
                                           const QString &archKey,
                                           bool isFlatpak,
                                           bool isArchLinux)
{
    auto makeMatch = [](const QJsonObject &obj, const QString &kind) {
        QVariantMap m;
        m.insert(QStringLiteral("name"), obj.value(QStringLiteral("name")).toString());
        m.insert(QStringLiteral("url"), obj.value(QStringLiteral("browser_download_url")).toString());
        m.insert(QStringLiteral("size"), obj.value(QStringLiteral("size")).toVariant());
        m.insert(QStringLiteral("kind"), kind);
        return m;
    };

    const QString archToken = (archKey == QStringLiteral("arm64"))
        ? QStringLiteral("arm64")
        : QStringLiteral("x86_64");

    if (osKey == QStringLiteral("macos")) {
        for (const QJsonValue &val : assets) {
            const QJsonObject obj = val.toObject();
            const QString name = obj.value(QStringLiteral("name")).toString().toLower();
            if (!name.endsWith(QStringLiteral(".dmg")))
                continue;
            if (archKey == QStringLiteral("arm64")
                && (name.contains(QStringLiteral("arm64")) || name.contains(QStringLiteral("aarch64")) || name.contains(QStringLiteral("universal")))) {
                return makeMatch(obj, QStringLiteral("dmg"));
            }
            if (archKey == QStringLiteral("x86_64")
                && (name.contains(QStringLiteral("x86_64")) || name.contains(QStringLiteral("x64")) || name.contains(QStringLiteral("intel")) || name.contains(QStringLiteral("universal")))) {
                return makeMatch(obj, QStringLiteral("dmg"));
            }
        }
        return {};
    }

    if (osKey == QStringLiteral("windows")) {
        for (const QJsonValue &val : assets) {
            const QJsonObject obj = val.toObject();
            const QString name = obj.value(QStringLiteral("name")).toString().toLower();
            if (!name.endsWith(QStringLiteral(".zip")) || !name.contains(QStringLiteral("win")))
                continue;
            if (archKey == QStringLiteral("x86_64")
                && (name.contains(QStringLiteral("x64")) || name.contains(QStringLiteral("x86_64")))) {
                return makeMatch(obj, QStringLiteral("zip"));
            }
            if (archKey == QStringLiteral("arm64") && name.contains(QStringLiteral("arm64")))
                return makeMatch(obj, QStringLiteral("zip"));
        }
        return {};
    }

    // Linux: prefer matching Arch package on Arch (when CPU arch matches), otherwise Flatpak bundle.
    if (osKey == QStringLiteral("linux")) {
        const QString archPkgToken = (archKey == QStringLiteral("arm64"))
            ? QStringLiteral("aarch64")
            : QStringLiteral("x86_64");

        if (isArchLinux && !isFlatpak) {
            for (const QJsonValue &val : assets) {
                const QJsonObject obj = val.toObject();
                const QString name = obj.value(QStringLiteral("name")).toString().toLower();
                if (name.contains(QStringLiteral(".pkg.tar."))
                    && !name.contains(QStringLiteral("-debug-"))
                    && name.contains(archPkgToken)) {
                    return makeMatch(obj, QStringLiteral("arch"));
                }
            }
        }

        for (const QJsonValue &val : assets) {
            const QJsonObject obj = val.toObject();
            const QString name = obj.value(QStringLiteral("name")).toString().toLower();
            if (name.endsWith(QStringLiteral(".flatpak"))
                && (name.contains(archToken) || (archKey == QStringLiteral("arm64") && name.contains(QStringLiteral("aarch64"))))) {
                return makeMatch(obj, QStringLiteral("flatpak"));
            }
        }
    }

    return {};
}

bool UpdateManager::applyReleaseJson(const QByteArray &jsonBytes, bool userInitiated)
{
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (userInitiated)
            setStatus(QStringLiteral("error"), tr("Could not parse release metadata."));
        return false;
    }

    const QJsonObject root = doc.object();
    const QString tag = root.value(QStringLiteral("tag_name")).toString().trimmed();
    const QString normalized = normalizeVersion(tag);
    if (normalized.isEmpty()) {
        if (userInitiated)
            setStatus(QStringLiteral("error"), tr("Latest release has no version tag."));
        return false;
    }

    m_lastCheckedUtc = QDateTime::currentDateTimeUtc();
    m_latestTag = tag;
    m_latestVersion = normalized;
    m_releaseNotes = cleanReleaseNotes(root.value(QStringLiteral("body")).toString());
    const QString htmlUrl = root.value(QStringLiteral("html_url")).toString().trimmed();
    m_releaseUrl = htmlUrl.isEmpty() ? QString::fromLatin1(kReleasesPageUrl) : htmlUrl;

    const bool isNewer = compareVersions(m_latestVersion, m_currentVersion) > 0;
    m_updateAvailable = isNewer;

    const QVariantMap matched = selectBestAsset(
        root.value(QStringLiteral("assets")).toArray(),
        m_osKey, m_archKey, m_isFlatpak, m_isArchLinux);

    m_assetName = matched.value(QStringLiteral("name")).toString();
    m_assetUrl = matched.value(QStringLiteral("url")).toString();
    m_assetSize = matched.value(QStringLiteral("size")).toLongLong();
    m_assetSizeLabel = formatBytes(m_assetSize);
    m_assetKind = matched.value(QStringLiteral("kind")).toString();
    m_fallbackCommand.clear();
    m_simulated = false;
    m_stagedFilePath.clear();

    const bool urlSafe = isTrustedDownloadUrl(QUrl(m_assetUrl));
    if (isNewer && urlSafe) {
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
        m_canSelfUpdate = true;
#else
        if (m_assetKind == QStringLiteral("arch")) {
            m_canSelfUpdate = m_hasPkexec;
            if (!m_canSelfUpdate) {
                m_fallbackCommand = QStringLiteral("curl -fLO %1 && sudo pacman -U %2")
                    .arg(shellQuote(m_assetUrl), shellQuote(m_assetName));
            }
        } else if (m_assetKind == QStringLiteral("flatpak")) {
            m_canSelfUpdate = m_hasFlatpakCli || m_isFlatpak;
            if (!m_canSelfUpdate) {
                m_fallbackCommand = QStringLiteral("curl -fLO %1 && flatpak install --user -y %2")
                    .arg(shellQuote(m_assetUrl), shellQuote(m_assetName));
            }
        } else {
            m_canSelfUpdate = false;
        }
#endif
    } else {
        m_canSelfUpdate = false;
    }

    saveState();
    setStatus(isNewer ? QStringLiteral("available") : QStringLiteral("upToDate"));
    return true;
}

void UpdateManager::scheduleStartupCheck()
{
    if (!m_autoCheck)
        return;
    if (m_lastCheckedUtc.isValid()) {
        const qint64 elapsedHours = m_lastCheckedUtc.secsTo(QDateTime::currentDateTimeUtc()) / 3600;
        if (elapsedHours < kAutoCheckCooldownHours)
            return;
    }
    QTimer::singleShot(3500, this, [this] {
        if (m_autoCheck && !busy())
            checkForUpdates(false);
    });
}

void UpdateManager::checkForUpdates(bool userInitiated)
{
    if (m_status == QStringLiteral("downloading") || m_status == QStringLiteral("installing"))
        return;

    if (m_checkReply) {
        m_checkReply->abort();
        m_checkReply->deleteLater();
        m_checkReply = nullptr;
    }

    if (userInitiated)
        setStatus(QStringLiteral("checking"));

    QNetworkRequest req{QUrl(QString::fromLatin1(kLatestReleaseApiUrl))};
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("LucidQuran/%1").arg(m_currentVersion));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(15000);

    QNetworkReply *reply = m_nam.get(req);
    m_checkReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, userInitiated] {
        onCheckFinished(reply, userInitiated);
    });
}

void UpdateManager::onCheckFinished(QNetworkReply *reply, bool userInitiated)
{
    if (reply != m_checkReply) {
        reply->deleteLater();
        return;
    }
    m_checkReply = nullptr;

    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netErr = reply->error();
    const QByteArray payload = reply->readAll();
    const QString errStr = reply->errorString();
    reply->deleteLater();

    if (netErr != QNetworkReply::NoError) {
        if (userInitiated) {
            if (httpStatus == 404)
                setStatus(QStringLiteral("upToDate"));
            else if (httpStatus == 403)
                setStatus(QStringLiteral("error"), tr("GitHub rate limit reached. Try again later."));
            else
                setStatus(QStringLiteral("error"), tr("Could not check for updates: %1").arg(errStr));
        }
        return;
    }

    applyReleaseJson(payload, userInitiated);
}

void UpdateManager::startUpdate()
{
    if (busy())
        return;
    if (!m_updateAvailable) {
        checkForUpdates(true);
        return;
    }
    if (m_status == QStringLiteral("readyToRestart")) {
        relaunchToUpdate();
        return;
    }
    if (m_simulated) {
        beginSimulatedDownload();
        return;
    }
    if (!m_canSelfUpdate || !isTrustedDownloadUrl(QUrl(m_assetUrl))) {
        openReleasePage();
        return;
    }
    beginDownload();
}

void UpdateManager::relaunchToUpdate()
{
    if (m_status != QStringLiteral("readyToRestart"))
        return;
    if (m_simulated) {
        m_downloadProgress = 1.0;
        m_downloadDetail = tr("Relaunching Lucid Quran…");
        emit progressChanged();
        setStatus(QStringLiteral("installing"));
        const QString exe = QCoreApplication::applicationFilePath();
        QTimer::singleShot(350, qApp, [exe] {
            QProcess::startDetached(exe, {});
            QCoreApplication::quit();
        });
        return;
    }
    if (m_stagedFilePath.isEmpty() || !QFileInfo::exists(m_stagedFilePath)) {
        setStatus(QStringLiteral("error"), tr("Staged update file is missing. Please download again."));
        return;
    }

    m_downloadProgress = 1.0;
    m_downloadDetail = tr("Installing update…");
    emit progressChanged();
    setStatus(QStringLiteral("installing"));

    QString installErr;
    if (!applyDownloadedUpdate(m_stagedFilePath, &installErr)) {
        setStatus(QStringLiteral("error"), installErr.isEmpty()
            ? tr("Could not launch installer. You can still download manually from GitHub.")
            : installErr);
    }
}

void UpdateManager::beginSimulatedDownload()
{
    cancelDownload();
    m_downloadProgress = 0.0;
    m_downloadDetail = tr("Connecting…");
    emit progressChanged();
    setStatus(QStringLiteral("downloading"));

    auto *timer = new QTimer(this);
    m_simTimer = timer;
    timer->setInterval(45);
    connect(timer, &QTimer::timeout, this, [this, timer] {
        m_downloadProgress = std::min(1.0, m_downloadProgress + 0.035);
        const qint64 total = m_assetSize > 0 ? m_assetSize : 63300000;
        const qint64 done = static_cast<qint64>(total * m_downloadProgress);
        m_downloadDetail = QStringLiteral("%1 / %2 · 28.4 MB/s")
            .arg(formatBytes(done), formatBytes(total));
        emit progressChanged();
        if (m_downloadProgress >= 1.0) {
            timer->stop();
            timer->deleteLater();
            m_simTimer = nullptr;
            m_downloadDetail = tr("Downloaded and ready to install");
            emit progressChanged();
            setStatus(QStringLiteral("readyToRestart"));
            emit toastRequested(tr("Update v%1 ready — relaunch to update").arg(m_latestVersion));
        }
    });
    timer->start();
}

void UpdateManager::beginDownload()
{
    cancelDownload();

    QString baseCache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (baseCache.isEmpty())
        baseCache = QDir::tempPath();
    m_stagingDir = QDir(baseCache).filePath(
        QStringLiteral("updates/v%1-%2")
            .arg(m_latestVersion, QString::number(QCoreApplication::applicationPid())));
    QDir(m_stagingDir).removeRecursively();
    if (!QDir().mkpath(m_stagingDir)) {
        setStatus(QStringLiteral("error"), tr("Could not create temporary update folder."));
        return;
    }

    const QString safeName = QFileInfo(m_assetName).fileName();
    m_downloadPath = QDir(m_stagingDir).filePath(safeName.isEmpty() ? QStringLiteral("update.pkg") : safeName);
    m_downloadFile.setFileName(m_downloadPath);
    if (!m_downloadFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(QStringLiteral("error"), tr("Could not write update package to disk."));
        return;
    }

    m_downloadProgress = 0.0;
    m_downloadDetail = tr("Connecting…");
    m_downloadTimer.restart();
    emit progressChanged();
    setStatus(QStringLiteral("downloading"));

    QNetworkRequest req{QUrl(m_assetUrl)};
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("LucidQuran/%1").arg(m_currentVersion));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = m_nam.get(req);
    m_downloadReply = reply;
    connect(reply, &QNetworkReply::readyRead, this, &UpdateManager::onDownloadReadyRead);
    connect(reply, &QNetworkReply::downloadProgress, this, &UpdateManager::onDownloadProgress);
    connect(reply, &QNetworkReply::finished, this, &UpdateManager::onDownloadFinished);
}

void UpdateManager::onDownloadReadyRead()
{
    if (!m_downloadReply || !m_downloadFile.isOpen())
        return;
    const QByteArray chunk = m_downloadReply->readAll();
    if (!chunk.isEmpty())
        m_downloadFile.write(chunk);
}

void UpdateManager::onDownloadProgress(qint64 received, qint64 total)
{
    const qint64 effectiveTotal = total > 0 ? total : m_assetSize;
    if (effectiveTotal > 0)
        m_downloadProgress = std::clamp(double(received) / double(effectiveTotal), 0.0, 1.0);

    const double secs = std::max(0.25, m_downloadTimer.elapsed() / 1000.0);
    const qint64 bps = static_cast<qint64>(received / secs);
    if (effectiveTotal > 0) {
        m_downloadDetail = QStringLiteral("%1 / %2 · %3/s")
            .arg(formatBytes(received), formatBytes(effectiveTotal), formatBytes(bps));
    } else {
        m_downloadDetail = QStringLiteral("%1 · %2/s")
            .arg(formatBytes(received), formatBytes(bps));
    }
    emit progressChanged();
}

void UpdateManager::onDownloadFinished()
{
    QNetworkReply *reply = m_downloadReply;
    m_downloadReply = nullptr;
    if (!reply)
        return;

    if (m_downloadFile.isOpen()) {
        const QByteArray rem = reply->readAll();
        if (!rem.isEmpty())
            m_downloadFile.write(rem);
        m_downloadFile.flush();
        m_downloadFile.close();
    }

    const QNetworkReply::NetworkError netErr = reply->error();
    const QString errStr = reply->errorString();
    const QUrl finalUrl = reply->url();
    reply->deleteLater();

    if (netErr == QNetworkReply::OperationCanceledError) {
        QFile::remove(m_downloadPath);
        setStatus(QStringLiteral("available"));
        return;
    }

    if (netErr != QNetworkReply::NoError || !isTrustedDownloadUrl(finalUrl)) {
        QFile::remove(m_downloadPath);
        setStatus(QStringLiteral("error"), tr("Download failed: %1").arg(errStr));
        return;
    }

    const qint64 actualSize = QFileInfo(m_downloadPath).size();
    if (actualSize <= 0 || (m_assetSize > 0 && actualSize != m_assetSize)) {
        QFile::remove(m_downloadPath);
        setStatus(QStringLiteral("error"), tr("Downloaded update file was incomplete. Please try again."));
        return;
    }

    m_stagedFilePath = m_downloadPath;
    m_downloadProgress = 1.0;
    m_downloadDetail = tr("Downloaded and verified — ready to relaunch");
    emit progressChanged();
    setStatus(QStringLiteral("readyToRestart"));
    emit toastRequested(tr("Update v%1 ready — relaunch to update").arg(m_latestVersion));
}

void UpdateManager::cancelDownload()
{
    if (m_simTimer) {
        m_simTimer->stop();
        m_simTimer->deleteLater();
        m_simTimer = nullptr;
    }
    if (m_downloadReply) {
        m_downloadReply->abort();
        m_downloadReply->deleteLater();
        m_downloadReply = nullptr;
    }
    if (m_downloadFile.isOpen())
        m_downloadFile.close();
    if (!m_downloadPath.isEmpty()) {
        QFile::remove(m_downloadPath);
        m_downloadPath.clear();
    }
    if (m_status == QStringLiteral("downloading")) {
        m_downloadProgress = 0.0;
        m_downloadDetail.clear();
        emit progressChanged();
        setStatus(m_updateAvailable ? QStringLiteral("available") : QStringLiteral("idle"));
    }
}

void UpdateManager::dismissBanner()
{
    if (m_latestVersion.isEmpty())
        return;
    m_dismissedVersion = m_latestVersion;
    saveState();
    emit changed();
}

void UpdateManager::openReleasePage()
{
    QDesktopServices::openUrl(QUrl(m_releaseUrl));
}

void UpdateManager::openRepoPage()
{
    QDesktopServices::openUrl(QUrl(repoUrl()));
}

void UpdateManager::copyFallbackCommand()
{
    if (m_fallbackCommand.isEmpty())
        return;
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(m_fallbackCommand);
        emit toastRequested(tr("Update command copied"));
    }
}

void UpdateManager::simulateAvailableUpdate(const QString &version, const QString &notes)
{
    const QString v = normalizeVersion(version);
    m_latestTag = QStringLiteral("v") + v;
    m_latestVersion = v;
    m_updateAvailable = compareVersions(v, m_currentVersion) > 0;
    m_releaseNotes = notes.isEmpty()
        ? QStringLiteral("• Improved physically-based 3D book lighting and matte cotton grain\n"
                         "• Faster page-flip transitions and smoother spread rendering\n"
                         "• Built-in update notifications and one-click app updates")
        : notes;
    m_releaseUrl = QStringLiteral("https://github.com/Trikooo/lucid-quran/releases/tag/v%1").arg(v);
    m_lastCheckedUtc = QDateTime::currentDateTimeUtc();
    m_dismissedVersion.clear();
    m_fallbackCommand.clear();
    m_stagedFilePath.clear();
    m_simulated = true;

#if defined(Q_OS_MACOS)
    m_assetName = QStringLiteral("LucidQuran-macos-arm64.dmg");
    m_assetSize = 64200000;
    m_assetKind = QStringLiteral("dmg");
    m_canSelfUpdate = true;
#elif defined(Q_OS_WIN)
    m_assetName = QStringLiteral("LucidQuran-windows-x64.zip");
    m_assetSize = 62100000;
    m_assetKind = QStringLiteral("zip");
    m_canSelfUpdate = true;
#else
    if (m_isArchLinux) {
        m_assetName = QStringLiteral("lucid-quran-%1-1-%2.pkg.tar.zst").arg(v, m_archKey == QStringLiteral("arm64") ? QStringLiteral("aarch64") : QStringLiteral("x86_64"));
        m_assetSize = 63300000;
        m_assetKind = QStringLiteral("arch");
        m_canSelfUpdate = true;
    } else {
        m_assetName = QStringLiteral("lucid-quran-linux-x86_64.flatpak");
        m_assetSize = 65400000;
        m_assetKind = QStringLiteral("flatpak");
        m_canSelfUpdate = true;
    }
#endif
    m_assetUrl = QStringLiteral("https://github.com/Trikooo/lucid-quran/releases/download/v%1/%2").arg(v, m_assetName);
    m_assetSizeLabel = formatBytes(m_assetSize);
    setStatus(m_updateAvailable ? QStringLiteral("available") : QStringLiteral("upToDate"));
}

bool UpdateManager::applyDownloadedUpdate(const QString &downloadedFilePath, QString *errorOut)
{
#if defined(Q_OS_MACOS)
    return applyMacUpdate(downloadedFilePath, errorOut);
#elif defined(Q_OS_WIN)
    return applyWindowsUpdate(downloadedFilePath, errorOut);
#else
    return applyLinuxUpdate(downloadedFilePath, errorOut);
#endif
}

#if defined(Q_OS_MACOS)
bool UpdateManager::applyMacUpdate(const QString &dmgPath, QString *errorOut)
{
    // Resolve running .app bundle path (e.g. /Applications/Lucid Quran.app)
    QDir dir(QCoreApplication::applicationDirPath());
    QString targetAppPath;
    for (int i = 0; i < 6; ++i) {
        if (dir.dirName().endsWith(QStringLiteral(".app"), Qt::CaseInsensitive)) {
            targetAppPath = dir.absolutePath();
            break;
        }
        if (!dir.cdUp())
            break;
    }
    if (targetAppPath.isEmpty()) {
        if (errorOut)
            *errorOut = tr("Not running from an application bundle. Opening the downloaded DMG instead.");
        QDesktopServices::openUrl(QUrl::fromLocalFile(dmgPath));
        return false;
    }

    const QString mountDir = QDir(m_stagingDir).filePath(QStringLiteral("mnt"));
    QDir().mkpath(mountDir);

    QProcess attach;
    attach.start(QStringLiteral("/usr/bin/hdiutil"),
                 {QStringLiteral("attach"), dmgPath,
                  QStringLiteral("-nobrowse"), QStringLiteral("-readonly"),
                  QStringLiteral("-mountpoint"), mountDir});
    if (!attach.waitForFinished(45000) || attach.exitCode() != 0) {
        if (errorOut)
            *errorOut = tr("Could not mount the downloaded disk image.");
        return false;
    }

    QString sourceAppPath;
    const QFileInfoList entries = QDir(mountDir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : entries) {
        if (fi.fileName().endsWith(QStringLiteral(".app"), Qt::CaseInsensitive)) {
            sourceAppPath = fi.absoluteFilePath();
            break;
        }
    }
    if (sourceAppPath.isEmpty()) {
        QProcess::execute(QStringLiteral("/usr/bin/hdiutil"),
                          {QStringLiteral("detach"), mountDir, QStringLiteral("-quiet")});
        if (errorOut)
            *errorOut = tr("Downloaded disk image did not contain Lucid Quran.app.");
        return false;
    }

    const qint64 pid = QCoreApplication::applicationPid();
    const QString parentDir = QFileInfo(targetAppPath).absolutePath();
    const bool parentWritable = QFileInfo(parentDir).isWritable();
    const QString backupPath = targetAppPath + QStringLiteral(".old-update");
    const QString scriptPath = QDir(m_stagingDir).filePath(QStringLiteral("apply_update.sh"));

    QString script;
    script += QStringLiteral("#!/bin/sh\n");
    script += QStringLiteral("PID=%1\n").arg(pid);
    script += QStringLiteral("SRC=%1\n").arg(shellQuote(sourceAppPath));
    script += QStringLiteral("DST=%1\n").arg(shellQuote(targetAppPath));
    script += QStringLiteral("BAK=%1\n").arg(shellQuote(backupPath));
    script += QStringLiteral("MNT=%1\n").arg(shellQuote(mountDir));
    script += QStringLiteral("STAGE=%1\n").arg(shellQuote(m_stagingDir));
    script += QStringLiteral(
        "while kill -0 \"$PID\" 2>/dev/null; do sleep 0.2; done\n");

    if (parentWritable) {
        script += QStringLiteral(
            "rm -rf \"$BAK\"\n"
            "mv \"$DST\" \"$BAK\" || exit 1\n"
            "if /usr/bin/ditto \"$SRC\" \"$DST\"; then\n"
            "  rm -rf \"$BAK\"\n"
            "  /usr/bin/xattr -dr com.apple.quarantine \"$DST\" 2>/dev/null || true\n"
            "else\n"
            "  rm -rf \"$DST\"\n"
            "  mv \"$BAK\" \"$DST\"\n"
            "fi\n");
    } else {
        // Needs admin privileges (e.g. /Applications owned by root): prompt via native macOS auth dialog.
        const QString innerCmd = QStringLiteral(
            "rm -rf %1 && mv %2 %1 && /usr/bin/ditto %3 %2 && rm -rf %1 && (/usr/bin/xattr -dr com.apple.quarantine %2 || true)")
            .arg(shellQuote(backupPath), shellQuote(targetAppPath), shellQuote(sourceAppPath));
        QString osaEscaped = innerCmd;
        osaEscaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        osaEscaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        script += QStringLiteral(
            "/usr/bin/osascript -e \"do shell script \\\"%1\\\" with administrator privileges\"\n")
            .arg(osaEscaped);
    }

    script += QStringLiteral(
        "/usr/bin/hdiutil detach \"$MNT\" -quiet 2>/dev/null || true\n"
        "/usr/bin/open -a \"$DST\"\n"
        "sleep 1\n"
        "rm -rf \"$STAGE\"\n");

    QFile sf(scriptPath);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QProcess::execute(QStringLiteral("/usr/bin/hdiutil"),
                          {QStringLiteral("detach"), mountDir, QStringLiteral("-quiet")});
        if (errorOut)
            *errorOut = tr("Could not write updater helper script.");
        return false;
    }
    sf.write(script.toUtf8());
    sf.close();
    sf.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    if (!QProcess::startDetached(QStringLiteral("/bin/sh"), {scriptPath})) {
        if (errorOut)
            *errorOut = tr("Could not start updater process.");
        return false;
    }

    QTimer::singleShot(150, qApp, &QCoreApplication::quit);
    return true;
}
#elif defined(Q_OS_WIN)
bool UpdateManager::applyWindowsUpdate(const QString &zipPath, QString *errorOut)
{
    const QString extractDir = QDir(m_stagingDir).filePath(QStringLiteral("extracted"));
    QDir().mkpath(extractDir);

    auto psQuote = [](QString s) {
        s.replace(QLatin1Char('\''), QStringLiteral("''"));
        return QLatin1Char('\'') + s + QLatin1Char('\'');
    };

    QProcess unzip;
    unzip.start(QStringLiteral("powershell.exe"),
                {QStringLiteral("-NoProfile"),
                 QStringLiteral("-NonInteractive"),
                 QStringLiteral("-Command"),
                 QStringLiteral("Expand-Archive -LiteralPath %1 -DestinationPath %2 -Force")
                     .arg(psQuote(QDir::toNativeSeparators(zipPath)),
                          psQuote(QDir::toNativeSeparators(extractDir)))});
    if (!unzip.waitForFinished(120000) || unzip.exitCode() != 0) {
        if (errorOut)
            *errorOut = tr("Could not extract the downloaded Windows update archive.");
        return false;
    }

    // Locate extracted root containing LucidQuran.exe (CI wraps inside LucidQuran\)
    QString payloadDir = extractDir;
    if (!QFileInfo::exists(QDir(payloadDir).filePath(QStringLiteral("LucidQuran.exe")))) {
        const QString nested = QDir(extractDir).filePath(QStringLiteral("LucidQuran"));
        if (QFileInfo::exists(QDir(nested).filePath(QStringLiteral("LucidQuran.exe"))))
            payloadDir = nested;
        else {
            if (errorOut)
                *errorOut = tr("Downloaded archive did not contain LucidQuran.exe.");
            return false;
        }
    }

    const QString installDir = QCoreApplication::applicationDirPath();
    const QString exePath = QCoreApplication::applicationFilePath();
    const qint64 pid = QCoreApplication::applicationPid();
    const QString scriptPath = QDir(m_stagingDir).filePath(QStringLiteral("apply_update.ps1"));

    QString ps;
    ps += QStringLiteral("$ErrorActionPreference = 'Stop'\n");
    ps += QStringLiteral("$pidToWait = %1\n").arg(pid);
    ps += QStringLiteral("$src = %1\n").arg(psQuote(QDir::toNativeSeparators(payloadDir)));
    ps += QStringLiteral("$dst = %1\n").arg(psQuote(QDir::toNativeSeparators(installDir)));
    ps += QStringLiteral("$exe = %1\n").arg(psQuote(QDir::toNativeSeparators(exePath)));
    ps += QStringLiteral("$stage = %1\n").arg(psQuote(QDir::toNativeSeparators(m_stagingDir)));
    ps += QStringLiteral(
        "try { Wait-Process -Id $pidToWait -Timeout 30 -ErrorAction SilentlyContinue } catch {}\n"
        "Start-Sleep -Milliseconds 350\n"
        "Copy-Item -Path (Join-Path $src '*') -Destination $dst -Recurse -Force\n"
        "Start-Process -FilePath $exe\n"
        "Start-Sleep -Seconds 1\n"
        "Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue\n");

    QFile sf(scriptPath);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut)
            *errorOut = tr("Could not write Windows updater script.");
        return false;
    }
    sf.write(ps.toUtf8());
    sf.close();

    const bool installWritable = QFileInfo(installDir).isWritable();
    bool started = false;
    if (installWritable) {
        started = QProcess::startDetached(
            QStringLiteral("powershell.exe"),
            {QStringLiteral("-NoProfile"),
             QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
             QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
             QStringLiteral("-File"), QDir::toNativeSeparators(scriptPath)});
    } else {
        // Elevate via UAC when installed under Program Files
        const QString elevateCmd = QStringLiteral(
            "Start-Process powershell.exe -Verb RunAs -WindowStyle Hidden -ArgumentList '-NoProfile','-ExecutionPolicy','Bypass','-File',%1")
            .arg(psQuote(QDir::toNativeSeparators(scriptPath)));
        started = QProcess::startDetached(
            QStringLiteral("powershell.exe"),
            {QStringLiteral("-NoProfile"), QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
             QStringLiteral("-Command"), elevateCmd});
    }

    if (!started) {
        if (errorOut)
            *errorOut = tr("Could not start Windows updater.");
        return false;
    }

    QTimer::singleShot(150, qApp, &QCoreApplication::quit);
    return true;
}
#else
bool UpdateManager::applyLinuxUpdate(const QString &packagePath, QString *errorOut)
{
    const qint64 pid = QCoreApplication::applicationPid();

    if (m_assetKind == QStringLiteral("flatpak") && m_isFlatpak) {
        // Inside Flatpak sandbox: copy to ~/Downloads if writable and hand off via desktop portal.
        QString targetPath = packagePath;
        const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (!downloads.isEmpty() && QFileInfo(downloads).isWritable()) {
            const QString dest = QDir(downloads).filePath(QFileInfo(packagePath).fileName());
            QFile::remove(dest);
            if (QFile::copy(packagePath, dest))
                targetPath = dest;
        }
        m_fallbackCommand = QStringLiteral("flatpak install --user -y %1").arg(shellQuote(targetPath));
        QDesktopServices::openUrl(QUrl::fromLocalFile(targetPath));
        setStatus(QStringLiteral("available"));
        emit toastRequested(tr("Update downloaded — complete install in your software center"));
        return true;
    }

    const QString scriptPath = QDir(m_stagingDir).filePath(QStringLiteral("apply_update.sh"));
    QString script;
    script += QStringLiteral("#!/bin/sh\n");
    script += QStringLiteral("PID=%1\n").arg(pid);
    script += QStringLiteral("PKG=%1\n").arg(shellQuote(packagePath));
    script += QStringLiteral("STAGE=%1\n").arg(shellQuote(m_stagingDir));
    script += QStringLiteral("while kill -0 \"$PID\" 2>/dev/null; do sleep 0.2; done\n");

    if (m_assetKind == QStringLiteral("arch") && m_hasPkexec) {
        const QString exePath = QCoreApplication::applicationFilePath();
        script += QStringLiteral(
            "if pkexec /usr/bin/pacman -U --noconfirm \"$PKG\"; then\n"
            "  nohup %1 >/dev/null 2>&1 &\n"
            "fi\n"
            "rm -rf \"$STAGE\"\n").arg(shellQuote(exePath));
    } else if (m_assetKind == QStringLiteral("flatpak") && m_hasFlatpakCli) {
        script += QStringLiteral(
            "if flatpak install --user -y --reinstall \"$PKG\"; then\n"
            "  nohup flatpak run io.github.trikooo.lucidquran >/dev/null 2>&1 &\n"
            "fi\n"
            "rm -rf \"$STAGE\"\n");
    } else {
        if (errorOut)
            *errorOut = tr("Automatic install is unavailable on this Linux setup. Use the release page or copy the update command.");
        return false;
    }

    QFile sf(scriptPath);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut)
            *errorOut = tr("Could not write updater helper script.");
        return false;
    }
    sf.write(script.toUtf8());
    sf.close();
    sf.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    if (!QProcess::startDetached(QStringLiteral("/bin/sh"), {scriptPath})) {
        if (errorOut)
            *errorOut = tr("Could not start updater process.");
        return false;
    }

    QTimer::singleShot(150, qApp, &QCoreApplication::quit);
    return true;
}
#endif
