#include "services/media/now_playing.h"

#include "services/media/media_app.h"
#include "services/media/media_art.h"
#include "services/media/media_service.h"

namespace {

constexpr int DEFAULT_INTERVAL = 1000;
constexpr int SHORTEST_INTERVAL = 50;

} // namespace

NowPlaying::NowPlaying(QObject *parent)
    : QObject(parent)
{
    m_ticker.setInterval(DEFAULT_INTERVAL);
    connect(&m_ticker, &QTimer::timeout, this, &NowPlaying::positionChanged);
    connect(MediaService::instance(), &MediaService::changed, this, &NowPlaying::read);
    read();
}

void NowPlaying::read()
{
    const MediaService *service = MediaService::instance();
    const std::optional<MediaPlayer> player = service->player();
    if (player == m_player && service->count() == m_count)
        return;
    m_player = player;
    m_count = service->count();
    emit playerChanged();
    emit positionChanged();
    if (!playing() || m_player->positionTime <= 0)
        m_ticker.stop();
    else if (!m_ticker.isActive())
        m_ticker.start();
}

const MediaPlayer &NowPlaying::player() const
{
    static const MediaPlayer none;
    return m_player ? *m_player : none;
}

void NowPlaying::setPositionInterval(int interval)
{
    interval = std::max(interval, SHORTEST_INTERVAL);
    if (interval == m_ticker.interval())
        return;
    m_ticker.setInterval(interval);
    emit positionIntervalChanged();
}

QString NowPlaying::thumbnail() const
{
    return MediaArt::url(player().art);
}

double NowPlaying::position() const
{
    return player().positionAt(MediaService::now());
}

void NowPlaying::playPause()
{
    MediaService::instance()->send(appId(), MediaSessions::PlayPause);
}

void NowPlaying::previous()
{
    MediaService::instance()->send(appId(), MediaSessions::Previous);
}

void NowPlaying::next()
{
    MediaService::instance()->send(appId(), MediaSessions::Next);
}

void NowPlaying::seek(double seconds)
{
    MediaService::instance()->seek(appId(), seconds);
}

void NowPlaying::toggleShuffle()
{
    MediaService::instance()->toggleShuffle(appId());
}

void NowPlaying::cycleRepeat()
{
    MediaService::instance()->cycleRepeat(appId());
}

void NowPlaying::switchSession(int direction)
{
    MediaService::instance()->switchPlayer(direction);
}

void NowPlaying::openApp()
{
    if (m_player)
        openMediaApp(m_player->app);
}
