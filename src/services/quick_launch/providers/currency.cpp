#include "core/json_file.h"
#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace {

// The European Central Bank publishes new rates once per day
constexpr qint64 FRESH = 12 * 3600;
// How long to wait before trying again after an error
constexpr qint64 WAIT = 60;

const QStringList COMMON{u"USD"_s, u"EUR"_s, u"GBP"_s, u"JPY"_s, u"CHF"_s, u"CAD"_s, u"AUD"_s, u"CNY"_s};

QString symbolOf(const QString &currency)
{
    static const QHash<QString, QString> symbols{
        {u"USD"_s, u"$"_s},  {u"EUR"_s, u"€"_s},  {u"GBP"_s, u"£"_s},   {u"JPY"_s, u"¥"_s},   {u"CNY"_s, u"¥"_s},
        {u"CAD"_s, u"C$"_s}, {u"AUD"_s, u"A$"_s}, {u"KRW"_s, u"₩"_s},   {u"INR"_s, u"₹"_s},   {u"BRL"_s, u"R$"_s},
        {u"TRY"_s, u"₺"_s},  {u"PLN"_s, u"zł"_s}, {u"SEK"_s, u"kr"_s},  {u"NOK"_s, u"kr"_s},  {u"DKK"_s, u"kr"_s},
        {u"CZK"_s, u"Kč"_s}, {u"HUF"_s, u"Ft"_s}, {u"RUB"_s, u"₽"_s},   {u"THB"_s, u"฿"_s},   {u"MXN"_s, u"Mex$"_s},
        {u"ZAR"_s, u"R"_s},  {u"SGD"_s, u"S$"_s}, {u"HKD"_s, u"HK$"_s}, {u"NZD"_s, u"NZ$"_s},
    };
    return symbols.value(currency, currency);
}

QString display(double value)
{
    if (value >= 1000)
        return grouped(value, 2);
    return withoutZeros(QString::number(value, 'f', value >= 1 ? 4 : 6));
}

QString displayAmount(double amount)
{
    return amount == std::floor(amount) ? grouped(amount, 0) : grouped(amount, 2);
}

class Currency : public Provider
{
public:
    explicit Currency(const ProviderSettings &settings)
        : Provider(settings)
    {
        const QJsonObject saved = readJson(FILE);
        m_rates = saved[u"rates"].toObject();
        m_updated = qint64(saved[u"timestamp"].toDouble());
    }

    // Only for a complete query such as 100 usd eur
    bool accepts(const QString &text) const override { return conversion().match(text).hasMatch(); }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        if (text.isEmpty())
            return {hint(u"Type currency conversion"_s, u"e.g. 100 usd eur, 50 gbp jpy, usd eur"_s)};
        update();
        if (m_rates.isEmpty()) {
            if (!m_updating)
                return {hint(u"Currency rates unavailable"_s, u"No internet connection and no cached rates"_s)};
            SearchResult loading = hint(u"Loading currency rates..."_s, u"From the European Central Bank"_s);
            loading.isLoading = true;
            return {loading};
        }
        static const QRegularExpression single(uR"(^([\d.,]+)?\s*([a-z]{3})$)"_s,
                                               QRegularExpression::CaseInsensitiveOption);
        if (const auto match = conversion().match(text); match.hasMatch()) {
            const QString from = match.captured(2).toUpper(), to = match.captured(3).toUpper();
            for (const QString &currency : {from, to}) {
                if (rateOf(currency) == 0)
                    return {hint(u"Unknown currency: "_s + currency, u"Check currency code"_s)};
            }
            return {convert(amountOf(match.captured(1)), from, to, true)};
        }
        if (const auto match = single.match(text); match.hasMatch() && rateOf(match.captured(2).toUpper()) != 0) {
            QList<SearchResult> results;
            const QString from = match.captured(2).toUpper();
            for (const QString &to : COMMON) {
                if (to != from && rateOf(to) != 0)
                    results.append(convert(amountOf(match.captured(1)), from, to, false));
            }
            return results;
        }
        if (const QList<SearchResult> names = suggestions(text.toUpper()); !names.isEmpty())
            return names;
        return {hint(u"Invalid format"_s, u"Use: [amount] SRC DST  e.g. 100 usd eur"_s)};
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"value"_s))
            return Stay;
        copy(result.data[u"value"_s].toString());
        return Close;
    }

