#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"
#include "win/shell/shell.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

// In milliseconds
constexpr qint64 FRESH = 30'000;

struct Query
{
    double quantity = 1;
    // In uppercase
    QString symbol;
};

// Parses 2.5k btc as an amount of 2500 and the symbol BTC
Query parse(const QString &text)
{
    static const QRegularExpression amount(uR"(^(\d+(?:\.\d+)?)([KMBT]?)(?=\s|$))"_s);
    Query query{1, text.toUpper().remove(u',').trimmed()};
    if (const auto match = amount.match(query.symbol); match.hasMatch()) {
        static const QHash<QString, double> factors{{u"K"_s, 1e3}, {u"M"_s, 1e6}, {u"B"_s, 1e9}, {u"T"_s, 1e12}};
        query.quantity = match.captured(1).toDouble() * factors.value(match.captured(2), 1);
        query.symbol = query.symbol.sliced(match.capturedLength()).trimmed();
    }
    return query;
}

QString errorOf(int status, const QByteArray &body, const QString &error)
{
    switch (status) {
    case 0:
        return error;
    case 403:
        return u"Access denied. Your IP might be blocked."_s;
    case 404:
        return u"Not found. Please verify the domain in the configuration file."_s;
    case 418:
        return u"IP banned due to rate limit violations."_s;
    case 429:
        return u"Rate limit reached. Please wait a moment."_s;
    default:
        const QString message = QJsonDocument::fromJson(body).object()[u"msg"].toString();
        return message.isEmpty() ? u"Request failed (Status %1)"_s.arg(status) : message;
    }
}

class Binance : public Provider
{
public:
    explicit Binance(const ProviderSettings &settings)
        : Provider(settings)
    {
        for (const QString &pair : option(u"pairs"_s, QStringList{u"BTC/USDT"_s}))
            m_pairs.append(pair.toUpper());
    }

    // Only if the text contains a coin or pair from the settings
    bool accepts(const QString &text) const override
    {
        const QString symbol = parse(text).symbol;
        return std::ranges::any_of(
            m_pairs, [&](const QString &pair) { return symbol == pair || symbol == pair.section(u'/', 0, 0); });
    }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        update();
        if (m_prices.isEmpty()) {
            if (!m_updating)
                return {hint(u"Crypto prices unavailable"_s, u"API Error: "_s + m_error)};
            SearchResult loading = hint(u"Loading crypto prices..."_s, u"Fetching latest data from Binance"_s);
            loading.isLoading = true;
            return {loading};
        }
        static const QRegularExpression twoCoins(uR"(^([A-Z0-9]+)(?:\s+TO\s+|\s*/\s*|\s+)([A-Z0-9]+)$)"_s);
        const Query query = parse(text);
        QStringList pairs;
        if (const auto match = twoCoins.match(query.symbol); match.hasMatch()) {
            pairs = {match.captured(1) + u'/' + match.captured(2)};
        } else {
            for (const QString &pair : std::as_const(m_pairs)) {
                if (pair.section(u'/', 0, 0).contains(query.symbol))
                    pairs.append(pair);
            }
        }
        QList<SearchResult> results;
        for (const QString &pair : std::as_const(pairs)) {
            if (const double price = m_prices.value(QString(pair).remove(u'/')); price > 0)
                results.append(row(pair, query.quantity, price));
        }
        if (results.isEmpty())
            return {hint(u"No matching pairs"_s, u"No results for '%1'"_s.arg(query.symbol))};
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        const QString pair = result.data[u"pair"_s].toString();
        if (pair.isEmpty())
            return Stay;
        if (opensPage())
            win::shellOpen(u"https://www.binance.com/en/trade/"_s + QString(pair).replace(u'/', u'_'));
        copy(result.title);
        return Close;
    }

private:
    bool opensPage() const { return option(u"open_url"_s, false); }

    static SearchResult hint(const QString &title, const QString &description)
    {
        return {.title = title, .description = description, .icon = quickLaunchIcon(u"binance"_s)};
    }

    SearchResult row(const QString &pair, double quantity, double price) const
    {
        const double total = quantity * price;
        const int decimals = total < 0.01 ? 6 : total < 1 ? 4 : option(u"round"_s, 2);
        SearchResult result = hint(u"%1 %2 = %3 %4"_s.arg(withoutZeros(QString::number(quantity, 'f', 8)),
                                                          pair.section(u'/', 0, 0), grouped(total, decimals),
                                                          pair.section(u'/', 1, 1)),
                                   opensPage() ? u"Open Binance"_s : u"Copy"_s);
        result.data[u"pair"_s] = pair;
        return result;
    }

    void update()
    {
        if (m_updating || (m_tried.isValid() && m_tried.elapsed() < FRESH))
            return;
        m_updating = true;
        const QString domain = option(u"domain"_s, u"api-gcp.binance.com"_s);
        QNetworkRequest request(
            QUrl((domain.contains(u"://"_s) ? domain : u"https://"_s + domain) + u"/api/v3/ticker/price"_s));
        request.setTransferTimeout(10'000);
        fetch(request, [this](const http::Reply &reply) {
            m_updating = false;
            m_tried.start();
            m_error = reply.error.isEmpty() ? QString() : errorOf(reply.status, reply.body, reply.error);
            if (m_error.isEmpty()) {
                for (const QJsonValue &entry : QJsonDocument::fromJson(reply.body).array())
                    m_prices[entry[u"symbol"].toString()] = entry[u"price"].toString().toDouble();
            } else {
                qWarning().noquote() << "Could not read the prices from Binance -" << m_error;
            }
            emit changed();
        });
    }

    QStringList m_pairs;
    // The key is the pair, for example BTCUSDT
    QHash<QString, double> m_prices;
    QString m_error;
    QElapsedTimer m_tried;
    bool m_updating = false;
};

} // namespace

Provider *makeBinance(const ProviderSettings &settings)
{
    return new Binance(settings);
}
