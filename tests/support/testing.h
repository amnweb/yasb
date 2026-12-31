#pragma once

#include "app/alerts.h"
#include "core/background.h"
#include "core/paths.h"
#include "qml_types/register_types.h"
#include "services/common/http.h"

#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QSignalSpy>
#include <QTest>

namespace testkit {

inline bool write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
}

inline QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A temporary config folder and AppData folder for a test
class Home
{
public:
    Home()
    {
        qputenv("YASB_CONFIG_HOME", path(u"config"_s).toUtf8());
        qputenv("LOCALAPPDATA", path(u"local"_s).toUtf8());
        QDir().mkpath(paths::configDir());
        QDir().mkpath(path(u"local"_s));
    }

    QString path(const QString &name) const { return m_folder.filePath(name); }
    // Creates a file in the config folder and returns its path
    QString config(const QString &name, const QByteArray &text) const
    {
        const QString file = paths::configDir() + u'/' + name;
        return write(file, text) ? file : QString();
    }
    QString widget(const QString &name, const QByteArray &text) const
    {
        return config(u"widgets/%1/%2.qml"_s.arg(name, name.sliced(name.lastIndexOf(u'.') + 1)), text);
    }

private:
    QTemporaryDir m_folder;
};

// Returns the message of the background::Failure thrown by work, or an empty string
inline QString failureOf(const std::function<void()> &work)
{
    try {
        work();
    } catch (const background::Failure &failure) {
        return failure.text;
    }
    return {};
}

// Returns the names of all files and folders directly inside this folder
inline QStringList entriesIn(const QString &folder)
{
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
}

// Closes all visible alerts and returns their titles
inline QStringList takeAlerts()
{
    QCoreApplication::processEvents();
    QStringList titles;
    for (const QWindow *window : QGuiApplication::topLevelWindows()) {
        if (window->isVisible() && window->property("heading").isValid())
            titles.append(window->property("heading").toString());
    }
    closeAlerts();
    titles.sort();
    return titles;
}

// Finds a widget on a bar by the name of its QML file. Returns null until the bar has loaded it.
inline QQuickItem *findWidget(QQuickItem *item, const QString &name)
{
    const QQmlContext *context = qmlContext(item);
    if (context != nullptr && context->baseUrl().fileName() == name + u".qml"_s)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = findWidget(child, name))
            return found;
    }
    return nullptr;
}

// Finds an item by its objectName. Returns null if there is none.
inline QQuickItem *named(QQuickItem *item, const QString &name)
{
    if (item->objectName() == name)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = named(child, name))
            return found;
    }
    return nullptr;
}

// Lets the test fail on any warning from now on. Messages of Qt about the offscreen platform are ignored, and also
// warnings that start with one of the patterns in allowed.
inline void failOnWarnings(const QStringList &allowed = {})
{
    const QStringList all = QStringList{u"QFontDatabase"_s, u"This plugin does not support"_s} + allowed;
    QTest::failOnWarning(QRegularExpression(u"^(?!%1)"_s.arg(all.join(u'|'))));
}

inline void expectLog(QtMsgType type, const QString &pattern)
{
    QTest::ignoreMessage(type, QRegularExpression(pattern, QRegularExpression::DotMatchesEverythingOption));
}

template<typename Test>
int run(int argc, char *argv[], const QByteArray &platform = "offscreen")
{
    // Without a real screen and Direct3D, so that no windows appear and no desktop is needed
    qputenv("QT_QPA_PLATFORM", platform);
    qputenv("QT_QUICK_BACKEND", "software");
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    QQuickStyle::setStyle(u"FluentWinUI3"_s);
    QGuiApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    http::useWindowsTls();
    registerQmlTypes();
    Test test;
    return QTest::qExec(&test, argc, argv);
}

} // namespace testkit

#define YASB_TEST(Class)                                                                                               \
    int main(int argc, char *argv[])                                                                                   \
    {                                                                                                                  \
        return testkit::run<Class>(argc, argv);                                                                        \
    }
