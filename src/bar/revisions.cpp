#include "bar/revisions.h"

#include "core/paths.h"

namespace {

QUrl numbered(const QString &path, int number)
{
    QUrl url = QUrl::fromLocalFile(path);
    if (number > 0)
        url.setQuery(u"revision=%1"_s.arg(number));
    return url;
}

} // namespace

QUrl Revisions::url(const QString &path) const
{
    return numbered(path, m_accepted.value(paths::key(path)));
}

QUrl Revisions::nextUrl(const QString &path)
{
    return numbered(path, ++m_latest[paths::key(path)]);
}

void Revisions::accept(const QString &path)
{
    const QString key = paths::key(path);
    m_accepted[key] = m_latest.value(key);
}

void Revisions::bump(const QString &path)
{
    nextUrl(path);
    accept(path);
}
