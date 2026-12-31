#pragma once

#include "services/systray/tray_message.h"

#include <QList>
#include <QObject>
#include <QQuickImageProvider>
#include <QTimer>

class TraySource;

struct TrayIcon
{
    // An ID assigned by YASB
    int id = 0;
    // Increases when the image changes
    int revision = 0;
    // The combined data of all messages from the app
    TrayMessage data;

    // The key used to save its position
    QString key() const;
    // The file name of the program up to the first dot
    QString process() const;
    QString tip() const { return data.tip.isEmpty() ? process() : data.tip; }
    // image://systray/...
    QString url() const;
    bool isHidden() const;
    // Applies the changes from a message
    void merge(const TrayMessage &message);

    // Sends a click to the app, like the icon in the taskbar
    void click(Qt::MouseButton button) const;
    void doubleClick() const;
};

// The tray icons of all apps, shared by the widgets on all bars
class TrayIcons : public QObject
{
    Q_OBJECT

public:
    // Returns the shared instance. The first caller decides whether the hook or the monitor is used.
    static TrayIcons *instance(bool useHook);
    // The first object is used as the shared instance, so that tests can create their own. It only contains icons that
    // are added explicitly.
    explicit TrayIcons(QObject *parent = nullptr);
    ~TrayIcons() override;

    const QList<TrayIcon> &icons() const { return m_icons; }
    // Returns null if it doesn't exist
    const TrayIcon *find(int id) const;
    void receive(const TrayMessage &message);

    // Asks all apps to add their icons again, like Explorer does after a start
    static void askApps();

Q_SIGNALS:
    void changed(int id);
    void removed(int id);

private:
    void listen(bool useHook);
    void stopListening();
    void remove(qsizetype index);
    void removeClosed();

    QList<TrayIcon> m_icons;
    int m_lastId = 0;
    QTimer m_ask;
    QTimer m_check;
    std::unique_ptr<TraySource> m_source;
};

// Provides image://systray/<id>/<revision>
class TrayIconProvider : public QQuickImageProvider
{
public:
    TrayIconProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
