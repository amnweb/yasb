#pragma once

#include "win/windows.h"

#include <hstring.h>
#include <objbase.h>

#include <array>

// The interfaces of Explorer for virtual desktops. They are undocumented and change between versions of Windows. If a
// new version needs changes, only this file has to be edited. Based on
// https://github.com/Ciantic/VirtualDesktopAccessor.
namespace win::explorer {

constexpr CLSID IMMERSIVE_SHELL = {0xC2F03A33, 0x21F5, 0x47FA, {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}};
constexpr GUID MANAGER = {0xC5E0CDCA, 0x7B6E, 0x41B2, {0x9F, 0xC4, 0xD9, 0x39, 0x75, 0xCC, 0x46, 0x7B}};
constexpr GUID PINNED_APPS = {0xB5A399E7, 0x1C87, 0x46B8, {0x88, 0xE9, 0xFC, 0x57, 0x47, 0xB1, 0x71, 0xBD}};
constexpr GUID NOTIFICATIONS = {0xA501FDEC, 0x4A09, 0x464C, {0xAE, 0x4E, 0x1B, 0x9C, 0x21, 0xB8, 0x49, 0x18}};

// Methods are called by their position in the interface, counted from 0 including the three methods of IUnknown.
// Methods that are the same in all versions are listed here, all others in Layout.
template<typename... Arguments>
HRESULT call(IUnknown *object, int method, Arguments... arguments)
{
    using Method = HRESULT(STDMETHODCALLTYPE *)(IUnknown *, Arguments...);
    return (*reinterpret_cast<Method **>(object))[method](object, arguments...);
}

namespace desktop {
constexpr int ID = 4;
} // namespace desktop

namespace manager {
constexpr int MOVE_VIEW = 4;
} // namespace manager

// A window in Explorer
namespace view {
constexpr IID IID_VIEW = {0x372E1D3B, 0x38D3, 0x42E4, {0xA1, 0x5B, 0x8A, 0xB2, 0xB1, 0x78, 0xF5, 0x13}};
constexpr int APP_ID = 17;
constexpr int DESKTOP_ID = 25;
constexpr int IN_SWITCHERS = 27;
} // namespace view

namespace views {
constexpr IID IID_VIEWS = {0x1841C6D7, 0x4F9D, 0x42C0, {0xAF, 0x41, 0x87, 0x47, 0x53, 0x8F, 0x10, 0xE5}};
constexpr int BY_Z_ORDER = 4;
constexpr int OF_WINDOW = 6;
constexpr int LISTEN = 12;
constexpr int STOP_LISTENING = 13;
} // namespace views

namespace pinned {
constexpr IID IID_PINNED = {0x4CE81583, 0x1E4C, 0x4632, {0xA6, 0x21, 0x07, 0xA5, 0x35, 0x43, 0x14, 0x8F}};
constexpr int HAS_APP = 3;
constexpr int ADD_APP = 4;
constexpr int REMOVE_APP = 5;
constexpr int HAS_VIEW = 6;
constexpr int ADD_VIEW = 7;
constexpr int REMOVE_VIEW = 8;
} // namespace pinned

namespace notifications {
constexpr IID IID_SERVICE = {0x0CD45E71, 0xD927, 0x4F15, {0x8B, 0x0A, 0x8F, 0xEF, 0x52, 0x53, 0x37, 0xBF}};
constexpr int LISTEN = 3;
constexpr int STOP_LISTENING = 4;
} // namespace notifications

// Names of desktops in Windows 10 since build 19041. In later versions, they are part of the other two interfaces.
namespace names {
constexpr int FIRST_BUILD = 19041;
constexpr IID IID_DESKTOP = {0x31EBDE3F, 0x6EC3, 0x4CBD, {0xB9, 0xFB, 0x0E, 0xF6, 0xD0, 0x9B, 0x41, 0xF4}};
constexpr int NAME = 5;
constexpr IID IID_MANAGER = {0x0F3A72B0, 0x4566, 0x487E, {0x9A, 0x33, 0x4E, 0xD3, 0x02, 0xF6, 0xD6, 0xCE}};
constexpr int SET_NAME = 14;
} // namespace names

// The interfaces that depend on the version: IDs, method positions and the type of the notifications
struct Layout
{
    // The first build of Windows with this layout
    int build;
    IID manager;
    IID desktop;
    IID notification;
    // Whether these methods of the manager have a monitor as first parameter: current, all, switchTo and create
    bool perMonitor;
    int current, all, switchTo, create, remove, find;
    // 0 if this version doesn't have it
    int setName, setWallpaper, setWallpaperOfAll;
    // The position in the desktop interface, or 0 if this version doesn't have it
    int name;
};

constexpr IID DESKTOP_11 = {0x3F07F4BE, 0xB107, 0x441A, {0xAF, 0x0F, 0x39, 0xD8, 0x25, 0x29, 0x07, 0x2C}};
constexpr IID DESKTOP_21H2 = {0x536D3495, 0xB208, 0x4CC9, {0xAE, 0x26, 0xDE, 0x81, 0x11, 0x27, 0x5B, 0xF8}};
constexpr IID MANAGER_21H2 = {0xB2F925B9, 0x5A0F, 0x4D2E, {0x9F, 0x4D, 0x2B, 0x15, 0x07, 0x59, 0x3C, 0x10}};

constexpr IID NOTIFICATION_23H2 = {0xB9E5E94D, 0x233E, 0x49AB, {0xAF, 0x5C, 0x2B, 0x45, 0x41, 0xC3, 0xAA, 0xDE}};
constexpr IID NOTIFICATION_22H2 = {0xB287FA1C, 0x7771, 0x471A, {0xA2, 0xDF, 0x9B, 0x6B, 0x21, 0xF0, 0xD6, 0x75}};
constexpr IID NOTIFICATION_21H2 = {0xCD403E52, 0xDEED, 0x4C13, {0xB4, 0x37, 0xB9, 0x83, 0x80, 0xF2, 0xB1, 0xE8}};
constexpr IID NOTIFICATION_10 = {0xC179334C, 0x4295, 0x40D3, {0xBE, 0xA1, 0xC6, 0x54, 0xD9, 0x65, 0x60, 0x5A}};
// Sends the new name of a desktop in Windows 10
constexpr IID NOTIFICATION_NAMES = {0x1BA7CF30, 0x3591, 0x43FA, {0xAB, 0xFA, 0x4A, 0xAF, 0x7A, 0xBE, 0xED, 0xB7}};
constexpr IID VIEW_NOTIFICATION = {0x727F9E97, 0x76EE, 0x497B, {0xA9, 0x42, 0xB6, 0x37, 0x13, 0x28, 0x48, 0x5C}};

// Sorted from newest to oldest
constexpr std::array LAYOUTS = {
    Layout{26100,
           {0x53F5CA0B, 0x158F, 0x4124, {0x90, 0x0C, 0x05, 0x71, 0x58, 0x06, 0x0B, 0x27}},
           DESKTOP_11,
           NOTIFICATION_23H2,
           false,
           6,
           7,
           9,
           11,
           13,
           14,
           16,
           17,
           18,
           5},
    Layout{22631,
           {0x4970BA3D, 0xFD4E, 0x4647, {0xBE, 0xA3, 0xD8, 0x90, 0x76, 0xEF, 0x4B, 0x9C}},
           DESKTOP_11,
           NOTIFICATION_23H2,
           false,
           6,
           7,
           9,
           10,
           12,
           13,
           15,
           16,
           17,
           5},
    Layout{22621,
           {0xA3175F2D, 0x239C, 0x4BD2, {0x8A, 0xA0, 0xEE, 0xBA, 0x8B, 0x0B, 0x13, 0x8E}},
           DESKTOP_11,
           NOTIFICATION_22H2,
           false,
           6,
           7,
           9,
           10,
           12,
           13,
           15,
           16,
           17,
           5},
    Layout{22449, MANAGER_21H2, DESKTOP_21H2, NOTIFICATION_21H2, true, 6, 8, 10, 11, 13, 14, 16, 17, 18, 6},
    Layout{21313, MANAGER_21H2, DESKTOP_21H2, NOTIFICATION_21H2, true, 6, 7, 9, 10, 12, 13, 15, 16, 17, 6},
    Layout{20231,
           {0x094AFE11, 0x44F2, 0x4BA0, {0x97, 0x6F, 0x29, 0xA9, 0x7E, 0x26, 0x3E, 0xE0}},
           {0x62FDF88B, 0x11CA, 0x4AFB, {0x8B, 0xD8, 0x22, 0x96, 0xDF, 0xAE, 0x49, 0xE2}},
           NOTIFICATION_21H2,
           true,
           6,
           7,
           9,
           10,
           11,
           12,
           0,
           0,
           0,
           0},
    // Windows 10
    Layout{0,
           {0xF31574D6, 0xB682, 0x4CDC, {0xBD, 0x56, 0x18, 0x27, 0x86, 0x0A, 0xBE, 0xC6}},
           {0xFF72FFDD, 0xBE7E, 0x43FC, {0x9C, 0x03, 0xAD, 0x81, 0x68, 0x1E, 0x88, 0xE4}},
           NOTIFICATION_10,
           false,
           6,
           7,
           9,
           10,
           11,
           12,
           0,
           0,
           0,
           0},
};

constexpr int FIRST_BUILD_WITH_WALLPAPERS = 21313;

// Whether this layout can be used for a build of Windows, provided that Explorer knows the ID of the manager. A wrong
// layout crashes YASB. Neither check is enough on its own:
// - Before 24H2, an update of Windows 11 can change the interfaces without a new build number.
// - 22449 has an additional method, but uses the ID of 21313.
// - Since 24H2, Explorer still accepts the ID of 23H2, but the methods are at different positions.
constexpr bool canHave(const Layout &layout, int build)
{
    if (build >= 26100)
        return layout.build == 26100;
    if (build < 20231)
        return layout.build == 0;
    if (layout.build == 22449)
        return build >= 22449;
    return layout.build != 26100;
}

// Interfaces called by Explorer. The parameters aren't used, but their number has to be correct.

struct Notification10 : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE created(void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyBegins(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyFailed(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyed(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE viewChanged(void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE currentChanged(void *, void *) = 0;
    // Only exists in the interface with names
    virtual HRESULT STDMETHODCALLTYPE renamed(void *, void *) = 0;
};

struct Notification21H2 : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE created(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyBegins(void *, void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyFailed(void *, void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyed(void *, void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE unknown(void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE moved(void *, void *, void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE renamed(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE viewChanged(void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE currentChanged(void *, void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE wallpaperChanged(void *, void *) = 0;
};

// Also used by 22H2 with a different ID
struct Notification23H2 : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE created(void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyBegins(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyFailed(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE destroyed(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE moved(void *, void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE renamed(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE viewChanged(void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE currentChanged(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE wallpaperChanged(void *, void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE switched(void *) = 0;
    virtual HRESULT STDMETHODCALLTYPE remoteConnected(void *) = 0;
};

struct ViewNotification : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE viewListChanged(void *view, UINT change, void *) = 0;
};

// The changes that affect which desktops have windows
constexpr std::array VIEW_CHANGES = {0u /* added */, 1u /* removed */, 10u /* in switchers */, 11u /* not any more */};

} // namespace win::explorer
