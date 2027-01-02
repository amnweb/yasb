#pragma once

#include "core/background.h"
#include "services/common/http.h"
#include "services/quick_launch/search_result.h"
#include "services/quick_launch/search_thread.h"

#include <QNetworkRequest>
#include <QObject>
#include <QPointer>

#include <atomic>
#include <functional>
#include <memory>

// Set when the results are no longer needed. Providers that take long check it regularly.
class Cancelled
{
public:
    void cancel() { *m_flag = true; }
    explicit operator bool() const { return *m_flag; }

private:
    std::shared_ptr<std::atomic_bool> m_flag = std::make_shared<std::atomic_bool>(false);
};

struct ProviderSettings
{
    // The options of the provider from the settings of the widget
    QVariantMap options;
    // The maximum number of results in the popup
    int maxResults = 50;
    // An object on the GUI thread that exists as long as the provider is used
    QPointer<QObject> owner;
};

// The base class for sources of results. All functions run on the search thread, so they don't need locks and may
// block. They must not use the clipboard, windows or other objects of the GUI thread directly. Use copy,
// background::post or background::ask for that.
class Provider : public QObject
{
    Q_OBJECT

public:
    // What the popup does after an action
    enum Outcome { Close, Refresh, Stay };

    explicit Provider(const ProviderSettings &settings);

    // Whether the provider can handle this text if it has no prefix ("*")
    virtual bool accepts(const QString &text) const;
    // text doesn't include the prefix or spaces at the start and end
    virtual QList<SearchResult> search(const QString &text, const Cancelled &cancelled) = 0;
    virtual Outcome open(const SearchResult &result) = 0;
    // Runs an item of the result's context menu
    virtual Outcome runAction(const QString &action, const SearchResult &result);
    // Called with the values of a form in the preview, by the ID of each field
    virtual Outcome submit(const QString &action, const SearchResult &result, const QVariantMap &values);
    // Called when the form was closed without submitting it
    virtual void cancelEdit() {}
    virtual void popupClosed() {}

Q_SIGNALS:
    // Emitted when there are new results, for example from a server
    void changed();

protected:
    template<typename T>
    T option(const QString &name, const T &standard) const
    {
        const QVariant value = m_settings.options.value(name);
        return value.isValid() && value.canConvert<T>() ? value.value<T>() : standard;
    }
    int maxResults() const { return m_settings.maxResults; }

    // Sends a request and calls done with the response on the search thread. done is not called if the provider has
    // been destroyed.
    void fetch(const QNetworkRequest &request, std::function<void(const http::Reply &)> done);
    // Runs work on a separate thread and calls done with the result on the search thread. Use this for work that takes
    // seconds, because it would block all other providers.
    template<typename Work, typename Done>
    void inBackground(Work work, Done done)
    {
        background::start([provider = QPointer(this), work = std::move(work), done = std::move(done)] {
            onSearchThread([provider, done, result = work()] {
                if (provider)
                    done(result);
            });
        });
    }
    // Runs work on the GUI thread. It gets an object that exists as long as the provider is used.
    void onGuiThread(std::function<void(QObject *owner)> work) const;
    // Copies a text to the clipboard
    static void copy(const QString &text);

private:
    ProviderSettings m_settings;
};
