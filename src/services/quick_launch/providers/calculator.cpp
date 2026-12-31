#include "services/quick_launch/calculation.h"
#include "services/quick_launch/providers/providers.h"

#include <QRegularExpression>

namespace {

class Calculator : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &text) const override
    {
        static const QRegularExpression allowed(uR"(^[\d\s+\-*/.()%^,a-z]+$)"_s,
                                                QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression digit(u"\\d"_s);
        static const QRegularExpression work(u"[+\\-*/%^]|sqrt|sin|cos|tan|log"_s,
                                             QRegularExpression::CaseInsensitiveOption);
        // Names such as 7-zip look like an expression but aren't one
        return allowed.match(text).hasMatch() && digit.match(text).hasMatch() && work.match(text).hasMatch()
               && calculate(text);
    }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const QString icon = quickLaunchIcon(u"calculator"_s);
        if (text.isEmpty())
            return {{.title = u"Type a math expression"_s,
                     .description = u"e.g. 2+2, sqrt(144), 15% of 200"_s,
                     .icon = icon}};
        if (const auto value = calculate(text)) {
            return {{.title = *value,
                     .description = text + u" - press Enter to copy"_s,
                     .icon = icon,
                     .data = {{u"value"_s, *value}}}};
        }
        return {{.title = text, .description = u"Continue typing a valid expression"_s, .icon = icon}};
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"value"_s))
            return Stay;
        copy(result.data[u"value"_s].toString());
        return Close;
    }
};

} // namespace

Provider *makeCalculator(const ProviderSettings &settings)
{
    return new Calculator(settings);
}
