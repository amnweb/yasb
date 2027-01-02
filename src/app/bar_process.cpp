#include "app/bar_process.h"

#include "app/command_client.h"
#include "core/background.h"
#include "win/system/process.h"

#include <QDeadlineTimer>
#include <QThread>

using namespace std::chrono_literals;

BarProcess BarProcess::yasb()
{
    const auto isRunning = [] { return win::isProcessRunning(u"yasb.exe"_s); };
    return {isRunning,
            [isRunning] {
                commands::send(u"stop"_s);
                for (const QDeadlineTimer deadline(15s); isRunning(); QThread::sleep(100ms)) {
                    if (deadline.hasExpired())
                        throw background::Failure{u"YASB did not stop"_s};
                }
            },
            [] { return commands::startYasb(); }};
}

StoppedBar::StoppedBar(const BarProcess &bar)
    : m_bar(bar)
    , m_wasRunning(bar.isRunning())
{
    if (m_wasRunning)
        bar.stop();
}

StoppedBar::~StoppedBar()
{
    startAgain();
}

bool StoppedBar::startAgain()
{
    if (!m_wasRunning || std::exchange(m_started, true))
        return true;
    return m_bar.isRunning() || m_bar.start();
}
