#pragma once

#include "services/systray/tray_source.h"

// Uses YASBTrayHook.dll in Explorer, which sends all messages of the taskbar through a pipe. The source code of the DLL
// is in the hook folder.
class TrayHook : public TraySource
{
    Q_OBJECT

public:
    TrayHook();
    ~TrayHook() override;

    // Whether there is a DLL for this PC. The reason is logged if there is none.
    static bool isSupported();

    void stop() override;

protected:
    void run() override;

private:
    // Returns false if YASB is exiting
    bool wait(DWORD milliseconds) const;
    // Loads the DLL into Explorer. The hook keeps it loaded until it has connected to the pipe.
    HHOOK inject(DWORD explorer) const;
    void handle(const QByteArray &message);

    // Set when YASB exits
    const HANDLE m_stop;
};
