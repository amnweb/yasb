#include "app/qt_setup.h"

#include "core/paths.h"
#include "win/windows.h"

#include <QDir>
#include <QQuickStyle>
#include <QQuickWindow>

namespace {

// Sets an environment variable for Qt in this process only, so programs started by YASB don't inherit it
void setForQt(const char *name, const QByteArray &value)
{
    qputenv(name, value);
    SetEnvironmentVariableA(name, nullptr);
}

} // namespace

void setUpQt()
{
    QQuickStyle::setStyle(u"FluentWinUI3"_s);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    // Qt would create an empty cache folder for each program. Its shaders for Direct3D 11 are already compiled.
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    // Direct3D windows don't need a GDI redirection surface. On some systems it would be drawn opaque over the
    // backdrop.
    setForQt("QT_QPA_DISABLE_REDIRECTION_SURFACE", "1");
    setForQt("QT_D3D_NO_VBLANK_THREAD", qEnvironmentVariable("QT_D3D_NO_VBLANK_THREAD", u"1"_s).toUtf8());
    // All YASB programs share one QML cache. By default, Qt creates one for each program.
    setForQt("QML_DISK_CACHE_PATH", QDir::toNativeSeparators(paths::appData(u"cache/qmlcache"_s)).toUtf8());
}
