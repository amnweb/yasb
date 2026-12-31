#include "cli/desktops_check.h"

#include "cli/console.h"
#include "core/background.h"
#include "win/shell/virtual_desktops.h"

#include <winrt/base.h>

namespace {

using console::print;

const QString NAME = u"YASB check"_s;

class Check
{
public:
    int run(bool full)
    {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        print(u"Windows build %1\n"_s.arg(win::build()));
        step(u"connect to Explorer"_s, [this] {
            m_desktops = win::VirtualDesktops::connect([this] { m_told = true; });
            return true;
        });
        if (m_desktops != nullptr) {
            print(u"      with the interfaces of build %1"_s.arg(m_desktops->interfaces()));
            read();
            if (full && !m_before.isEmpty() && !m_current.isNull())
                change();
        }
        m_desktops.reset();
        print(u"\n%1 of %2 checks passed"_s.arg(m_count - m_failed).arg(m_count));
        return m_failed == 0 ? 0 : 1;
    }

private:
    bool step(const QString &what, const std::function<bool()> &work)
    {
        ++m_count;
        bool passed = false;
        try {
            passed = work();
        } catch (...) {
            background::caught(what);
        }
        m_failed += passed ? 0 : 1;
        print((passed ? u"OK    "_s : u"FAIL  "_s) + what);
        return passed;
    }

    // Explorer calls back through window messages, so process them while waiting
    static bool waitFor(const std::function<bool()> &done, int milliseconds = 2000)
    {
        const ULONGLONG end = GetTickCount64() + ULONGLONG(milliseconds);
        do {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                DispatchMessageW(&message);
            if (done())
                return true;
            Sleep(20);
        } while (GetTickCount64() < end);
        return false;
    }

    // Does something that should trigger a notification from Explorer, and waits for it
    void changes(const QString &what, const std::function<void()> &work, const std::function<bool()> &done)
    {
        m_told = false;
        if (!step(what, [&] { return work(), true; }))
            return;
        step(what + u": done"_s, [&] { return waitFor(done); });
        step(what + u": told"_s, [&] { return waitFor([this] { return m_told; }); });
    }

    void read()
    {
        step(u"listen for changes"_s, [this] { return m_desktops->listen(); });
        step(u"read the desktops"_s, [this] { return !(m_before = m_desktops->all()).isEmpty(); });
        step(u"read the one in view"_s, [this] {
            m_current = m_desktops->current();
            return std::ranges::find(m_before, m_current, &win::VirtualDesktop::id) != m_before.end();
        });
        for (qsizetype index = 0; index < m_before.size(); ++index) {
            const win::VirtualDesktop &desktop = m_before[index];
            print(u"      %1. %2%3%4"_s.arg(index + 1).arg(desktop.name.isEmpty() ? u"(no name)"_s : desktop.name,
                                                           desktop.hasWindows ? u", has windows"_s : QString(),
                                                           desktop.id == m_current ? u", in view"_s : QString()));
        }
        step(u"read the pins of the window in front"_s, [this] {
            const auto pinned = m_desktops->pinned(GetForegroundWindow());
            print(pinned ? u"      window pinned: %1, app pinned: %2"_s.arg(pinned->window).arg(pinned->app)
                         : u"      it isn't one that Alt+Tab shows"_s);
            return true;
        });
    }

    const win::VirtualDesktop *find(const QUuid &id)
    {
        m_now = m_desktops->all();
        const auto found = std::ranges::find(m_now, id, &win::VirtualDesktop::id);
        return found == m_now.end() ? nullptr : &*found;
    }

    void change()
    {
        QUuid made;
        changes(u"make a desktop"_s, [&] { made = m_desktops->create(); }, [&] { return find(made) != nullptr; });
        if (made.isNull())
            return;
        changes(
            u"name it"_s, [&] { m_desktops->rename(made, NAME); },
            [&] { return find(made) != nullptr && find(made)->name == NAME; });
        withWindow(made);
        changes(u"switch to it"_s, [&] { m_desktops->switchTo(made); }, [&] { return m_desktops->current() == made; });
        changes(
            u"switch back"_s, [&] { m_desktops->switchTo(m_current); },
            [&] { return m_desktops->current() == m_current; });
        changes(u"delete it"_s, [&] { m_desktops->remove(made, m_current); }, [&] { return find(made) == nullptr; });
        step(u"all is as before"_s, [&] {
            const auto ids = [](const QList<win::VirtualDesktop> &desktops) {
                QStringList texts;
                for (const win::VirtualDesktop &desktop : desktops)
                    texts.append(desktop.id.toString() + desktop.name);
                return texts;
            };
            return ids(m_desktops->all()) == ids(m_before) && m_desktops->current() == m_current;
        });
    }

    void withWindow(const QUuid &made)
    {
        const HWND window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_APPWINDOW, L"STATIC", win::wide(NAME),
                                            WS_OVERLAPPEDWINDOW, 100, 100, 300, 120, nullptr, nullptr, nullptr,
                                            nullptr);
        ShowWindow(window, SW_SHOWNOACTIVATE);
        const auto pins = [&] { return m_desktops->pinned(window); };
        if (step(u"know a new window"_s, [&] { return waitFor([&] { return pins().has_value(); }); })) {
            changes(
                u"move the window to it"_s, [&] { m_desktops->move(window, made); },
                [&] { return find(made) != nullptr && find(made)->hasWindows; });
            for (const bool pin : {true, false}) {
                step(pin ? u"pin the window"_s : u"unpin the window"_s, [&] {
                    m_desktops->pinWindow(window, pin);
                    return waitFor([&] { return pins() && pins()->window == pin; });
                });
            }
            for (const bool pin : {true, false}) {
                step(pin ? u"pin the app"_s : u"unpin the app"_s, [&] {
                    m_desktops->pinApp(window, pin);
                    return waitFor([&] { return pins() && pins()->app == pin; });
                });
            }
        }
        DestroyWindow(window);
    }

    std::unique_ptr<win::VirtualDesktops> m_desktops;
    QList<win::VirtualDesktop> m_before;
    QList<win::VirtualDesktop> m_now;
    QUuid m_current;
    bool m_told = false;
    int m_count = 0;
    int m_failed = 0;
};

} // namespace

int desktopscheck::run(bool full)
{
    return Check().run(full);
}
