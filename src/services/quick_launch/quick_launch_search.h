#pragma once

#include "services/quick_launch/provider_list.h"
#include "services/quick_launch/result_model.h"

#include <QTimer>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

class QWindow;

// Searches with the providers and runs the selected results for the quick launch popup
class QuickLaunchSearch : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The settings of each provider by its ID: enabled, prefix, priority and its own options
    Q_PROPERTY(QVariantMap providers READ providers WRITE setProviders NOTIFY settingsChanged)
    Q_PROPERTY(int maxResults READ maxResults WRITE setMaxResults NOTIFY settingsChanged)
    // If the text is empty, show the providers with a prefix
    Q_PROPERTY(bool homePage READ homePage WRITE setHomePage NOTIFY settingsChanged)
    Q_PROPERTY(ResultModel *results READ results CONSTANT)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    // The completion of the text, based on the first app in the results
    Q_PROPERTY(QString prediction READ prediction NOTIFY stateChanged)
    // [{prefix, name, placeholder}]
    Q_PROPERTY(QVariantList prefixes READ prefixes NOTIFY prefixesChanged)

public:
    explicit QuickLaunchSearch(QObject *parent = nullptr);
    ~QuickLaunchSearch() override;

    QVariantMap providers() const { return m_settings; }
    void setProviders(const QVariantMap &providers);
    int maxResults() const { return m_maxResults; }
    void setMaxResults(int count);
    bool homePage() const { return m_homePage; }
    void setHomePage(bool shown);
    ResultModel *results() { return &m_results; }
    bool loading() const { return m_state != Idle; }
    QString prediction() const { return m_prediction; }
    QVariantList prefixes() const;

    Q_INVOKABLE void search(const QString &text);
    // Repeats the search with the same text
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void execute(int row);
    // [{id, label, enabled, separatorBefore}]
    Q_INVOKABLE QVariantList contextActions(int row);
    Q_INVOKABLE void runContextAction(int row, const QString &action);
    // Returns {} if there is no preview. shown tells whether the preview is enabled in the settings of the provider.
    Q_INVOKABLE QVariantMap preview(int row);
    Q_INVOKABLE void previewAction(int row, const QString &action, const QVariantMap &values);
    Q_INVOKABLE void cancelEdit();
    // Called when the popup was closed
    Q_INVOKABLE void deactivate();
    // Activates the popup, because Windows doesn't do this if it was opened with a hotkey
    Q_INVOKABLE void activate(QWindow *window);
    // Hides a window from screen captures, so that the color picker doesn't read the pixels of its own windows
    Q_INVOKABLE void excludeFromCapture(QWindow *window);
    // Returns the colors of size x size physical pixels around a global position, row by row
    Q_INVOKABLE QStringList colorsAround(int x, int y, int size);

Q_SIGNALS:
    void settingsChanged();
    void stateChanged();
    void prefixesChanged();
    // Emitted when the popup should close
    void closeRequested();
    // Emitted when a result wants to change the text in the search field. text includes the prefix.
    void queryRequested(const QString &text);
    // Emitted when the user should pick a color from the screen. prefix belongs to the provider that gets it.
    void colorPickRequested(const QString &prefix);

private:
    enum State {
        Idle,
        Searching,
        // There are results, but a provider is still loading more
        Waiting,
    };

    void configure();
    QList<SearchResult> homeResults() const;
    void show(const QList<SearchResult> &results);
    void run(const SearchResult &result, std::function<Provider::Outcome(Provider &)> work);
    // The prefix of the result's provider followed by a space, or an empty string
    QString prefixOf(const SearchResult &result) const;

    QVariantMap m_settings;
    int m_maxResults = 50;
    bool m_homePage = false;
    ResultModel m_results;
    std::shared_ptr<ProviderList> m_providers;
    // Combines several property changes, because QML sets the properties one after another
    QTimer m_configure;
    QString m_text;
    QString m_prediction;
    State m_state = Idle;
    // Cancels the current search
    Cancelled m_cancelled;
};
