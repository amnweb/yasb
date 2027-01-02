#include "updater/update_check.h"

#include "core/background.h"
#include "core/json_file.h"
#include "core/paths.h"
#include "updater/update.h"

#include <QDateTime>

using namespace std::chrono_literals;

namespace {

constexpr auto CHECK_EVERY = 1h;
constexpr auto LEAST_BETWEEN = 55min;

QString stateFile()
{
    return paths::appData(u"update_check.json"_s);
}

} // namespace

UpdateCheck::UpdateCheck(updater::Outside outside, QObject *parent)
    : QObject(parent)
    , m_outside(std::move(outside))
{
    m_timer.setInterval(CHECK_EVERY);
    connect(&m_timer, &QTimer::timeout, this, &UpdateCheck::check);
}

void UpdateCheck::start()
{
    if (!updater::canUpdate(m_outside))
        return;
    m_timer.start();
    check();
}

void UpdateCheck::check()
{
    const double checked = readJson(stateFile())[u"checked"_s].toDouble();
    if (double(QDateTime::currentSecsSinceEpoch()) - checked < double(std::chrono::seconds(LEAST_BETWEEN).count()))
        return;
    look([this] {
        QString told = readJson(stateFile())[u"told"_s].toString();
        if (m_release && told != m_release->version) {
            told = m_release->version;
            const QString text = updater::isRolling(m_release->channel)
                                     ? u"New %1 build is available!"_s.arg(m_release->channel)
                                     : u"New version %1 is available!"_s.arg(told);
            // Don't show a notification if the update window is opened anyway
            if (!m_opens)
                m_outside.showToast({u"Update Available"_s, text, u"update"_s, u"View update"_s});
        }
        writeJson(stateFile(), QJsonObject{{u"checked"_s, QDateTime::currentSecsSinceEpoch()}, {u"told"_s, told}});
    });
}

void UpdateCheck::open()
{
    if (m_release) {
        emit openRequested(*m_release);
        return;
    }
    m_opens = true;
    look([] {});
}

void UpdateCheck::look(std::function<void()> done)
{
    if (std::exchange(m_looking, true))
        return;
    background::run(
        this, [outside = m_outside] { return updater::findUpdate(outside); },
        [this, done = std::move(done)](const std::optional<updater::Release> &release, const QString &failure) {
            m_looking = false;
            if (!failure.isEmpty()) {
                // Keep the result of the last check. The next check tries again.
                qInfo().noquote() << "Could not check for a new YASB:" << failure;
                m_opens = false;
                return;
            }
            m_release = release;
            if (m_release)
                emit found();
            done();
            if (std::exchange(m_opens, false) && m_release)
                emit openRequested(*m_release);
        },
        u"The check failed"_s);
}
