#include "services/language/keyboard_language.h"

#include <QDebug>
#include <QSettings>

namespace {

const QString LAYOUTS_KEY = uR"(HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\Keyboard Layouts)"_s;

QString idOf(HKL layout)
{
    return QString::number(quint64(layout), 16);
}

QString localeInfo(quint16 language, LCTYPE type)
{
    wchar_t text[LOCALE_NAME_MAX_LENGTH];
    return GetLocaleInfoW(language, type, text, int(std::size(text))) > 0 ? QString::fromWCharArray(text) : QString();
}

QList<HKL> installedLayouts()
{
    QList<HKL> layouts(std::max(0, GetKeyboardLayoutList(0, nullptr)));
    layouts.resize(std::max(0, GetKeyboardLayoutList(int(layouts.size()), layouts.data())));
    QList<HKL> unique;
    for (const HKL layout : std::as_const(layouts)) {
        if (layout != nullptr && !unique.contains(layout))
            unique.append(layout);
    }
    return unique;
}

// Returns null if a window of YASB is active, so that the language of the previous window is kept
HKL layoutInFront()
{
    DWORD process = 0;
    const HWND window = GetForegroundWindow();
    const DWORD thread = GetWindowThreadProcessId(window, &process);
    return window != nullptr && process == GetCurrentProcessId() ? nullptr : GetKeyboardLayout(thread);
}

// These windows have no text input, so their language can't be changed
bool isShellWindow(HWND window)
{
    wchar_t name[64]{};
    GetClassNameW(window, name, int(std::size(name)));
    static const QStringList shell{u"Progman"_s, u"WorkerW"_s, u"Shell_TrayWnd"_s, u"Shell_SecondaryTrayWnd"_s};
    return shell.contains(QString::fromWCharArray(name));
}

} // namespace

KeyboardLanguage::KeyboardLanguage(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &KeyboardLanguage::refresh);
    m_timer.start();
    refresh();
}

void KeyboardLanguage::setUpdateInterval(int interval)
{
    interval = std::clamp(interval, 250, 3'600'000);
    if (interval == m_timer.interval())
        return;
    m_timer.setInterval(interval);
    emit updateIntervalChanged();
}

QVariantMap KeyboardLanguage::describe(HKL layout)
{
    const quint16 language = LOWORD(layout), device = HIWORD(layout);
    const QString code = localeInfo(language, LOCALE_SISO639LANGNAME);
    const QString isoCode = localeInfo(language, LOCALE_SISO639LANGNAME2);
    return {
        {u"language_code"_s, code},
        {u"iso_language_code"_s, isoCode.isEmpty() ? code : isoCode},
        {u"country_code"_s, localeInfo(language, LOCALE_SISO3166CTRYNAME)},
        {u"full_name"_s, localeInfo(language, LOCALE_SLANGUAGE)},
        {u"native_country_name"_s, localeInfo(language, LOCALE_SNATIVECTRYNAME)},
        {u"native_lang_name"_s, localeInfo(language, LOCALE_SNATIVELANGNAME)},
        {u"layout_name"_s, localeInfo(device, LOCALE_SNAME)},
        {u"full_layout_name"_s, localeInfo(device, LOCALE_SLANGUAGE)},
        {u"layout_country_name"_s, localeInfo(device, LOCALE_SCOUNTRY)},
    };
}

QString KeyboardLanguage::registryName(HKL layout)
{
    const quint16 device = HIWORD(layout);
    // An input method editor (IME) has its own layout
    if ((device & 0xF000) == 0xE000)
        return u"%1"_s.arg(quint32(quint64(layout)), 8, 16, u'0').toUpper();
    if ((device & 0xF000) != 0xF000)
        return u"%1"_s.arg(device, 8, 16, u'0').toUpper();
    // A variant such as Dvorak is found by its Layout Id
    const QString id = u"%1"_s.arg(device & 0x0FFF, 4, 16, u'0');
    const QSettings registry(LAYOUTS_KEY, QSettings::NativeFormat);
    for (const QString &name : registry.childGroups()) {
        if (registry.value(name + u"/Layout Id"_s).toString().compare(id, Qt::CaseInsensitive) == 0)
            return name.toUpper();
    }
    return {};
}

void KeyboardLanguage::refresh()
{
    if (const bool capsLock = (GetKeyState(VK_CAPITAL) & 1) != 0; capsLock != m_capsLock) {
        m_capsLock = capsLock;
        emit capsLockChanged();
    }
    if (const QList<HKL> installed = installedLayouts(); installed != m_installed) {
        m_installed = installed;
        readLayouts();
    }
    if (const HKL layout = layoutInFront())
        setLayout(layout);
}

void KeyboardLanguage::setLayout(HKL layout)
{
    if (layout == m_layout)
        return;
    m_layout = layout;
    m_language = describe(layout);
    emit languageChanged();
    for (QVariant &entry : m_layouts) {
        QVariantMap map = entry.toMap();
        map.insert(u"current"_s, map.value(u"id"_s) == idOf(layout));
        entry = map;
    }
    emit layoutsChanged();
}

void KeyboardLanguage::readLayouts()
{
    const QSettings registry(LAYOUTS_KEY, QSettings::NativeFormat);
    m_layouts.clear();
    for (const HKL layout : std::as_const(m_installed)) {
        const QVariantMap language = describe(layout);
        const QString name = language.value(u"full_name"_s).toString();
        if (name.isEmpty())
            continue;
        const QString key = registryName(layout);
        const QString text = key.isEmpty() ? QString() : registry.value(key + u"/Layout Text"_s).toString();
        m_layouts.append(QVariantMap{
            {u"id"_s, idOf(layout)},
            {u"name"_s, name},
            {u"code"_s, language.value(u"iso_language_code"_s).toString().toUpper()},
            {u"layout"_s, text.isEmpty() ? name : text},
            {u"current"_s, layout == m_layout},
        });
    }
    std::ranges::stable_sort(m_layouts, {},
                             [](const QVariant &layout) { return layout.toMap().value(u"name"_s).toString(); });
    emit layoutsChanged();
}

void KeyboardLanguage::rememberWindow()
{
    m_target = GetForegroundWindow();
}

void KeyboardLanguage::activate(const QString &id)
{
    bool valid = false;
    const HKL layout = reinterpret_cast<HKL>(id.toULongLong(&valid, 16));
    if (!valid)
        return;
    if (!m_installed.contains(layout)) {
        qCritical().noquote() << u"Keyboard layout %1 is not installed"_s.arg(id);
        return;
    }
    if (m_target != nullptr && IsWindow(m_target) && !isShellWindow(m_target)) {
        SetForegroundWindow(m_target);
        PostMessageW(m_target, WM_INPUTLANGCHANGEREQUEST, 0, LPARAM(layout));
    } else if (ActivateKeyboardLayout(layout, 0) == nullptr
               && LoadKeyboardLayoutW(win::wide(registryName(layout)), KLF_ACTIVATE) == nullptr) {
        qCritical().noquote() << u"Could not switch to keyboard layout %1:"_s.arg(id) << win::errorText();
        return;
    }
    // Update the layout without waiting for the window to switch
    setLayout(layout);
}
