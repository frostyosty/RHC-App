#include "TrayUI.h"
#include "ui/CustomModal.h"
#include "Globals.h"
#include "DashboardUI.h"
#include "include/DatabaseManager.h"
#include "ui/SmoothButton.h"
#include <windows.h>
#include <shellapi.h>
#include <chrono>
#include "ui/Dpi.h"
#include "ui/DoubleBuffer.h"
#include <gdiplus.h>
#include <algorithm>
using RHC::UI::Dpi;

#include "../cloak/SafeModeCloak.h"

namespace RHC {
    namespace TrayUI {
        HWND hBtnSleep = NULL;
        HWND hBtnShutDown = NULL;

        // Timer 1 hides the Red Wall; timer 2 looks after the tray icon
        static const UINT_PTR TRAY_TIMER = 2;
        // Explorer broadcasts this when it (and so the taskbar) starts again, and every icon in
        // the tray has to be added again
        static UINT g_taskbarCreated = 0;
        static bool g_iconShown = false;

        // Adds the icon, or confirms it's still there. False when there's no taskbar to put it in yet
        static bool EnsureTrayIcon() {
            if (g_iconShown && Shell_NotifyIconW(NIM_MODIFY, &nid)) return true;
            // Not there (never added, or Explorer restarted and lost it): drop any half-gone copy and add it
            Shell_NotifyIconW(NIM_DELETE, &nid);
            g_iconShown = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
            return g_iconShown;
        }

        // Every 3 s until the icon is in, then every 30 s to put it back if it went missing
        static void ScheduleTrayCheck() {
            SetTimer(nid.hWnd, TRAY_TIMER, g_iconShown ? 30000 : 3000, NULL);
        }

        void InstallTrayIcon(HINSTANCE hInstance) {
            nid.cbSize = sizeof(NOTIFYICONDATAW); nid.hWnd = g_hMainWindow; nid.uID = 1001;
            nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; nid.uCallbackMessage = WM_TRAYICON;
            nid.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON)); wcscpy(nid.szTip, L"RHC Momentum Shield");

            g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
            // The app runs elevated and Explorer doesn't, so Windows drops Explorer's broadcast
            // unless this window lets it in. Looked up at run time: mingw's headers only declare it
            // when built for Windows 7 and later
            typedef BOOL (WINAPI *FilterFn)(HWND, UINT, DWORD, void*);
            if (auto allow = (FilterFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "ChangeWindowMessageFilterEx")) {
                allow(g_hMainWindow, g_taskbarCreated, 1 /* MSGFLT_ALLOW */, NULL);
            }

