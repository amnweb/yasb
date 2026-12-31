#pragma once

#include "icons/icon_source.h"

#include <QHash>
#include <QImage>
#include <QObject>

#include <condition_variable>
#include <deque>
#include <mutex>

// Loads and caches the icons for all widgets. Uses its own thread, because Windows and other programs can take a long
// time to answer.
class IconService : public QObject
{
    Q_OBJECT

public:
    static IconService &instance();

    // Returns the icon with the given size in pixels. Can be called from any thread. The image is transparent while the
    // icon is loading, and null if there is none.
    QImage icon(const IconSource &source, int size);
    // Increases with every changed() signal. It is part of the image URLs, so QML requests the icons again.
    int revision() const { return m_revision; }
    // Loads all icons again, for example because apps can have different icons in dark mode
    void reload();

Q_SIGNALS:
    // Emitted on the GUI thread, once for all icons that were loaded in the meantime
    void changed();

private:
    struct Key
    {
        IconSource source;
        int size;

        bool operator==(const Key &) const = default;
        friend size_t qHash(const Key &key, size_t seed = 0) { return qHashMulti(seed, key.source, key.size); }
    };
    struct Entry
    {
        QImage image;
        // The process of the window or the program of the process when the icon was loaded. Needed because Windows
        // reuses handles and process IDs.
        QString owner;
        // The title of an Explorer window, because its icon changes with the folder
        QString title;
        bool complete = true;
    };

    IconService();
    void enqueue(const Key &key, bool first);
    void loadIcons();
    void store(const Key &key, const Entry &entry);
    void dropClosed();
    void announce();

    int m_revision = 0;

    std::mutex m_mutex;
    std::condition_variable m_wake;
    QHash<Key, Entry> m_icons;
    qsizetype m_bytes = 0;
    std::deque<Key> m_queue;
    // Icons of windows that didn't answer in time
    std::deque<Key> m_later;
    // True if changed() is already scheduled
    bool m_announcing = false;
};
