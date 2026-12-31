#include "config/yaml_value.h"

#include <yaml-cpp/yaml.h>

#include <limits>

namespace {

using Kind = YamlValue::Kind;

// Converts an unquoted scalar according to YAML 1.1
YamlValue plainScalar(const QString &text)
{
    static const QRegularExpression yes(u"^(?:yes|Yes|YES|true|True|TRUE|on|On|ON)$"_s);
    static const QRegularExpression no(u"^(?:no|No|NO|false|False|FALSE|off|Off|OFF)$"_s);
    static const QRegularExpression null(u"^(?:~|null|Null|NULL|)$"_s);
    static const QRegularExpression integer(
        u"^([-+]?)(?:0b([01_]+)|0x([0-9a-fA-F_]+)|(0[0-7_]+)|(0|[1-9][0-9_]*)|([1-9][0-9_]*(?::[0-5]?[0-9])+))$"_s);
    static const QRegularExpression real(
        u"^(?:[-+]?[0-9][0-9_]*\\.[0-9_]*(?:[eE][-+][0-9]+)?|\\.[0-9][0-9_]*(?:[eE][-+][0-9]+)?)$"_s);
    static const QRegularExpression infinite(u"^([-+]?)\\.(?:inf|Inf|INF)$"_s);

    YamlValue value;
    value.text = text;
    if (null.match(text).hasMatch())
        return value;
    if (yes.match(text).hasMatch() || no.match(text).hasMatch()) {
        value.kind = Kind::Bool;
        value.boolean = yes.match(text).hasMatch();
        return value;
    }
    if (const auto match = integer.match(text); match.hasMatch()) {
        bool ok = true;
        qint64 number = 0;
        if (match.hasCaptured(6)) {
            // Sexagesimal numbers, for example 1:30 for 90
            for (const QString &part : match.captured(6).remove(u'_').split(u':'))
                number = number * 60 + part.toLongLong();
        } else {
            static constexpr int bases[] = {2, 16, 8, 10};
            for (int group = 2; group <= 5; ++group) {
                if (match.hasCaptured(group))
                    number = match.captured(group).remove(u'_').toLongLong(&ok, bases[group - 2]);
            }
        }
        if (ok) {
            value.kind = Kind::Int;
            value.integer = match.captured(1) == u"-"_s ? -number : number;
            return value;
        }
    }
    if (real.match(text).hasMatch()) {
        value.kind = Kind::Float;
        value.real = QString(text).remove(u'_').toDouble();
        return value;
    }
    if (const auto match = infinite.match(text); match.hasMatch()) {
        value.kind = Kind::Float;
        value.real = std::numeric_limits<double>::infinity() * (match.captured(1) == u"-"_s ? -1 : 1);
        return value;
    }
    value.kind = Kind::String;
    return value;
}

YamlValue scalar(const YAML::Node &node)
{
    const QString text = QString::fromStdString(node.Scalar());
    if (node.Tag() == "?")
        return plainScalar(text);
    YamlValue value;
    value.kind = Kind::String;
    value.text = text;
    return value;
}

void insert(QList<YamlValue::Entry> &entries, YamlValue::Entry entry, bool replace)
{
    const auto found = std::ranges::find(entries, entry.key, &YamlValue::Entry::key);
    if (found == entries.end())
        entries.append(std::move(entry));
    else if (replace)
        *found = std::move(entry);
}

YamlValue convert(const YAML::Node &node, int depth = 0)
{
    // An alias can reference itself, so limit the depth
    if (depth > 64)
        throw YamlError{u"the document is nested too deeply"_s};
    YamlValue value;
    switch (node.Type()) {
    case YAML::NodeType::Undefined:
    case YAML::NodeType::Null:
        return value;
    case YAML::NodeType::Scalar:
        return scalar(node);
    case YAML::NodeType::Sequence:
        value.kind = Kind::List;
        for (const YAML::Node &item : node)
            value.items.append(convert(item, depth + 1));
        return value;
    case YAML::NodeType::Map:
        break;
    }
    value.kind = Kind::Map;
    QList<YamlValue> merged;
    for (const auto &pair : node) {
        if (!pair.first.IsScalar() && !pair.first.IsNull())
            throw YamlError{u"line %1: a key must be plain text"_s.arg(pair.first.Mark().line + 1)};
        const YamlValue key = pair.first.IsNull() ? YamlValue{} : scalar(pair.first);
        const YamlValue entry = convert(pair.second, depth + 1);
        if (pair.first.Tag() == "?" && key.text == u"<<"_s) {
            if (entry.kind == Kind::List)
                merged += entry.items;
            else
                merged.append(entry);
            continue;
        }
        insert(value.entries, {key.text, key.kind == Kind::String, entry}, true);
    }
    for (const YamlValue &source : merged) {
        for (const YamlValue::Entry &entry : source.entries)
            insert(value.entries, entry, false);
    }
    return value;
}

} // namespace

const YamlValue *YamlValue::find(const QString &key) const
{
    const auto found = std::ranges::find(entries, key, &Entry::key);
    return found == entries.end() ? nullptr : &found->value;
}

YamlValue YamlValue::parse(const QByteArray &yaml)
{
    if (!yaml.isValidUtf8())
        throw YamlError{u"the file is not UTF-8 text"_s};
    try {
        const std::vector<YAML::Node> documents = YAML::LoadAll(yaml.toStdString());
        if (documents.size() > 1)
            throw YamlError{u"expected a single document, but found another one"_s};
        return documents.empty() ? YamlValue{} : convert(documents.front());
    } catch (const YAML::Exception &error) {
        const QString message = QString::fromStdString(error.msg);
        if (error.mark.is_null())
            throw YamlError{message};
        throw YamlError{u"line %1, column %2: %3"_s.arg(error.mark.line + 1).arg(error.mark.column + 1).arg(message)};
    }
}
