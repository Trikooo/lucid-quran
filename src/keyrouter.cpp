#include "keyrouter.h"

#include <QKeyEvent>
#include <QQuickWindow>

KeyRouter::KeyRouter(QObject *parent)
    : QObject(parent) {}

void KeyRouter::attachWindow(QQuickWindow *window) {
    if (window)
        window->installEventFilter(this);
}

void KeyRouter::setActiveModal(const QString &modal) {
    const QString norm = modal.isEmpty() ? QStringLiteral("none") : modal;
    if (m_activeModal == norm)
        return;
    m_activeModal = norm;
    emit activeModalChanged();
}

bool KeyRouter::eventFilter(QObject *watched, QEvent *event) {
    Q_UNUSED(watched);
    if (event->type() != QEvent::KeyPress)
        return false;

    auto *ke = static_cast<QKeyEvent *>(event);
    const int key = ke->key();
    const Qt::KeyboardModifiers mods = ke->modifiers();
    const QString text = ke->text();

    // Global function keys work in every mode.
    if (key == Qt::Key_F11) {
        emit toggleFullscreen();
        return true;
    }
    if (key == Qt::Key_F3) {
        emit togglePerfHud();
        return true;
    }

    if (m_activeModal != QLatin1String("none"))
        return handleModalKey(key, mods, text);

    return handleReadingKey(key, mods, text);
}

bool KeyRouter::handleModalKey(int key, Qt::KeyboardModifiers mods, const QString &text) {
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool hasInput = (m_activeModal == QLatin1String("search")
                           || m_activeModal == QLatin1String("surahs"));

    if (key == Qt::Key_Escape) {
        emit modalClose();
        return true;
    }

    if (m_activeModal == QLatin1String("help")) {
        if (key == Qt::Key_Question || text == QLatin1String("?")) {
            emit modalClose();
            return true;
        }
        return true; // swallow stray keys while help sheet is open
    }

    // Unified list navigation across Search, Surahs, and Bookmarks regardless of inner focus.
    if (key == Qt::Key_Down || (ctrl && key == Qt::Key_N) || (ctrl && key == Qt::Key_J)) {
        emit modalMove(1);
        return true;
    }
    if (key == Qt::Key_Up || (ctrl && key == Qt::Key_P) || (ctrl && key == Qt::Key_K)) {
        emit modalMove(-1);
        return true;
    }
    if (key == Qt::Key_PageDown) {
        emit modalMove(m_activeModal == QLatin1String("surahs") ? 10 : 6);
        return true;
    }
    if (key == Qt::Key_PageUp) {
        emit modalMove(m_activeModal == QLatin1String("surahs") ? -10 : -6);
        return true;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        emit modalActivate();
        return true;
    }

    if (m_activeModal == QLatin1String("bookmarks")) {
        if (!ctrl && !alt && key == Qt::Key_J) {
            emit modalMove(1);
            return true;
        }
        if (!ctrl && !alt && key == Qt::Key_K) {
            emit modalMove(-1);
            return true;
        }
        if (key == Qt::Key_Delete || key == Qt::Key_Backspace || (!ctrl && !alt && key == Qt::Key_X)) {
            emit modalDelete();
            return true;
        }
        if (!ctrl && !alt && key == Qt::Key_B) {
            emit modalClose();
            return true;
        }
        return true;
    }

    // Search & Surahs: allow switching modal cleanly with Ctrl+K/Ctrl+P, and route all text
    // editing keys straight to the filter TextInput (auto-restoring focus if user clicked list).
    if (hasInput) {
        if (ctrl && (key == Qt::Key_K || key == Qt::Key_P)) {
            if (m_activeModal != QLatin1String("search"))
                emit openSearch(QString());
            else
                emit modalEnsureInputFocus();
            return true;
        }
        // Let TextInput handle printable characters, Backspace, Delete, Left/Right, Home/End,
        // Ctrl+A/C/V/X/Z, and IME composition. Ensure it has active focus first!
        if (!text.isEmpty() || key == Qt::Key_Backspace || key == Qt::Key_Delete)
            emit modalEnsureInputFocus();
        return false;
    }

    return false;
}

