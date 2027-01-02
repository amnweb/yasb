#include "app/application.h"
#include "app/lifecycle.h"
#include "app/qt_setup.h"
#include "app/single_instance.h"
#include "config/dotenv.h"
#include "core/log.h"
#include "core/paths.h"

int main(int argc, char *argv[])
{
    logging::start(paths::logFile(), u"YASB"_s);
    dotenv::load();
    setUpQt();
    const bool restarted = std::any_of(
        argv + 1, argv + argc, [](const char *argument) { return qstrcmp(argument, lifecycle::RESTART_WAIT) == 0; });
    // Check this before anything expensive is started
    if (!acquireSingleInstance(BAR_LOCK, restarted))
        return 1;
    const int code = Application(argc, argv).run();
    // Background threads can still be waiting for Windows. Exit without destroying static objects, because those
    // threads may use them.
    std::_Exit(code);
}
