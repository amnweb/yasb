#include "services/updates/update_source.h"

#include "core/background.h"

namespace {

updates::Tool toolOf(const QString &id)
{
    const auto &tools = updates::tools();
    const auto found = std::ranges::find(tools, id, &updates::Tool::id);
    return found != tools.end() ? *found : updates::Tool();
}

} // namespace

UpdateSource::UpdateSource(const Key &key)
    : m_tool(toolOf(key.id))
    , m_interval(key.interval)
{
    m_next.setSingleShot(true);
    connect(&m_next, &QTimer::timeout, this, &UpdateSource::check);
    m_next.start(m_tool.firstCheck);
}

void UpdateSource::check()
{
    if (m_checking || m_installing)
        return;
    m_next.stop();
    m_checking = true;
    emit changed();
    background::run(
        this, m_tool.check,
        [this](const updates::Found &found, const QString &failure) {
            m_checking = false;
            m_error = failure;
            if (failure.isEmpty()) {
                m_found = found;
                m_checked = found.installed ? QDateTime::currentDateTime() : QDateTime();
            }
            // Continue even if the tool isn't installed, because the user can install it later
            m_next.start(m_interval);
            if (std::exchange(m_isOutdated, false))
                check();
            else
                emit changed();
        },
        u"Could not check %1."_s.arg(m_tool.name));
}

void UpdateSource::install(const QStringList &ids)
{
    if (m_installing || ids.isEmpty() || !m_tool.install)
        return;
    m_installing = true;
    emit changed();
    background::run(
        this,
        [install = m_tool.install, ids] {
            install(ids);
            return true;
        },
        [this](bool, const QString &failure) {
            m_installing = false;
            if (failure.isEmpty()) {
                m_isOutdated = m_checking;
                check();
            } else {
                m_error = failure;
            }
            emit changed();
        },
        u"Could not update with %1."_s.arg(m_tool.name));
}
