#pragma once

#include "services/brightness/display_io.h"
#include "win/events/native_window.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>

// A display with a brightness that YASB can change
struct Display
{
    // The HMONITOR, which fits in an int
    int id = 0;
    QString name;
    // The number and connector
    QString subtitle;
    // Empty if it is unknown, for example because the display is turned off
    std::optional<int> brightness;
    std::optional<int> contrast;
};

// The brightness and contrast of all displays, shared by all widgets. External monitors are controlled with DDC/CI and
// the internal display with the power plan.
class BrightnessService : public QObject
{
    Q_OBJECT

public:
    static BrightnessService &instance();

    // The displays that YASB can control. Empty until they have been checked.
    QList<Display> displays() const;
    std::optional<int> brightness(int id) const;

    void setBrightness(int id, int percent);
    void setContrast(int id, int percent);
    // Reads the external monitors again, because the user can change them with their own buttons
    void refresh();
    // Calls refresh() at this interval in seconds. 0 turns it off. The value of the first widget is used.
    void pollEvery(int seconds);

Q_SIGNALS:
    void changed();

private:
    enum class Method { Unknown, None, Monitor, Panel };
    struct State
    {
        Display display;
        HMONITOR monitor = nullptr;
        Method method = Method::Unknown;
        // True while the display is being read or changed
        bool busy = false;
        // A new value that was set in the meantime
        std::optional<int> wantedBrightness;
        std::optional<int> wantedContrast;
    };
    struct Answer
    {
        display::Description description;
        std::optional<int> brightness;
        std::optional<int> contrast;
        std::optional<int> panel;
    };

    explicit BrightnessService(QObject *parent);
    void findDisplays();
    void receive(int id, int search, const Answer &answer);
    State *find(int id);
    void write(State &state);
    void read(State &state);
    std::optional<LRESULT> onMessage(UINT message, WPARAM wParam, LPARAM lParam);

    QList<State> m_displays;
    // Results of an earlier search are ignored
    int m_search = 0;
    QTimer m_changedScreens;
    QTimer m_poll;
    // Windows also sends events for changes made by YASB
    QElapsedTimer m_sinceWrite;
    win::NativeWindow m_window;
};
