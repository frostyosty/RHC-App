#include "NightfallUI.h"
#include "Globals.h"
#include "DesktopUtils.h"
#include "ui/CustomModal.h"
#include "ui/Form.h"
#include "ui/Palette.h"
#include "include/DatabaseManager.h"
#include <cstdio>
#include <cwchar>
#include "ui/Dpi.h"
using RHC::UI::Dpi;
using RHC::UI::Theme;
using RHC::UI::UINode;
namespace Form = RHC::UI::Form;
namespace Palette = RHC::UI::Palette;

namespace RHC {
    namespace NightfallUI {
        HWND hwnd = NULL; HWND hSleepEdit = NULL; HWND hWakeEdit = NULL;
        HWND g_hOverlay = NULL; int g_OverlayMode = 0;
        int g_StillTicks = 0; // flashlight timer ticks since the mouse last moved

        LRESULT CALLBACK OverlayProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            switch(uMsg) {
                case WM_ERASEBKGND: return 1;
                case WM_PAINT: {
                    PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
                    HBRUSH hBrush = CreateSolidBrush(RGB(0,0,0)); FillRect(hdc, &ps.rcPaint, hBrush);
                    DeleteObject(hBrush); EndPaint(hwnd, &ps); return 0;
                }
                case WM_TIMER: {
                    if (g_OverlayMode == 2) {
                        POINT pt; GetCursorPos(&pt);
                        static POINT lastPt = {-1, -1};
                        // After half a second without the mouse moving, look 10 times a second instead of 60,
                        // so a still night doesn't wake the CPU 60 times a second
                        if (pt.x != lastPt.x || pt.y != lastPt.y) {
                            if (g_StillTicks >= 30) SetTimer(hwnd, 1, 16, NULL);
                            g_StillTicks = 0;
                            lastPt = pt;
                            int vx = GetSystemMetrics(SM_XVIRTUALSCREEN); int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
                            int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN); int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
                            
                            HRGN hRgn = CreateRectRgn(vx, vy, vx + vw, vy + vh);
                            // Flashlight Hole Radius = 75px at 100% scale
                            HRGN hHole = CreateEllipticRgn(pt.x - Dpi::Scale(75), pt.y - Dpi::Scale(75), pt.x + Dpi::Scale(75), pt.y + Dpi::Scale(75));
                            CombineRgn(hRgn, hRgn, hHole, RGN_DIFF);
                            SetWindowRgn(hwnd, hRgn, TRUE);
                            DeleteObject(hHole); // hRgn is now owned by the system
                        } else if (g_StillTicks < 30) {
                            g_StillTicks++;
                            if (g_StillTicks == 30) SetTimer(hwnd, 1, 100, NULL);
                        }
                    }
                    return 0;
                }
                case WM_NCHITTEST: return HTCLIENT; // Eat clicks outside the hole
            }
            return DefWindowProcA(hwnd, uMsg, wParam, lParam);
        }

        void UpdateOverlay(int mode, int param) {
            if (!g_hOverlay) return;
            if (g_OverlayMode != mode) {
                g_OverlayMode = mode;
                if (mode == 0) {
                    KillTimer(g_hOverlay, 1); ShowWindow(g_hOverlay, SW_HIDE);
                } else if (mode == 1) {
                    KillTimer(g_hOverlay, 1);
                    SetWindowLong(g_hOverlay, GWL_EXSTYLE, WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT);
                    SetWindowRgn(g_hOverlay, NULL, TRUE);
                    SetWindowPos(g_hOverlay, HWND_TOPMOST, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN), SWP_NOACTIVATE);
                    ShowWindow(g_hOverlay, SW_SHOWNA);
                } else if (mode == 2) {
                    SetWindowLong(g_hOverlay, GWL_EXSTYLE, WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED);
                    SetLayeredWindowAttributes(g_hOverlay, 0, 255, LWA_ALPHA);
                    SetWindowPos(g_hOverlay, HWND_TOPMOST, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN), SWP_NOACTIVATE);
                    g_StillTicks = 0; SetTimer(g_hOverlay, 1, 16, NULL); // 60 FPS Flashlight Tracking
                    ShowWindow(g_hOverlay, SW_SHOWNA);
                }
            }
            if (mode == 1) SetLayeredWindowAttributes(g_hOverlay, 0, param, LWA_ALPHA);
        }

        // The schedule window: one card with bedtime and wake-up fields
        static UINode* g_root = NULL;

        static bool ParseTime(const wchar_t* text, int& minutes) {
            int h = -1, m = -1;
            if (swscanf(text, L"%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return false;
            minutes = h * 60 + m;
            return true;
        }

        LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            LRESULT handled = 0;
            if (Form::HandleMessage(hwnd, g_root, uMsg, wParam, lParam, handled)) return handled;
            switch (uMsg) {
                case WM_CREATE: {
                    HWND title = Form::Text(hwnd, L"Nightfall", Form::TitleFont(), Form::TEXT);
                    HWND desc = Form::Text(hwnd, L"At bedtime the screen goes dark, with a small light around the mouse, until you wake up. It fades in over the last 5 minutes.", Form::BodyFont(), Form::MUTED);
                    HWND lblSleep = Form::Text(hwnd, L"BEDTIME", Form::CapsFont(), Form::MUTED);
                    HWND lblWake = Form::Text(hwnd, L"WAKE UP", Form::CapsFont(), Form::MUTED);
                    hSleepEdit = Form::Edit(hwnd, L"22:30", L"22:30");
                    hWakeEdit = Form::Edit(hwnd, L"06:00", L"06:00");
                    HWND hint = Form::Text(hwnd, L"24-hour time, like 22:30", Form::SmallFont(), Form::MUTED);
                    HWND lock = Form::Button(hwnd, L"Lock schedule", 1, Theme::Primary());

                    RHC::DatabaseManager db("rhc_state.db");
                    int nStart = db.getInt("NIGHTFALL_START", -1); int nEnd = db.getInt("NIGHTFALL_END", -1);
                    wchar_t buf[16];
                    if (nStart != -1) { swprintf(buf, 16, L"%02d:%02d", nStart / 60, nStart % 60); SetWindowTextW(hSleepEdit, buf); }
                    if (nEnd != -1) { swprintf(buf, 16, L"%02d:%02d", nEnd / 60, nEnd % 60); SetWindowTextW(hWakeEdit, buf); }

                    std::string fieldH = "height: " + std::to_string(Form::FIELD_H) + "px;";
                    UINode* card = Form::Card(g_root);
                    Form::Add(card, title, "height: 26px;");
                    Form::Add(card, desc, "height: 60px; margin-top: 6px;");
                    UINode* times = Form::Add(card, NULL, "height: 56px; flex-direction: row; align-items: stretch; margin-top: 16px;");
                    UINode* sleepCol = Form::Add(times, NULL, "flex-grow: 1; height: 56px; flex-direction: column; margin-right: 12px;");
                    Form::Add(sleepCol, lblSleep, "height: 16px; margin-bottom: 6px;");
                    Form::Field(sleepCol, hSleepEdit, fieldH);
                    UINode* wakeCol = Form::Add(times, NULL, "flex-grow: 1; height: 56px; flex-direction: column;");
                    Form::Add(wakeCol, lblWake, "height: 16px; margin-bottom: 6px;");
                    Form::Field(wakeCol, hWakeEdit, fieldH);
                    Form::Add(card, hint, "height: 18px; margin-top: 8px;");
                    Form::Add(card, lock, "height: 38px; margin-top: 18px;");
                    Form::Fit(hwnd, g_root, card, 380);
                    return 0;
                }
                case WM_COMMAND:
                    if (LOWORD(wParam) == 1 && HIWORD(wParam) == BN_CLICKED) {
                        wchar_t sBuf[16] = {0}, wBuf[16] = {0};
                        GetWindowTextW(hSleepEdit, sBuf, 16); GetWindowTextW(hWakeEdit, wBuf, 16);
                        int start = 0, end = 0;
                        if (ParseTime(sBuf, start) && ParseTime(wBuf, end) && start != end) {
                            RHC::DatabaseManager db("rhc_state.db"); db.putInt("NIGHTFALL_START", start); db.putInt("NIGHTFALL_END", end);
                            wchar_t msg[128];
                            swprintf(msg, 128, L"Lights out from %02d:%02d to %02d:%02d every night.", start / 60, start % 60, end / 60, end % 60);
                            RHC::UI::CustomModal::Show(hwnd, L"Nightfall is set", msg); ShowWindow(hwnd, SW_HIDE);
                        } else {
                            RHC::UI::CustomModal::Show(hwnd, L"Check the times", L"Use 24-hour times like 22:30 and 06:00, and make bedtime and wake-up different.");
                        }
                    }
                    return 0;
                case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
            }
            return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        }

        void Initialize(HINSTANCE hInstance) {
            WNDCLASSW wc = {0}; wc.lpfnWndProc = WndProc; wc.hInstance = hInstance; wc.lpszClassName = L"RHC_Nightfall";
            wc.hbrBackground = CreateSolidBrush(Palette::Bg); wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON)); RegisterClassW(&wc);
            // Sized to fit its card in WM_CREATE
            hwnd = CreateWindowExW(0, L"RHC_Nightfall", L"Nightfall Schedule", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                                   CW_USEDEFAULT, CW_USEDEFAULT, Dpi::Scale(380), Dpi::Scale(300), NULL, NULL, hInstance, NULL);
            RHC::Utils::ApplyDarkTitleBar(hwnd);

            WNDCLASSA owc = {0}; owc.lpfnWndProc = OverlayProc; owc.hInstance = hInstance; owc.lpszClassName = "RHC_Overlay"; RegisterClassA(&owc);
            g_hOverlay = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, "RHC_Overlay", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, hInstance, NULL);
        }
        void Show() { ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
        HWND GetWindowHandle() { return hwnd; }
    }
}
