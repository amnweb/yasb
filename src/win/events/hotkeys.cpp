#include "win/events/hotkeys.h"

#include "win/events/native_window.h"

#include <QDebug>
#include <QHash>

namespace {

UINT keyCode(const QString &name)
{
    static const QHash<QString, UINT> keys = {
        {u"space"_s, VK_SPACE},
        {u"tab"_s, VK_TAB},
        {u"enter"_s, VK_RETURN},
        {u"return"_s, VK_RETURN},
        {u"esc"_s, VK_ESCAPE},
        {u"escape"_s, VK_ESCAPE},
        {u"backspace"_s, VK_BACK},
        {u"delete"_s, VK_DELETE},
        {u"del"_s, VK_DELETE},
        {u"insert"_s, VK_INSERT},
        {u"ins"_s, VK_INSERT},
        {u"home"_s, VK_HOME},
        {u"end"_s, VK_END},
        {u"pageup"_s, VK_PRIOR},
        {u"pgup"_s, VK_PRIOR},
        {u"pagedown"_s, VK_NEXT},
        {u"pgdn"_s, VK_NEXT},
        {u"left"_s, VK_LEFT},
        {u"up"_s, VK_UP},
        {u"right"_s, VK_RIGHT},
        {u"down"_s, VK_DOWN},
        {u"pause"_s, VK_PAUSE},
        {u"capslock"_s, VK_CAPITAL},
        {u"caps"_s, VK_CAPITAL},
        {u"numlock"_s, VK_NUMLOCK},
        {u"scrolllock"_s, VK_SCROLL},
        {u"printscreen"_s, VK_SNAPSHOT},
        {u"prtsc"_s, VK_SNAPSHOT},
        {u"multiply"_s, VK_MULTIPLY},
        {u"add"_s, VK_ADD},
        {u"subtract"_s, VK_SUBTRACT},
        {u"decimal"_s, VK_DECIMAL},
        {u"divide"_s, VK_DIVIDE},
        {u"semicolon"_s, VK_OEM_1},
        {u"equal"_s, VK_OEM_PLUS},
        {u"equals"_s, VK_OEM_PLUS},
        {u"comma"_s, VK_OEM_COMMA},
        {u"minus"_s, VK_OEM_MINUS},
        {u"period"_s, VK_OEM_PERIOD},
        {u"slash"_s, VK_OEM_2},
        {u"backquote"_s, VK_OEM_3},
        {u"grave"_s, VK_OEM_3},
        {u"bracketleft"_s, VK_OEM_4},
        {u"backslash"_s, VK_OEM_5},
        {u"bracketright"_s, VK_OEM_6},
        {u"quote"_s, VK_OEM_7},
    };
    if (const UINT key = keys.value(name))
        return key;
    if (name.size() == 1) {
        const char16_t character = name.toUpper().front().unicode();
        return (character >= u'A' && character <= u'Z') || (character >= u'0' && character <= u'9') ? character : 0;
    }
    bool ok = false;
    if (name.startsWith(u"numpad"_s)) {
        const int digit = name.sliced(6).toInt(&ok);
        return ok && digit >= 0 && digit <= 9 ? UINT(VK_NUMPAD0 + digit) : 0;
    }
    if (name.startsWith(u'f')) {
        const int number = name.sliced(1).toInt(&ok);
        return ok && number >= 1 && number <= 24 ? UINT(VK_F1 + number - 1) : 0;
    }
    return 0;
}

} // namespace

std::optional<win::KeyCombination> win::parseHotkey(const QString &text)
{
    KeyCombination combination;
    QString key;
    bool any = false;
    for (const QString &raw : text.split(u'+')) {
        const QString part = raw.trimmed().toLower();
        if (part.isEmpty())
            continue;
        any = true;
        if (part == u"win"_s || part == u"windows"_s || part == u"super"_s || part == u"meta"_s) {
            combination.modifiers |= MOD_WIN;
        } else if (part == u"alt"_s) {
            combination.modifiers |= MOD_ALT;
        } else if (part == u"ctrl"_s || part == u"control"_s) {
            combination.modifiers |= MOD_CONTROL;
        } else if (part == u"shift"_s) {
            combination.modifiers |= MOD_SHIFT;
        } else if (!key.isEmpty()) {
            qWarning().noquote() << u"Invalid hotkey '%1': multiple non-modifier keys"_s.arg(text);
            return std::nullopt;
        } else {
            key = part;
        }
    }
    if (!any)
        return std::nullopt;
    if (key.isEmpty()) {
        qWarning().noquote() << u"Invalid hotkey '%1': no key specified"_s.arg(text);
        return std::nullopt;
    }
    combination.key = keyCode(key);
    if (combination.key == 0) {
        qWarning().noquote() << u"Invalid hotkey '%1': unknown key '%2'"_s.arg(text, key);
        return std::nullopt;
    }
    return combination;
}

win::Hotkeys::Hotkeys(std::function<void(const KeyCombination &)> pressed)
    : m_pressed(std::move(pressed))
{
}

win::Hotkeys::~Hotkeys()
{
    clear();
}

void win::Hotkeys::set(const QList<KeyCombination> &combinations, const QStringList &names)
{
    clear();
    if (combinations.isEmpty())
        return;
    if (!m_window) {
        m_window = std::make_unique<NativeWindow>(
            L"YasbHotkeys", [this](UINT message, WPARAM id, LPARAM) -> std::optional<LRESULT> {
                if (message != WM_HOTKEY)
                    return std::nullopt;
                // Use a copy, because the handler can reload the bars and replace the hotkeys
                if (const std::optional<KeyCombination> combination = m_registered.value(qsizetype(id)))
                    m_pressed(*combination);
                return 0;
            });
    }
    for (qsizetype index = 0; index < combinations.size(); ++index) {
        const KeyCombination &combination = combinations[index];
        if (RegisterHotKey(m_window->handle(), int(index), combination.modifiers | MOD_NOREPEAT, combination.key)) {
            m_registered.append(combination);
        } else {
            m_registered.append(std::nullopt);
            qWarning().noquote() << u"Failed to register hotkey %1 - it may be in use by another application."_s.arg(
                names.value(index));
        }
    }
}

void win::Hotkeys::clear()
{
    for (qsizetype index = 0; index < m_registered.size(); ++index) {
        if (m_registered[index])
            UnregisterHotKey(m_window->handle(), int(index));
    }
    m_registered.clear();
}
