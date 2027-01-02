#include "services/quick_launch/quick_launch_search.h"

#include "win/window/window_actions.h"

#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>
#include <QWindow>

namespace {

HWND handleOf(QWindow *window)
{
    return window != nullptr ? reinterpret_cast<HWND>(window->winId()) : nullptr;
}

} // namespace

QuickLaunchSearch::QuickLaunchSearch(QObject *parent)
    : QObject(parent)
{
    m_configure.setSingleShot(true);
    connect(&m_configure, &QTimer::timeout, this, &QuickLaunchSearch::configure);
    m_configure.start(0);
}

QuickLaunchSearch::~QuickLaunchSearch()
{
    m_cancelled.cancel();
}

void QuickLaunchSearch::setProviders(const QVariantMap &providers)
{
    if (providers == m_settings)
        return;
    m_settings = providers;
    m_configure.start(0);
    emit settingsChanged();
}

void QuickLaunchSearch::setMaxResults(int count)
{
    count = std::clamp(count, 1, 500);
    if (count == m_maxResults)
        return;
    m_maxResults = count;
    m_configure.start(0);
    emit settingsChanged();
}

void QuickLaunchSearch::setHomePage(bool shown)
{
    if (shown == m_homePage)
        return;
    m_homePage = shown;
    emit settingsChanged();
}

void QuickLaunchSearch::configure()
{
    const auto providers = ProviderList::with(m_settings, m_maxResults);
    if (providers == m_providers)
        return;
    if (m_providers)
        m_providers->disconnect(this);
    m_providers = providers;
    connect(m_providers.get(), &ProviderList::changed, this, &QuickLaunchSearch::refresh);
    emit prefixesChanged();
    refresh();
}

QVariantList QuickLaunchSearch::prefixes() const
{
    QVariantList prefixes;
    for (const auto &entry : m_providers ? m_providers->entries() : QList<ProviderList::Entry>()) {
        if (!entry.prefix.isEmpty())
            prefixes.append(QVariantMap{
                {u"prefix"_s, entry.prefix}, {u"name"_s, entry.name}, {u"placeholder"_s, entry.placeholder}});
    }
    return prefixes;
}

void QuickLaunchSearch::search(const QString &text)
{
    m_text = text;
    m_prediction.clear();
    m_cancelled.cancel();
    if (m_homePage && text.trimmed().isEmpty()) {
        m_state = Idle;
        m_results.setResults(homeResults());
    } else {
        m_state = Searching;
        if (m_providers) {
            m_cancelled = Cancelled();
            m_providers->search(text, m_cancelled, [this](const QList<SearchResult> &results) { show(results); });
        }
    }
    emit stateChanged();
}

void QuickLaunchSearch::refresh()
{
    if (m_state != Idle || m_results.rowCount() > 0)
        search(m_text);
}

QList<SearchResult> QuickLaunchSearch::homeResults() const
{
    QList<SearchResult> results;
    for (const auto &entry : m_providers ? m_providers->entries() : QList<ProviderList::Entry>()) {
        if (!entry.prefix.isEmpty())
            results.append({.title = entry.prefix,
                            .description = u"Activate "_s + entry.name,
                            .icon = entry.icon,
                            .provider = entry.id,
                            .query = QString()});
    }
    return results;
}

void QuickLaunchSearch::show(const QList<SearchResult> &results)
{
    m_state = std::ranges::any_of(results, &SearchResult::isLoading) ? Waiting : Idle;
    m_results.setResults(results);
    const auto app = std::ranges::find_if(
        results, [](const SearchResult &result) { return result.provider == u"apps" && !result.isSeparator; });
    if (!m_text.isEmpty() && app != results.end() && app->title.size() > m_text.size()
        && app->title.startsWith(m_text, Qt::CaseInsensitive))
        m_prediction = m_text + app->title.sliced(m_text.size());
    emit stateChanged();
}

QString QuickLaunchSearch::prefixOf(const SearchResult &result) const
{
    const ProviderList::Entry *entry = m_providers ? m_providers->find(result.provider) : nullptr;
    return entry != nullptr && !entry->prefix.isEmpty() ? entry->prefix + u' ' : QString();
}

