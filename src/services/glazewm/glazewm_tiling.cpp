#include "services/glazewm/glazewm_tiling.h"

GlazewmTiling::GlazewmTiling(QObject *parent)
    : GlazewmConnection(u"focus_changed tiling_direction_changed focused_container_moved"_s,
                        u"query tiling-direction"_s, parent)
{
}

void GlazewmTiling::toggleTilingDirection()
{
    command(u"toggle-tiling-direction"_s);
}

void GlazewmTiling::read(const QJsonObject &answer)
{
    const QString direction = answer[u"tilingDirection"_s].toString();
    if (!direction.isEmpty() && direction != u"horizontal"_s && direction != u"vertical"_s) {
        qWarning().noquote() << "GlazeWM has an unknown tiling direction:" << direction;
        return;
    }
    if (std::exchange(m_direction, direction) != direction)
        emit directionChanged();
}
