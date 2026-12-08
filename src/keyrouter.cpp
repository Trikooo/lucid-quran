#include "keyrouter.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>

namespace {

// Resolves a layout-independent physical US-QWERTY Qt::Key so Vim/reading/Ctrl shortcuts
// (hjkl, s, c, b, t, m, y, g, /, [, ], 0-9, Ctrl+K/P/J/N/O/I) work identically whether the
// active XKB keyboard layout is English, Arabic, or any other non-Latin script.
int resolveShortcutKey(const QKeyEvent *ke) {
    const int key = ke->key();
    const bool shift = ke->modifiers().testFlag(Qt::ShiftModifier);

    // 1. Primary path on Linux Wayland & X11: evdev keycode = nativeScanCode() - 8.
#ifdef Q_OS_LINUX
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
#endif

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

bool isShiftedPunctuationKey(int key) {
    return key == Qt::Key_Question || key == Qt::Key_Colon
        || key == Qt::Key_BraceLeft || key == Qt::Key_BraceRight
        || key == Qt::Key_Plus || key == Qt::Key_Exclam
        || key == Qt::Key_At || key == Qt::Key_NumberSign;
}

QString keyToken(int key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return QString(QChar('A' + (key - Qt::Key_A)));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return QString::number(key - Qt::Key_0);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
        return QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
    switch (key) {
    case Qt::Key_Space:        return QStringLiteral("Space");
    case Qt::Key_Return:
    case Qt::Key_Enter:        return QStringLiteral("Enter");
    case Qt::Key_Tab:          return QStringLiteral("Tab");
    case Qt::Key_Comma:        return QStringLiteral(",");
    case Qt::Key_Period:       return QStringLiteral(".");
    case Qt::Key_Slash:        return QStringLiteral("/");
    case Qt::Key_Question:     return QStringLiteral("?");
    case Qt::Key_Semicolon:    return QStringLiteral(";");
    case Qt::Key_Colon:        return QStringLiteral(":");
    case Qt::Key_BracketLeft:  return QStringLiteral("[");
    case Qt::Key_BracketRight: return QStringLiteral("]");
    case Qt::Key_BraceLeft:    return QStringLiteral("{");
    case Qt::Key_BraceRight:   return QStringLiteral("}");
    case Qt::Key_Minus:        return QStringLiteral("-");
    case Qt::Key_Equal:        return QStringLiteral("=");
    case Qt::Key_Plus:         return QStringLiteral("+");
    case Qt::Key_Backslash:    return QStringLiteral("\\");
    case Qt::Key_QuoteLeft:    return QStringLiteral("`");
    case Qt::Key_Left:         return QStringLiteral("←");
    case Qt::Key_Right:        return QStringLiteral("→");
    case Qt::Key_Up:           return QStringLiteral("↑");
    case Qt::Key_Down:         return QStringLiteral("↓");
    default:                   return {};
    }
}

int parseKeyToken(const QString &tok) {
    if (tok.size() == 1) {
        const QChar c = tok.at(0).toUpper();
        if (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
            return Qt::Key_A + (c.unicode() - 'A');
        if (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            return Qt::Key_0 + (c.unicode() - '0');
        switch (tok.at(0).unicode()) {
        case ',': return Qt::Key_Comma;
        case '.': return Qt::Key_Period;
        case '/': return Qt::Key_Slash;
        case '?': return Qt::Key_Question;
        case ';': return Qt::Key_Semicolon;
        case ':': return Qt::Key_Colon;
        case '[': return Qt::Key_BracketLeft;
        case ']': return Qt::Key_BracketRight;
        case '{': return Qt::Key_BraceLeft;
        case '}': return Qt::Key_BraceRight;
        case '-': return Qt::Key_Minus;
        case '=': return Qt::Key_Equal;
        case '+': return Qt::Key_Plus;
        case '\\': return Qt::Key_Backslash;
        case '`': return Qt::Key_QuoteLeft;
        default: break;
        }
    }
    const QString up = tok.toUpper();
    if (up.startsWith(QLatin1Char('F')) && up.size() <= 3) {
        bool ok = false;
        const int n = up.mid(1).toInt(&ok);
        if (ok && n >= 1 && n <= 12)
            return Qt::Key_F1 + (n - 1);
    }
    if (up == QLatin1String("SPACE")) return Qt::Key_Space;
    if (up == QLatin1String("ENTER") || up == QLatin1String("RETURN")) return Qt::Key_Return;
    if (up == QLatin1String("TAB")) return Qt::Key_Tab;
    return 0;
}

} // namespace

KeyRouter::KeyRouter(QObject *parent)
    : QObject(parent) {
    initDefaultBindings();
}

void KeyRouter::initDefaultBindings() {
    m_actions = {
        // Study & Audio
        { "openTafsir",          "Open Tafsir for focused verse",       "STUDY & AUDIO", Qt::Key_E,        Qt::NoModifier,    Qt::Key_E,        Qt::NoModifier },
        { "toggleAudio",         "Play or pause Al-Minshawi",           "STUDY & AUDIO", Qt::Key_P,        Qt::NoModifier,    Qt::Key_P,        Qt::NoModifier },
        { "stopAudio",           "Stop audio recitation",               "STUDY & AUDIO", Qt::Key_P,        Qt::ShiftModifier, Qt::Key_P,        Qt::ShiftModifier },
        { "cycleAudioMode",      "Cycle recitation mode",               "STUDY & AUDIO", Qt::Key_A,        Qt::NoModifier,    Qt::Key_A,        Qt::NoModifier },
        { "toggleBookmark",      "Bookmark verse or page",              "STUDY & AUDIO", Qt::Key_M,        Qt::NoModifier,    Qt::Key_M,        Qt::NoModifier },
        { "copyVerse",           "Copy focused verse or page",          "STUDY & AUDIO", Qt::Key_Y,        Qt::NoModifier,    Qt::Key_Y,        Qt::NoModifier },

        // Navigation
        { "openSearch",          "Open omni-search",                    "NAVIGATION",    Qt::Key_Slash,    Qt::NoModifier,    Qt::Key_Slash,    Qt::NoModifier },
        { "openSurahs",          "Open Surah index",                    "NAVIGATION",    Qt::Key_S,        Qt::NoModifier,    Qt::Key_S,        Qt::NoModifier },
        { "openBookmarks",       "Open Bookmarks",                      "NAVIGATION",    Qt::Key_B,        Qt::NoModifier,    Qt::Key_B,        Qt::NoModifier },

        // Appearance & Tools
        { "cycleTheme",          "Cycle theme (Paper / Night / Sepia)", "VIEW & TOOLS",  Qt::Key_T,        Qt::NoModifier,    Qt::Key_T,        Qt::NoModifier },
        { "toggleTajweed",       "Toggle Tajweed colors",               "VIEW & TOOLS",  Qt::Key_C,        Qt::NoModifier,    Qt::Key_C,        Qt::NoModifier },
        { "toggleTajweedLegend", "Toggle printed Tajweed legend",       "VIEW & TOOLS",  Qt::Key_R,        Qt::NoModifier,    Qt::Key_R,        Qt::NoModifier },
        { "toggleViewMode",      "Toggle two-page / single page",       "VIEW & TOOLS",  Qt::Key_V,        Qt::NoModifier,    Qt::Key_V,        Qt::NoModifier },
        { "toggleQuickHud",      "Toggle quick action bar",             "VIEW & TOOLS",  Qt::Key_Period,   Qt::ControlModifier, Qt::Key_Period, Qt::ControlModifier },
        { "openSettings",        "Open settings",                       "VIEW & TOOLS",  Qt::Key_Comma,    Qt::NoModifier,    Qt::Key_Comma,    Qt::NoModifier },
        { "toggleStatus",        "Show reading status",                 "VIEW & TOOLS",  Qt::Key_I,        Qt::NoModifier,    Qt::Key_I,        Qt::NoModifier },
        { "toggleFullscreen",    "Toggle fullscreen",                   "VIEW & TOOLS",  Qt::Key_F,        Qt::NoModifier,    Qt::Key_F,        Qt::NoModifier },
        { "togglePerfHud",       "Toggle performance HUD",              "VIEW & TOOLS",  Qt::Key_F3,       Qt::NoModifier,    Qt::Key_F3,       Qt::NoModifier },
        { "toggleLightingStudio","Open Lighting Studio",                "VIEW & TOOLS",  Qt::Key_F4,       Qt::NoModifier,    Qt::Key_F4,       Qt::NoModifier },
        { "openHelp",            "Show keyboard shortcuts",             "VIEW & TOOLS",  Qt::Key_Question, Qt::NoModifier,    Qt::Key_Question, Qt::NoModifier },
    };
}

void KeyRouter::attachWindow(QQuickWindow *window) {
    if (window)
        window->installEventFilter(this);
}

void KeyRouter::setActiveModal(const QString &modal) {
    const QString norm = modal.isEmpty() ? QStringLiteral("none") : modal;
    if (m_activeModal == norm)
        return;
    m_activeModal = norm;
    if (m_activeModal != QLatin1String("settings") && !m_capturingAction.isEmpty()) {
        m_capturingAction.clear();
        emit captureChanged();
    }
    emit activeModalChanged();
}

Qt::KeyboardModifiers KeyRouter::cleanMods(int key, Qt::KeyboardModifiers mods) {
    Qt::KeyboardModifiers out = Qt::NoModifier;
    if (mods.testFlag(Qt::ControlModifier))
        out |= Qt::ControlModifier;
    if (mods.testFlag(Qt::AltModifier))
        out |= Qt::AltModifier;
    if (mods.testFlag(Qt::ShiftModifier) && !isShiftedPunctuationKey(key))
        out |= Qt::ShiftModifier;
    return out;
}

QString KeyRouter::formatBinding(int key, Qt::KeyboardModifiers mods) {
    const QString tok = keyToken(key);
    if (tok.isEmpty())
        return {};
    QStringList parts;
    if (mods.testFlag(Qt::ControlModifier)) parts.append(QStringLiteral("Ctrl"));
    if (mods.testFlag(Qt::AltModifier))     parts.append(QStringLiteral("Alt"));
    if (mods.testFlag(Qt::ShiftModifier))   parts.append(QStringLiteral("Shift"));
    parts.append(tok);
    return parts.join(QLatin1Char('+'));
}

QStringList KeyRouter::bindingToKeycaps(int key, Qt::KeyboardModifiers mods) {
    const QString tok = keyToken(key);
    if (tok.isEmpty())
        return {};
    QStringList out;
    if (mods.testFlag(Qt::ControlModifier)) out.append(QStringLiteral("Ctrl"));
    if (mods.testFlag(Qt::AltModifier))     out.append(QStringLiteral("Alt"));
    if (mods.testFlag(Qt::ShiftModifier))   out.append(QStringLiteral("⇧"));
    out.append(tok);
    return out;
}

bool KeyRouter::parseBinding(const QString &str, int &outKey, Qt::KeyboardModifiers &outMods) {
    const QString s = str.trimmed();
    if (s.isEmpty())
        return false;
    Qt::KeyboardModifiers mods = Qt::NoModifier;
    // Handle literal "+" key cleanly as well as "Ctrl+." / "Shift+P".
    QStringList parts;
    if (s == QLatin1String("+")) {
        parts = { QStringLiteral("+") };
    } else if (s.endsWith(QLatin1String("++"))) {
        parts = s.left(s.size() - 2).split(QLatin1Char('+'), Qt::SkipEmptyParts);
        parts.append(QStringLiteral("+"));
    } else {
        parts = s.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    }
    if (parts.isEmpty())
        return false;
    const int k = parseKeyToken(parts.last());
    if (k == 0)
        return false;
    for (int i = 0; i + 1 < parts.size(); ++i) {
        const QString m = parts[i].toLower();
        if (m == QLatin1String("ctrl") || m == QLatin1String("control"))
            mods |= Qt::ControlModifier;
        else if (m == QLatin1String("alt"))
            mods |= Qt::AltModifier;
        else if (m == QLatin1String("shift"))
            mods |= Qt::ShiftModifier;
    }
    outKey = k;
    outMods = cleanMods(k, mods);
    return true;
}

void KeyRouter::loadCustomBindings(const QVariantMap &bindings) {
    bool changed = false;
    for (ActionBinding &a : m_actions) {
        a.key = a.defaultKey;
        a.mods = a.defaultMods;
        if (bindings.contains(a.id)) {
            int k = 0;
            Qt::KeyboardModifiers m = Qt::NoModifier;
            if (parseBinding(bindings.value(a.id).toString(), k, m)) {
                a.key = k;
                a.mods = m;
                changed = true;
            }
        }
    }
    if (changed)
        emit shortcutsChanged();
}

QVariantMap KeyRouter::customBindingsMap() const {
    QVariantMap map;
    for (const ActionBinding &a : m_actions) {
        if (a.key != a.defaultKey || a.mods != a.defaultMods)
            map.insert(a.id, formatBinding(a.key, a.mods));
    }
    return map;
}

bool KeyRouter::hasCustomShortcuts() const {
    for (const ActionBinding &a : m_actions) {
        if (a.key != a.defaultKey || a.mods != a.defaultMods)
            return true;
    }
    return false;
}

QVariantList KeyRouter::shortcutEntries() const {
    QVariantList list;
    list.reserve(m_actions.size());
    for (const ActionBinding &a : m_actions) {
        QVariantMap m;
        m.insert("id", a.id);
        m.insert("label", tr(a.labelKey));
        m.insert("group", tr(a.groupKey));
        m.insert("keys", bindingToKeycaps(a.key, a.mods));
        m.insert("defaultKeys", bindingToKeycaps(a.defaultKey, a.defaultMods));
        m.insert("isCustom", a.key != a.defaultKey || a.mods != a.defaultMods);
        list.append(m);
    }
    return list;
}

void KeyRouter::retranslate() {
    emit shortcutsChanged();
}

QStringList KeyRouter::keysFor(const QString &actionId) const {
    for (const ActionBinding &a : m_actions) {
        if (a.id == actionId)
            return bindingToKeycaps(a.key, a.mods);
    }
    return {};
}

void KeyRouter::startCapture(const QString &actionId) {
    if (m_capturingAction == actionId)
        return;
    m_capturingAction = actionId;
    emit captureChanged();
}

void KeyRouter::cancelCapture() {
    if (m_capturingAction.isEmpty())
        return;
    m_capturingAction.clear();
    emit captureChanged();
}

bool KeyRouter::assignShortcut(const QString &actionId, const QString &binding) {
    int k = 0;
    Qt::KeyboardModifiers m = Qt::NoModifier;
    if (!parseBinding(binding, k, m))
        return false;

    int targetIdx = -1;
    for (int i = 0; i < m_actions.size(); ++i) {
        if (m_actions[i].id == actionId) {
            targetIdx = i;
            break;
        }
    }
    if (targetIdx < 0)
        return false;

    const int oldKey = m_actions[targetIdx].key;
    const Qt::KeyboardModifiers oldMods = m_actions[targetIdx].mods;

    // Resolve any collision cleanly by swapping with the previous holder!
    for (int i = 0; i < m_actions.size(); ++i) {
        if (i != targetIdx && m_actions[i].key == k && m_actions[i].mods == m) {
            m_actions[i].key = oldKey;
            m_actions[i].mods = oldMods;
        }
    }

    m_actions[targetIdx].key = k;
    m_actions[targetIdx].mods = m;
    emit shortcutsChanged();
    return true;
}

void KeyRouter::resetShortcut(const QString &actionId) {
    for (ActionBinding &a : m_actions) {
        if (a.id == actionId) {
            if (a.key != a.defaultKey || a.mods != a.defaultMods) {
                a.key = a.defaultKey;
                a.mods = a.defaultMods;
                emit shortcutsChanged();
            }
            return;
        }
    }
}

void KeyRouter::resetAllShortcuts() {
    bool changed = false;
    for (ActionBinding &a : m_actions) {
        if (a.key != a.defaultKey || a.mods != a.defaultMods) {
            a.key = a.defaultKey;
            a.mods = a.defaultMods;
            changed = true;
        }
    }
    cancelCapture();
    if (changed)
        emit shortcutsChanged();
}

bool KeyRouter::triggerAction(const QString &id) {
    if (id == QLatin1String("openTafsir"))          { emit openTafsir(); return true; }
    if (id == QLatin1String("toggleAudio"))         { emit toggleAudioPlay(); return true; }
    if (id == QLatin1String("stopAudio"))           { emit stopAudio(); return true; }
    if (id == QLatin1String("cycleAudioMode"))      { emit cycleAudioMode(); return true; }
    if (id == QLatin1String("toggleBookmark"))      { emit toggleBookmark(); return true; }
    if (id == QLatin1String("copyVerse"))           { emit copyRequested(); return true; }
    if (id == QLatin1String("openSearch"))          { emit openSearch(QString()); return true; }
    if (id == QLatin1String("openSurahs"))          { emit openSurahs(); return true; }
    if (id == QLatin1String("openBookmarks"))       { emit openBookmarks(); return true; }
    if (id == QLatin1String("cycleTheme"))          { emit cyclePaperMode(); return true; }
    if (id == QLatin1String("toggleTajweed"))       { emit toggleTajweed(); return true; }
    if (id == QLatin1String("toggleTajweedLegend")) { emit openTajweedLegend(); return true; }
    if (id == QLatin1String("toggleViewMode"))      { emit toggleViewMode(); return true; }
    if (id == QLatin1String("toggleQuickHud"))      { emit toggleQuickHud(); return true; }
    if (id == QLatin1String("openSettings"))        { emit openSettings(); return true; }
    if (id == QLatin1String("toggleStatus"))        { emit toggleStatus(); return true; }
    if (id == QLatin1String("toggleFullscreen"))    { emit toggleFullscreen(); return true; }
    if (id == QLatin1String("togglePerfHud"))       { emit togglePerfHud(); return true; }
    if (id == QLatin1String("toggleLightingStudio")){ emit toggleLightingStudio(); return true; }
    if (id == QLatin1String("openHelp"))            { emit openHelp(); return true; }
    return false;
}

bool KeyRouter::matchCustomAction(int key, Qt::KeyboardModifiers mods) {
    const Qt::KeyboardModifiers cm = cleanMods(key, mods);
    for (const ActionBinding &a : m_actions) {
        if (a.key == key && a.mods == cm)
            return triggerAction(a.id);
    }
    return false;
}

bool KeyRouter::handleCaptureKey(int key, Qt::KeyboardModifiers mods) {
    // Ignore bare modifier presses until the user hits the main key.
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt
        || key == Qt::Key_Meta || key == Qt::Key_AltGr) {
        return true;
    }
    if (key == Qt::Key_Escape) {
        cancelCapture();
        return true;
    }
    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        const QString id = m_capturingAction;
        cancelCapture();
        resetShortcut(id);
        return true;
    }
    const Qt::KeyboardModifiers cm = cleanMods(key, mods);
    const QString formatted = formatBinding(key, cm);
    if (formatted.isEmpty())
        return true;

    const QString id = m_capturingAction;
    QString label;
    for (const ActionBinding &a : m_actions) {
        if (a.id == id) {
            label = tr(a.labelKey);
            break;
        }
    }
    assignShortcut(id, formatted);
    cancelCapture();
    emit shortcutCaptured(id, label, formatted);
    return true;
}

bool KeyRouter::eventFilter(QObject *watched, QEvent *event) {
    Q_UNUSED(watched);

    // Right-click anywhere in the reading view (or over QuickHud / Audio bar / Tafsir)
    // toggles the compact Quick Action HUD open and closed seamlessly!
    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::RightButton
            && m_capturingAction.isEmpty()
            && (m_activeModal == QLatin1String("none") || m_activeModal == QLatin1String("tafsir"))) {
            emit toggleQuickHud();
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::KeyRelease) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (!ke->isAutoRepeat() && m_activeModal == QLatin1String("none") && m_capturingAction.isEmpty()) {
            const int k = resolveShortcutKey(ke);
            if (k == Qt::Key_Left || k == Qt::Key_Right || k == Qt::Key_Space
                || k == Qt::Key_PageUp || k == Qt::Key_PageDown
                || k == Qt::Key_H || k == Qt::Key_L) {
                emit turnKeyReleased();
            }
        }
        return false;
    }

    if (event->type() != QEvent::KeyPress)
        return false;

    auto *ke = static_cast<QKeyEvent *>(event);
    const int rawKey = ke->key();
    const int shortcutKey = resolveShortcutKey(ke);
    const Qt::KeyboardModifiers mods = ke->modifiers();
    const QString text = ke->text();
    const bool isRepeat = ke->isAutoRepeat();

    // Live shortcut capture inside Settings takes top priority!
    if (!m_capturingAction.isEmpty())
        return handleCaptureKey(shortcutKey, mods);

    // Global function keys work in every mode.
    if (rawKey == Qt::Key_F11) {
        emit toggleFullscreen();
        return true;
    }
    if (rawKey == Qt::Key_F3) {
        emit togglePerfHud();
        return true;
    }
    if (rawKey == Qt::Key_F4) {
        emit toggleLightingStudio();
        return true;
    }

    if (m_activeModal != QLatin1String("none")) {
        const bool hasInput = (m_activeModal == QLatin1String("search")
                               || m_activeModal == QLatin1String("surahs"));
        const int modalKey = (hasInput && !mods.testFlag(Qt::ControlModifier)) ? rawKey : shortcutKey;
        return handleModalKey(modalKey, mods, text);
    }

    return handleReadingKey(shortcutKey, mods, text, isRepeat);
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
        return true;
    }

    if (m_activeModal == QLatin1String("settings")) {
        if (key == Qt::Key_Comma) {
            emit modalClose();
            return true;
        }
        return true;
    }

    if (m_activeModal == QLatin1String("tafsir")) {
        const bool shift = mods.testFlag(Qt::ShiftModifier);
        if (!ctrl && !alt && (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_E)) {
            emit modalClose();
            return true;
        }
        // Also allow the user's custom "openTafsir" shortcut to toggle Tafsir closed.
        const Qt::KeyboardModifiers cm = cleanMods(key, mods);
        for (const ActionBinding &a : m_actions) {
            if (a.id == QLatin1String("openTafsir") && a.key == key && a.mods == cm) {
                emit modalClose();
                return true;
            }
        }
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
        if (!ctrl && !alt && (key == Qt::Key_Right || key == Qt::Key_BracketRight || text == QLatin1String("]"))) {
            emit tafsirNextAyah();
            return true;
        }
        if (!ctrl && !alt && (key == Qt::Key_Left || key == Qt::Key_BracketLeft || text == QLatin1String("["))) {
            emit tafsirPrevAyah();
            return true;
        }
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
        return true;
    }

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

    if (hasInput) {
        if (ctrl && (key == Qt::Key_K || key == Qt::Key_P)) {
            if (m_activeModal != QLatin1String("search"))
                emit openSearch(QString());
            else
                emit modalEnsureInputFocus();
            return true;
        }
        if (!text.isEmpty() || key == Qt::Key_Backspace || key == Qt::Key_Delete)
            emit modalEnsureInputFocus();
        return false;
    }

    return false;
}

