#include "services/network_traffic/network_traffic.h"

#include "services/network/connection_watcher.h"

#include <QCoreApplication>

#include <atomic>

using Clock = std::chrono::steady_clock;

struct TrafficSampler::State
{
    explicit State(const QString &adapter)
        : adapterName(adapter)
    {
    }

    TrafficReading read();
    TrafficReading sample();

    const QString adapterName;
    std::atomic<bool> networkChanged = true;
    std::atomic<bool> reset = false;
    // When the next thread starts, the stopped one may still be reading
    std::mutex mutex;
    TrafficSession session;
    // Looked up again when the network changes
    std::optional<NetworkConnection> connection;
    std::optional<win::NetworkAdapter> adapter;
    // Makes sure that an error is only logged once
    bool failed = false;
};

TrafficReading TrafficSampler::State::read()
{
    const std::lock_guard lock(mutex);
    try {
        const TrafficReading reading = sample();
        failed = false;
        return reading;
    } catch (...) {
        if (!std::exchange(failed, true))
            background::caught(u"Could not read the network traffic"_s);
        session.pause();
        networkChanged = true;
        return {std::nullopt, noData(), u"Network statistics are unavailable."_s};
    }
}

TrafficReading TrafficSampler::State::sample()
{
    if (networkChanged.exchange(false)) {
        connection = readConnection(adapterName);
        adapter = connection ? win::networkAdapter(connection->adapterId) : std::nullopt;
    }
    const bool startsAgain = reset.exchange(false);
    if (!connection) {
        session.pause();
        if (startsAgain)
            session = TrafficSession();
        return {std::nullopt, noData(), {}};
    }
    const bool there = adapter && win::readCounters(*adapter);
    const ConnectionKey key{connection->adapterId, connection->name};
    const double now = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
    const auto totals = session.sample(key, there ? adapter : std::nullopt, now, startsAgain);
    const bool connected = there ? adapter->connected : connection->connectivity != u"none"_s;
    return {connected ? std::optional(key) : std::nullopt,
            {
                {u"connected"_s, connected},
                {u"available"_s, connected},
                {u"internetAvailable"_s, connection->connectivity == u"internet"_s},
                {u"profileName"_s, connection->name},
                {u"adapterName"_s, there ? adapter->name : connection->name},
                {u"ipAddress"_s, there ? adapter->ipAddress : QString()},
                {u"isWifi"_s, connection->kind == u"wifi"_s},
                {u"interfaces"_s, there ? QVariantList{adapter->name} : QVariantList()},
                {u"uploadRate"_s, totals.uploadRate},
                {u"downloadRate"_s, totals.downloadRate},
                {u"sessionUploaded"_s, totals.uploaded},
                {u"sessionDownloaded"_s, totals.downloaded},
                {u"sessionSeconds"_s, totals.seconds},
            },
            {}};
}

QVariantMap TrafficSampler::noData()
{
    return {
        {u"connected"_s, false},
        {u"available"_s, false},
        {u"internetAvailable"_s, QVariant::fromValue(nullptr)},
        {u"profileName"_s, QString()},
        {u"adapterName"_s, QString()},
        {u"ipAddress"_s, QString()},
        {u"isWifi"_s, false},
        {u"interfaces"_s, QVariantList()},
        {u"uploadRate"_s, 0.0},
        {u"downloadRate"_s, 0.0},
        {u"sessionUploaded"_s, 0},
        {u"sessionDownloaded"_s, 0},
        {u"sessionSeconds"_s, 0},
    };
}

QVariantMap TrafficSampler::noHistory()
{
    return {{u"daily"_s, QVariantList()}, {u"hourly"_s, QVariantList()}, {u"updatedAt"_s, 0}, {u"loading"_s, false}};
}

TrafficSampler &TrafficSampler::instance(const QString &adapter)
{
    static QHash<QString, QPointer<TrafficSampler>> samplers;
    // Adapter names in Windows are not case-sensitive
    QPointer<TrafficSampler> &sampler = samplers[adapter.toCaseFolded()];
    if (sampler == nullptr)
        sampler = new TrafficSampler(adapter);
    return *sampler;
}

TrafficSampler::TrafficSampler(const QString &adapter)
    : QObject(qApp)
    , m_state(std::make_shared<State>(adapter))
    , m_poller([state = m_state] {
        {
            // Skip the time when no widget was reading. Otherwise the traffic of that time would appear as one very
            // high speed.
            const std::lock_guard lock(state->mutex);
            state->session.pause();
        }
        state->networkChanged = true;
        return [state] { return state->read(); };
    })
{
    connect(&ConnectionWatcher::instance(), &ConnectionWatcher::networkChanged, this, [this] {
        m_state->networkChanged = true;
        m_poller.readNow();
    });
}

