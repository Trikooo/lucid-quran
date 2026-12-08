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
      m_directory(directory) {
    // Ask hyprctl for Hyprland's effective window rounding so outer chrome harmonizes when set.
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
    applyUnifiedPalette();
    refreshRounding();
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
    switch (m_paperMode) {
    case Night: return "#14110c";
    case Sepia: return "#fffaf0";
    default:    return "#fffdf7";
    }
}

void Theme::setPaperMode(int mode) {
    const int normalized = ((mode % 3) + 3) % 3;
    if (normalized == m_paperMode)
        return;
    m_paperMode = normalized;
    applyUnifiedPalette();
    emit paperChanged();
    emit changed();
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
    case Night: return "#090a0d";
    case Sepia: return "#16120e";
    default: return "#141210";
    }
}

QString Theme::deskEdge() const {
    switch (m_paperMode) {
    case Night: return "#040507";
    case Sepia: return "#0d0a08";
    default: return "#0c0b09";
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
    case Night: return "#ded8ca";
    case Sepia: return "#352b20";
    default: return "#2c2720";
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

void Theme::applyUnifiedPalette() {
    switch (m_paperMode) {
    case Night:
        m_accent        = "#d4a853";
        m_surface       = "#171920";
        m_surfaceRaised = "#20232d";
        m_surfaceBorder = "#303545";
        m_uiText        = "#ece6d9";
        m_uiMuted       = "#9297a8";
        m_scrim         = "#040507";
        break;
    case Sepia:
        m_accent        = "#8f5f1e";
        m_surface       = "#ede2ca";
        m_surfaceRaised = "#e2d3b5";
        m_surfaceBorder = "#c8b38d";
        m_uiText        = "#231a10";
        m_uiMuted       = "#6c5941";
        m_scrim         = "#15100a";
        break;
    default: // Cream (Mushaf Paper)
        m_accent        = "#9e6f27";
        m_surface       = "#f7f1e3";
        m_surfaceRaised = "#ede4d0";
        m_surfaceBorder = "#d5c7ab";
        m_uiText        = "#1f1912";
        m_uiMuted       = "#6f624d";
        m_scrim         = "#14100a";
        break;
    }
}
