#include "services/brightness/display_list.h"

QHash<int, QByteArray> DisplayList::roleNames() const
{
    return {{Monitor, "monitor"},
            {Name, "name"},
            {Subtitle, "subtitle"},
            {Brightness, "brightness"},
            {Contrast, "contrast"}};
}

int DisplayList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant DisplayList::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= m_displays.size())
        return {};
    const Display &display = m_displays[index.row()];
    switch (role) {
    case Monitor:
        return display.id;
    case Name:
        return display.name;
    case Subtitle:
        return display.subtitle;
    case Brightness:
        return display.brightness.value_or(-1);
    case Contrast:
        return display.contrast.value_or(-1);
    }
    return {};
}

void DisplayList::update(const QList<Display> &displays)
{
    if (!std::ranges::equal(displays, m_displays, {}, &Display::id, &Display::id)) {
        beginResetModel();
        m_displays = displays;
        endResetModel();
        emit countChanged();
        return;
    }
    for (int row = 0; row < displays.size(); ++row) {
        const Display &display = displays[row];
        Display &shown = m_displays[row];
        if (display.name == shown.name && display.subtitle == shown.subtitle && display.brightness == shown.brightness
            && display.contrast == shown.contrast)
            continue;
        shown = display;
        emit dataChanged(index(row), index(row));
    }
}
