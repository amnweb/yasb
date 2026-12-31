#include "support/testing.h"
#include "win/network/network_adapters.h"
#include "win/network/ports.h"

#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>

namespace {

// Only the ports of this program, so that the test doesn't depend on others
QList<win::Port> ownPorts(quint16 port)
{
    QList<win::Port> ports = win::openPorts();
    ports.removeIf([port](const win::Port &one) {
        return one.process != GetCurrentProcessId() || (one.localPort != port && one.remotePort != port);
    });
    return ports;
}

} // namespace

class TestWinNetwork : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void openPortsAreFound()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const quint16 port = server.serverPort();
        const QString address = u"127.0.0.1:%1"_s.arg(port);
        const auto listening = ownPorts(port);
        QCOMPARE(listening.size(), 1);
        QVERIFY(listening[0].isTcp);
        QCOMPARE(listening[0].local, address);
        QCOMPARE(listening[0].localPort, port);
        QCOMPARE(listening[0].state, u"LISTENING"_s);

        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, port);
        QVERIFY(client.waitForConnected());
        const auto connected = ownPorts(port);
        const auto own = std::ranges::find(connected, client.localPort(), &win::Port::localPort);
        QVERIFY(own != connected.end());
        QCOMPARE(own->remote, address);
        QCOMPARE(own->remotePort, port);
        QCOMPARE(own->state, u"ESTABLISHED"_s);
    }

    void udpPortsHaveNoOtherSide()
    {
        QUdpSocket socket;
        QVERIFY(socket.bind(QHostAddress::LocalHost));
        const auto ports = ownPorts(socket.localPort());
        QCOMPARE(ports.size(), 1);
        QVERIFY(!ports[0].isTcp);
        QCOMPARE(ports[0].local, u"127.0.0.1:%1"_s.arg(socket.localPort()));
        QCOMPARE(ports[0].remote, QString());
        QCOMPARE(ports[0].state, QString());
    }

    void adaptersThatAreNotThere()
    {
        QVERIFY(!win::networkAdapter(u"00000000-0000-0000-0000-000000000001"_s));
        QCOMPARE(win::networkAdapterId(u"no such adapter"_s), QString());
        win::NetworkAdapter gone{.index = 0x00FFFFFF};
        QVERIFY(!win::readCounters(gone));
        QCOMPARE(win::adapterDescription(0x00FFFFFF), QString());
    }
};

YASB_TEST(TestWinNetwork)
#include "tst_win_network.moc"
