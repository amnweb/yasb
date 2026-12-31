#include "services/language/keyboard_language.h"
#include "support/testing.h"

class TestLanguage : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void keyboardLayoutsHaveTheirNames()
    {
        const auto layout = [](quint64 handle) { return reinterpret_cast<HKL>(handle); };
        QCOMPARE(KeyboardLanguage::registryName(layout(0x04090409)), u"00000409"_s);
        QCOMPARE(KeyboardLanguage::registryName(layout(0xE0010804)), u"E0010804"_s);
        // United States-Dvorak has the Layout Id 0002
        QCOMPARE(KeyboardLanguage::registryName(layout(0xFFFFFFFFF0020409)), u"00010409"_s);
        const QVariantMap english = KeyboardLanguage::describe(layout(0x04090409));
        QCOMPARE(english[u"language_code"_s], QVariant(u"en"_s));
        QCOMPARE(english[u"iso_language_code"_s], QVariant(u"eng"_s));
        QCOMPARE(english[u"country_code"_s], QVariant(u"US"_s));
    }

    void anUnknownLayoutIsIgnored()
    {
        KeyboardLanguage keyboard;
        const QVariantMap before = keyboard.language();
        testkit::expectLog(QtCriticalMsg, u"12345678 is not installed"_s);
        keyboard.activate(u"12345678"_s);
        keyboard.activate(u"not hex"_s);
        QCOMPARE(keyboard.language(), before);
    }
};

YASB_TEST(TestLanguage)
#include "tst_language.moc"
