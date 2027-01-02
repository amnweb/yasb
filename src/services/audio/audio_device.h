#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QVariantList>

#include <functional>
#include <memory>
#include <optional>

enum class AudioFlow { Output, Input };

struct AudioLevel
{
    // From 0 to 100
    int volume = 0;
    bool muted = false;

    bool operator==(const AudioLevel &) const = default;
};

// A change to the volume, the mute state or both
struct AudioChange
{
    std::optional<int> volume;
    std::optional<bool> muted;

    // Returns the level with this change applied
    AudioLevel on(const AudioLevel &level) const
    {
        return {volume.value_or(level.volume), muted.value_or(level.muted)};
    }
};

struct AudioDeviceInfo
{
    bool available = false;
    QString name;
    // All active devices: [{id, name, current}]
    QVariantList devices;

    bool operator==(const AudioDeviceInfo &) const = default;
};

// An app with an audio session
struct AudioApp
{
    // Identifies the app for as long as its session exists
    int key = 0;
    quint32 process = 0;
    // The file name, for example vlc.exe
    QString program;
    QString name;
    QString appId;
    AudioLevel level;

    bool operator==(const AudioApp &) const = default;
};

// A batch of work for the audio thread, done in the order of the fields. The answer always contains the current level,
// so an empty request just reads it.
struct AudioRequest
{
    AudioChange change;
    // Keyed by AudioApp::key
    QMap<int, AudioChange> appChanges;
    // The ID of the new default device, or empty to keep the current one
    QString newDefault;
    // Opens the default device again, for example after it has changed
    bool open = false;
    bool readApps = false;
};

struct AudioAnswer
{
    // Only set if the request opened the device
    std::optional<AudioDeviceInfo> device;
    // Not set if Windows could not read the level
    std::optional<AudioLevel> level;
    std::optional<QList<AudioApp>> apps;
};

// Callbacks for changes made outside YASB. They can be called on any thread.
struct AudioEvents
{
    std::function<void()> deviceChanged;
    std::function<void()> levelChanged;
};

// Access to the default audio device. Every call goes to the Windows audio service or a driver and can block, so this
// is only used, and destroyed, on the worker thread of AudioEndpoint.
class AudioDevice
{
public:
    static std::shared_ptr<AudioDevice> ofWindows(AudioFlow flow, const AudioEvents &events);

    virtual ~AudioDevice() = default;
    virtual AudioAnswer answer(const AudioRequest &request) = 0;

    // The name for an app that only has a file name. "my.app.exe" becomes "My App".
    static QString nameOfProgram(const QString &program);
};
