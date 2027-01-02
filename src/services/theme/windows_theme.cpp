#include "services/theme/windows_theme.h"

#include "win/windows.h"

#include <QDebug>
#include <QGuiApplication>
#include <QStyleHints>

namespace {

constexpr wchar_t KEY[] = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";

bool appsAreDark()
{
    DWORD light = 0, size = sizeof light;
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, KEY, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light,
                                        &size);
    if (status != ERROR_SUCCESS)
        qWarning().noquote() << "Could not read Windows' theme:" << win::errorText(DWORD(status));
    return light == 0;
}

} // namespace

WindowsTheme::WindowsTheme(QObject *parent)
    : QObject(parent)
    , m_dark(appsAreDark())
{
    // Emitted by Qt when the mode was changed in the Windows settings or by this class
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { update(appsAreDark()); });
}

void WindowsTheme::update(bool dark)
{
    if (dark == m_dark)
        return;
    m_dark = dark;
    emit darkChanged();
}

void WindowsTheme::setDark(bool dark)
{
    const DWORD light = dark ? 0 : 1;
    for (const wchar_t *name : {L"AppsUseLightTheme", L"SystemUsesLightTheme"}) {
        const LSTATUS status = RegSetKeyValueW(HKEY_CURRENT_USER, KEY, name, REG_DWORD, &light, sizeof light);
        if (status != ERROR_SUCCESS) {
            qCritical().noquote() << "Could not set Windows' theme:" << win::errorText(DWORD(status));
            return;
        }
    }
    // All windows have to be notified. Don't wait for them, because one of them could hang.
    if (!SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet")))
        qWarning().noquote() << "Could not tell apps about the new theme:" << win::errorText();
    update(dark);
}