bool KeyRouter::handleReadingKey(int key, Qt::KeyboardModifiers mods, const QString &text) {
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool meta = mods.testFlag(Qt::MetaModifier);

    if (alt || meta)
        return false;

    if (ctrl) {
        if (key == Qt::Key_K || key == Qt::Key_P) {
            emit openSearch(QString());
            return true;
        }
        if (key == Qt::Key_O) {
            emit jumpBack();
            return true;
        }
        if (key == Qt::Key_I) {
            emit jumpForward();
            return true;
        }
        return false;
    }

    if (key == Qt::Key_Escape) {
        emit escapePressed();
        return true;
    }

    // Page turning
    if (key == Qt::Key_Space) {
        if (shift)
            emit previousTurn();
        else
            emit nextTurn();
        return true;
    }
    if (key == Qt::Key_Right || key == Qt::Key_PageDown || (!shift && key == Qt::Key_L)) {
        emit nextTurn();
        return true;
    }
    if (key == Qt::Key_Left || key == Qt::Key_PageUp || (!shift && key == Qt::Key_H)) {
        emit previousTurn();
        return true;
    }
    if (key == Qt::Key_Home) {
        emit firstPage();
        return true;
    }
    if (key == Qt::Key_End) {
        emit lastPage();
        return true;
    }

    // Surah & Juz navigation
    if (key == Qt::Key_BracketRight || text == QLatin1String("]")) {
        emit nextSurah();
        return true;
    }
    if (key == Qt::Key_BracketLeft || text == QLatin1String("[")) {
        emit previousSurah();
        return true;
    }
    if (key == Qt::Key_BraceRight || text == QLatin1String("}")) {
        emit nextJuz();
        return true;
    }
    if (key == Qt::Key_BraceLeft || text == QLatin1String("{")) {
        emit previousJuz();
        return true;
    }

    // Numeric page jump prefix (0-9) and g/G
    if (!shift && key >= Qt::Key_0 && key <= Qt::Key_9) {
        emit digitPressed(QString::number(key - Qt::Key_0));
        return true;
    }
    if (key == Qt::Key_G) {
        emit goKeyPressed(shift);
        return true;
    }

    // Verse selection, bookmark, copy
    if (key == Qt::Key_Down || (!shift && key == Qt::Key_J)) {
        emit selectNextVerse();
        return true;
    }
    if (key == Qt::Key_Up || (!shift && key == Qt::Key_K)) {
        emit selectPreviousVerse();
        return true;
    }
    if (!shift && key == Qt::Key_M) {
        emit toggleBookmark();
        return true;
    }
    if (!shift && key == Qt::Key_Y) {
        emit copyRequested();
        return true;
    }
    if ((!shift && key == Qt::Key_C) || (shift && key == Qt::Key_T)) {
        emit toggleTajweed();
        return true;
    }

    // Overlays & view toggles
    if (key == Qt::Key_Slash || key == Qt::Key_Colon || text == QLatin1String("/") || text == QLatin1String(":")) {
        emit openSearch(QString());
        return true;
    }
    if (!shift && key == Qt::Key_S) {
        emit openSurahs();
        return true;
    }
    if (!shift && key == Qt::Key_B) {
        emit openBookmarks();
        return true;
    }
    if (key == Qt::Key_Question || text == QLatin1String("?")) {
        emit openHelp();
        return true;
    }
    if (!shift && key == Qt::Key_T) {
        emit cyclePaperMode();
        return true;
    }
    if (!shift && key == Qt::Key_V) {
        emit toggleViewMode();
        return true;
    }
    if (!shift && key == Qt::Key_I) {
        emit toggleStatus();
        return true;
    }
    if (!shift && key == Qt::Key_F) {
        emit toggleFullscreen();
        return true;
    }
    if (!shift && key == Qt::Key_Q) {
        emit quitRequested();
        return true;
    }

    return false;
}
