#include "win/events/window_messages.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QHash>
#include <QPointer>

namespace {

struct Registered
{
    QPointer<QObject> owner;
    win::MessageHandler handler;
};

class Filter : public QObject, public QAbstractNativeEventFilter
{
public:
    explicit Filter(QObject *parent)
        : QObject(parent)
    {
        QCoreApplication::instance()->installNativeEventFilter(this);
    }

    bool nativeEventFilter(const QByteArray &type, void *data, qintptr *result) override
    {
        if (type != "windows_generic_MSG")
            return false;
        const MSG *message = static_cast<const MSG *>(data);
        const auto found = handlers.constFind(message->message);
        if (found == handlers.constEnd())
            return false;
        // Use a copy, because a handler can add or remove handlers
        const QList<Registered> current = *found;
        for (const Registered &registered : current) {
            if (registered.owner.isNull())
                continue;
            if (const auto answer = registered.handler(message->hwnd, message->wParam, message->lParam)) {
                // Null for posted messages, because their sender doesn't wait for a result
                if (result)
                    *result = *answer;
                return true;
            }
        }
        return false;
    }

    QHash<UINT, QList<Registered>> handlers;
};

} // namespace

void win::onMessage(UINT message, QObject *owner, MessageHandler handler)
{
    static QPointer<Filter> filter;
    if (filter.isNull())
        filter = new Filter(QCoreApplication::instance());
    filter->handlers[message].append({owner, std::move(handler)});
    QObject::connect(owner, &QObject::destroyed, filter, [message, active = filter.data()](QObject *gone) {
        // The pointer is already null while the object is being destroyed
        active->handlers[message].removeIf(
            [gone](const Registered &registered) { return registered.owner.isNull() || registered.owner == gone; });
    });
}
