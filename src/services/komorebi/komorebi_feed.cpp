#include "services/komorebi/komorebi_feed.h"

#include "core/background.h"

namespace {

KomorebiCommands &commands()
{
    static KomorebiCommands current = KomorebiCommands::ofKomorebic();
    return current;
}

} // namespace

void KomorebiFeed::setCommands(const KomorebiCommands &own)
{
    commands() = own;
}

KomorebiFeed::KomorebiFeed(int)
{
    // Combines several events into one update
    m_publish.setSingleShot(true);
    connect(&m_publish, &QTimer::timeout, this, &KomorebiFeed::changed);
    m_listener = std::make_unique<KomorebiListener>(commands(),
                                                    [self = QPointer(this)](const std::optional<QJsonObject> &state) {
                                                        background::post([self, state] {
                                                            if (self)
                                                                self->receive(state);
                                                        });
                                                    });
}

void KomorebiFeed::receive(const std::optional<QJsonObject> &state)
{
    if (state && !(*state)[u"monitors"_s][u"elements"_s].isArray())
        return;
    m_state = state;
    if (!state)
        m_asked.reset();
    if (!m_publish.isActive())
        m_publish.start(0);
}

void KomorebiFeed::focus(int monitor, int workspace)
{
    // Only run one komorebic process at a time and then only select the last workspace, so that fast scrolling doesn't
    // start many processes
    m_asked = {monitor, workspace};
    sendFocus();
}

void KomorebiFeed::sendFocus()
{
    if (m_focusing || !m_asked)
        return;
    const auto [monitor, workspace] = *std::exchange(m_asked, std::nullopt);
    m_focusing = true;
    background::run(
        this,
        [focus = commands().focus, monitor, workspace] {
            focus(monitor, workspace);
            return true;
        },
        [this](bool, const QString &) {
            m_focusing = false;
            sendFocus();
        },
        u"Could not switch komorebi's workspace."_s);
}
