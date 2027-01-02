#include "win/system/type_text.h"

#include "win/windows.h"

#include <QDebug>

#include <vector>

void win::typeText(const QString &text)
{
    std::vector<INPUT> inputs;
    for (const QChar letter : text) {
        if (letter == u'\r')
            continue;
        INPUT input{.type = INPUT_KEYBOARD};
        // An emoji consists of two UTF-16 units, and Windows combines them again
        if (letter == u'\n') {
            input.ki.wVk = VK_RETURN;
        } else {
            input.ki.wScan = letter.unicode();
            input.ki.dwFlags = KEYEVENTF_UNICODE;
        }
        inputs.push_back(input);
        input.ki.dwFlags |= KEYEVENTF_KEYUP;
        inputs.push_back(input);
    }
    if (!inputs.empty() && SendInput(UINT(inputs.size()), inputs.data(), sizeof(INPUT)) != inputs.size())
        qWarning().noquote() << "Could not type a text -" << errorText();
}
