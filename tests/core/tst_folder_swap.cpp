#include "support/testing.h"

#include "core/files.h"
#include "core/folder_swap.h"

#include <QProcess>

using testkit::entriesIn;
using testkit::failureOf;

namespace {

using Tree = QMap<QString, QByteArray>;

const Tree FRESH{{u"assets/icon.png"_s, "png"}, {u"config.yaml"_s, "new"}, {u"themes/yasb.qml"_s, "new theme"}};

Tree treeIn(const QString &folder)
{
    Tree tree;
    for (const QString &name : files::in(folder))
        tree.insert(name, testkit::read(folder + u'/' + name));
    return tree;
}

bool staysGit(const QString &name)
{
    return name == u".git"_s;
}

struct Folders
{
    const QTemporaryDir root;
    const QString config = root.filePath(u"config"_s);

    explicit Folders(const Tree &old) { write(config, old); }

    static void write(const QString &folder, const Tree &tree)
    {
        for (auto file = tree.begin(); file != tree.end(); ++file)
            files::write(folder + u'/' + file.key(), file.value());
    }

    // Returns the error, or an empty string. between is called when the new files are in place.
    QString swap(const std::function<void(const QString &fresh)> &between = {}) const
    {
        return failureOf([&] {
            FolderSwap swap(config, staysGit);
            write(swap.fresh(), FRESH);
            if (between)
                between(swap.fresh());
            swap.run(u"C:/copy.zip"_s);
        });
    }
};

// A program that uses the folder as working directory, so that Windows can't delete it
class Terminal
{
public:
    explicit Terminal(const QString &folder)
    {
        m_process.setWorkingDirectory(folder);
        m_process.start(u"cmd.exe"_s, {u"/q"_s, u"/c"_s, u"echo ready& pause"_s});
        m_process.waitForReadyRead();
    }
    ~Terminal()
    {
        m_process.write("\n");
        m_process.closeWriteChannel();
        m_process.waitForFinished();
    }

private:
    QProcess m_process;
};

} // namespace

class TestFolderSwap : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theFilesAreReplaced()
    {
        const Folders folders({{u"config.yaml"_s, "old"},
                               {u"later.qml"_s, "old"},
                               {u"widgets/later/Later.qml"_s, "old"},
                               {u".git/objects/ab"_s, "history"}});
        QDir(folders.config).mkpath(u".git/refs"_s);
        QDir(folders.config).mkpath(u"empty/inside"_s);
        for (const QString &name : {u"config.yaml"_s, u"later.qml"_s, u".git/objects/ab"_s})
            QVERIFY(SetFileAttributesW(win::wide(folders.config + u'/' + name), FILE_ATTRIBUTE_READONLY));

        QCOMPARE(folders.swap(), QString());

        Tree expected = FRESH;
        expected[u".git/objects/ab"_s] = "history";
        QCOMPARE(treeIn(folders.config), expected);
        QCOMPARE(entriesIn(folders.config), (QStringList{u".git"_s, u"assets"_s, u"config.yaml"_s, u"themes"_s}));
        QVERIFY(QFileInfo(folders.config + u"/.git/refs"_s).isDir());
        // There are no other files next to it
        QCOMPARE(entriesIn(folders.root.path()), QStringList{u"config"_s});
        SetFileAttributesW(win::wide(folders.config + u"/.git/objects/ab"_s), FILE_ATTRIBUTE_NORMAL);
    }

    void aTerminalInAFolderThatStays()
    {
        const Folders folders({{u"config.yaml"_s, "old"}, {u"themes/yasb.qml"_s, "old"}, {u"themes/b.qml"_s, "old"}});
        for (const QString &folder : {folders.config, folders.config + u"/themes"_s}) {
            const Terminal terminal(folder);
            QCOMPARE(folders.swap(), QString());
            QCOMPARE(treeIn(folders.config), FRESH);
        }
    }

    void aFolderToRemoveIsInUse()
    {
        const Tree old{{u"config.yaml"_s, "old"}, {u"widgets/later/parts/Part.qml"_s, "old"}};
        const Folders folders(old);
        {
            const Terminal terminal(folders.config + u"/widgets/later/parts"_s);
            const QString failure = folders.swap();
            QVERIFY2(failure.contains(u"parts is in use"_s), qPrintable(failure));
        }
        QCOMPARE(treeIn(folders.config), old);
        QCOMPARE(folders.swap(), QString());
        QVERIFY(!QFileInfo::exists(folders.config + u"/widgets"_s));
    }

    void aFileInUse()
    {
        const Tree old{{u"config.yaml"_s, "old"}, {u"themes/yasb.qml"_s, "old"}};
        const Folders folders(old);
        QFile open(folders.config + u"/themes/yasb.qml"_s);
        QVERIFY(open.open(QIODevice::ReadOnly));
        const QString failure = folders.swap();
        QVERIFY2(failure.contains(u"yasb.qml is in use"_s), qPrintable(failure));
        QCOMPARE(treeIn(folders.config), old);
        QCOMPARE(entriesIn(folders.root.path()), QStringList{u"config"_s});
    }

    void aFailureHalfwayPutsAllBack()
    {
        const Tree old{{u"config.yaml"_s, "precious"}, {u"widgets/Mine.qml"_s, "mine"}};
        const Folders folders(old);
        QDir(folders.config).mkpath(u"empty"_s);
        QFile open;
        // The last new file can't be moved, after all old files were already moved
        const QString failure = folders.swap([&](const QString &fresh) {
            open.setFileName(fresh + u"/themes/yasb.qml"_s);
            QVERIFY(open.open(QIODevice::ReadOnly));
        });
        open.close();
        QVERIFY2(failure.contains(u"yasb.qml is in use"_s), qPrintable(failure));
        QCOMPARE(treeIn(folders.config), old);
        QCOMPARE(entriesIn(folders.config), (QStringList{u"config.yaml"_s, u"empty"_s, u"widgets"_s}));
    }

    void aLinkedFolderAndALinkInIt()
    {
        const Folders folders({});
        const QString real = folders.root.filePath(u"dotfiles"_s), other = folders.root.filePath(u"elsewhere"_s);
        Folders::write(real, {{u"config.yaml"_s, "old"}});
        Folders::write(other, {{u"mine.txt"_s, "not part of the config"}});
        const auto link = [](const QString &path, const QString &target) {
            return QProcess::execute(u"cmd.exe"_s, {u"/q"_s, u"/c"_s, u"mklink"_s, u"/j"_s,
                                                    QDir::toNativeSeparators(path), QDir::toNativeSeparators(target)})
                   == 0;
        };
        QVERIFY(link(folders.config, real));
        QVERIFY(link(real + u"/themes"_s, other));

        QCOMPARE(folders.swap(), QString());

        QVERIFY(QFileInfo(folders.config).isJunction());
        QVERIFY(!QFileInfo(real + u"/themes"_s).isJunction());
        QCOMPARE(treeIn(real), FRESH);
        QCOMPARE(testkit::read(other + u"/mine.txt"_s), "not part of the config");
        QCOMPARE(entriesIn(other), QStringList{u"mine.txt"_s});
    }
};

YASB_TEST(TestFolderSwap)
#include "tst_folder_swap.moc"
