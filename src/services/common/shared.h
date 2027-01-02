#pragma once

#include <map>
#include <memory>

// Returns the shared instance, or creates it with make if there are no users yet. known must live longer than all
// users.
template<typename T, typename Make>
std::shared_ptr<T> sharedIn(std::weak_ptr<T> &known, Make make)
{
    if (std::shared_ptr<T> existing = known.lock())
        return existing;
    // deleteLater, because the last user can release it while T is emitting a signal
    std::shared_ptr<T> made(make(), [](T *object) { object->deleteLater(); });
    known = made;
    return made;
}

// Returns the instance for this key, for example one connection per server. It is destroyed with its last user, so it
// survives a reload of the bars.
template<typename T, typename Key>
std::shared_ptr<T> sharedFor(const Key &key)
{
    static std::map<Key, std::weak_ptr<T>> all;
    return sharedIn(all[key], [&key] { return new T(key); });
}
