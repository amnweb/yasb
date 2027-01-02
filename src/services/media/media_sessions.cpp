#include "services/media/media_sessions.h"

#include "core/background.h"
#include "services/media/media_app.h"
#include "win/text.h"

#include <QDebug>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include <map>
#include <mutex>

using winrt::Windows::Foundation::IAsyncOperation;
using winrt::Windows::Media::MediaPlaybackAutoRepeatMode;
using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Storage::Streams;
using Session = GlobalSystemMediaTransportControlsSession;
using Manager = GlobalSystemMediaTransportControlsSessionManager;

namespace {

// Returned by an app that is still starting
constexpr winrt::hresult NOT_READY = HRESULT_FROM_WIN32(ERROR_NOT_READY);
// The time between 1601, where Windows starts counting, and 1970, in units of 100 ns
constexpr qint64 UNIX_EPOCH = 116'444'736'000'000'000;
constexpr double TICKS_PER_SECOND = 10'000'000;

MediaTimeline timelineOf(const Session &session)
{
    const auto timeline = session.GetTimelineProperties();
    if (timeline == nullptr)
        return {};
    return {.position = double(timeline.Position().count()) / TICKS_PER_SECOND,
            .updated = double(timeline.LastUpdatedTime().time_since_epoch().count() - UNIX_EPOCH) / TICKS_PER_SECOND,
            .duration = double(timeline.EndTime().count()) / TICKS_PER_SECOND};
}

MediaPlayback playbackOf(const Session &session)
{
    const auto info = session.GetPlaybackInfo();
    if (info == nullptr)
        return {};
    MediaPlayback playback{.playing = info.PlaybackStatus()
                                      == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing};
    if (const auto rate = info.PlaybackRate(); rate != nullptr && rate.Value() > 0)
        playback.rate = rate.Value();
    if (const auto controls = info.Controls()) {
        playback.canPlayPause = controls.IsPlayPauseToggleEnabled();
        playback.canPrevious = controls.IsPreviousEnabled();
        playback.canNext = controls.IsNextEnabled();
        playback.canSeek = controls.IsPlaybackPositionEnabled();
        playback.canShuffle = controls.IsShuffleEnabled();
        playback.canRepeat = controls.IsRepeatEnabled();
    }
    if (const auto shuffle = info.IsShuffleActive())
        playback.shuffle = shuffle.Value();
    if (const auto repeat = info.AutoRepeatMode()) {
        const MediaPlaybackAutoRepeatMode mode = repeat.Value();
        playback.repeat = mode == MediaPlaybackAutoRepeatMode::Track  ? u"track"_s
                          : mode == MediaPlaybackAutoRepeatMode::List ? u"list"_s
                                                                      : u"none"_s;
    }
    return playback;
}

// Watches the media sessions on threads of Windows. A lock makes sure that only one thread reads and reports at a time,
// so that the last reported state is the newest one.
class Watch : public std::enable_shared_from_this<Watch>
{
public:
    explicit Watch(MediaSessions *owner)
        : m_owner(owner)
    {
    }

    static winrt::fire_and_forget start(std::shared_ptr<Watch> watch)
    {
        co_await winrt::resume_background();
        try {
            const Manager manager = co_await Manager::RequestAsync();
            const auto changed = [weak = watch->weak_from_this()](bool follow) {
                return [weak, follow](const auto &, const auto &) {
                    if (const auto self = weak.lock())
                        self->refresh(follow);
                };
            };
            {
                const std::lock_guard lock(watch->m_mutex);
                watch->m_manager = manager;
                watch->m_sessionsChanged = manager.SessionsChanged(winrt::auto_revoke, changed(false));
                watch->m_currentChanged = manager.CurrentSessionChanged(winrt::auto_revoke, changed(true));
            }
            watch->refresh(true);
        } catch (...) {
            background::caught(u"Could not follow what plays"_s);
        }
    }

