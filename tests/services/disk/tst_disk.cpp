#include "services/disk/disk_sensors.h"
#include "support/testing.h"

#include <winioctl.h>

#include <numeric>

namespace {

constexpr qint64 GIB = 1024LL * 1024 * 1024;

void put(QByteArray &data, qsizetype offset, quint64 value, int size)
{
    for (int byte = 0; byte < size; ++byte)
        data[offset + byte] = char(value >> (8 * byte));
}

QByteArray statisticsPage(quint8 number, qsizetype offset, quint64 value, int size, quint8 flags = 0xC0)
{
    QByteArray page(512, '\0');
    page[2] = char(number);
    put(page, offset, value, size);
    page[offset + 7] = char(flags);
    return page;
}

QByteArray model(const QByteArray &vendor, const QByteArray &product, int bus)
{
    constexpr DWORD SIZE = offsetof(STORAGE_DEVICE_DESCRIPTOR, RawDeviceProperties);
    STORAGE_DEVICE_DESCRIPTOR header{};
    header.VendorIdOffset = vendor.isEmpty() ? 0 : SIZE;
    header.ProductIdOffset = SIZE + DWORD(vendor.size()) + 1;
    header.BusType = STORAGE_BUS_TYPE(bus);
    return QByteArray(reinterpret_cast<const char *>(&header), SIZE) + vendor + '\0' + product + QByteArray(4, '\0');
}

QByteArray temperature(short value, short warning)
{
    STORAGE_TEMPERATURE_DATA_DESCRIPTOR data{};
    data.WarningTemperature = warning;
    data.InfoCount = 1;
    data.TemperatureInfo[0].Temperature = value;
    return {reinterpret_cast<const char *>(&data), sizeof data};
}

QByteArray smartTable(quint8 attribute, quint64 raw)
{
    QByteArray table(512, '\0');
    table[2] = 9;
    table[14] = char(attribute);
    put(table, 19, raw, 6);
    const auto sum = std::accumulate(table.begin(), table.end(), 0U, [](unsigned a, char b) { return a + quint8(b); });
    table[511] = char(0U - sum);
    return table;
}

} // namespace

class TestDisk : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theModelHasTheVendorWhenTheDiskGivesOne()
    {
        QCOMPARE(disk::parseModel(model("", "Fast 1000  ", BusTypeNvme)), std::pair(u"Fast 1000"_s, int(BusTypeNvme)));
        QCOMPARE(disk::parseModel(model("Acme    ", "Stick", BusTypeUsb)), std::pair(u"Acme Stick"_s, int(BusTypeUsb)));
        QCOMPARE(disk::parseModel({}), std::pair(QString(), 0));
    }

    void theTemperatureIsUnknownWhenNotReported()
    {
        QCOMPARE(disk::parseTemperature(temperature(38, 75)), std::pair(38, 75));
        QCOMPARE(disk::parseTemperature(temperature(38, -0x8000)), std::pair(38, -1));
        QCOMPARE(disk::parseTemperature(temperature(-0x8000, 75)), std::pair(-1, -1));
        QCOMPARE(disk::parseTemperature({}), std::pair(-1, -1));
    }

    void theTemperatureComesFromSmart()
    {
        QByteArray table = smartTable(194, 26);
        QCOMPARE(disk::parseSmartTemperature(disk::parseSmart(table)), 26);
        // The checksum is wrong
        table[19] = 27;
        QVERIFY(disk::parseSmart(table).isEmpty());
        QVERIFY(disk::parseSmart({}).isEmpty());
        QCOMPARE(disk::parseSmartTemperature({}), -1);
    }

    void theTotalWrittenIsInTheUnitThatAgreesWithTheLog_data()
    {
        constexpr quint64 SECTORS = 5000 * GIB / 512;
        QTest::addColumn<disk::Smart>("smart");
        QTest::addColumn<quint64>("sectors");
        QTest::addColumn<qint64>("written");
        QTest::newRow("a log that started over")
            << disk::Smart{{241, 3857}, {246, 27483}} << 3794503263ULL << 3857 * GIB;
        QTest::newRow("GiB") << disk::Smart{{241, 69507}} << 145767239648ULL << 69507 * GIB;
        QTest::newRow("32 MiB") << disk::Smart{{241, 5000 * 32}} << SECTORS << 5000 * GIB;
        QTest::newRow("sectors") << disk::Smart{{241, SECTORS}} << SECTORS + 2048 << 5000 * GIB;
        QTest::newRow("sectors, over") << disk::Smart{{246, SECTORS}} << SECTORS % (1ULL << 32) << 5000 * GIB;
        QTest::newRow("disagree") << disk::Smart{{241, 3000}} << 3794503263ULL << -1LL;
        QTest::newRow("no attribute") << disk::Smart{{9, 12064}} << 3794503263ULL << -1LL;
    }
    void theTotalWrittenIsInTheUnitThatAgreesWithTheLog()
    {
        QFETCH(disk::Smart, smart);
        QFETCH(quint64, sectors);
        QTEST(disk::parseAtaWritten(smart, statisticsPage(1, 24, sectors, 6)), "written");
        QCOMPARE(disk::parseAtaWritten(smart, statisticsPage(1, 24, sectors, 6, 0x80)), -1LL);
        QCOMPARE(disk::parseAtaWritten(smart, {}), -1LL);
    }

    void healthAndHoursAreUnknownWhenNotReported()
    {
        QByteArray log(512, '\0');
        log[5] = 44;
        put(log, 48, 1000, 8);
        put(log, 128, 21170, 8);
        QCOMPARE(disk::parseNvmeHealth(log), 56);
        QCOMPARE(disk::parseNvmeWritten(log), 512'000'000LL);
        QCOMPARE(disk::parseNvmePowerOn(log), 21170LL);
        log[5] = char(-126); // 130
        QCOMPARE(disk::parseNvmeHealth(log), 0);
        QCOMPARE(disk::parseNvmeHealth({}), -1);
        QCOMPARE(disk::parseNvmeWritten({}), -1LL);
        QCOMPARE(disk::parseNvmePowerOn({}), -1LL);

        QCOMPARE(disk::parseAtaHealth(statisticsPage(7, 8, 21, 1)), 79);
        QCOMPARE(disk::parseAtaHealth(statisticsPage(7, 8, 21, 1, 0x80)), -1);
        QCOMPARE(disk::parseAtaHealth(QByteArray(512, '\0')), -1);
        QCOMPARE(disk::parseAtaPowerOn(statisticsPage(1, 16, 12064, 4)), 12064LL);
        QCOMPARE(disk::parseAtaPowerOn(statisticsPage(1, 16, 12064, 4, 0x80)), -1LL);
        QCOMPARE(disk::parseAtaPowerOn({}), -1LL);
    }
};

YASB_TEST(TestDisk)
#include "tst_disk.moc"