void QuickLaunchSearch::run(const SearchResult &result, std::function<Provider::Outcome(Provider &)> work)
{
    // Cancel the current search, so that this doesn't have to wait for it, and start it again afterwards
    const bool searching = m_state == Searching;
    m_cancelled.cancel();
    m_providers->run(result, std::move(work), [search = QPointer(this), searching](Provider::Outcome outcome) {
        if (!search)
            return;
        if (outcome == Provider::Close)
            emit search->closeRequested();
        else if (outcome == Provider::Refresh || searching)
            search->refresh();
    });
}

void QuickLaunchSearch::execute(int row)
{
    const SearchResult *picked = m_results.result(row);
    if (picked == nullptr || picked->isSeparator || !m_providers)
        return;
    // Use a copy, because the signals below can change the results
    const SearchResult result = *picked;
    if (result.query)
        emit queryRequested(prefixOf(result) + *result.query);
    else if (result.picksColor)
        emit colorPickRequested(prefixOf(result));
    else
        run(result, [result](Provider &provider) { return provider.open(result); });
}

QVariantList QuickLaunchSearch::contextActions(int row)
{
    QVariantList actions;
    if (const SearchResult *result = m_results.result(row)) {
        for (const MenuAction &action : result->actions)
            actions.append(QVariantMap{{u"id"_s, action.id},
                                       {u"label"_s, action.label},
                                       {u"enabled"_s, action.enabled},
                                       {u"separatorBefore"_s, action.separatorBefore}});
    }
    return actions;
}

void QuickLaunchSearch::runContextAction(int row, const QString &action)
{
    if (const SearchResult *result = m_results.result(row); result != nullptr && m_providers)
        run(*result, [action, result = *result](Provider &provider) { return provider.runAction(action, result); });
}

QVariantMap QuickLaunchSearch::preview(int row)
{
    const SearchResult *result = m_results.result(row);
    QVariantMap preview = result != nullptr ? result->preview.toMap() : QVariantMap();
    if (!preview.isEmpty()) {
        const ProviderList::Entry *entry = m_providers ? m_providers->find(result->provider) : nullptr;
        preview[u"shown"_s] = entry == nullptr || entry->showPreview;
    }
    return preview;
}

void QuickLaunchSearch::previewAction(int row, const QString &action, const QVariantMap &values)
{
    if (const SearchResult *result = m_results.result(row); result != nullptr && m_providers)
        run(*result,
            [action, values, result = *result](Provider &provider) { return provider.submit(action, result, values); });
}

void QuickLaunchSearch::cancelEdit()
{
    if (m_providers)
        m_providers->forEach([](Provider &provider) { provider.cancelEdit(); });
}

void QuickLaunchSearch::deactivate()
{
    m_cancelled.cancel();
    m_state = Idle;
    m_results.setResults({});
    if (m_providers)
        m_providers->forEach([](Provider &provider) { provider.popupClosed(); });
}

void QuickLaunchSearch::activate(QWindow *window)
{
    if (const HWND handle = handleOf(window))
        win::takeFocus(handle);
}

void QuickLaunchSearch::excludeFromCapture(QWindow *window)
{
    if (const HWND handle = handleOf(window))
        SetWindowDisplayAffinity(handle, WDA_EXCLUDEFROMCAPTURE);
}

QStringList QuickLaunchSearch::colorsAround(int x, int y, int size)
{
    QScreen *screen = QGuiApplication::screenAt({x, y});
    if (screen == nullptr || size <= 0)
        return {};
    const QPoint point = QPoint(x, y) - screen->geometry().topLeft();
    const qreal scale = screen->devicePixelRatio();
    // The area in logical pixels that contains all required physical pixels
    const int span = int(std::ceil(size / scale)) + 2;
    const QPoint corner = point - QPoint(span / 2, span / 2);
    const QImage image = screen->grabWindow(0, corner.x(), corner.y(), span, span).toImage();
    const QPoint first(qRound((point.x() - corner.x()) * scale) - size / 2,
                       qRound((point.y() - corner.y()) * scale) - size / 2);
    QStringList colors;
    for (int row = 0; row < size; ++row) {
        for (int column = 0; column < size; ++column) {
            const QPoint pixel = first + QPoint(column, row);
            colors.append((image.valid(pixel) ? image.pixelColor(pixel) : QColor(Qt::black)).name().toUpper());
        }
    }
    return colors;
}
