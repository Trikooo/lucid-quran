#pragma once

#include <QObject>
#include <QString>

class QQuickWindow;

// Single centralized keyboard shortcut & modal navigation router installed directly on the
// QQuickWindow via eventFilter(). Eliminates scattered QML Shortcut/Keys.onPressed listeners
// and focus traps so shortcuts never stop working after opening or closing any overlay.
class KeyRouter : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString activeModal READ activeModal WRITE setActiveModal NOTIFY activeModalChanged)

public:
    explicit KeyRouter(QObject *parent = nullptr);

    void attachWindow(QQuickWindow *window);

    QString activeModal() const { return m_activeModal; }
    void setActiveModal(const QString &modal);

signals:
    void activeModalChanged();

    // Reading-mode navigation & actions
    void nextTurn();
    void previousTurn();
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
    bool handleReadingKey(int key, Qt::KeyboardModifiers mods, const QString &text);
    bool handleModalKey(int key, Qt::KeyboardModifiers mods, const QString &text);

    QString m_activeModal = QStringLiteral("none");
};
