#include "services/brightness/brightness.h"

#include "core/background.h"

#include <QDebug>
#include <QGuiApplication>

namespace {

// How long to ignore change events after setting the brightness of the internal display, in milliseconds
constexpr int ECHO = 500;

struct MonitorInfo
{
    HMONITOR monitor;
    QString device;
};

QList<MonitorInfo> monitors()
{
    QList<MonitorInfo> found;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
            MONITORINFOEXW info{};
            info.cbSize = sizeof info;
            if (GetMonitorInfoW(monitor, &info))
                reinterpret_cast<QList<MonitorInfo> *>(data)->append({monitor, QString::fromWCharArray(info.szDevice)});
            return TRUE;
        },
        LPARAM(&found));
    return found;
}

} // namespace

BrightnessService &BrightnessService::instance()
{
    static QPointer<BrightnessService> service;
    if (service == nullptr)
        service = new BrightnessService(qApp);
    return *service;
}

BrightnessService::BrightnessService(QObject *parent)
    : QObject(parent)
    , m_window(L"YasbBrightness",
               [this](UINT message, WPARAM wParam, LPARAM lParam) { return onMessage(message, wParam, lParam); })
{
    if (RegisterPowerSettingNotification(m_window.handle(), &GUID_DEVICE_POWER_POLICY_VIDEO_BRIGHTNESS,
                                         DEVICE_NOTIFY_WINDOW_HANDLE)
        == nullptr)
        qWarning().noquote() << "Could not watch the brightness of the built-in display:" << win::errorText();
    connect(&m_poll, &QTimer::timeout, this, &BrightnessService::refresh);
    // When a display is added or removed, all displays get new handles and Windows sends an event for each of them
    m_changedScreens.setSingleShot(true);
    m_changedScreens.setInterval(1000);
    connect(&m_changedScreens, &QTimer::timeout, this, &BrightnessService::findDisplays);
    for (const auto signal : {&QGuiApplication::screenAdded, &QGuiApplication::screenRemoved})
        connect(qGuiApp, signal, &m_changedScreens, qOverload<>(&QTimer::start));
    findDisplays();
}

QList<Display> BrightnessService::displays() const
{
    QList<Display> displays;
    for (const State &state : m_displays) {
        if (state.method == Method::Monitor || state.method == Method::Panel) {
            displays.append(state.display);
            const QString number = u"Monitor %1"_s.arg(displays.size());
            QString &subtitle = displays.last().subtitle;
            subtitle = subtitle.isEmpty() ? number : number + u" · "_s + subtitle;
        }
    }
    return displays;
}

std::optional<int> BrightnessService::brightness(int id) const
{
    const auto state = std::ranges::find(m_displays, id, [](const State &state) { return state.display.id; });
    return state == m_displays.end() ? std::nullopt : state->display.brightness;
}

BrightnessService::State *BrightnessService::find(int id)
{
    const auto state = std::ranges::find(m_displays, id, [](const State &state) { return state.display.id; });
    return state == m_displays.end() ? nullptr : &*state;
}

void BrightnessService::findDisplays()
{
    ++m_search;
    m_displays.clear();
    for (const auto &[monitor, device] : monitors()) {
        State state{.monitor = monitor, .busy = true};
        state.display.id = int(qintptr(monitor));
        state.display.name = u"Monitor %1"_s.arg(m_displays.size() + 1);
        m_displays.append(state);
        // Use a thread for each display, because one that doesn't answer takes a long time
        background::run(
            this,
            [monitor, device] {
                Answer answer{.description = display::describe(monitor, device)};
                if (answer.description.internal) {
                    answer.panel = display::readPanel();
                } else {
                    answer.brightness = display::read(monitor, display::Control::Brightness);
                    if (answer.brightness)
                        answer.contrast = display::read(monitor, display::Control::Contrast);
                }
                return answer;
            },
            [this, id = state.display.id, search = m_search](const Answer &answer, const QString &) {
                receive(id, search, answer);
            },
            u"Could not ask a display for its brightness"_s);
    }
    emit changed();
}

void BrightnessService::receive(int id, int search, const Answer &answer)
{
    State *state = search == m_search ? find(id) : nullptr;
    if (state == nullptr)
        return;
    if (!answer.description.name.isEmpty())
        state->display.name = answer.description.name;
    state->display.subtitle = answer.description.connection;
    // Windows only has one brightness for all internal displays
    const bool panelTaken = std::ranges::find(m_displays, Method::Panel, &State::method) != m_displays.end();
    if (answer.panel && !panelTaken) {
        state->method = Method::Panel;
        state->display.brightness = answer.panel;
    } else if (answer.brightness) {
        state->method = Method::Monitor;
        state->display.brightness = answer.brightness;
        state->display.contrast = answer.contrast;
    } else {
        state->method = Method::None;
    }
    state->busy = false;
    emit changed();
    write(*state);
}

