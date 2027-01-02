#pragma once

#include "app/bar_process.h"

#include <QStringList>

namespace testkit {

// A fake YASB process that records its calls
struct FakeBar
{
    bool running = false;
    bool startsAgain = true;
    QStringList calls;

    // Must not be used after this object was destroyed
    BarProcess process()
    {
        return {[this] { return running; },
                [this] {
                    calls.append(u"stop"_s);
                    running = false;
                },
                [this] {
                    calls.append(u"start"_s);
                    return running = startsAgain;
                }};
    }
};

} // namespace testkit