    // Runs a command for a session. If the player has accepted it, done is called on the thread of the owner.
    static winrt::fire_and_forget command(std::shared_ptr<Watch> watch, QString id, QString what,
                                          std::function<IAsyncOperation<bool>(const Session &)> send,
                                          std::function<void(MediaSessions *)> done = {})
    {
        co_await winrt::resume_background();
        try {
            const Session session = watch->sessionOf(id);
            if (session != nullptr && co_await send(session) && done)
                watch->tell(done);
        } catch (...) {
            background::caught(u"Could not %1 in %2"_s.arg(what, id));
        }
    }

private:
    struct Tracked
    {
        Session session{nullptr};
        Session::MediaPropertiesChanged_revoker trackChanged;
        Session::TimelinePropertiesChanged_revoker timelineChanged;
        Session::PlaybackInfoChanged_revoker playbackChanged;
        // Counts how often the track was read
        int reads = 0;
        MediaApp app;
    };

    void tell(std::function<void(MediaSessions *)> work) const
    {
        background::post([owner = m_owner, work = std::move(work)] {
            if (owner)
                work(owner);
        });
    }

    Session sessionOf(const QString &id)
    {
        const std::lock_guard lock(m_mutex);
        const auto tracked = m_sessions.find(id);
        return tracked != m_sessions.end() ? tracked->second.session : nullptr;
    }

    void refresh(bool follow)
    {
        QStringList added;
        // Destroyed after the lock has been released
        std::map<QString, Tracked> gone;
        try {
            const std::lock_guard lock(m_mutex);
            std::map<QString, Session> sessions;
            // In the order of Windows
            QStringList ids;
            for (const Session &session : m_manager.GetSessions()) {
                const QString id = win::text(session.SourceAppUserModelId());
                if (sessions.insert_or_assign(id, session).second)
                    ids.append(id);
            }
            const Session current = m_manager.GetCurrentSession();

            for (auto tracked = m_sessions.begin(); tracked != m_sessions.end();) {
                const auto next = std::next(tracked);
                if (!sessions.contains(tracked->first))
                    gone.insert(m_sessions.extract(tracked));
                tracked = next;
            }
            for (const auto &[id, session] : sessions) {
                if (!m_sessions.contains(id)) {
                    track(id, session);
                    added.append(id);
                }
            }
            QList<MediaApp> apps;
            for (const QString &id : std::as_const(ids))
                apps.append(m_sessions[id].app);
            tell([apps, id = current != nullptr ? win::text(current.SourceAppUserModelId()) : QString(),
                  follow](MediaSessions *owner) { emit owner->appsChanged(apps, id, follow); });
            for (const auto &[id, tracked] : m_sessions) {
                // Report the playback state first. If the player was already playing, there is no position yet that
                // would have to be changed.
                tellPlayback(id, tracked.session);
                tellTimeline(id, tracked.session);
            }
        } catch (...) {
            background::caught(u"Could not read what plays"_s);
        }
        for (const QString &id : std::as_const(added))
            readTrack(shared_from_this(), id);
    }

    void track(const QString &id, const Session &session)
    {
        // The app can close at any time, and its session is destroyed with it
        const auto handler = [weak = weak_from_this(),
                              id](void (Watch::*tellChange)(const QString &, const Session &)) {
            return [weak, id, tellChange](const Session &session, const auto &) {
                const auto self = weak.lock();
                if (self == nullptr)
                    return;
                try {
                    const std::lock_guard lock(self->m_mutex);
                    ((*self).*tellChange)(id, session);
                } catch (const winrt::hresult_error &) {
                }
            };
        };
        Tracked &tracked = m_sessions[id];
        tracked.session = session;
        tracked.app = mediaApp(id);
        tracked.timelineChanged = session.TimelinePropertiesChanged(winrt::auto_revoke, handler(&Watch::tellTimeline));
        tracked.playbackChanged = session.PlaybackInfoChanged(winrt::auto_revoke, handler(&Watch::tellPlayback));
        tracked.trackChanged = session.MediaPropertiesChanged(
            winrt::auto_revoke, [weak = weak_from_this(), id](const auto &, const auto &) {
                if (const auto self = weak.lock())
                    readTrack(self, id);
            });
    }

    void tellPlayback(const QString &id, const Session &session)
    {
        tell([id, playback = playbackOf(session)](MediaSessions *owner) { emit owner->playbackChanged(id, playback); });
    }
    void tellTimeline(const QString &id, const Session &session)
    {
        tell([id, timeline = timelineOf(session)](MediaSessions *owner) { emit owner->timelineChanged(id, timeline); });
    }

