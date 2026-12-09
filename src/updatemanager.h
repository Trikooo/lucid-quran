#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantMap>

// Cross-platform GitHub Releases update checker and in-place self-updater.
// Queries https://api.github.com/repos/Trikooo/lucid-quran/releases/latest,
// matches the current OS + CPU architecture asset, streams downloads with
// live progress/speed, and applies updates in-place (macOS .app swap,
// Windows portable directory swap, Linux Flatpak / Arch pacman).
class UpdateManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
    Q_PROPERTY(QString latestTag READ latestTag NOTIFY changed)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY changed)
    Q_PROPERTY(bool bannerVisible READ bannerVisible NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY changed)
    Q_PROPERTY(QString releaseUrl READ releaseUrl NOTIFY changed)
    Q_PROPERTY(QString assetName READ assetName NOTIFY changed)
    Q_PROPERTY(QString assetSizeLabel READ assetSizeLabel NOTIFY changed)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY progressChanged)
    Q_PROPERTY(QString downloadDetail READ downloadDetail NOTIFY progressChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY changed)
    Q_PROPERTY(QString lastCheckedLabel READ lastCheckedLabel NOTIFY changed)
    Q_PROPERTY(QString platformLabel READ platformLabel CONSTANT)
    Q_PROPERTY(bool canSelfUpdate READ canSelfUpdate NOTIFY changed)
    Q_PROPERTY(QString primaryActionLabel READ primaryActionLabel NOTIFY changed)
    Q_PROPERTY(QString fallbackCommand READ fallbackCommand NOTIFY changed)
    Q_PROPERTY(bool autoCheck READ autoCheck WRITE setAutoCheck NOTIFY changed)
    Q_PROPERTY(bool isMacOS READ isMacOS CONSTANT)
    Q_PROPERTY(QString repoUrl READ repoUrl CONSTANT)

public:
    explicit UpdateManager(const QString &stateDirectory = {}, QObject *parent = nullptr);
    ~UpdateManager() override;

    QString currentVersion() const { return m_currentVersion; }
    QString latestVersion() const { return m_latestVersion; }
    QString latestTag() const { return m_latestTag; }
    bool updateAvailable() const { return m_updateAvailable; }
    bool bannerVisible() const;
    QString status() const { return m_status; }
    bool busy() const;
    QString releaseNotes() const { return m_releaseNotes; }
    QString releaseUrl() const { return m_releaseUrl; }
    QString assetName() const { return m_assetName; }
    QString assetSizeLabel() const { return m_assetSizeLabel; }
    double downloadProgress() const { return m_downloadProgress; }
    QString downloadDetail() const { return m_downloadDetail; }
    QString errorMessage() const { return m_errorMessage; }
    QString lastCheckedLabel() const;
    QString platformLabel() const { return m_platformLabel; }
    bool canSelfUpdate() const { return m_canSelfUpdate; }
    QString primaryActionLabel() const;
    QString fallbackCommand() const { return m_fallbackCommand; }
    bool autoCheck() const { return m_autoCheck; }
    void setAutoCheck(bool enabled);
    bool isMacOS() const;
    QString repoUrl() const { return QStringLiteral("https://github.com/Trikooo/lucid-quran"); }

    Q_INVOKABLE void checkForUpdates(bool userInitiated = true);
    Q_INVOKABLE void startUpdate();
    Q_INVOKABLE void relaunchToUpdate();
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void dismissBanner();
    Q_INVOKABLE void openReleasePage();
    Q_INVOKABLE void openRepoPage();
    Q_INVOKABLE void copyFallbackCommand();
    Q_INVOKABLE void scheduleStartupCheck();
    Q_INVOKABLE void simulateAvailableUpdate(const QString &version, const QString &notes = {});

    // Pure testable helpers
    static int compareVersions(const QString &a, const QString &b);
    static QString normalizeVersion(const QString &raw);
    static QString formatBytes(qint64 bytes);
    static QVariantMap selectBestAsset(const QJsonArray &assets,
                                       const QString &osKey,
                                       const QString &archKey,
                                       bool isFlatpak,
                                       bool isArchLinux);
    bool applyReleaseJson(const QByteArray &jsonBytes, bool userInitiated);

signals:
    void changed();
    void progressChanged();
    void toastRequested(const QString &message);

private:
    void loadState();
    void saveState() const;
    QString stateFilePath() const;
    void detectPlatform();
    void setStatus(const QString &status, const QString &error = {});
    void onCheckFinished(QNetworkReply *reply, bool userInitiated);
    void beginDownload();
    void beginSimulatedDownload();
    void onDownloadReadyRead();
    void onDownloadProgress(qint64 received, qint64 total);
    void onDownloadFinished();
    bool applyDownloadedUpdate(const QString &downloadedFilePath, QString *errorOut);

#if defined(Q_OS_MACOS)
    bool applyMacUpdate(const QString &dmgPath, QString *errorOut);
#elif defined(Q_OS_WIN)
    bool applyWindowsUpdate(const QString &zipPath, QString *errorOut);
#else
    bool applyLinuxUpdate(const QString &packagePath, QString *errorOut);
#endif

    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_checkReply;
    QPointer<QNetworkReply> m_downloadReply;
    QFile m_downloadFile;
    QElapsedTimer m_downloadTimer;
    QPointer<QTimer> m_simTimer;
    QString m_stagingDir;
    QString m_downloadPath;
    QString m_stagedFilePath;
    bool m_simulated = false;

    QString m_stateDirectory;
    QString m_currentVersion;
    QString m_latestVersion;
    QString m_latestTag;
    bool m_updateAvailable = false;
    QString m_status = QStringLiteral("idle");
    QString m_releaseNotes;
    QString m_releaseUrl = QStringLiteral("https://github.com/Trikooo/lucid-quran/releases/latest");
    QString m_assetName;
    QString m_assetUrl;
    qint64 m_assetSize = 0;
    QString m_assetSizeLabel;
    QString m_assetKind; // "dmg", "zip", "arch", "flatpak"
    double m_downloadProgress = 0.0;
    QString m_downloadDetail;
    QString m_errorMessage;
    QDateTime m_lastCheckedUtc;
    QString m_dismissedVersion;
    bool m_autoCheck = true;

    QString m_osKey;      // "macos", "windows", "linux"
    QString m_archKey;    // "arm64", "x86_64"
    bool m_isFlatpak = false;
    bool m_isArchLinux = false;
    bool m_hasFlatpakCli = false;
    bool m_hasPkexec = false;
    QString m_platformLabel;
    bool m_canSelfUpdate = false;
    QString m_fallbackCommand;
};
