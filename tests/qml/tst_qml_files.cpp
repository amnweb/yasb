#include "support/testing.h"

class TestQmlFiles : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void everyQmlFileCompiles()
    {
        QQmlEngine engine;
        int files = 0;
        QStringList errors;
        using Flag = QDirListing::IteratorFlag;
        for (const auto &entry : QDirListing(paths::qmlDir(), {u"*.qml"_s}, Flag::FilesOnly | Flag::Recursive)) {
            const QQmlComponent component(&engine, paths::url(entry.filePath()));
            ++files;
            if (!component.isReady())
                errors.append(component.errorString());
        }
        QVERIFY(files > 100);
        QVERIFY2(errors.isEmpty(), qPrintable(errors.join(u'\n')));
    }
};

YASB_TEST(TestQmlFiles)
#include "tst_qml_files.moc"