            EnsureTrayIcon();
            ScheduleTrayCheck();
        }

        static void ShowDashboard() {
            RHC::DashboardUI::UpdateDashboardText();
            ShowWindow(g_hDashboardWindow, SW_RESTORE);
            SetForegroundWindow(g_hDashboardWindow);
        }

        // The Red Wall: a red gradient with the headline, and what set it off in a pill under it.
        // At Nightfall it's night blue and says to go to sleep, over the Sleep / Shut Down buttons.
        static void PaintWall(HDC hdc, const RECT& rect, bool withText) {
            bool isNightfall = (g_RedWallReason.find(L"Nightfall") != std::wstring::npos);
            int w = rect.right - rect.left, h = rect.bottom - rect.top;

            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            Gdiplus::Color top = isNightfall ? Gdiplus::Color(255, 17, 24, 39) : Gdiplus::Color(255, 200, 38, 38);
            Gdiplus::Color bottom = isNightfall ? Gdiplus::Color(255, 3, 7, 18) : Gdiplus::Color(255, 127, 22, 22);
            // One pixel larger than the window: GDI+ wraps the gradient at the brush edge
            Gdiplus::LinearGradientBrush bg(Gdiplus::Rect(rect.left, rect.top - 1, w, h + 2), top, bottom, Gdiplus::LinearGradientModeVertical);
            g.FillRectangle(&bg, rect.left, rect.top, w, h);
            if (!withText) return;

            static HFONT fontIcon = CreateFontW(Dpi::Scale(56), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Emoji");
            static HFONT fontHead = CreateFontW(Dpi::Scale(44), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            static HFONT fontPill = CreateFontW(Dpi::Scale(18), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            static HFONT fontNote = CreateFontW(Dpi::Scale(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

            int cy = rect.top + h / 2;
            SetBkMode(hdc, TRANSPARENT);
            HGDIOBJ oldFont = SelectObject(hdc, fontIcon);

            RECT r = { rect.left, cy - Dpi::Scale(150), rect.right, cy - Dpi::Scale(70) };
            SetTextColor(hdc, RGB(255, 255, 255));
            DrawTextW(hdc, isNightfall ? L"\U0001F319" : L"\U0001F6E1", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, fontHead);
            r = { rect.left, cy - Dpi::Scale(64), rect.right, cy };
            DrawTextW(hdc, isNightfall ? L"Nightfall" : L"Momentum protected", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            std::wstring pill = isNightfall ? L"Go to sleep. Or power off." : g_RedWallReason;
            if (!pill.empty()) {
                SelectObject(hdc, fontPill);
                RECT measure = { 0, 0, 0, 0 };
                DrawTextW(hdc, pill.c_str(), -1, &measure, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
                int pw = std::min<int>(measure.right + Dpi::Scale(40), w - Dpi::Scale(40));
                int ph = Dpi::Scale(40);
                Gdiplus::REAL px = (Gdiplus::REAL)(rect.left + (w - pw) / 2), py = (Gdiplus::REAL)(cy + Dpi::Scale(18));
                Gdiplus::REAL d = (Gdiplus::REAL)ph;
                Gdiplus::GraphicsPath path;
                path.AddArc(px, py, d, d, 90, 180);
                path.AddArc(px + pw - d, py, d, d, 270, 180);
                path.CloseFigure();
                Gdiplus::SolidBrush fill(Gdiplus::Color(70, 0, 0, 0));
                g.FillPath(&fill, &path);
                Gdiplus::Pen edge(Gdiplus::Color(60, 255, 255, 255), 1.0f);
                g.DrawPath(&edge, &path);
                RECT pr = { (LONG)px + Dpi::Scale(20), (LONG)py, (LONG)px + pw - Dpi::Scale(20), (LONG)py + ph };
                DrawTextW(hdc, pill.c_str(), -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }

            if (!isNightfall) {
                SelectObject(hdc, fontNote);
                SetTextColor(hdc, RGB(254, 202, 202));
                r = { rect.left, cy + Dpi::Scale(74), rect.right, cy + Dpi::Scale(104) };
                DrawTextW(hdc, L"Hold the line. This screen closes by itself in a moment.", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            SelectObject(hdc, oldFont);
        }

        LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            if (g_taskbarCreated != 0 && uMsg == g_taskbarCreated) {
                g_iconShown = false;
                EnsureTrayIcon();
                ScheduleTrayCheck();
                return 0;
            }
            switch (uMsg) {
                case WM_RHC_SHOW_DASHBOARD:
                    EnsureTrayIcon();
                    ScheduleTrayCheck();
                    if (wParam == 1) ShowDashboard();
                    return 0;
                case WM_CREATE: {
                    hBtnSleep = CreateWindowExW(0, L"BUTTON", L"Sleep PC", WS_CHILD, 0, 0, Dpi::Scale(150), Dpi::Scale(40), hwnd, (HMENU)(UINT_PTR)ID_BTN_NIGHT_SLEEP, NULL, NULL);
                    hBtnShutDown = CreateWindowExW(0, L"BUTTON", L"Shut Down", WS_CHILD, 0, 0, Dpi::Scale(150), Dpi::Scale(40), hwnd, (HMENU)(UINT_PTR)ID_BTN_NIGHT_SHUTDOWN, NULL, NULL);
                    RHC::UI::SmoothButton::Attach(hBtnSleep);
                    RHC::UI::SmoothButton::Attach(hBtnShutDown);
                    return 0;
                }
                case WM_QUERYENDSESSION: 
                    RHC::CloakEngine::EngageDeadMansSwitch(); 
                    return TRUE;
                case WM_TIMER: 
                    if (wParam == 1) { 
                        KillTimer(hwnd, 1); 
                        ShowWindow(hwnd, SW_HIDE); 
                    } 
                    if (wParam == TRAY_TIMER) {
                        bool wasShown = g_iconShown;
                        EnsureTrayIcon();
                        if (g_iconShown != wasShown) ScheduleTrayCheck();
                    }
                    return 0;
                case WM_POWERBROADCAST:
                    if (wParam == PBT_APMSUSPEND) {
                        g_SystemIsSleeping = true;
                    } else if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
                        g_SystemIsSleeping = false;
                    }
                    return TRUE;
                case WM_TRAYICON:
                    if (lParam == WM_LBUTTONDBLCLK) { 
                        ShowDashboard();
                    } 
                    else if (lParam == WM_RBUTTONUP) { 
                        POINT pt; GetCursorPos(&pt); 
                        HMENU hMenu = CreatePopupMenu(); 
                        AppendMenuW(hMenu, MF_STRING, ID_TRAY_OPEN, L"Open Dashboard");
                        if (GetAsyncKeyState(VK_SHIFT) & 0x8000) {
                            AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL); 
                            
                            RHC::DatabaseManager db("rhc_state.db");
                            std::string unlockStr = db.getString("EXIT_UNLOCK_TIME", "0");
                            long long unlockTime = unlockStr.empty() ? 0 : std::stoll(unlockStr);
                            long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                            
                            if (unlockTime == 0) {
                                AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, L"Exit Dev (Initiate 6-Hour Delay)");
                            } else if (now < unlockTime) {
                                long long diffMs = unlockTime - now;
                                long long hours = diffMs / 3600000;
                                long long mins = (diffMs % 3600000) / 60000;
                                long long secs = (diffMs % 60000) / 1000;
                                wchar_t buf[256];
                                swprintf_s(buf, L"Exit Dev Locked (Pending: %lldh %lldm %llds)", hours, mins, secs);
                                AppendMenuW(hMenu, MF_GRAYED | MF_STRING, ID_TRAY_EXIT, buf);
                            } else {
                                AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, L"Exit Dev Shield (Ready)");
                            }
                        } 
                        SetForegroundWindow(hwnd); 
                        TrackPopupMenu(hMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, NULL); 
                        DestroyMenu(hMenu); 
                    } 
                    return 0;
                case WM_COMMAND: {
                    int id = LOWORD(wParam);
                    if (id == ID_TRAY_OPEN) ShowDashboard();

                    if (id == ID_TRAY_EXIT) { 
                        RHC::DatabaseManager db("rhc_state.db");
                        std::string unlockStr = db.getString("EXIT_UNLOCK_TIME", "0");
                        long long unlockTime = unlockStr.empty() ? 0 : std::stoll(unlockStr);
                        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                        
                        if (unlockTime == 0) {
                            long long targetTime = now + (6LL * 60LL * 60LL * 1000LL); 
                            db.putString("EXIT_UNLOCK_TIME", std::to_string(targetTime));
                            RHC::UI::CustomModal::Show(hwnd, L"Delay Initiated", L"6-Hour exit delay started! You can close the shield once the delay expires.");
                        } else if (now >= unlockTime) {
                            db.putString("EXIT_UNLOCK_TIME", "0");
                            Shell_NotifyIconW(NIM_DELETE, &nid); 
                            PostQuitMessage(0); 
                        } else {
                            RHC::UI::CustomModal::Show(hwnd, L"Access Denied", L"Bypass locked. Please wait for the 6-hour delay to expire.");
                        }
                    }
                    
                    if (id == ID_BTN_NIGHT_SLEEP) {
                        typedef BOOLEAN (WINAPI *PSetSuspendState)(BOOLEAN, BOOLEAN, BOOLEAN);
                        HMODULE hPowrProf = LoadLibraryA("PowrProf.dll");
                        if (hPowrProf) {
                            PSetSuspendState pSetSuspendState = (PSetSuspendState)GetProcAddress(hPowrProf, "SetSuspendState");
                            if (pSetSuspendState) {
                                pSetSuspendState(FALSE, FALSE, FALSE); 
                            }
                            FreeLibrary(hPowrProf);
                        }
                    }
                    if (id == ID_BTN_NIGHT_SHUTDOWN) {
                        HANDLE hToken; TOKEN_PRIVILEGES tkp;
                        OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken);
                        LookupPrivilegeValue(NULL, SE_SHUTDOWN_NAME, &tkp.Privileges[0].Luid);
                        tkp.PrivilegeCount = 1; tkp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
                        AdjustTokenPrivileges(hToken, FALSE, &tkp, 0, (PTOKEN_PRIVILEGES)NULL, 0);
                        ExitWindowsEx(EWX_SHUTDOWN | EWX_FORCE, SHTDN_REASON_MAJOR_OTHER);
                    }
                    return 0;
                }
                case WM_ERASEBKGND:
                    return 1; // WM_PAINT fills everything
                case WM_PRINTCLIENT: {
                    // SmoothButton asks for this to paint behind its rounded corners
                    RECT rect; GetClientRect(hwnd, &rect);
                    PaintWall((HDC)wParam, rect, false);
                    return 0;
                }
                case WM_PAINT: {
                    PAINTSTRUCT ps;
                    HDC hdcPaint = BeginPaint(hwnd, &ps);
                    RECT rect;
                    GetClientRect(hwnd, &rect);
                    {
                        RHC::UI::DoubleBuffer buffer(hdcPaint, &rect);
                        PaintWall(buffer.getDC(), rect, true);
                    }

                    bool isNightfall = (g_RedWallReason.find(L"Nightfall") != std::wstring::npos);
                    if (isNightfall) {
                        int midX = rect.right / 2;
                        int top = rect.bottom / 2 + Dpi::Scale(110);
                        SetWindowPos(hBtnSleep, NULL, midX - Dpi::Scale(160), top, Dpi::Scale(150), Dpi::Scale(40), SWP_NOZORDER);
                        SetWindowPos(hBtnShutDown, NULL, midX + Dpi::Scale(10), top, Dpi::Scale(150), Dpi::Scale(40), SWP_NOZORDER);
                    }
                    ShowWindow(hBtnSleep, isNightfall ? SW_SHOW : SW_HIDE);
                    ShowWindow(hBtnShutDown, isNightfall ? SW_SHOW : SW_HIDE);
                    EndPaint(hwnd, &ps);
                    return 0;
                }
                case WM_CLOSE: 
                    ShowWindow(hwnd, SW_HIDE); 
                    return 0;
                case WM_DESTROY: 
                    Shell_NotifyIconW(NIM_DELETE, &nid); 
                    PostQuitMessage(0); 
                    return 0;
            }
            return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        }
    }
}
