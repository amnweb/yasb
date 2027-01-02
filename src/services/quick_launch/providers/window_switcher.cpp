#include "core/background.h"
#include "services/quick_launch/fuzzy.h"
#include "services/quick_launch/providers/providers.h"
#include "services/window_switcher/window_list.h"
#include "services/windows/window_tracker.h"
#include "win/window/desktop.h"

namespace {

class WindowSwitcher : public Provider
{
public:
    explicit WindowSwitcher(const ProviderSettings &settings)
        : Provider(settings)
    {
        // Finding the windows takes a moment, so start before the first search
        background::post([] { WindowTracker::instance(); });
    }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        struct Match
        {
            // Sorted by score and then by the order of the windows
            int score;
            qsizetype place;
            OpenWindow window;
            QString app;
        };
        const QList<HWND> order = win::topLevelWindows();
        QList<Match> matches;
        for (const OpenWindow &window : background::ask([] { return WindowTracker::instance()->windows(); })) {
            const QString app = QFileInfo(window.process()).completeBaseName();
            const auto score = std::max(fuzzyScore(text, window.title), fuzzyScore(text, app));
            const qsizetype place = order.indexOf(window.handle);
            if (score)
                matches.append({-*score, place < 0 ? order.size() : place, window, app});
        }
        std::ranges::stable_sort(matches, {}, [](const Match &match) { return std::pair(match.score, match.place); });
        QList<SearchResult> results;
        for (const Match &match : std::as_const(matches)) {
            const QString app = match.app.isEmpty() ? u"Unknown"_s : match.app;
            results.append({.title = match.window.title.isEmpty() ? app : match.window.title,
                            .description = u"Running - "_s + app,
                            .iconSource = IconSource::window(quint64(match.window.handle)),
                            .data = {{u"window"_s, match.window.number()}}});
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        const HWND window = OpenWindow::handleOf(result.data[u"window"_s].toInt());
        if (!IsWindow(window))
            return Refresh;
        background::post([window] { switchToWindow(window); });
        return Close;
    }
};

} // namespace

Provider *makeWindowSwitcher(const ProviderSettings &settings)
{
    return new WindowSwitcher(settings);
}
