#include "services/logitech/logitech_service.h"

#include "core/background.h"
#include "services/common/shared.h"
#include "services/logitech/hid_collection.h"

#include <QDeadlineTimer>

#include <algorithm>
#include <atomic>
#include <vector>

using namespace std::chrono_literals;

namespace {

// A sleeping device can take more than a second to respond
constexpr auto ANSWER_TIMEOUT = 2s;
constexpr auto REGISTER_TIMEOUT = 1s;
// Windows adds the collections of a device one after another
constexpr auto ARRIVAL_TIME = 500ms;
// Windows can't wait for more handles, and one of them is used to wake up the thread
constexpr size_t MAX_COLLECTIONS = MAXIMUM_WAIT_OBJECTS - 1;

// Requests from the GUI thread and from Windows to the worker thread
struct Requests
{
    const win::Handle wake{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    std::atomic<bool> stopped = false;
    std::atomic<bool> refresh = false;
    std::atomic<bool> search = true;

    void set(std::atomic<bool> &request)
    {
        request = true;
        SetEvent(wake.get());
    }
};

// Communicates with all receivers and devices on a single thread
class Conversation : public HidppLink
{
public:
    struct Events
    {
        LogitechDevices::Changed changed;
        std::function<void()> refreshed;
    };

    Conversation(std::shared_ptr<Requests> requests, const Events &events)
        : m_requests(std::move(requests))
        , m_refreshed(events.refreshed)
        , m_devices(*this, events.changed)
    {
    }

    void run()
    {
        const HidArrivals arrivals([requests = m_requests] { requests->set(requests->search); });
        // Start the first search immediately
        m_searchAt = QDeadlineTimer(0);
        m_requests->search = false;
        while (!m_requests->stopped) {
            if (m_requests->search.exchange(false))
                m_searchAt = QDeadlineTimer(ARRIVAL_TIME);
            if (m_requests->refresh.exchange(false)) {
                m_refreshing = true;
                m_devices.refresh();
            }
            if (m_refreshing && !m_devices.readsBatteries()) {
                m_refreshing = false;
                m_refreshed();
            }
            if (m_searchAt && m_searchAt->hasExpired()) {
                m_searchAt.reset();
                search();
            }
            if (m_devices.hasTasks()) {
                m_devices.doTask();
                continue;
            }
            if (const auto received = wait(m_searchAt.value_or(QDeadlineTimer(QDeadlineTimer::Forever))))
                m_devices.onReport(received->first, received->second);
        }
    }

    std::optional<QByteArray> ask(const QString &endpoint, quint8 index, quint8 feature, quint8 function,
                                  const QByteArray &parameters) override
    {
        m_id = m_id % 15 + 1;
        return send(endpoint, hidpp::Request{index, feature, function, quint8(m_id)}, parameters, hidpp::LONG_LENGTH,
                    ANSWER_TIMEOUT);
    }
    std::optional<QByteArray> askRegister(const QString &endpoint, quint8 action, quint8 address,
                                          const QByteArray &parameters) override
    {
        return send(endpoint, hidpp::RegisterRequest{action, address}, parameters, hidpp::SHORT_LENGTH,
                    REGISTER_TIMEOUT);
    }

private:
    struct Open
    {
        QString endpoint;
        std::unique_ptr<HidCollection> collection;
    };
    using Received = std::pair<QString, QByteArray>;

    bool has(const QString &endpoint) const
    {
        return std::ranges::find(m_collections, endpoint, &Open::endpoint) != m_collections.end();
    }

