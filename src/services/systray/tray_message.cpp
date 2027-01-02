#include "services/systray/tray_message.h"

#include "icons/extract.h"
#include "win/system/process.h"

#include <shellapi.h>

#include <cstring>

namespace {

// The NOTIFYICONDATA struct as it is sent. Handles always have 32 bits.
#pragma pack(push, 1)
struct IconData
{
    DWORD size;
    DWORD window;
    DWORD number;
    DWORD flags;
    DWORD callback;
    DWORD icon;
    wchar_t tip[128];
    DWORD state;
    DWORD stateMask;
    wchar_t info[256];
    DWORD version;
    wchar_t infoTitle[64];
    DWORD infoFlags;
    GUID guid;
    DWORD balloonIcon;
};
struct ShellTrayData
{
    DWORD signature;
    DWORD message;
    IconData icon;
};
#pragma pack(pop)

template<typename Handle>
Handle toHandle(DWORD number)
{
    return reinterpret_cast<Handle>(qintptr(LONG(number)));
}

} // namespace

std::optional<TrayMessage> TrayMessage::read(QByteArrayView data, const QImage &image)
{
    ShellTrayData sent{};
    if (data.size() < qsizetype(offsetof(ShellTrayData, icon.tip)))
        return std::nullopt;
    std::memcpy(&sent, data.data(), size_t(std::min<qsizetype>(data.size(), sizeof sent)));
    if (sent.message != NIM_ADD && sent.message != NIM_MODIFY && sent.message != NIM_DELETE
        && sent.message != NIM_SETVERSION)
        return std::nullopt;

    const IconData &icon = sent.icon;
    TrayMessage message{
        .kind = sent.message, .flags = icon.flags, .window = toHandle<HWND>(icon.window), .number = icon.number};
    if ((icon.flags & NIF_GUID) != 0)
        message.guid = QUuid(icon.guid);
    if (message.kind == NIM_DELETE)
        return message;
    message.program = win::processPath(win::windowProcess(message.window));
    // For other messages, this field contains a timeout
    if (icon.version <= NOTIFYICON_VERSION_4)
        message.version = icon.version;
    if ((icon.flags & NIF_MESSAGE) != 0)
        message.callback = icon.callback;
    if ((icon.flags & NIF_ICON) != 0)
        message.image = image.isNull() ? icons::fromHandle(toHandle<HICON>(icon.icon)) : image;
    if ((icon.flags & NIF_TIP) != 0) {
        message.tip = QString::fromWCharArray(icon.tip, qsizetype(wcsnlen(icon.tip, std::size(icon.tip))));
        message.tip.remove(u'\r');
    }
    if ((icon.flags & NIF_STATE) != 0) {
        message.state = icon.state;
        message.stateMask = icon.stateMask;
    }
    return message;
}
