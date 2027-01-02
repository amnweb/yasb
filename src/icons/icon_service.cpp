#include "icons/icon_service.h"

#include "core/background.h"
#include "icons/icon_loader.h"
#include "win/system/process.h"

namespace {

constexpr qsizetype MOST_BYTES = 16 * 1024 * 1024;

QString ownerOf(const IconSource &source)
{
    if (source.kind == IconSource::Window)
        return QString::number(win::windowProcess(reinterpret_cast<HWND>(source.number)));
    return source.kind == IconSource::Process ? win::processPath(DWORD(source.number)) : QString();
}

QString titleOf(const IconSource &source)
{
    if (source.kind != IconSource::Window)
        return {};
    const HWND window = reinterpret_cast<HWND>(source.number);
    wchar_t text[256]{};
    if (GetClassNameW(window, text, int(std::size(text))) == 0 || wcscmp(text, L"CabinetWClass") != 0)
        return {};
    // Unlike GetWindowText, this never waits for the window
    InternalGetWindowText(window, text, int(std::size(text)));
    return QString::fromWCharArray(text);
}

} // namespace

IconService &IconService::instance()
{
    // Never deleted, because its thread runs until the process ends. Created by addImageProviders() on the GUI thread.
    static auto *service = new IconService;
    return *service;
}

IconService::IconService()
{
    background::start([this] { loadIcons(); });
}

QImage IconService::icon(const IconSource &source, int size)
{
    if (size <= 0 || source.isEmpty())
        return {};
    const Key key{source, size};
    const QString owner = ownerOf(source), title = titleOf(source);
    const std::lock_guard lock(m_mutex);
    const auto found = m_icons.constFind(key);
    if (found == m_icons.cend() || found->owner != owner) {
        enqueue(key, true);
        QImage blank(size, size, QImage::Format_ARGB32_Premultiplied);
        blank.fill(Qt::transparent);
        return blank;
    }
    if (found->title != title)
        enqueue(key, true);
    else if (!found->complete)
        enqueue(key, false);
    return found->image;
}

void IconService::enqueue(const Key &key, bool first)
{
    if (std::ranges::find(m_queue, key) != m_queue.end())
        return;
    std::erase(m_later, key);
    (first ? m_queue : m_later).push_back(key);
    m_wake.notify_one();
}

void IconService::loadIcons()
{
    for (;;) {
        std::unique_lock lock(m_mutex);
        m_wake.wait(lock, [this] { return !m_queue.empty() || !m_later.empty(); });
        const bool first = !m_queue.empty();
        const Key key = first ? m_queue.front() : m_later.front();
        lock.unlock();

        // Read these before loading the icon. If they change in the meantime, the next check notices it.
        Entry entry{.owner = ownerOf(key.source), .title = titleOf(key.source)};
        try {
            const LoadedIcon loaded = loadIcon(key.source, key.size);
            entry.image = loaded.image;
            entry.complete = loaded.complete;
        } catch (...) {
            background::caught(u"Could not load an icon"_s);
        }
        lock.lock();
        // Remove the key after loading, so that the same icon isn't queued again in the meantime
        std::erase(first ? m_queue : m_later, key);
        store(key, entry);
    }
}

void IconService::store(const Key &key, const Entry &entry)
{
    const auto previous = m_icons.constFind(key);
    const bool known = previous != m_icons.cend();
    const bool changed = !known || previous->image != entry.image;
    m_bytes += entry.image.sizeInBytes() - (known ? previous->image.sizeInBytes() : 0);
    m_icons.insert(key, entry);
    if (m_bytes > MOST_BYTES)
        dropClosed();
    if (changed && !std::exchange(m_announcing, true))
        background::post([this] { announce(); });
}

void IconService::dropClosed()
{
    m_icons.removeIf([this](const QHash<Key, Entry>::iterator &icon) {
        if (ownerOf(icon.key().source) == icon->owner)
            return false;
        m_bytes -= icon->image.sizeInBytes();
        return true;
    });
}

void IconService::announce()
{
    {
        const std::lock_guard lock(m_mutex);
        m_announcing = false;
    }
    ++m_revision;
    emit changed();
}

void IconService::reload()
{
    {
        const std::lock_guard lock(m_mutex);
        m_icons.clear();
        m_bytes = 0;
    }
    ++m_revision;
    emit changed();
}
