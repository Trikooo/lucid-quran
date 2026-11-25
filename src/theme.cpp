// Theme watching adapted from Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Ask hyprctl for Hyprland's effective window rounding so panels match the desktop.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                  ? QStandardPaths::findExecutable("hyprctl") : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();
}

Theme::~Theme() {
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

QString Theme::readColor(const QString &path, const QString &key, const QString &fallback) {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QRegularExpression expression(
            QStringLiteral("^\\s*%1\\s*=\\s*[\"'](#[0-9a-fA-F]{6})[\"']").arg(QRegularExpression::escape(key)),
            QRegularExpression::MultilineOption);
        const auto match = expression.match(QString::fromUtf8(file.readAll()));
        if (match.hasMatch())
            return match.captured(1).toLower();
    }
    return fallback;
}

QString Theme::accentForeground() const {
    const QColor c(m_accent);
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? "black" : "white";
}

void Theme::setPaperMode(int mode) {
    const int normalized = ((mode % 3) + 3) % 3;
    if (normalized == m_paperMode)
        return;
    m_paperMode = normalized;
    emit paperChanged();
}

void Theme::cyclePaperMode() {
    setPaperMode((m_paperMode + 1) % 3);
}

QString Theme::paperModeName() const {
    switch (m_paperMode) {
    case Night: return tr("Night Ink");
    case Sepia: return tr("Warm Sepia");
    default: return tr("Mushaf Paper");
    }
}

QString Theme::desk() const {
    switch (m_paperMode) {
    case Night: return "#0a0b0e";
    case Sepia: return "#171411";
    default: return "#111216";
    }
}

QString Theme::deskEdge() const {
    switch (m_paperMode) {
    case Night: return "#050608";
    case Sepia: return "#0e0c0a";
    default: return "#090a0d";
    }
}

QString Theme::paper() const {
    switch (m_paperMode) {
    case Night: return "#16181e";
    case Sepia: return "#efe5cf";
    default: return "#f8f3e6";
    }
}

QString Theme::paperEdge() const {
    switch (m_paperMode) {
    case Night: return "#12141a";
    case Sepia: return "#e6d8bc";
    default: return "#efe7d4";
    }
}

QString Theme::ink() const {
    switch (m_paperMode) {
    case Night: return "#e8e3d6";
    case Sepia: return "#221b12";
    default: return "#1a1712";
    }
}

QString Theme::inkSubtle() const {
    switch (m_paperMode) {
    case Night: return "#8e8a7d";
    case Sepia: return "#6e5d47";
    default: return "#6d6455";
    }
}

QString Theme::spineShade() const {
    switch (m_paperMode) {
    case Night: return "#000000";
    case Sepia: return "#4a3820";
    default: return "#52442c";
    }
}

void Theme::reload() {
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    const QString colors = m_directory + "/theme/colors.toml";
    const QString accent = readColor(colors, "accent", "#d4a853");
    const QString surface = readColor(colors, "background", "#16181f");
    const QString raised = readColor(colors, "lighter_background", "#1f222c");
    const QString border = readColor(colors, "selection", "#2e3342");
    const QString text = readColor(colors, "foreground", "#e4e7f0");
    QString muted = "#8a91a6";
    if (QFileInfo::exists(colors)) {
        const QColor fg(text), bg(surface);
        const QColor blended(qRound(fg.red() * 0.62 + bg.red() * 0.38),
                             qRound(fg.green() * 0.62 + bg.green() * 0.38),
                             qRound(fg.blue() * 0.62 + bg.blue() * 0.38));
        muted = blended.name(QColor::HexRgb);
    }

    if (accent != m_accent || surface != m_surface || raised != m_surfaceRaised
        || border != m_surfaceBorder || text != m_uiText || muted != m_uiMuted) {
        m_accent = accent;
        m_surface = surface;
        m_surfaceRaised = raised;
        m_surfaceBorder = border;
        m_uiText = text;
        m_uiMuted = muted;
        emit changed();
    }
}
