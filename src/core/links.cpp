#include "core/links.h"

#include "core/version.h"

QString links::docs()
{
    const bool stable = QLatin1StringView(yasb::CHANNEL) == "stable"_L1;
    return u"https://docs.yasb.dev/%1"_s.arg(stable ? u"latest"_s : u"preview"_s);
}
