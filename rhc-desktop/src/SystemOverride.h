#pragma once
#include <windows.h>

namespace RHC {
    namespace SystemOverride {
        void Initialize(HINSTANCE hInstance);
        void Show();
        void UpdateUI(); // shows what's scheduled and enables the buttons to match
        HWND GetWindowHandle();
    }
}
