#pragma once
#include <windows.h>

namespace RHC {
    namespace TrayUI {
        LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
        // Puts the icon in the tray and keeps it there: it retries until the taskbar exists (at
        // logon the app can start before Explorer has one) and adds it again when Explorer restarts
        void InstallTrayIcon(HINSTANCE hInstance);
    }
}