    static winrt::fire_and_forget readTrack(std::shared_ptr<Watch> watch, QString id)
    {
        co_await winrt::resume_background();
        try {
            Session session{nullptr};
            int read = 0;
            {
                const std::lock_guard lock(watch->m_mutex);
                const auto tracked = watch->m_sessions.find(id);
                if (tracked == watch->m_sessions.end())
                    co_return;
                session = tracked->second.session;
                // A new track causes several events, and only the result of the last one is used
                read = ++tracked->second.reads;
            }
            const auto properties = co_await session.TryGetMediaPropertiesAsync();
            if (properties == nullptr)
                co_return;
            MediaTrack track{
                win::text(properties.Title()), win::text(properties.Artist()), win::text(properties.AlbumTitle()), {}};
            if (const auto thumbnail = properties.Thumbnail()) {
                try {
                    const auto stream = co_await thumbnail.OpenReadAsync();
                    const Buffer buffer(uint32_t(stream.Size()));
                    const auto file = co_await stream.ReadAsync(buffer, buffer.Capacity(),
                                                                InputStreamOptions::ReadAhead);
                    track.art = QByteArray(reinterpret_cast<const char *>(file.data()), file.Length());
                } catch (...) {
                    background::caught(u"Could not read the album art of %1"_s.arg(id));
                }
            }
            const std::lock_guard lock(watch->m_mutex);
            const auto tracked = watch->m_sessions.find(id);
            if (tracked != watch->m_sessions.end() && tracked->second.reads == read)
                watch->tell([id, track](MediaSessions *owner) { emit owner->trackChanged(id, track); });
        } catch (const winrt::hresult_error &error) {
            if (error.code() != NOT_READY)
                background::caught(u"Could not read what %1 plays"_s.arg(id));
        }
    }

    const QPointer<MediaSessions> m_owner;
    std::mutex m_mutex;
    Manager m_manager{nullptr};
    Manager::SessionsChanged_revoker m_sessionsChanged;
    Manager::CurrentSessionChanged_revoker m_currentChanged;
    std::map<QString, Tracked> m_sessions;
};

class WindowsMediaSessions : public MediaSessions
{
public:
    WindowsMediaSessions()
        : m_watch(std::make_shared<Watch>(this))
    {
        Watch::start(m_watch);
    }

    void send(const QString &id, Command command) override
    {
        switch (command) {
        case PlayPause:
            Watch::command(m_watch, id, u"play or pause"_s,
                           [](const Session &session) { return session.TryTogglePlayPauseAsync(); });
            break;
        case Previous:
            Watch::command(m_watch, id, u"skip back"_s,
                           [](const Session &session) { return session.TrySkipPreviousAsync(); });
            break;
        case Next:
            Watch::command(m_watch, id, u"skip"_s, [](const Session &session) { return session.TrySkipNextAsync(); });
            break;
        }
    }
    void setShuffle(const QString &id, bool shuffle) override
    {
        Watch::command(m_watch, id, u"shuffle"_s,
                       [shuffle](const Session &session) { return session.TryChangeShuffleActiveAsync(shuffle); });
    }
    void setRepeat(const QString &id, const QString &repeat) override
    {
        const auto mode = repeat == u"track"_s  ? MediaPlaybackAutoRepeatMode::Track
                          : repeat == u"list"_s ? MediaPlaybackAutoRepeatMode::List
                                                : MediaPlaybackAutoRepeatMode::None;
        Watch::command(m_watch, id, u"repeat"_s,
                       [mode](const Session &session) { return session.TryChangeAutoRepeatModeAsync(mode); });
    }
    void seek(const QString &id, double seconds) override
    {
        Watch::command(
            m_watch, id, u"seek"_s,
            [ticks = qint64(seconds * TICKS_PER_SECOND)](const Session &session) {
                return session.TryChangePlaybackPositionAsync(ticks);
            },
            [id, seconds](MediaSessions *owner) { emit owner->sought(id, seconds); });
    }

private:
    // Shared, because threads of Windows can still use it for a short time after this object was destroyed
    std::shared_ptr<Watch> m_watch;
};

} // namespace

std::unique_ptr<MediaSessions> MediaSessions::ofWindows()
{
    return std::make_unique<WindowsMediaSessions>();
}
