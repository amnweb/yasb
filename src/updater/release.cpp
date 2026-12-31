#include "updater/release.h"

#include "core/settings.h"

#include <QVersionNumber>

using namespace updater;

namespace {

// Removes trailing zeros, because 3.1 and 3.1.0 are the same version
QVersionNumber numberOf(const QString &version)
{
    return QVersionNumber::fromString(version).normalized();
}

} // namespace

Build Build::current()
{
    return from(QString::fromLatin1(settings::VERSION), QString::fromLatin1(settings::CHANNEL));
}

Build Build::from(const QString &version, const QString &channel)
{
    const QString name = channel.section(u'-', 0, 0), detail = channel.section(u'-', 1);
    if (isRolling(name))
        return {version, name, detail};
    return {version, name == "pr"_L1 ? name : u"stable"_s, {}};
}

QString Release::installerName() const
{
    return installerUrl.section(u'/', -1);
}

QString Release::title() const
{
    if (!isRolling(channel))
        return u"Version "_s + version;
    return u"New %1 Build (%2)"_s.arg(channel.left(1).toUpper() + channel.sliced(1), version);
}

bool Release::isNewerThan(const Build &build) const
{
    if (isRolling(channel))
        return version != build.commit;
    return numberOf(version) > numberOf(build.version);
}

bool updater::isRolling(const QString &channel)
{
    return channel == "preview"_L1 || channel == "dev"_L1;
}
