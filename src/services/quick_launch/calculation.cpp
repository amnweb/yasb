#include "services/quick_launch/calculation.h"

#include <QHash>
#include <QList>
#include <QRegularExpression>

#include <cmath>
#include <numbers>

namespace {

struct Invalid
{
};

// Integers are exact as long as they fit into 64 bits
struct Number
{
    double value = 0;
    std::optional<qint64> whole;

    static Number of(qint64 whole) { return {double(whole), whole}; }
    static Number of(double value)
    {
        if (!std::isfinite(value))
            throw Invalid();
        return {value, std::nullopt};
    }
};

template<typename Exact>
Number combine(const Number &left, const Number &right, Exact exact, double inexact)
{
    qint64 whole = 0;
    // exact returns whether there was an overflow
    if (left.whole && right.whole && !exact(*left.whole, *right.whole, &whole))
        return Number::of(whole);
    return Number::of(inexact);
}

Number add(const Number &left, const Number &right)
{
    return combine(left, right, qAddOverflow<qint64>, left.value + right.value);
}

Number multiply(const Number &left, const Number &right)
{
    return combine(left, right, qMulOverflow<qint64>, left.value * right.value);
}

Number negate(const Number &number)
{
    return multiply(Number::of(qint64(-1)), number);
}

// Rounds down to an integer
Number floored(double value)
{
    value = std::floor(value);
    return std::abs(value) < 9e15 ? Number::of(qint64(value)) : Number::of(value);
}

Number divide(const Number &left, const Number &right)
{
    if (right.value == 0)
        throw Invalid();
    if (left.whole && right.whole && *right.whole != -1 && *left.whole % *right.whole == 0)
        return Number::of(*left.whole / *right.whole);
    return Number::of(left.value / right.value);
}

// The result has the sign of the right operand, so that 7 // 2 * 2 + 7 % 2 is also 7 for negative numbers
Number remainder(const Number &left, const Number &right)
{
    if (right.value == 0)
        throw Invalid();
    if (left.whole && right.whole && *right.whole != -1) {
        const qint64 rest = *left.whole % *right.whole;
        return Number::of(rest != 0 && (rest < 0) != (*right.whole < 0) ? rest + *right.whole : rest);
    }
    return Number::of(left.value - std::floor(left.value / right.value) * right.value);
}

Number power(const Number &base, const Number &exponent)
{
    if (base.whole && exponent.whole && *exponent.whole >= 0 && *exponent.whole <= 64) {
        Number result = Number::of(qint64(1));
        for (qint64 i = 0; i < *exponent.whole; ++i)
            result = multiply(result, base);
        if (result.whole)
            return result;
    }
    return Number::of(std::pow(base.value, exponent.value));
}

Number roundTo(const Number &number, int digits)
{
    const double factor = std::pow(10.0, digits);
    // Halves are rounded to the nearest even number: 2.5 becomes 2 and 3.5 becomes 4
    const double rounded = std::nearbyint(number.value * factor) / factor;
    return digits == 0 ? floored(rounded) : Number::of(rounded);
}

Number call(const QString &name, const QList<Number> &values)
{
    static const QHash<QString, double (*)(double)> functions{
        {u"sqrt"_s, std::sqrt}, {u"sin"_s, std::sin},   {u"cos"_s, std::cos},
        {u"tan"_s, std::tan},   {u"log2"_s, std::log2}, {u"log10"_s, std::log10},
    };
    if (values.isEmpty())
        throw Invalid();
    const Number &first = values.first();
    if (name == u"min")
        return std::ranges::min(values, {}, &Number::value);
    if (name == u"max")
        return std::ranges::max(values, {}, &Number::value);
    if (name == u"sum")
        return std::accumulate(values.begin() + 1, values.end(), first, add);
    if (values.size() == 2) {
        if (name == u"pow")
            return power(first, values[1]);
        if (name == u"log")
            return divide(Number::of(std::log(first.value)), Number::of(std::log(values[1].value)));
        if (name == u"round" && values[1].whole && std::abs(*values[1].whole) <= 15)
            return roundTo(first, int(*values[1].whole));
    }
    if (values.size() != 1)
        throw Invalid();
    if (name == u"abs")
        return first.value < 0 ? negate(first) : first;
    if (name == u"round")
        return first.whole ? first : roundTo(first, 0);
    if (name == u"floor")
        return first.whole ? first : floored(first.value);
    if (name == u"ceil")
        return first.whole ? first : floored(std::ceil(first.value));
    if (name == u"log")
        return Number::of(std::log(first.value));
    if (const auto function = functions.value(name))
        return Number::of(function(first.value));
    throw Invalid();
}

// A recursive descent parser with one method for each level of operator precedence
class Parser
{
public:
    explicit Parser(const QString &text)
        : m_text(text)
    {
    }

