#pragma once

#include "win/windows.h"

#include <memory>

namespace win {

struct CloseHandleOf
{
    using pointer = HANDLE;
    void operator()(HANDLE handle) const
    {
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }
};
// A handle that is closed automatically, for example of an event or process
using Handle = std::unique_ptr<HANDLE, CloseHandleOf>;

} // namespace win
