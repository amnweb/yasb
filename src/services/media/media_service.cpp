#include "services/media/media_service.h"

#include "services/media/media_art.h"

#include <QCoreApplication>
#include <QDateTime>

namespace {

MediaService *shared = nullptr;

} // namespace

MediaService *MediaService::instance()
{
    if (shared == nullptr)
        new MediaService(MediaSessions::ofWindows(), QCoreApplication::instance());
    return shared;
}

MediaService::MediaService(std::unique_ptr<MediaSessions> sessions, QObject *parent)
    : QObject(parent)
    , m_sessions(std::move(sessions))
{
    if (shared == nullptr)
        shared = this;
    connect(m_sessions.get(), &MediaSessions::appsChanged, this, &MediaService::setApps);
    connect(m_sessions.get(), &MediaSessions::trackChanged, this, &MediaService::setTrack);
    connect(m_sessions.get(), &MediaSessions::playbackChanged, this,
            [this](const QString &id, const MediaPlayback &playback) {
                change(id, [&](MediaPlayer &player) { player.apply(playback, now()); });
            });
    connect(m_sessions.get(), &MediaSessions::timelineChanged, this,
            [this](const QString &id, const MediaTimeline &timeline) {
                change(id, [&](MediaPlayer &player) { player.apply(timeline); });
            });
    connect(m_sessions.get(), &MediaSessions::sought, this, [this](const QString &id, double seconds) {
        change(id, [&](MediaPlayer &player) {
            player.position = seconds;
            player.positionTime = now();
        });
    });
}

MediaService::~MediaService()
{
    if (shared == this)
        shared = nullptr;
}

double MediaService::now()
{
    return double(QDateTime::currentMSecsSinceEpoch()) / 1000;
}

std::optional<MediaPlayer> MediaService::player() const
{
    const auto player = std::ranges::find(m_players, m_current, [](const MediaPlayer &one) { return one.app.id; });
    return player != m_players.end() ? std::optional(*player) : std::nullopt;
}

MediaPlayer *MediaService::find(const QString &id)
{
    const auto player = std::ranges::find(m_players, id, [](const MediaPlayer &one) { return one.app.id; });
    return player != m_players.end() ? &*player : nullptr;
}

void MediaService::change(const QString &id, const std::function<void(MediaPlayer &)> &work)
{
    MediaPlayer *player = find(id);
    if (player == nullptr)
        return;
    const MediaPlayer before = *player;
    work(*player);
    if (*player != before)
        emit changed();
}

void MediaService::setApps(const QList<MediaApp> &apps, const QString &current, bool follow)
{
    m_players.removeIf([&](const MediaPlayer &player) {
        if (apps.contains(player.app))
            return false;
        m_art.remove(player.art);
        return true;
    });
    for (const MediaApp &app : apps) {
        if (find(app.id) == nullptr)
            m_players.append(MediaPlayer{.app = app});
    }
    // Keep the player selected by the user until Windows switches to another one or the player is closed
    if (follow || find(m_current) == nullptr) {
        if (find(current) != nullptr)
            m_current = current;
        else
            m_current = m_players.isEmpty() ? QString() : m_players.first().app.id;
    }
    MediaArt::keep(m_art);
    emit changed();
}

void MediaService::setTrack(const QString &id, const MediaTrack &track)
{
    change(id, [&](MediaPlayer &player) {
        player.title = track.title;
        player.artist = track.artist;
        player.album = track.album;
        // Use a new number if the album art has changed, so that QML loads it again
        if (track.art == m_art.value(player.art))
            return;
        m_art.remove(player.art);
        player.art = 0;
        if (!track.art.isEmpty()) {
            player.art = ++m_lastArt;
            m_art.insert(player.art, track.art);
        }
        MediaArt::keep(m_art);
    });
}

void MediaService::toggleShuffle(const QString &id)
{
    if (const MediaPlayer *player = find(id); player != nullptr && player->playback.canShuffle)
        m_sessions->setShuffle(id, !player->playback.shuffle);
}

void MediaService::cycleRepeat(const QString &id)
{
    const MediaPlayer *player = find(id);
    if (player == nullptr || !player->playback.canRepeat)
        return;
    const QString &repeat = player->playback.repeat;
    m_sessions->setRepeat(id, repeat == u"none"_s ? u"list"_s : repeat == u"list"_s ? u"track"_s : u"none"_s);
}

void MediaService::switchPlayer(int direction)
{
    const auto count = m_players.size();
    if (count == 0)
        return;
    const MediaPlayer *current = find(m_current);
    const qsizetype index = current != nullptr ? current - m_players.constData() : 0;
    m_current = m_players[((index + direction) % count + count) % count].app.id;
    emit changed();
}