    void search()
    {
        std::map<QString, QList<HidCollectionInfo>> endpoints;
        for (const HidCollectionInfo &info : findHidCollections())
            endpoints[info.endpoint()].append(info);
        for (const auto &[endpoint, infos] : endpoints) {
            const bool isNew = !has(endpoint);
            // All requests need long reports, so ignore devices without them
            if (isNew && std::ranges::find(infos, hidpp::LONG_LENGTH, &HidCollectionInfo::outputLength) == infos.end())
                continue;
            for (const HidCollectionInfo &info : infos) {
                const bool isOpen = std::ranges::any_of(
                    m_collections, [&](const Open &open) { return open.collection->info().path == info.path; });
                if (isOpen || m_collections.size() >= MAX_COLLECTIONS)
                    continue;
                if (auto collection = HidCollection::open(info))
                    m_collections.push_back({endpoint, std::move(collection)});
            }
            if (isNew && has(endpoint))
                m_devices.open(endpoint, infos.first().bluetooth);
        }
    }

    // Waits for the next report. Returns nothing after the deadline or if there is a new request.
    std::optional<Received> wait(const QDeadlineTimer &deadline)
    {
        std::vector<HANDLE> handles{m_requests->wake.get()};
        for (const Open &open : m_collections)
            handles.push_back(open.collection->ready());
        const DWORD time = deadline.isForever() ? INFINITE : DWORD(deadline.remainingTime());
        const DWORD result = WaitForMultipleObjects(DWORD(handles.size()), handles.data(), FALSE, time);
        if (result <= WAIT_OBJECT_0 || result >= WAIT_OBJECT_0 + handles.size()) {
            if (result == WAIT_FAILED)
                Sleep(100);
            return std::nullopt;
        }
        const auto open = m_collections.begin() + (result - WAIT_OBJECT_0 - 1);
        const QString endpoint = open->endpoint;
        if (const auto report = open->collection->take())
            return Received(endpoint, *report);
        m_collections.erase(open);
        if (!has(endpoint))
            m_devices.close(endpoint);
        return std::nullopt;
    }

    template<typename Request>
    std::optional<QByteArray> send(const QString &endpoint, const Request &request, const QByteArray &parameters,
                                   int length, std::chrono::milliseconds timeout)
    {
        const auto open = std::ranges::find_if(m_collections, [&](const Open &open) {
            return open.endpoint == endpoint && open.collection->info().outputLength == length;
        });
        if (open == m_collections.end() || !open->collection->write(request.report(parameters)))
            return std::nullopt;
        const QDeadlineTimer deadline(timeout);
        while (!m_requests->stopped && !deadline.hasExpired() && has(endpoint)) {
            const auto received = wait(deadline);
            if (!received)
                continue;
            if (received->first == endpoint && request.isAnsweredBy(received->second))
                return received->second.sliced(4);
            if (received->first == endpoint && request.isRefusedBy(received->second))
                return std::nullopt;
            m_devices.onReport(received->first, received->second);
        }
        return std::nullopt;
    }

    const std::shared_ptr<Requests> m_requests;
    const std::function<void()> m_refreshed;
    std::vector<Open> m_collections;
    std::optional<QDeadlineTimer> m_searchAt;
    bool m_refreshing = false;
    int m_id = 0;
    LogitechDevices m_devices;
};

class WirelessLogitech : public LogitechService
{
public:
    WirelessLogitech()
        : m_requests(std::make_shared<Requests>())
    {
        const auto tell = [self = QPointer(this)](const std::function<void(WirelessLogitech &)> &work) {
            background::post([self, work] {
                if (self)
                    work(*self);
            });
        };
        const Conversation::Events events{
            .changed =
                [tell](const QList<LogitechDevice> &devices) {
                    tell([devices](WirelessLogitech &self) { self.setDevices(devices); });
                },
            .refreshed = [tell] { tell([](WirelessLogitech &self) { emit self.refreshed(); }); }};
        background::start([requests = m_requests, events] { Conversation(requests, events).run(); });
    }
    ~WirelessLogitech() override { m_requests->set(m_requests->stopped); }

    void refresh() override { m_requests->set(m_requests->refresh); }

private:
    const std::shared_ptr<Requests> m_requests;
};

} // namespace

std::shared_ptr<LogitechService> LogitechService::shared()
{
    static std::weak_ptr<LogitechService> known;
    return sharedIn(known, [] { return new WirelessLogitech; });
}