private:
    static const QRegularExpression &conversion()
    {
        static const QRegularExpression pattern(uR"(^([\d.,]+)?\s*([a-z]{3})\s+(?:(?:to|in)\s+)?([a-z]{3})$)"_s,
                                                QRegularExpression::CaseInsensitiveOption);
        return pattern;
    }

    static SearchResult hint(const QString &title, const QString &description)
    {
        return {.title = title, .description = description, .icon = quickLaunchIcon(u"currency"_s)};
    }

    static double amountOf(QString text)
    {
        bool isNumber = false;
        const double amount = text.remove(u',').toDouble(&isNumber);
        return isNumber ? amount : 1;
    }

    // The rate relative to the euro, or 0 if the currency is unknown
    double rateOf(const QString &currency) const { return currency == u"EUR" ? 1 : m_rates[currency].toDouble(); }

    SearchResult convert(double amount, const QString &from, const QString &to, bool withRate) const
    {
        const double rate = rateOf(to) / rateOf(from);
        const QString value = display(amount * rate);
        SearchResult result = hint((symbolOf(to) == to ? QString() : symbolOf(to)) + value + u' ' + to,
                                   u"%1 %2 -> %3"_s.arg(displayAmount(amount), from, to));
        if (withRate)
            result.description += u" · Rate: "_s + withoutZeros(QString::number(rate, 'f', 6));
        result.data[u"value"_s] = value;
        return result;
    }

    QList<SearchResult> suggestions(const QString &start) const
    {
        QStringList names = m_rates.keys();
        names.prepend(u"EUR"_s);
        QList<SearchResult> results;
        for (const QString &name : std::as_const(names)) {
            if (name.startsWith(start) && results.size() < 10)
                results.append(
                    hint(name, u"%1 · Type amount and target e.g. 100 %2 usd"_s.arg(symbolOf(name), name.toLower())));
        }
        return results;
    }

    void update()
    {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        if (m_updating || now - m_updated < FRESH || now - m_tried < WAIT)
            return;
        m_updating = true;
        m_tried = now;
        QNetworkRequest request(
            QUrl(option(u"server"_s, u"https://www.ecb.europa.eu/stats/eurofxref/eurofxref-daily.xml"_s)));
        request.setTransferTimeout(10'000);
        fetch(request, [this](const http::Reply &reply) {
            m_updating = false;
            QJsonObject rates;
            for (QXmlStreamReader xml(reply.body); !xml.atEnd(); xml.readNext()) {
                const auto currency = xml.attributes().value("currency"_L1);
                if (xml.isStartElement() && !currency.isEmpty())
                    rates[currency] = xml.attributes().value("rate"_L1).toDouble();
            }
            if (rates.isEmpty()) {
                qWarning().noquote() << "Could not read the currency rates -" << reply.error;
            } else {
                m_rates = rates;
                m_updated = QDateTime::currentSecsSinceEpoch();
                writeJson(FILE, QJsonObject{{u"rates"_s, m_rates}, {u"timestamp"_s, double(m_updated)}});
            }
            emit changed();
        });
    }

    const QString FILE = paths::appData(u"services/quick_launch/currency_rates.json"_s);
    QJsonObject m_rates;
    // In seconds since 1970
    qint64 m_updated = 0;
    qint64 m_tried = 0;
    bool m_updating = false;
};

} // namespace

Provider *makeCurrency(const ProviderSettings &settings)
{
    return new Currency(settings);
}
