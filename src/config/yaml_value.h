#pragma once

#include <QList>
#include <QString>

#include <utility>

// A YAML 1.1 document. An unquoted yes is read as true, and a quoted "40" stays a string. The order of the keys is
// kept.
struct YamlValue
{
    enum class Kind { Null, Bool, Int, Float, String, List, Map };

    struct Entry;

    Kind kind = Kind::Null;
    bool boolean = false;
    qint64 integer = 0;
    double real = 0;
    QString text;
    QList<YamlValue> items;
    QList<Entry> entries;

    const YamlValue *find(const QString &key) const;
    bool isMap() const { return kind == Kind::Map; }

    // Throws YamlError
    static YamlValue parse(const QByteArray &yaml);
};

struct YamlValue::Entry
{
    QString key;
    // False if YAML reads the key as another type, for example 1 or on
    bool keyIsText = true;
    YamlValue value;
};

struct YamlError
{
    QString message;
};
