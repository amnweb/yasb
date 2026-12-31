#pragma once

#include <QObject>
#include <QString>

// The GitHub account for the sign-in from the popup. It is used by all widgets without a token in their settings. The
// token is stored encrypted, so only this Windows user can read it.
class GitHubAccount : public QObject
{
    Q_OBJECT

public:
    static GitHubAccount &instance();

    // Empty if the user isn't signed in
    QString token() const;
    void setToken(const QString &token);

Q_SIGNALS:
    void changed();

private:
    using QObject::QObject;
};