void BrightnessService::setBrightness(int id, int percent)
{
    State *state = find(id);
    if (state == nullptr)
        return;
    percent = std::clamp(percent, 0, 100);
    state->wantedBrightness = percent;
    // Update the value without waiting for the display
    const bool different = state->display.brightness != percent;
    state->display.brightness = percent;
    write(*state);
    if (different)
        emit changed();
}

void BrightnessService::setContrast(int id, int percent)
{
    State *state = find(id);
    if (state == nullptr || !state->display.contrast)
        return;
    percent = std::clamp(percent, 0, 100);
    state->wantedContrast = percent;
    const bool different = state->display.contrast != percent;
    state->display.contrast = percent;
    write(*state);
    if (different)
        emit changed();
}

void BrightnessService::write(State &state)
{
    // A slider sends many values. Wait until the display is ready, then only write the latest one.
    if (state.busy || (!state.wantedBrightness && !state.wantedContrast))
        return;
    const auto brightness = std::exchange(state.wantedBrightness, std::nullopt);
    const auto contrast = std::exchange(state.wantedContrast, std::nullopt);
    const Method method = state.method;
    if (method != Method::Monitor && method != Method::Panel)
        return;
    state.busy = true;
    if (method == Method::Panel)
        m_sinceWrite.start();
    background::run(
        this,
        [monitor = state.monitor, method, brightness, contrast] {
            if (method == Method::Panel) {
                if (brightness)
                    display::writePanel(*brightness);
                return true;
            }
            if (brightness)
                display::write(monitor, display::Control::Brightness, *brightness);
            if (contrast)
                display::write(monitor, display::Control::Contrast, *contrast);
            return true;
        },
        [this, id = state.display.id, search = m_search](bool, const QString &) {
            if (State *state = search == m_search ? find(id) : nullptr) {
                state->busy = false;
                write(*state);
            }
        },
        u"Could not set the brightness"_s);
}

void BrightnessService::refresh()
{
    for (State &state : m_displays) {
        if (state.method == Method::Monitor && !state.busy)
            read(state);
    }
}

void BrightnessService::read(State &state)
{
    state.busy = true;
    background::run(
        this,
        [monitor = state.monitor, hasContrast = state.display.contrast.has_value()] {
            Answer answer{.brightness = display::read(monitor, display::Control::Brightness)};
            if (answer.brightness && hasContrast)
                answer.contrast = display::read(monitor, display::Control::Contrast);
            return answer;
        },
        [this, id = state.display.id, search = m_search](const Answer &answer, const QString &) {
            State *state = search == m_search ? find(id) : nullptr;
            if (state == nullptr)
                return;
            state->busy = false;
            const Display before = state->display;
            if (!state->wantedBrightness)
                state->display.brightness = answer.brightness;
            if (!state->wantedContrast && answer.contrast)
                state->display.contrast = answer.contrast;
            const bool different = before.brightness != state->display.brightness
                                   || before.contrast != state->display.contrast;
            write(*state);
            if (different)
                emit changed();
        },
        u"Could not read the brightness"_s);
}

void BrightnessService::pollEvery(int seconds)
{
    static bool set = false;
    if (!std::exchange(set, true) && seconds > 0)
        m_poll.start(seconds * 1000);
}

std::optional<LRESULT> BrightnessService::onMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_POWERBROADCAST || wParam != PBT_POWERSETTINGCHANGE)
        return std::nullopt;
    const auto *setting = reinterpret_cast<const POWERBROADCAST_SETTING *>(lParam);
    const auto state = std::ranges::find(m_displays, Method::Panel, &State::method);
    if (setting->DataLength < sizeof(DWORD) || state == m_displays.end() || state->busy
        || (m_sinceWrite.isValid() && m_sinceWrite.elapsed() < ECHO))
        return TRUE;
    DWORD value = 0;
    memcpy(&value, setting->Data, sizeof value);
    if (const int percent = int(std::min<DWORD>(value, 100)); percent != state->display.brightness) {
        state->display.brightness = percent;
        emit changed();
    }
    return TRUE;
}
