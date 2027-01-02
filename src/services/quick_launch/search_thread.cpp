#include "services/quick_launch/search_thread.h"

#include "core/background.h"

#include <QThread>

namespace {

// This object lives on the search thread, so everything posted to it runs there
QObject *searchObject()
{
    static QObject *const object = [] {
        auto *created = new QObject;
        created->moveToThread(background::startEventThread(u"Quick Launch"_s));
        return created;
    }();
    return object;
}

} // namespace

QThread *searchThread()
{
    return searchObject()->thread();
}

void onSearchThread(std::function<void()> work)
{
    QMetaObject::invokeMethod(
        searchObject(),
        [work = std::move(work)] {
            try {
                work();
            } catch (...) {
                qWarning().noquote() << background::caught(u"Quick Launch failed"_s);
            }
        },
        Qt::QueuedConnection);
}
