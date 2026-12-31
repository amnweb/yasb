#include "win/events/wnf.h"

#include <QDebug>

namespace {

using Callback = LONG(NTAPI *)(quint64 state, ULONG change, void *type, void *context, const void *data, ULONG size);
using Subscribe = LONG(NTAPI *)(void **subscription, quint64 state, ULONG change, Callback callback, void *context,
                                const void *type, ULONG group, ULONG unknown);
using Publish = LONG(NTAPI *)(quint64 state, const void *type, const void *data, ULONG size, const void *scope);
using Query = LONG(NTAPI *)(const quint64 *state, const void *type, const void *scope, ULONG *change, void *data,
                            ULONG *size);

template<typename Function>
Function function(const char *name)
{
    return reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name)));
}

LONG NTAPI onChanged(quint64, ULONG, void *, void *context, const void *, ULONG)
{
    (*static_cast<std::function<void()> *>(context))();
    return 0;
}

} // namespace

std::optional<quint32> win::wnf::read(quint64 state)
{
    static const auto query = function<Query>("NtQueryWnfStateData");
    quint32 data[2]{};
    ULONG size = sizeof data, change = 0;
    if (query == nullptr || query(&state, nullptr, nullptr, &change, data, &size) != 0 || size < sizeof data[0])
        return std::nullopt;
    return data[0];
}

bool win::wnf::publish(quint64 state, quint32 value)
{
    static const auto publish = function<Publish>("RtlPublishWnfStateData");
    const LONG status = publish != nullptr ? publish(state, nullptr, &value, sizeof value, nullptr) : -1;
    if (status != 0)
        qWarning().noquote() << u"Windows did not take a new state (0x%1)"_s.arg(quint32(status), 8, 16, u'0');
    return status == 0;
}

void win::wnf::subscribe(quint64 state, std::function<void()> changed)
{
    static const auto subscribe = function<Subscribe>("RtlSubscribeWnfStateChangeNotification");
    void *subscription = nullptr;
    // Never deleted, because Windows can call it until the process ends
    auto *context = new std::function<void()>(std::move(changed));
    const LONG status = subscribe != nullptr ? subscribe(&subscription, state, 0, onChanged, context, nullptr, 0, 0)
                                             : -1;
    if (status != 0)
        qWarning().noquote() << u"Could not watch a state of Windows (0x%1)"_s.arg(quint32(status), 8, 16, u'0');
}
