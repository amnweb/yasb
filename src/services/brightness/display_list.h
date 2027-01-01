#pragma once

#include "services/brightness/brightness.h"

#include <QAbstractListModel>
#include <QtQmlIntegration/qqmlintegration.h>

// A list of displays with the roles monitor, name, subtitle, brightness and contrast. Values are updated in place, so
// that a slider isn't recreated while it is dragged.
class DisplayList : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("DisplayList is created by YASB")
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    using QAbstractListModel::QAbstractListModel;

    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    int count() const { return int(m_displays.size()); }

    void update(const QList<Display> &displays);

Q_SIGNALS:
    void countChanged();

private:
    enum Role { Monitor = Qt::UserRole, Name, Subtitle, Brightness, Contrast };

    QList<Display> m_displays;
};
