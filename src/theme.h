#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>

// Unified bespoke Mushaf UI & paper theme system (independent of external desktop themes).
// Provides three cohesive palettes (Mushaf Paper / Night Ink / Warm Sepia) where all
// surfaces, borders, text, and antique-gold accents harmonize with the active reading paper.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QString surface READ surface NOTIFY changed)
    Q_PROPERTY(QString surfaceRaised READ surfaceRaised NOTIFY changed)
    Q_PROPERTY(QString surfaceBorder READ surfaceBorder NOTIFY changed)
    Q_PROPERTY(QString uiText READ uiText NOTIFY changed)
    Q_PROPERTY(QString uiMuted READ uiMuted NOTIFY changed)
    Q_PROPERTY(QString scrim READ scrim NOTIFY changed)
    Q_PROPERTY(bool isDark READ isDark NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int panelRadius READ panelRadius NOTIFY changed)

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
    QString scrim() const { return m_scrim; }
    bool isDark() const { return m_paperMode == Night; }
    int radius() const { return m_radius; }
    int panelRadius() const { return m_radius > 0 ? m_radius : 10; }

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
    void applyUnifiedPalette();
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#9e6f27";
    QString m_surface = "#f7f1e3";
    QString m_surfaceRaised = "#ede4d0";
    QString m_surfaceBorder = "#d5c7ab";
    QString m_uiText = "#1f1912";
    QString m_uiMuted = "#6f624d";
    QString m_scrim = "#14100a";
    int m_paperMode = Cream;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll;
    QTimer m_roundingTimeout;
};
