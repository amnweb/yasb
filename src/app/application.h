#pragma once

#include <QGuiApplication>
#include <QQmlEngine>

#include <memory>

class AddonUpdates;
class BarManager;
class CommandServer;
class ConfigWatcher;
class GraphicsMemory;
class Tray;
class UpdateCheck;
struct YasbConfig;

// Owns the QML engine, the bars, the tray and the file watcher, and runs them until YASB exits
class Application : public QGuiApplication
{
    Q_OBJECT

public:
    Application(int &argc, char **argv);
    ~Application() override;

    int run();

protected:
    bool event(QEvent *event) override;

private:
    bool start();
    void startBars(const YasbConfig &config);
    bool showSetup();
    void finishSetup();
    // Opens a link or file without waiting for the program that shows it
    Q_INVOKABLE void openUrl(const QUrl &url);

    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<CommandServer> m_commands;
    std::unique_ptr<GraphicsMemory> m_graphicsMemory;
    std::unique_ptr<BarManager> m_bars;
    std::unique_ptr<ConfigWatcher> m_watcher;
    std::unique_ptr<UpdateCheck> m_updateCheck;
    std::unique_ptr<Tray> m_tray;
    std::unique_ptr<AddonUpdates> m_addonUpdates;
};
