#include "services/github/github_account.h"

#include "core/paths.h"
#include "win/system/data_protection.h"

#include <QCoreApplication>
#include <QDebug>
#include <QSaveFile>

namespace {

const QByteArray PURPOSE = "yasb.github.notifications.v1";

QString tokenFile()
{
    return paths::appData(u"services/github/token"_s);
}

} // namespace

GitHubAccount &GitHubAccount::instance()
{
    static auto *account = new GitHubAccount(QCoreApplication::instance());
    return *account;
}

QString GitHubAccount::token() const
{
    QFile file(tokenFile());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(win::unprotectData(file.readAll(), PURPOSE)).trimmed();
}

void GitHubAccount::setToken(const QString &token)
{
    const QByteArray data = win::protectData(token.toUtf8(), PURPOSE);
    QSaveFile file(tokenFile());
    if (data.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        qWarning().noquote() << "Could not save the sign-in to GitHub -" << file.errorString();
    emit changed();
}