void TrafficSampler::join(QObject *user, int interval, const Show &show)
{
    m_poller.join(user, interval, [this, show](const TrafficReading &reading) {
        follow(reading);
        show(reading);
    });
}

void TrafficSampler::reset()
{
    m_state->reset = true;
    m_poller.readNow();
}

void TrafficSampler::refreshHistory()
{
    m_nextHistory = {};
    requestHistory();
}

void TrafficSampler::follow(const TrafficReading &reading)
{
    const auto key = reading.key ? std::optional(std::pair(*reading.key, QDate::currentDate())) : std::nullopt;
    if (key != m_historyKey) {
        m_historyKey = key;
        m_nextHistory = {};
        QVariantMap history = noHistory();
        history.insert(u"loading"_s, key.has_value());
        setHistory(history);
    }
    requestHistory();
}

void TrafficSampler::setHistory(const QVariantMap &history)
{
    if (history == m_history)
        return;
    m_history = history;
    emit historyChanged();
}

void TrafficSampler::requestHistory()
{
    if (!m_historyKey || m_historyPending || Clock::now() < m_nextHistory)
        return;
    m_historyPending = true;
    m_nextHistory = Clock::now() + std::chrono::minutes(1);
    if (m_history.value(u"updatedAt"_s).toLongLong() == 0) {
        QVariantMap history = m_history;
        history.insert(u"loading"_s, true);
        setHistory(history);
    }
    background::run(
        this, [key = *m_historyKey] { return readUsage(key.first, key.second); },
        [this, key = *m_historyKey](const QVariantMap &usage, const QString &) {
            m_historyPending = false;
            if (key != m_historyKey) {
                requestHistory();
                return;
            }
            QVariantMap history = m_history;
            history.insert(usage);
            history.insert(u"loading"_s, false);
            setHistory(history);
        },
        u"Could not read Windows' network usage."_s);
}

NetworkTrafficMonitor::NetworkTrafficMonitor(QObject *parent)
    : QObject(parent)
{
    QTimer::singleShot(0, this, &NetworkTrafficMonitor::join);
}

void NetworkTrafficMonitor::join()
{
    m_sampler = &TrafficSampler::instance(m_interface);
    connect(m_sampler, &TrafficSampler::historyChanged, this, &NetworkTrafficMonitor::historyChanged);
    m_sampler->join(this, m_interval, [this](const TrafficReading &reading) { show(reading); });
}

void NetworkTrafficMonitor::setInterfaceName(const QString &text)
{
    QString name = text.trimmed();
    if (name.isEmpty() || name.compare(u"auto"_s, Qt::CaseInsensitive) == 0)
        name = u"auto"_s;
    if (name == m_interface)
        return;
    m_interface = name;
    emit settingsChanged();
    if (m_sampler == nullptr || m_sampler == &TrafficSampler::instance(name))
        return;
    // The widget shows a different adapter now, so disconnect from the old one and reset the values
    m_sampler->disconnect(this);
    m_sampler->leave(this);
    m_data = TrafficSampler::noData();
    m_error.clear();
    m_loading = true;
    emit dataChanged();
    emit stateChanged();
    join();
    emit historyChanged();
}

void NetworkTrafficMonitor::setUpdateInterval(int interval)
{
    interval = std::clamp(interval, 1000, 60'000);
    if (interval == m_interval)
        return;
    m_interval = interval;
    emit settingsChanged();
    if (m_sampler != nullptr)
        m_sampler->setInterval(this, interval);
}

QVariantMap NetworkTrafficMonitor::history() const
{
    return m_sampler != nullptr && connected() ? m_sampler->history() : TrafficSampler::noHistory();
}

void NetworkTrafficMonitor::show(const TrafficReading &reading)
{
    if (reading.data != m_data) {
        const bool wasConnected = connected();
        m_data = reading.data;
        emit dataChanged();
        if (wasConnected != connected())
            emit historyChanged();
    }
    if (m_loading || m_error != reading.error) {
        m_loading = false;
        m_error = reading.error;
        emit stateChanged();
    }
}

void NetworkTrafficMonitor::reset()
{
    if (m_sampler != nullptr && connected())
        m_sampler->reset();
}

void NetworkTrafficMonitor::refresh()
{
    if (m_sampler != nullptr)
        m_sampler->refreshHistory();
}
