#pragma once
#include <windows.h>

namespace RHC {
    namespace SystemOverride {
        void Initialize(HINSTANCE hInstance);
        void Show();
        void UpdateUI(); // shows what's scheduled and enables the buttons to match
        HWND GetWindowHandle();
        // The time from an HTTP Date header online, or 0 when offline
        long long GetNetworkTimeMs();
        // Now, checked online, and never earlier than the last time it was asked (ms since the epoch)
        long long GetTimeMs();
    }
}
