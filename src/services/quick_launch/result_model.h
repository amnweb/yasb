#pragma once

#include "services/quick_launch/search_result.h"

#include <QAbstractListModel>
#include <QtQmlIntegration/qqmlintegration.h>

// The results as a model for a ListView
class ResultModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("ResultModel is created by YASB")

public:
    explicit ResultModel(QObject *parent = nullptr);

    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    // Returns null if the row doesn't exist
    const SearchResult *result(int row) const;
    void setResults(const QList<SearchResult> &results);

private:
    void refreshIcons();

    QList<SearchResult> m_results;
};
