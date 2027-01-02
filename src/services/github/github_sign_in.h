#pragma once

#include "services/common/http.h"

#include <QObject>
#include <QString>
#include <QUrl>

#include <chrono>
#include <functional>

// Signs in to GitHub without a password: the user enters a code on the website, and YASB asks for the token until it is
// available. https://docs.github.com/apps/oauth-apps/building-oauth-apps/authorizing-oauth-apps
class GitHubSignIn : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    bool isBusy() const { return m_busy; }
    // Empty until GitHub has sent the code
    QString code() const { return m_code; }
    QUrl page() const { return m_page; }

    void start();
    void cancel();

    // GitHub only allows one request every 5 seconds. Tests use shorter seconds to save time.
    static void setSecond(std::chrono::milliseconds length);

Q_SIGNALS:
    void changed();
    void succeeded(const QString &token);
    void failed(const QString &error);

private:
    void post(const QString &path, const QList<std::pair<QString, QString>> &fields,
              std::function<void(const http::Reply &)> done);
    void pollLater();
    void poll();
    void finish();
    void fail(const QString &error);

    bool m_busy = false;
    QString m_code;
    QUrl m_page;
    QString m_deviceCode;
    // In seconds
    int m_interval = 0;
    // Results of an earlier sign-in are ignored
    int m_session = 0;
};
