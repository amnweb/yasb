#pragma once

#include <functional>

// The running YASB process. It has files of the config folder open.
struct BarProcess
{
    std::function<bool()> isRunning;
    // Returns when YASB has exited. Throws background::Failure if it doesn't.
    std::function<void()> stop;
    // Returns false if YASB can't be started
    std::function<bool()> start;

    static BarProcess yasb();
};

// Stops YASB if it is running, and starts it again in the destructor
class StoppedBar
{
public:
    explicit StoppedBar(const BarProcess &bar);
    ~StoppedBar();
    Q_DISABLE_COPY_MOVE(StoppedBar)

    bool wasRunning() const { return m_wasRunning; }
    // Starts YASB now instead of in the destructor. Returns false if YASB was running before and can't be started.
    bool startAgain();
    // For callers that start YASB in a different way
    void leaveStopped() { m_started = true; }

private:
    const BarProcess &m_bar;
    const bool m_wasRunning;
    bool m_started = false;
};
