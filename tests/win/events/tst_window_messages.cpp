#include "win/events/window_messages.h"
#include "support/testing.h"

#include <QAbstractEventDispatcher>

class TestWindowMessages : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        QVERIFY(m_window);
    }

    void cleanup() { DestroyWindow(m_window); }

    // Simulates a click on a title bar. In this case, Qt provides no pointer for the result.
    void anAnswerToAPostedMessage()
    {
        QObject owner;
        QList<WPARAM> seen;
        win::onMessage(WM_NCLBUTTONUP, &owner, [&](HWND window, WPARAM hit, LPARAM) -> std::optional<LRESULT> {
            if (window == m_window)
                seen.append(hit);
            return 0;
        });
        QVERIFY(PostMessageW(m_window, WM_NCLBUTTONUP, HTMAXBUTTON, 0));
        QTRY_COMPARE(seen, QList<WPARAM>{HTMAXBUTTON});
    }

    void anAnswerToASentMessage()
    {
        QObject owner;
        win::onMessage(WM_NCHITTEST, &owner, [](HWND, WPARAM, LPARAM) -> std::optional<LRESULT> { return HTCAPTION; });
        MSG message{.hwnd = m_window, .message = WM_NCHITTEST};
        qintptr result = 0;
        QVERIFY(QAbstractEventDispatcher::instance()->filterNativeEvent("windows_generic_MSG", &message, &result));
        QCOMPARE(result, qintptr(HTCAPTION));
    }

    void untilTheOwnerIsGone()
    {
        int calls = 0;
        auto owner = std::make_unique<QObject>();
        win::onMessage(WM_APP, owner.get(), [&](HWND, WPARAM, LPARAM) -> std::optional<LRESULT> {
            ++calls;
            return std::nullopt;
        });
        MSG message{.hwnd = m_window, .message = WM_APP};
        QVERIFY(!QAbstractEventDispatcher::instance()->filterNativeEvent("windows_generic_MSG", &message, nullptr));
        QCOMPARE(calls, 1);
        owner.reset();
        QVERIFY(!QAbstractEventDispatcher::instance()->filterNativeEvent("windows_generic_MSG", &message, nullptr));
        QCOMPARE(calls, 1);
    }

private:
    HWND m_window = nullptr;
};

YASB_TEST(TestWindowMessages)
#include "tst_window_messages.moc"
