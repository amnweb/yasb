#pragma once

#include "services/quick_launch/quick_launch_search.h"
#include "support/testing.h"

namespace testkit {

// The quick launch popup without a window
class Launcher
{
public:
    // Uses a single provider with the prefix !
    explicit Launcher(const QString &id, QVariantMap options = {})
    {
        options.insert({{u"enabled"_s, true}, {u"prefix"_s, u"!"_s}});
        configure({{id, options}});
    }
    explicit Launcher(const QVariantMap &providers) { configure(providers); }

    // Returns the results after all providers have finished
    QStringList find(const QString &text)
    {
        search.search(text);
        return wait();
    }
    QStringList wait()
    {
        [[maybe_unused]] const bool done = QTest::qWaitFor([this] { return !search.loading(); }, 10'000);
        for (const QString &icon : column("icon")) {
            const QUrl url(icon);
            if (url.isLocalFile() && !QFileInfo::exists(url.toLocalFile()))
                qWarning().noquote() << "There is no icon" << icon;
        }
        return column("title");
    }
    QStringList column(const char *role)
    {
        QStringList values;
        ResultModel *model = search.results();
        for (int row = 0; row < model->rowCount(); ++row)
            values.append(model->data(model->index(row), model->roleNames().key(role)).toString());
        return values;
    }
    int rowOf(const QString &title) { return int(column("title").indexOf(title)); }
    // Runs the result in this row and returns whether the popup closes
    bool pick(int row)
    {
        QSignalSpy closed(&search, &QuickLaunchSearch::closeRequested);
        search.execute(row);
        settle();
        return !closed.isEmpty();
    }
    bool pickAction(int row, const QString &action)
    {
        QSignalSpy closed(&search, &QuickLaunchSearch::closeRequested);
        search.runContextAction(row, action);
        settle();
        return !closed.isEmpty();
    }
    // Waits until the search thread is idle
    static void settle()
    {
        for (int i = 0; i < 2; ++i) {
            bool done = false;
            onSearchThread([&done] { background::post([&done] { done = true; }); });
            [[maybe_unused]] const bool finished = QTest::qWaitFor([&done] { return done; });
        }
    }

    QuickLaunchSearch search;

private:
    void configure(const QVariantMap &providers)
    {
        search.setProviders(providers);
        QSignalSpy changed(&search, &QuickLaunchSearch::prefixesChanged);
        changed.wait(1000);
    }
};

} // namespace testkit
