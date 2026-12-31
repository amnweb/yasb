#include "addons/addons.h"
#include "app/lifecycle.h"
#include "app/qt_setup.h"
#include "app/single_instance.h"
#include "app/tool_window.h"
#include "core/log.h"
#include "core/paths.h"
#include "qml_types/register_types.h"
#include "services/common/http.h"
#include "win/shell/shell.h"

#include <QGuiApplication>
#include <QIcon>
#include <QProcess>
#include <QWindow>

// yasb_addons.exe, the Addons window. A yasb-addons:// link on the website opens it on an addon.

namespace {

const QString NAME = u"Addons"_s;
const QString LINK = u"yasb-addons://"_s;

QString linkedAddon(const QStringList &arguments)
{
    for (const QString &argument : arguments) {
        if (!argument.startsWith(LINK, Qt::CaseInsensitive))
            continue;
        QString id = argument.sliced(LINK.size()).toLower();
        // Browsers add a slash at the end
        return id.remove(u'/');
    }
    return {};
}

int run(int argc, char *argv[], const QStringList &arguments)
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"YASB Addons"_s);
    QGuiApplication::setWindowIcon(QIcon(paths::appIcon()));
    http::useWindowsTls();
    registerQmlTypes();

    Addons addons;
    auto window = std::make_unique<ToolWindow>(
        NAME, QVariantMap{{u"addons"_s, QVariant::fromValue(&addons)},
                          {u"startSection"_s, arguments.contains(u"--installed"_s) ? u"installed"_s : u"all"_s},
                          {u"startAddon"_s, linkedAddon(arguments)}});
    if (window->window() == nullptr)
        return 1;
    window->listen(
        [shown = window->window()](const QString &addon) { QMetaObject::invokeMethod(shown, "openAddon", addon); });
    addons.refresh();
    const int code = QGuiApplication::exec();
    addons.wait();
    // This also closes its pipe. Otherwise the new window would think that YASB Addons is already open.
    window.reset();
    if (addons.reopening()) {
        QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                {LINK + *addons.reopening(), QString::fromLatin1(lifecycle::RESTART_WAIT)});
    }
    return code;
}

} // namespace

int main(int argc, char *argv[])
{
    const QStringList arguments = win::programArguments();
    if (ToolWindow::tellOpen(NAME, linkedAddon(arguments)))
        return 0;
    logging::start(paths::appData(u"addons/addons.log"_s), u"YASB Addons"_s);
    if (!acquireSingleInstance(ADDONS_LOCK, arguments.contains(QLatin1StringView(lifecycle::RESTART_WAIT))))
        return 1;
    setUpQt();
    const int code = run(argc, argv, arguments);
    // Don't wait for downloads that are still running
    std::_Exit(code);
}
