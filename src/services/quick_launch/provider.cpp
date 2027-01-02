#include "services/quick_launch/provider.h"

#include <QClipboard>
#include <QGuiApplication>

Provider::Provider(const ProviderSettings &settings)
    : m_settings(settings)
{
}

bool Provider::accepts(const QString &) const
{
    return true;
}

Provider::Outcome Provider::runAction(const QString &, const SearchResult &)
{
    return Stay;
}

Provider::Outcome Provider::submit(const QString &, const SearchResult &, const QVariantMap &)
{
    return Refresh;
}

void Provider::fetch(const QNetworkRequest &request, std::function<void(const http::Reply &)> done)
{
    http::send(qApp, "GET", request, {}, [provider = QPointer(this), done = std::move(done)](const http::Reply &reply) {
        onSearchThread([provider, done, reply] {
            if (provider)
                done(reply);
        });
    });
}

void Provider::onGuiThread(std::function<void(QObject *)> work) const
{
    background::post([owner = m_settings.owner, work = std::move(work)] {
        if (owner)
            work(owner);
    });
}

void Provider::copy(const QString &text)
{
    background::post([text] { QGuiApplication::clipboard()->setText(text); });
}
