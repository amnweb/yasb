#include "support/testing.h"

#include <private/qqmlmetatype_p.h>

namespace {

struct Node
{
    QString kind;
    QMap<QString, QString> values;
    QList<Node> children;

    QString operator[](const char *key) const { return values.value(QString::fromLatin1(key)); }
    bool is(const char *key) const { return (*this)[key] == u"true"_s; }
};

Node readNode(QStringListIterator &lines, const QString &kind)
{
    static const QRegularExpression open(u"^(\\w+) \\{$"_s), value(u"^(\\w+): (.*)$"_s);
    Node node{kind, {}, {}};
    while (lines.hasNext()) {
        const QString line = lines.next().trimmed();
        if (line == u"}"_s)
            break;
        if (const auto match = open.match(line); match.hasMatch())
            node.children.append(readNode(lines, match.captured(1)));
        else if (const auto pair = value.match(line); pair.hasMatch())
            node.values.insert(pair.captured(1), pair.captured(2).remove(u'"'));
    }
    return node;
}

// Returns the type of a property or parameter. Pointers are written as Type*.
QString typeName(const Node &node)
{
    return node.values.value(u"type"_s, u"void"_s) + (node.is("isPointer") ? u"*"_s : QString());
}

// Whether the C++ type matches the one in the contract. For objects, a derived type is allowed.
bool fits(const QMetaType &type, const QString &wanted, const QSet<QString> &registered)
{
    const QString name = QString::fromLatin1(type.name());
    if (name == wanted)
        return true;
    // In the contract, types of YASB don't have the *
    if (name.endsWith(u'*') && registered.contains(wanted))
        return name.chopped(1) == wanted;
    return wanted == u"QObject*"_s && type.flags().testFlag(QMetaType::PointerToQObject);
}

} // namespace

class TestContract : public QObject
{
    Q_OBJECT

    QList<Node> m_types;
    QSet<QString> m_names;

    QStringList differences(const Node &wanted, const QMetaObject &meta) const
    {
        QStringList problems;
        QSet<QString> known;
        for (const Node &member : wanted.children) {
            const QString name = member["name"];
            known.insert(name);
            if (member.kind == u"Property"_s) {
                const QMetaProperty property = meta.property(meta.indexOfProperty(name.toLatin1().constData()));
                if (!property.isValid()) {
                    problems.append(u"no property "_s + name);
                    continue;
                }
                if (!fits(property.metaType(), typeName(member), m_names))
                    problems.append(
                        u"%1 is %2, not %3"_s.arg(name, QLatin1StringView(property.typeName()), typeName(member)));
                if (property.isWritable() == member.is("isReadonly"))
                    problems.append(name + (property.isWritable() ? u" is writable"_s : u" is read-only"_s));
                if (property.isConstant() != member.is("isPropertyConstant"))
                    problems.append(name + u": constant differs"_s);
                if (QString::fromLatin1(property.notifySignal().name()) != member["notify"])
                    problems.append(u"%1 notifies %2, not %3"_s.arg(
                        name, QString::fromLatin1(property.notifySignal().name()), member["notify"]));
                continue;
            }
            const bool isSignal = member.kind == u"Signal"_s;
            bool found = false;
            for (int index = 0; index < meta.methodCount() && !found; ++index) {
                const QMetaMethod method = meta.method(index);
                if (QString::fromLatin1(method.name()) != name || method.parameterCount() != member.children.size()
                    || (method.methodType() == QMetaMethod::Signal) != isSignal)
                    continue;
                found = fits(method.returnMetaType(), typeName(member), m_names);
                for (int parameter = 0; parameter < method.parameterCount(); ++parameter)
                    found = found
                            && fits(method.parameterMetaType(parameter), typeName(member.children[parameter]), m_names);
            }
            if (!found)
                problems.append(u"no %1 %2 with these %3 parameters"_s.arg(member.kind.toLower(), name)
                                    .arg(member.children.size()));
        }
        // Properties and methods that are missing in the contract would also be missing in editors
        for (int index = meta.propertyOffset(); index < meta.propertyCount(); ++index) {
            if (const QString name = QString::fromLatin1(meta.property(index).name()); !known.contains(name))
                problems.append(u"property %1 is not in the contract"_s.arg(name));
        }
        for (int index = meta.methodOffset(); index < meta.methodCount(); ++index) {
            const QMetaMethod method = meta.method(index);
            const QString name = QString::fromLatin1(method.name());
            if (method.access() == QMetaMethod::Public && !known.contains(name))
                problems.append(u"method %1 is not in the contract"_s.arg(name));
        }
        return problems;
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString text = QString::fromUtf8(testkit::read(QStringLiteral(TEST_CONTRACT)));
        const QStringList all = text.split(u'\n');
        QStringListIterator lines(all);
        while (lines.hasNext()) {
            if (lines.next().trimmed() == u"Module {"_s)
                m_types = readNode(lines, u"Module"_s).children;
        }
        for (const Node &type : std::as_const(m_types))
            m_names.insert(type["name"]);
        QCOMPARE(m_types.size(), 68);
    }

    void typesOfferWhatQmlExpects_data()
    {
        QTest::addColumn<int>("index");
        for (int index = 0; index < m_types.size(); ++index) {
            if (m_types[index].values.contains(u"exports"_s))
                QTest::newRow(qPrintable(m_types[index]["name"])) << index;
        }
    }

    void typesOfferWhatQmlExpects()
    {
        QFETCH(const int, index);
        const Node &wanted = m_types[index];
        const QQmlType type = QQmlMetaType::qmlType(QHashedString(wanted["name"]), QHashedString(u"Yasb"_s),
                                                    QTypeRevision::fromVersion(1, 0));
        QVERIFY2(type.isValid(), "It is not registered");
        QCOMPARE(type.isSingleton(), wanted.is("isSingleton"));
        if (!type.isSingleton())
            QCOMPARE(type.isCreatable(), wanted["isCreatable"] != u"false"_s);
        const QMetaObject *meta = type.metaObject();
        QCOMPARE(QString::fromLatin1(meta->superClass()->className()), wanted["prototype"]);
        const QStringList problems = differences(wanted, *meta);
        QVERIFY2(problems.isEmpty(), qPrintable(u"\n  "_s + problems.join(u"\n  "_s)));
    }

    void everyQmlFileCompiles()
    {
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        int files = 0;
        QStringList errors;
        using Flag = QDirListing::IteratorFlag;
        for (const auto &entry : QDirListing(paths::qmlDir(), {u"*.qml"_s}, Flag::FilesOnly | Flag::Recursive)) {
            const QQmlComponent component(&engine, QUrl::fromLocalFile(entry.absoluteFilePath()));
            ++files;
            if (!component.isReady())
                errors.append(component.errorString());
        }
        QVERIFY(files > 100);
        QVERIFY2(errors.isEmpty(), qPrintable(errors.join(u'\n')));
    }
};

YASB_TEST(TestContract)
#include "tst_contract.moc"
