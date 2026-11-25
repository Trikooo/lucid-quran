#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Follows Omarchy's live accent and Hyprland corner rounding, and provides
// three serene paper palettes for reading the mushaf (Cream, Night, Sepia).
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QString surface READ surface NOTIFY changed)
    Q_PROPERTY(QString surfaceRaised READ surfaceRaised NOTIFY changed)
    Q_PROPERTY(QString surfaceBorder READ surfaceBorder NOTIFY changed)
    Q_PROPERTY(QString uiText READ uiText NOTIFY changed)
    Q_PROPERTY(QString uiMuted READ uiMuted NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)

    Q_PROPERTY(int paperMode READ paperMode WRITE setPaperMode NOTIFY paperChanged)
    Q_PROPERTY(QString paperModeName READ paperModeName NOTIFY paperChanged)
    Q_PROPERTY(QString desk READ desk NOTIFY paperChanged)
    Q_PROPERTY(QString deskEdge READ deskEdge NOTIFY paperChanged)
    Q_PROPERTY(QString paper READ paper NOTIFY paperChanged)
    Q_PROPERTY(QString paperEdge READ paperEdge NOTIFY paperChanged)
    Q_PROPERTY(QString ink READ ink NOTIFY paperChanged)
    Q_PROPERTY(QString inkSubtle READ inkSubtle NOTIFY paperChanged)
    Q_PROPERTY(QString spineShade READ spineShade NOTIFY paperChanged)

public:
    enum PaperMode {
        Cream = 0,
        Night = 1,
        Sepia = 2
    };
    Q_ENUM(PaperMode)

    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr,
                   const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return m_accent; }
    QString accentForeground() const;
    QString surface() const { return m_surface; }
    QString surfaceRaised() const { return m_surfaceRaised; }
    QString surfaceBorder() const { return m_surfaceBorder; }
    QString uiText() const { return m_uiText; }
    QString uiMuted() const { return m_uiMuted; }
    int radius() const { return m_radius; }

    int paperMode() const { return m_paperMode; }
    void setPaperMode(int mode);
    Q_INVOKABLE void cyclePaperMode();
    QString paperModeName() const;

    QString desk() const;
    QString deskEdge() const;
    QString paper() const;
    QString paperEdge() const;
    QString ink() const;
    QString inkSubtle() const;
    QString spineShade() const;

    static QString readColor(const QString &path, const QString &key, const QString &fallback);

signals:
    void changed();
    void paperChanged();

private:
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#d4a853";
    QString m_surface = "#16181f";
    QString m_surfaceRaised = "#1f222c";
    QString m_surfaceBorder = "#2e3342";
    QString m_uiText = "#e4e7f0";
    QString m_uiMuted = "#8a91a6";
    int m_paperMode = Cream;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll;
    QTimer m_roundingTimeout;
};
