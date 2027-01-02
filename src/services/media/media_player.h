#pragma once

#include <QByteArray>
#include <QString>

// These structs contain the data of a player, grouped by the events that change them. Times are in seconds.

struct MediaTimeline
{
    double position = 0;
    // The Unix time when the player reported the position. 0 or less if it never did.
    double updated = 0;
    double duration = 0;
};

struct MediaPlayback
{
    bool playing = false;
    double rate = 1;
    bool canPlayPause = true;
    bool canPrevious = true;
    bool canNext = true;
    bool canSeek = false;
    bool canShuffle = false;
    bool canRepeat = false;
    bool shuffle = false;
    // none, track or list
    QString repeat = u"none"_s;

    bool operator==(const MediaPlayback &) const = default;
};

struct MediaTrack
{
    QString title;
    QString artist;
    QString album;
    // The content of an image file. Can be empty.
    QByteArray art;
};

// The app of a player
struct MediaApp
{
    // The App User Model ID
    QString id;
    QString name;
    // For example Spotify.exe
    QString process;

    bool operator==(const MediaApp &) const = default;
};

// A player with all data for the widgets
struct MediaPlayer
{
    MediaApp app;
    QString title;
    QString artist;
    QString album;
    // The number of the album art in MediaArt, or 0 if there is none
    int art = 0;
    MediaPlayback playback;
    // The position at positionTime (Unix time). positionTime is 0 if the player never reported a position.
    double position = 0;
    double positionTime = 0;
    double duration = 0;

    double positionAt(double now) const;
    void apply(const MediaTimeline &timeline);
    void apply(const MediaPlayback &changed, double now);

    bool operator==(const MediaPlayer &) const = default;
};
