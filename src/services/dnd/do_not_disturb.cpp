#include "services/dnd/do_not_disturb.h"

#include "core/background.h"
#include "win/events/wnf.h"
#include "win/text.h"

#include <QCoreApplication>

#include <winrt/base.h>

namespace {

// Undocumented interface of the shell for Do Not Disturb, which was called Focus Assist before Windows 11
struct __declspec(uuid("6BFF4732-81EC-4FFB-AE67-B6C1BC29631F")) IQuietHoursSettings : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE get_UserSelectedProfile(LPWSTR *profile) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_UserSelectedProfile(LPCWSTR profile) = 0;
};
constexpr GUID QUIET_HOURS_SETTINGS{0xf53321fa, 0x34f8, 0x4b7f, {0xb9, 0xa3, 0x36, 0x18, 0x77, 0xcb, 0x94, 0xcf}};

constexpr QLatin1StringView STATUSES[] = {"disabled"_L1, "priority"_L1, "alarms"_L1};
constexpr QLatin1StringView PROFILES[] = {
    "Microsoft.QuietHoursProfile.Unrestricted"_L1,
    "Microsoft.QuietHoursProfile.PriorityOnly"_L1,
    "Microsoft.QuietHoursProfile.AlarmsOnly"_L1,
};

qsizetype indexOf(const QString &status)
{
    const auto *found = std::ranges::find(STATUSES, status);
    return found == std::end(STATUSES) ? -1 : found - STATUSES;
}

winrt::com_ptr<IQuietHoursSettings> settings()
{
    winrt::com_ptr<IQuietHoursSettings> settings;
    CoCreateInstance(QUIET_HOURS_SETTINGS, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(settings.put()));
    return settings;
}

QString readStatus()
{
    LPWSTR text = nullptr;
    if (const auto shell = settings(); shell == nullptr || FAILED(shell->get_UserSelectedProfile(&text)))
        return u"unknown"_s;
    const QString profile = win::takeText(text);
    const auto *found = std::ranges::find(PROFILES, profile);
    return found == std::end(PROFILES) ? u"unknown"_s : QString(STATUSES[found - PROFILES]);
}

// The status, shared by all widgets. It is read on a background thread, because it is stored by the shell.
class Status : public QObject
{
    Q_OBJECT

public:
    static Status &instance()
    {
        static auto *status = new Status(qApp);
        return *status;
    }

    const QString &value() const { return m_value; }

    void set(const QString &value)
    {
        const qsizetype index = indexOf(value);
        background::run(
            this,
            [index] {
                if (const auto shell = settings())
                    shell->put_UserSelectedProfile(win::wide(QString(PROFILES[index])));
                return readStatus();
            },
            [this](const QString &status, const QString &) { show(status); }, u"Could not set do not disturb"_s);
        // Update the widgets without waiting for the shell
        show(value);
    }

Q_SIGNALS:
    void changed();

private:
    explicit Status(QObject *parent)
        : QObject(parent)
    {
        win::wnf::subscribe(win::wnf::QUIET_HOURS_PROFILE, [this] { background::post([this] { read(); }); });
        read();
    }

    void read()
    {
        background::run(
            this, readStatus, [this](const QString &status, const QString &) { show(status); },
            u"Could not read do not disturb"_s);
    }

    void show(const QString &value)
    {
        if (value.isEmpty() || value == m_value)
            return;
        m_value = value;
        emit changed();
    }

    QString m_value = u"unknown"_s;
};

} // namespace

DoNotDisturb::DoNotDisturb(QObject *parent)
    : QObject(parent)
{
    connect(&Status::instance(), &Status::changed, this, &DoNotDisturb::statusChanged);
}

QString DoNotDisturb::status() const
{
    return Status::instance().value();
}

void DoNotDisturb::setStatus(const QString &status)
{
    if (available() && indexOf(status) >= 0)
        Status::instance().set(status);
}

void DoNotDisturb::toggle(const QString &wanted)
{
    setStatus(status() == u"disabled"_s ? wanted : u"disabled"_s);
}

void DoNotDisturb::cycle()
{
    if (available())
        setStatus(STATUSES[(indexOf(status()) + 1) % std::ssize(STATUSES)]);
}

#include "do_not_disturb.moc"
