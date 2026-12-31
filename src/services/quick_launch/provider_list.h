#pragma once

#include "services/quick_launch/provider.h"

#include <QList>

class ProviderRunner;

// The enabled providers of a widget. This class is used on the GUI thread, and the providers run on the search thread.
class ProviderList : public QObject
{
    Q_OBJECT

public:
    struct Entry
    {
        QString id;
        QString name;
        QString placeholder;
        // The URL of an image
        QString icon;
        // Empty if the provider is used for every text
        QString prefix;
        bool showPreview = true;
    };
    using Settings = QVariantMap;

    // settings contains {enabled, prefix, priority, …} for each provider ID. Widgets with the same settings share an
    // instance.
    static std::shared_ptr<ProviderList> with(const Settings &settings, int maxResults);
    ~ProviderList() override;

    // In the order of their results
    const QList<Entry> &entries() const { return m_entries; }
    const Entry *find(const QString &id) const;

    // Calls done with the results unless the search was cancelled
    void search(const QString &text, const Cancelled &cancelled, std::function<void(const QList<SearchResult> &)> done);
    // Lets the provider handle a result, then calls done with what the popup should do
    void run(const SearchResult &result, std::function<Provider::Outcome(Provider &)> work,
             std::function<void(Provider::Outcome)> done);
    void forEach(std::function<void(Provider &)> work);

Q_SIGNALS:
    // Emitted when a provider has new results
    void changed();

private:
    ProviderList(const Settings &settings, int maxResults);

    Settings m_settings;
    int m_maxResults;
    QList<Entry> m_entries;
    ProviderRunner *m_runner;
};
