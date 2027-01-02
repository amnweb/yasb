#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <algorithm>
#include <functional>

// What QML knows about every RowList, because Qt can't register templates
class RowModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("RowModel is created by YASB")
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    using QAbstractListModel::QAbstractListModel;

    int count() const { return rowCount(); }

Q_SIGNALS:
    void countChanged();
};

// A list model for QML. Rows are identified by their first role, for example an address. An update only changes rows
// that are different, so that delegates that are open or dragged are kept.
template<typename Row>
class RowList : public RowModel
{
public:
    struct Role
    {
        QByteArray name;
        // Can be a pointer to a member of Row
        std::function<QVariant(const Row &)> value;
    };

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }

    QHash<int, QByteArray> roleNames() const override
    {
        QHash<int, QByteArray> names;
        for (qsizetype role = 0; role < m_roles.size(); ++role)
            names.insert(Qt::UserRole + int(role), m_roles[role].name);
        return names;
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        const int position = role - Qt::UserRole;
        if (index.row() < 0 || index.row() >= m_rows.size() || position < 0 || position >= m_roles.size())
            return {};
        return m_roles[position].value(m_rows[index.row()]);
    }

    const QList<Row> &rows() const { return m_rows; }

protected:
    RowList(QList<Role> roles, QObject *parent)
        : RowModel(parent)
        , m_roles(std::move(roles))
    {
    }

    void replaceRows(const QList<Row> &rows)
    {
        const qsizetype before = m_rows.size();
        const auto key = [this](const Row &row) { return m_roles.first().value(row); };
        for (int row = count() - 1; row >= 0; --row) {
            if (std::ranges::find(rows, key(m_rows[row]), key) != rows.end())
                continue;
            beginRemoveRows({}, row, row);
            m_rows.removeAt(row);
            endRemoveRows();
        }
        for (int row = 0; row < rows.size(); ++row) {
            const auto known = std::ranges::find(m_rows.cbegin() + row, m_rows.cend(), key(rows[row]), key);
            if (known == m_rows.cend()) {
                beginInsertRows({}, row, row);
                m_rows.insert(row, rows[row]);
                endInsertRows();
                continue;
            }
            if (const int from = int(known - m_rows.cbegin()); from != row) {
                beginMoveRows({}, from, from, {}, row);
                m_rows.move(from, row);
                endMoveRows();
            }
            if (!(m_rows[row] == rows[row])) {
                m_rows[row] = rows[row];
                emit dataChanged(index(row), index(row));
            }
        }
        if (m_rows.size() != before)
            emit countChanged();
    }

private:
    const QList<Role> m_roles;
    QList<Row> m_rows;
};
