#include "config/qml_ini.h"

#include "core/paths.h"

#include <QFile>
#include <QLibraryInfo>

QString writeQmlIni(const QString &folder)
{
    const QStringList importPaths = {QLibraryInfo::path(QLibraryInfo::QmlImportsPath), paths::qmlDir(),
                                     paths::qmlTypesDir()};
    static constexpr std::pair<const char *, const char *> files[] = {
        {".qmlls.ini", "importPaths"},
        {".qmllint.ini", "AdditionalQmlImportPaths"},
    };
    for (const auto &[name, setting] : files) {
        const QString text = u"; Written by YASB. Run yasbc write-qml-ini again if you move YASB or this folder.\n"
                             u"\n[General]\n%1=\"%2\"\n"_s.arg(QLatin1StringView(setting), importPaths.join(u';'));
        QFile file(folder + u'/' + QLatin1StringView(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.flush())
            return file.errorString();
    }
    return {};
}
