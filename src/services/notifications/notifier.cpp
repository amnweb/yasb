#include "services/notifications/notifier.h"

#include "core/paths.h"
#include "win/shell/toast.h"
#include "win/windows.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>

#include <mmsystem.h>

void Notifier::toast(const QString &title, const QString &message)
{
    win::showToast({title, message});
}

void Notifier::playSound(const QString &source)
{
    play(source);
}

bool Notifier::play(const QString &source)
{
    const QUrl url(source);
    QString path = url.isLocalFile() ? url.toLocalFile() : source;
    if (path.isEmpty())
        path = paths::assetsDir() + u"/sound/notification01.wav"_s;
    if (!QFileInfo(path).isFile()) {
        qWarning().noquote() << u"The sound %1 does not exist"_s.arg(path);
        return false;
    }
    if (PlaySoundW(win::wide(QDir::toNativeSeparators(path)), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT))
        return true;
    qWarning().noquote() << u"Could not play the sound %1"_s.arg(path);
    return false;
}

void Notifier::stopSound()
{
    PlaySoundW(nullptr, nullptr, 0);
}