    Number parse()
    {
        const Number result = sum();
        if (!rest().isEmpty())
            throw Invalid();
        return result;
    }

private:
    QStringView rest()
    {
        while (m_place < m_text.size() && m_text[m_place].isSpace())
            ++m_place;
        return QStringView(m_text).sliced(m_place);
    }
    bool take(QStringView sign)
    {
        if (!rest().startsWith(sign))
            return false;
        m_place += sign.size();
        return true;
    }

    Number sum()
    {
        Number left = product();
        while (true) {
            if (take(u"+"))
                left = add(left, product());
            else if (take(u"-"))
                left = add(left, negate(product()));
            else
                return left;
        }
    }

    Number product()
    {
        Number left = signedValue();
        while (true) {
            if (take(u"//")) {
                const Number right = signedValue(), quotient = divide(left, right);
                left = quotient.whole ? quotient : floored(quotient.value);
            } else if (take(u"/")) {
                left = divide(left, signedValue());
            } else if (take(u"*")) {
                left = multiply(left, signedValue());
            } else if (take(u"%")) {
                left = remainder(left, signedValue());
            } else {
                return left;
            }
        }
    }

    // The power operator has a higher precedence than the sign, so -2^2 is -4
    Number signedValue()
    {
        const Depth depth(m_depth);
        if (take(u"-"))
            return negate(signedValue());
        if (take(u"+"))
            return signedValue();
        const Number base = value();
        return take(u"**") || take(u"^") ? power(base, signedValue()) : base;
    }

    Number value()
    {
        if (take(u"(")) {
            const Number inside = sum();
            if (!take(u")"))
                throw Invalid();
            return inside;
        }
        static const QRegularExpression number(uR"(\A(\d+(\.\d*)?|\.\d+)(e[+-]?\d+)?)"_s,
                                               QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression name(u"\\A[a-z]+(2|10)?"_s, QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression hex(u"\\A0x([0-9a-f]{1,15})\\b"_s, QRegularExpression::CaseInsensitiveOption);
        const QStringView text = rest();
        if (const auto match = hex.matchView(text); match.hasMatch()) {
            m_place += match.capturedLength();
            return Number::of(match.capturedView(1).toLongLong(nullptr, 16));
        }
        if (const auto match = number.matchView(text); match.hasMatch()) {
            m_place += match.capturedLength();
            bool isWhole = false;
            const qint64 whole = match.capturedView().toLongLong(&isWhole);
            return isWhole ? Number::of(whole) : Number::of(match.capturedView().toDouble());
        }
        const auto match = name.matchView(text);
        if (!match.hasMatch())
            throw Invalid();
        m_place += match.capturedLength();
        const QString word = match.captured().toLower();
        if (word == u"pi")
            return Number::of(std::numbers::pi);
        if (word == u"e")
            return Number::of(std::numbers::e);
        if (!take(u"("))
            throw Invalid();
        QList<Number> values;
        do {
            values.append(sum());
        } while (take(u","));
        if (!take(u")"))
            throw Invalid();
        return call(word, values);
    }

    // Limits the nesting depth, so that a text with many parentheses can't cause a stack overflow
    struct Depth
    {
        explicit Depth(int &count)
            : m_count(count)
        {
            if (++m_count > 200)
                throw Invalid();
        }
        ~Depth() { --m_count; }
        int &m_count;
    };

    QString m_text;
    qsizetype m_place = 0;
    int m_depth = 0;
};

QString display(const Number &number)
{
    if (number.whole)
        return QString::number(*number.whole);
    if (number.value == std::trunc(number.value) && std::abs(number.value) < 1e15)
        return QString::number(qint64(number.value));
    // With more digits, the result of 0.1 + 0.2 would not be shown as 0.3
    return QString::number(number.value, 'g', 15);
}

} // namespace

std::optional<QString> calculate(const QString &expression)
{
    static const QRegularExpression percentage(uR"(\A\s*([\d.]+)\s*%\s*of\s+([\d.]+)\s*\z)"_s,
                                               QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression thousands(uR"((?<=\d),(?=\d{3}(\D|\z)))"_s);
    // In 1,000 the comma is a thousands separator, but in max(1,000) it separates two numbers
    QString text = expression;
    if (!text.contains(u'('))
        text.remove(thousands);
    try {
        if (const auto match = percentage.match(text); match.hasMatch())
            return display(Number::of(match.captured(1).toDouble() / 100 * match.captured(2).toDouble()));
        return display(Parser(text).parse());
    } catch (const Invalid &) {
        return std::nullopt;
    }
}
