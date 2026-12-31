#include "services/quick_launch/providers/providers.h"
#include "win/shell/shell.h"

namespace {

struct Page
{
    QString title;
    // The location in the Settings app
    QString place;
    QString icon;
    // The part after ms-settings:
    QString address;
    // Additional search terms
    QString words;
};

const QList<Page> &pages()
{
    static const QList<Page> all{
        {u"Wi-Fi"_s, u"Network & internet > Wi-Fi"_s, u"wi-fi"_s, u"network-wifi"_s, u"wifi,wi-fi,wireless,network"_s},
        {u"Bluetooth"_s, u"Bluetooth & devices"_s, u"bluetooth"_s, u"bluetooth"_s, u"bluetooth"_s},
        {u"Display"_s, u"System > Display"_s, u"display"_s, u"display"_s,
         u"display,screen,monitor,resolution,scale,scaling"_s},
        {u"Sound"_s, u"System > Sound"_s, u"sound"_s, u"sound"_s, u"sound,audio,speaker,volume,microphone"_s},
        {u"Notifications"_s, u"System > Notifications"_s, u"notifications"_s, u"notifications"_s,
         u"notifications,notification"_s},
        {u"Power & battery"_s, u"System > Power & battery"_s, u"power-battery"_s, u"powersleep"_s,
         u"power,battery,energy,power plan"_s},
        {u"Storage"_s, u"System > Storage"_s, u"storage"_s, u"storagesense"_s, u"storage,disk,space,cleanup"_s},
        {u"Multitasking"_s, u"System > Multitasking"_s, u"multitasking"_s, u"multitasking"_s,
         u"multitasking,snap,virtual desktop"_s},
        {u"VPN"_s, u"Network & internet > VPN"_s, u"vpn"_s, u"network-vpn"_s, u"vpn"_s},
        {u"Proxy"_s, u"Network & internet > Proxy"_s, u"proxy"_s, u"network-proxy"_s, u"proxy"_s},
        {u"Personalization"_s, u"Personalization"_s, u"personalization"_s, u"personalization"_s,
         u"personalization,theme,themes,wallpaper,background,desktop background"_s},
        {u"Colors"_s, u"Personalization > Colors"_s, u"colors"_s, u"colors"_s,
         u"colors,colour,accent,dark mode,light mode"_s},
        {u"Lock screen"_s, u"Personalization > Lock screen"_s, u"lock-screen"_s, u"lockscreen"_s,
         u"lock screen,lockscreen"_s},
        {u"Taskbar"_s, u"Personalization > Taskbar"_s, u"taskbar"_s, u"taskbar"_s, u"taskbar"_s},
        {u"Start"_s, u"Personalization > Start"_s, u"start"_s, u"personalization-start"_s, u"start menu,start"_s},
        {u"Installed apps"_s, u"Apps > Installed apps"_s, u"installed-apps"_s, u"appsfeatures"_s,
         u"apps,installed apps,programs,uninstall,add remove"_s},
        {u"Default apps"_s, u"Apps > Default apps"_s, u"default-apps"_s, u"defaultapps"_s,
         u"default apps,defaults,file association"_s},
        {u"Startup apps"_s, u"Apps > Startup"_s, u"startup-apps"_s, u"startupapps"_s, u"startup apps,startup"_s},
        {u"Accounts"_s, u"Accounts > Your info"_s, u"accounts"_s, u"yourinfo"_s, u"accounts,account,user,profile"_s},
        {u"Sign-in options"_s, u"Accounts > Sign-in options"_s, u"sign-in-options"_s, u"signinoptions"_s,
         u"signin,sign in,password,pin,hello"_s},
        {u"Date & time"_s, u"Time & language > Date & time"_s, u"date-time"_s, u"dateandtime"_s,
         u"date,time,timezone,clock,time zone"_s},
        {u"Language & region"_s, u"Time & language > Language & region"_s, u"language-region"_s, u"regionlanguage"_s,
         u"language,region,locale,input"_s},
        {u"Typing"_s, u"Time & language > Typing"_s, u"typing"_s, u"typing"_s, u"keyboard,typing"_s},
        {u"Windows Update"_s, u"Windows Update"_s, u"windows-update"_s, u"windowsupdate"_s,
         u"update,windows update,check for updates"_s},
        {u"Privacy & security"_s, u"Privacy & security"_s, u"privacy-security"_s, u"privacy"_s,
         u"privacy,permissions"_s},
        {u"Windows Security"_s, u"Privacy & security > Windows Security"_s, u"windows-security"_s, u"windowsdefender"_s,
         u"windows security,virus,antivirus,defender,firewall,protection"_s},
        {u"Mouse"_s, u"Bluetooth & devices > Mouse"_s, u"mouse"_s, u"mousetouchpad"_s, u"mouse,cursor,pointer"_s},
        {u"Touchpad"_s, u"Bluetooth & devices > Touchpad"_s, u"touchpad"_s, u"devices-touchpad"_s, u"touchpad"_s},
        {u"Printers & scanners"_s, u"Bluetooth & devices > Printers & scanners"_s, u"printers-scanners"_s,
         u"printers"_s, u"printers,printer,scanners"_s},
        {u"Camera"_s, u"Bluetooth & devices > Camera"_s, u"camera"_s, u"camera"_s, u"camera,webcam"_s},
        {u"Accessibility"_s, u"Accessibility"_s, u"accessibility"_s, u"easeofaccess"_s,
         u"accessibility,ease of access,narrator"_s},
        {u"About"_s, u"System > About"_s, u"about"_s, u"about"_s,
         u"about,system info,device name,rename pc,specs,specifications"_s},
        {u"Night light"_s, u"System > Display > Night light"_s, u"night-light"_s, u"nightlight"_s,
         u"night light,nightlight,blue light"_s},
        {u"Focus"_s, u"System > Focus"_s, u"focus"_s, u"quiethours"_s, u"focus,do not disturb,focus assist"_s},
        {u"Ethernet"_s, u"Network & internet > Ethernet"_s, u"ethernet"_s, u"network-ethernet"_s,
         u"ethernet,wired,lan"_s},
        {u"Mobile hotspot"_s, u"Network & internet > Mobile hotspot"_s, u"mobile-hotspot"_s, u"network-mobilehotspot"_s,
         u"mobile hotspot,hotspot,tethering"_s},
    };
    return all;
}

class WindowsSettings : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &text) const override { return text.size() >= 2; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        QList<SearchResult> results;
        for (const Page &page : pages()) {
            if (!page.words.contains(text, Qt::CaseInsensitive) && !page.title.contains(text, Qt::CaseInsensitive))
                continue;
            results.append({.title = page.title,
                            .description = page.place,
                            .icon = quickLaunchIcon(u"settings-page-"_s + page.icon),
                            .data = {{u"address"_s, page.address}}});
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        win::shellOpen(u"ms-settings:"_s + result.data[u"address"_s].toString());
        return Close;
    }
};

} // namespace

Provider *makeSettings(const ProviderSettings &settings)
{
    return new WindowsSettings(settings);
}
