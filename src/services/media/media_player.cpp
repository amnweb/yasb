#include "services/media/media_player.h"

double MediaPlayer::positionAt(double now) const
{
    double at = position;
    if (playback.playing && positionTime > 0)
        at += (now - positionTime) * playback.rate;
    at = std::max(at, 0.0);
    return duration > 0 ? std::min(at, duration) : at;
}

void MediaPlayer::apply(const MediaTimeline &timeline)
{
    if (timeline.updated <= 0)
        return;
    if (timeline.updated > positionTime) {
        position = timeline.position;
        positionTime = timeline.updated;
    }
    duration = timeline.duration;
}

void MediaPlayer::apply(const MediaPlayback &changed, double now)
{
    if (changed.playing != playback.playing && positionTime > 0) {
        // Many players don't report the position when they start or pause, so calculate it here
        position = positionAt(now);
        positionTime = now;
    }
    playback = changed;
}
