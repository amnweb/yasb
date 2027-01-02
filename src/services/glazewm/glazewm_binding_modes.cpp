#include "services/glazewm/glazewm_binding_modes.h"

#include <QJsonArray>

GlazewmBindingModes::GlazewmBindingModes(QObject *parent)
    : GlazewmConnection(u"binding_modes_changed"_s, u"query binding-modes"_s, parent)
{
}

void GlazewmBindingModes::enableBindingMode(const QString &name)
{
    if (!name.isEmpty())
        command(u"wm-enable-binding-mode --name "_s + name);
}

void GlazewmBindingModes::disableBindingMode()
{
    if (active())
        command(u"wm-disable-binding-mode --name "_s + m_name);
}

void GlazewmBindingModes::read(const QJsonObject &answer)
{
    const QJsonValue mode = answer[u"bindingModes"_s][0];
    const QString name = mode[u"name"_s].toString(), displayName = mode[u"displayName"_s].toString();
    if (name == m_name && displayName == m_displayName)
        return;
    m_name = name;
    m_displayName = displayName;
    emit bindingModeChanged();
}
