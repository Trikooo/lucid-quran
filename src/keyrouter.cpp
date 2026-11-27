#include "keyrouter.h"

#include <QKeyEvent>
#include <QQuickWindow>

namespace {

// Resolves a layout-independent physical US-QWERTY Qt::Key so Vim/reading/Ctrl shortcuts
// (hjkl, s, c, b, t, m, y, g, /, [, ], 0-9, Ctrl+K/P/J/N/O/I) work identically whether the
// active XKB keyboard layout is English, Arabic, or any other non-Latin script.
int resolveShortcutKey(const QKeyEvent *ke) {
    const int key = ke->key();
    const bool shift = ke->modifiers().testFlag(Qt::ShiftModifier);

    // 1. Primary path on Linux Wayland & X11: evdev keycode = nativeScanCode() - 8.
    const quint32 sc = ke->nativeScanCode();
    if (sc >= 9) {
        switch (sc - 8) {
        case 2:  return Qt::Key_1;
        case 3:  return Qt::Key_2;
        case 4:  return Qt::Key_3;
        case 5:  return Qt::Key_4;
        case 6:  return Qt::Key_5;
        case 7:  return Qt::Key_6;
        case 8:  return Qt::Key_7;
        case 9:  return Qt::Key_8;
        case 10: return Qt::Key_9;
        case 11: return Qt::Key_0;
        case 12: return Qt::Key_Minus;
        case 13: return Qt::Key_Equal;
        case 16: return Qt::Key_Q;
        case 17: return Qt::Key_W;
        case 18: return Qt::Key_E;
        case 19: return Qt::Key_R;
        case 20: return Qt::Key_T;
        case 21: return Qt::Key_Y;
        case 22: return Qt::Key_U;
        case 23: return Qt::Key_I;
        case 24: return Qt::Key_O;
        case 25: return Qt::Key_P;
        case 26: return shift ? Qt::Key_BraceLeft : Qt::Key_BracketLeft;
        case 27: return shift ? Qt::Key_BraceRight : Qt::Key_BracketRight;
        case 30: return Qt::Key_A;
        case 31: return Qt::Key_S;
        case 32: return Qt::Key_D;
        case 33: return Qt::Key_F;
        case 34: return Qt::Key_G;
        case 35: return Qt::Key_H;
        case 36: return Qt::Key_J;
        case 37: return Qt::Key_K;
        case 38: return Qt::Key_L;
        case 39: return shift ? Qt::Key_Colon : Qt::Key_Semicolon;
        case 44: return Qt::Key_Z;
        case 45: return Qt::Key_X;
        case 46: return Qt::Key_C;
        case 47: return Qt::Key_V;
        case 48: return Qt::Key_B;
        case 49: return Qt::Key_N;
        case 50: return Qt::Key_M;
        case 51: return Qt::Key_Comma;
        case 52: return Qt::Key_Period;
        case 53: return shift ? Qt::Key_Question : Qt::Key_Slash;
        default: break;
        }
    }

    // 2. Fallback for synthetic events (nativeScanCode == 0) or Arabic Unicode keysyms/text:
    // standard Arabic 101/102 PC keyboard positional mapping to QWERTY.
    const QString text = ke->text();
    if (text == QStringLiteral("لا") || text == QStringLiteral("لآ"))
        return Qt::Key_B;

    const int code = (!text.isEmpty() && text.at(0).unicode() >= 0x0600)
        ? int(text.at(0).unicode())
        : key;

    if (code >= 0x0660 && code <= 0x0669)
        return Qt::Key_0 + (code - 0x0660);

    switch (code) {
    case 0x0636: return Qt::Key_Q; // ض
    case 0x0635: return Qt::Key_W; // ص
    case 0x062B: return Qt::Key_E; // ث
    case 0x0642: return Qt::Key_R; // ق
    case 0x0641: return Qt::Key_T; // ف
    case 0x063A: return Qt::Key_Y; // غ
    case 0x0639: return Qt::Key_U; // ع
    case 0x0647: return Qt::Key_I; // ه
    case 0x062E: return Qt::Key_O; // خ
    case 0x062D: return Qt::Key_P; // ح
    case 0x062C: return shift ? Qt::Key_BraceLeft : Qt::Key_BracketLeft;   // ج
    case 0x062F: return shift ? Qt::Key_BraceRight : Qt::Key_BracketRight; // د
    case 0x0634: return Qt::Key_A; // ش
    case 0x0633: return Qt::Key_S; // س
    case 0x064A: return Qt::Key_D; // ي
    case 0x0628: return Qt::Key_F; // ب
    case 0x0644: return Qt::Key_G; // ل
    case 0x0627: return Qt::Key_H; // ا
    case 0x062A: return Qt::Key_J; // ت
    case 0x0646: return Qt::Key_K; // ن
    case 0x0645: return Qt::Key_L; // م
    case 0x0643: return shift ? Qt::Key_Colon : Qt::Key_Semicolon; // ك
    case 0x0626: return Qt::Key_Z; // ئ
    case 0x0621: return Qt::Key_X; // ء
    case 0x0624: return Qt::Key_C; // ؤ
    case 0x0631: return Qt::Key_V; // ر
    case 0x0649: return Qt::Key_N; // ى
    case 0x0629: return Qt::Key_M; // ة
    case 0x0648: return Qt::Key_Comma;  // و
    case 0x0632: return Qt::Key_Period; // ز
    case 0x0638: return shift ? Qt::Key_Question : Qt::Key_Slash; // ظ
    case 0x061F: return Qt::Key_Question; // ؟
    default: break;
    }

    return key;
}

} // namespace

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
    const int rawKey = ke->key();
    const int shortcutKey = resolveShortcutKey(ke);
    const Qt::KeyboardModifiers mods = ke->modifiers();
    const QString text = ke->text();

    // Global function keys work in every mode.
    if (rawKey == Qt::Key_F11) {
        emit toggleFullscreen();
        return true;
    }
    if (rawKey == Qt::Key_F3) {
        emit togglePerfHud();
        return true;
    }

    if (m_activeModal != QLatin1String("none")) {
        // In text-input modals, only use layout-independent keys for Ctrl-modified shortcuts;
        // let unmodified Arabic/Unicode typing go straight to the filter TextInput!
        const bool hasInput = (m_activeModal == QLatin1String("search")
                               || m_activeModal == QLatin1String("surahs"));
        const int modalKey = (hasInput && !mods.testFlag(Qt::ControlModifier)) ? rawKey : shortcutKey;
        return handleModalKey(modalKey, mods, text);
    }

    return handleReadingKey(shortcutKey, mods, text);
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

    if (m_activeModal == QLatin1String("settings")) {
        if (key == Qt::Key_Comma) {
            emit modalClose();
            return true;
        }
        return true; // swallow stray reading keys while settings page is open
    }

    if (m_activeModal == QLatin1String("tafsir")) {
        const bool shift = mods.testFlag(Qt::ShiftModifier);
        if (!ctrl && !alt && key == Qt::Key_E) {
            emit modalClose();
            return true;
        }
        // Smooth scrolling inside Tafsir text (J/K, arrows, Space/PgDn/PgUp, Ctrl+D/U).
        if (!ctrl && !alt && (key == Qt::Key_J || key == Qt::Key_Down)) {
            emit tafsirScroll(1);
            return true;
        }
        if (!ctrl && !alt && (key == Qt::Key_K || key == Qt::Key_Up)) {
            emit tafsirScroll(-1);
            return true;
        }
        if ((key == Qt::Key_Space && !shift) || key == Qt::Key_PageDown || (ctrl && key == Qt::Key_D)) {
            emit tafsirScroll(8);
            return true;
        }
        if ((key == Qt::Key_Space && shift) || key == Qt::Key_PageUp || (ctrl && key == Qt::Key_U)) {
            emit tafsirScroll(-8);
            return true;
        }
        // Step between Ayahs live while keeping Tafsir open!
        if (!ctrl && !alt && (key == Qt::Key_Right || key == Qt::Key_BracketRight || text == QLatin1String("]"))) {
            emit tafsirNextAyah();
            return true;
        }
        if (!ctrl && !alt && (key == Qt::Key_Left || key == Qt::Key_BracketLeft || text == QLatin1String("["))) {
            emit tafsirPrevAyah();
            return true;
        }
        // Switch between Tafasir via Tab / Shift+Tab or 1..9!
        if (key == Qt::Key_Tab) {
            emit tafsirSwitchEdition(shift ? -1 : 1);
            return true;
        }
        if (key == Qt::Key_Backtab) {
            emit tafsirSwitchEdition(-1);
            return true;
        }
        if (!ctrl && !alt && !shift && key >= Qt::Key_1 && key <= Qt::Key_9) {
            emit tafsirSelectEdition(key - Qt::Key_1);
            return true;
        }
        if (!ctrl && !alt && !shift && key == Qt::Key_0) {
            emit tafsirSelectEdition(9);
            return true;
        }
        // Listen to Al-Minshawi right from inside Tafsir!
        if (!ctrl && !alt && key == Qt::Key_P) {
            if (shift)
                emit stopAudio();
            else
                emit toggleAudioPlay();
            return true;
        }
        if (!ctrl && !alt && !shift && key == Qt::Key_A) {
            emit cycleAudioMode();
            return true;
        }
        // Adjust Tafsir font size, bookmark, copy.
        if (key == Qt::Key_Plus || key == Qt::Key_Equal || text == QLatin1String("+")) {
            emit tafsirZoom(1);
            return true;
        }
        if (key == Qt::Key_Minus || text == QLatin1String("-")) {
            emit tafsirZoom(-1);
            return true;
        }
        if (!ctrl && !alt && !shift && key == Qt::Key_M) {
            emit toggleBookmark();
            return true;
        }
        if (!ctrl && !alt && !shift && key == Qt::Key_Y) {
            emit tafsirCopy();
            return true;
        }
        return true; // swallow stray keys while reading Tafsir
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
        if (key == Qt::Key_Period) {
            emit toggleQuickHud();
            return true;
        }
        if (key == Qt::Key_Comma) {
            emit openSettings();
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

    // Verse selection, Tafsir, Audio recitation, bookmark, copy
    if (key == Qt::Key_Return || key == Qt::Key_Enter || (!shift && key == Qt::Key_E)) {
        emit openTafsir();
        return true;
    }
    if (key == Qt::Key_P) {
        if (shift)
            emit stopAudio();
        else
            emit toggleAudioPlay();
        return true;
    }
    if (!shift && key == Qt::Key_A) {
        emit cycleAudioMode();
        return true;
    }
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
    if ((!shift && key == Qt::Key_R) || (shift && key == Qt::Key_C)) {
        emit openTajweedLegend();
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
    if (!shift && key == Qt::Key_Comma) {
        emit openSettings();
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
