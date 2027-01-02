#include "services/quick_launch/result_model.h"

#include "icons/icon_service.h"

namespace {

enum Role { Title = Qt::UserRole, Description, Icon, IconText, Separator, Loading, ProviderId, Path };

} // namespace

ResultModel::ResultModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(&IconService::instance(), &IconService::changed, this, &ResultModel::refreshIcons);
}

QHash<int, QByteArray> ResultModel::roleNames() const
{
    return {{Title, "title"},         {Description, "description"}, {Icon, "icon"},           {IconText, "iconText"},
            {Separator, "separator"}, {Loading, "loading"},         {ProviderId, "provider"}, {Path, "path"}};
}

int ResultModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_results.size());
}

QVariant ResultModel::data(const QModelIndex &index, int role) const
{
    // Return empty values for rows that no longer exist, because QML would show undefined
    static const SearchResult none;
    const SearchResult *found = result(index.row());
    const SearchResult &row = found != nullptr ? *found : none;
    switch (role) {
    case Title:
        return row.title;
    case Description:
        return row.description;
    case Icon:
        return row.iconSource ? row.iconSource->url(IconService::instance().revision()) : row.icon;
    case IconText:
        return row.iconText;
    case Separator:
        return row.isSeparator;
    case Loading:
        return row.isLoading;
    case ProviderId:
        return row.provider;
    case Path:
        return row.path;
    default:
        return {};
    }
}

const SearchResult *ResultModel::result(int row) const
{
    return row >= 0 && row < m_results.size() ? &m_results[row] : nullptr;
}

void ResultModel::setResults(const QList<SearchResult> &results)
{
    beginResetModel();
    m_results = results;
    endResetModel();
}

void ResultModel::refreshIcons()
{
    // The new revision is part of the icon URLs, so QML loads them again
    if (!m_results.isEmpty())
        emit dataChanged(index(0), index(int(m_results.size()) - 1), {Icon});
}
