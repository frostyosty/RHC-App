#pragma once
#include <string>
#include <windows.h>

namespace RHC {
    namespace UIAScanner {
        struct Scan {
            std::string text; // the window title and every element's name
            std::string url;  // the address in the browser's address bar, "" when it has none
            std::string addressText; // whatever the address bar holds, a search being typed included
            // The address bar has the keyboard: what it holds is being typed, or is the browser's
            // inline completion ("y" fills in youtube.com), not the page on screen
            bool addressFocused = false;
        };
        Scan ScanWindow(HWND hwnd);
    }
}
