#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class QQuickWindow;

// Single centralized keyboard shortcut & modal navigation router installed directly on the
// QQuickWindow via eventFilter(). Supports layout-independent physical key mapping (works in
// Arabic & Latin layouts) AND user-customizable action shortcuts with live key capture!
class KeyRouter : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString activeModal READ activeModal WRITE setActiveModal NOTIFY activeModalChanged)
    Q_PROPERTY(QString capturingAction READ capturingAction NOTIFY captureChanged)
    Q_PROPERTY(QVariantList shortcutEntries READ shortcutEntries NOTIFY shortcutsChanged)
    Q_PROPERTY(bool hasCustomShortcuts READ hasCustomShortcuts NOTIFY shortcutsChanged)

public:
    explicit KeyRouter(QObject *parent = nullptr);

    void attachWindow(QQuickWindow *window);

    QString activeModal() const { return m_activeModal; }
    void setActiveModal(const QString &modal);

    QString capturingAction() const { return m_capturingAction; }
    QVariantList shortcutEntries() const;
    bool hasCustomShortcuts() const;

    void loadCustomBindings(const QVariantMap &bindings);
    QVariantMap customBindingsMap() const;

    Q_INVOKABLE QStringList keysFor(const QString &actionId) const;
    Q_INVOKABLE void startCapture(const QString &actionId);
    Q_INVOKABLE void cancelCapture();
    Q_INVOKABLE bool assignShortcut(const QString &actionId, const QString &binding);
    Q_INVOKABLE void resetShortcut(const QString &actionId);
    Q_INVOKABLE void resetAllShortcuts();
    void retranslate();

signals:
    void activeModalChanged();
    void captureChanged();
    void shortcutsChanged();
    void shortcutCaptured(const QString &actionId, const QString &label, const QString &binding);

    // Reading-mode navigation & actions
    void nextTurn(bool isRepeat = false);
    void previousTurn(bool isRepeat = false);
    void turnKeyReleased();
    void firstPage();
    void lastPage();
    void nextSurah();
    void previousSurah();
    void nextJuz();
    void previousJuz();
    void digitPressed(const QString &digit);
    void goKeyPressed(bool shift);
    void selectNextVerse();
    void selectPreviousVerse();
    void toggleBookmark();
    void copyRequested();
    void openSearch(const QString &prefix);
    void openSurahs();
    void openBookmarks();
    void openHelp();
    void openSettings();
    void toggleQuickHud();
    void openTajweedLegend();
    void openTafsir();
    void toggleAudioPlay();
    void stopAudio();
    void cycleAudioMode();
    void cyclePaperMode();
    void toggleTajweed();
    void toggleViewMode();
    void toggleStatus();
    void toggleFullscreen();
    void togglePerfHud();
    void toggleLightingStudio();
    void jumpBack();
    void jumpForward();
    void escapePressed();
    void quitRequested();

    // Modal navigation actions (work regardless of whether TextInput or ListView has focus)
    void modalMove(int delta);
    void modalActivate();
    void modalDelete();
    void modalClose();
    void modalEnsureInputFocus();

    // Keyboard-driven Tafsir panel controls
    void tafsirScroll(int lines);
    void tafsirNextAyah();
    void tafsirPrevAyah();
    void tafsirSwitchEdition(int delta);
    void tafsirSelectEdition(int index);
    void tafsirZoom(int delta);
    void tafsirCopy();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct ActionBinding {
        QString id;
        const char *labelKey = nullptr;
        const char *groupKey = nullptr;
        int defaultKey = 0;
        Qt::KeyboardModifiers defaultMods = Qt::NoModifier;
        int key = 0;
        Qt::KeyboardModifiers mods = Qt::NoModifier;
    };

    void initDefaultBindings();
    bool triggerAction(const QString &id);
    bool matchCustomAction(int key, Qt::KeyboardModifiers mods);
    bool handleCaptureKey(int key, Qt::KeyboardModifiers mods);
    bool handleReadingKey(int key, Qt::KeyboardModifiers mods, const QString &text, bool isRepeat = false);
    bool handleModalKey(int key, Qt::KeyboardModifiers mods, const QString &text);

    static Qt::KeyboardModifiers cleanMods(int key, Qt::KeyboardModifiers mods);
    static QString formatBinding(int key, Qt::KeyboardModifiers mods);
    static QStringList bindingToKeycaps(int key, Qt::KeyboardModifiers mods);
    static bool parseBinding(const QString &str, int &outKey, Qt::KeyboardModifiers &outMods);

    QString m_activeModal = QStringLiteral("none");
    QString m_capturingAction;
    QVector<ActionBinding> m_actions;
};