bool KeyRouter::handleReadingKey(int key, Qt::KeyboardModifiers mods, const QString &text, bool isRepeat) {
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool meta = mods.testFlag(Qt::MetaModifier);

    if (meta)
        return false;

    // 1. Check all user-customizable action bindings first (supports Ctrl/Alt/Shift combinations!).
    if (matchCustomAction(key, mods))
        return true;

    if (alt)
        return false;

    // 2. Built-in secondary Ctrl shortcuts (always available unless overridden above).
    if (ctrl) {
        if (key == Qt::Key_K || key == Qt::Key_P) {
            emit openSearch(QString());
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

    // Core reading navigation
    if (key == Qt::Key_Space) {
        if (shift) emit previousTurn(isRepeat);
        else emit nextTurn(isRepeat);
        return true;
    }
    if (key == Qt::Key_Right || key == Qt::Key_PageDown || (!shift && key == Qt::Key_L)) {
        emit nextTurn(isRepeat);
        return true;
    }
    if (key == Qt::Key_Left || key == Qt::Key_PageUp || (!shift && key == Qt::Key_H)) {
        emit previousTurn(isRepeat);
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
    if (key == Qt::Key_BracketRight || text == QLatin1String("]")) { emit nextSurah(); return true; }
    if (key == Qt::Key_BracketLeft  || text == QLatin1String("[")) { emit previousSurah(); return true; }
    if (key == Qt::Key_BraceRight   || text == QLatin1String("}")) { emit nextJuz(); return true; }
    if (key == Qt::Key_BraceLeft    || text == QLatin1String("{")) { emit previousJuz(); return true; }

    // Numeric page jump prefix (0-9) and g/G
    if (!shift && key >= Qt::Key_0 && key <= Qt::Key_9) {
        emit digitPressed(QString::number(key - Qt::Key_0));
        return true;
    }
    if (key == Qt::Key_G) {
        emit goKeyPressed(shift);
        return true;
    }

    // Verse focus & universal Enter -> Tafsir alias
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        emit openTafsir();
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

    // Secondary aliases (colon for search, Shift+T / Shift+C for Tajweed, Q for quit)
    if (key == Qt::Key_Colon || text == QLatin1String(":")) {
        emit openSearch(QString());
        return true;
    }
    if (shift && key == Qt::Key_T) {
        emit toggleTajweed();
        return true;
    }
    if (shift && key == Qt::Key_C) {
        emit openTajweedLegend();
        return true;
    }
    if (!shift && key == Qt::Key_Q) {
        emit quitRequested();
        return true;
    }

    return false;
}
