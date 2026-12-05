#include "SystemOverride.h"
#include "ui/CustomModal.h"
#include "Globals.h"
#include "HostsBlocker.h"
#include "TaskSchedulerSetup.h"
#include "include/DatabaseManager.h"
#include "include/StringUtils.h"
#include <chrono>
#include <ctime>
#include <cwchar>
#include <iomanip>
#include <sstream>
#include <wininet.h>
#include "ui/Dpi.h"
#include "ui/Form.h"
#include "ui/Palette.h"
#include "DesktopUtils.h"
using RHC::UI::Dpi;
using RHC::UI::Theme;
using RHC::UI::UINode;
namespace Form = RHC::UI::Form;
namespace Palette = RHC::UI::Palette;

namespace RHC {
    namespace SystemOverride {
        HWND hwnd = NULL; HWND hCombo = NULL; HWND hStatusText = NULL; HWND hBtnPause = NULL; HWND hBtnUninstall = NULL;
        static UINode* g_root = NULL;

        long long GetNetworkTimeMs() {
            if (g_PreviewMode) return 0; // the preview draws offline
            HMODULE hWinInet = LoadLibraryA("wininet.dll");
            if (!hWinInet) return 0;
            typedef PVOID(WINAPI *IOpenA)(LPCSTR, DWORD, LPCSTR, LPCSTR, DWORD);
            typedef PVOID(WINAPI *IOpenUrlA)(PVOID, LPCSTR, LPCSTR, DWORD, DWORD, PVOID);
            typedef BOOL(WINAPI *IQueryInfoA)(PVOID, DWORD, LPVOID, LPDWORD, LPDWORD);
            typedef BOOL(WINAPI *IClose)(PVOID);

            IOpenA pInternetOpenA = (IOpenA)GetProcAddress(hWinInet, "InternetOpenA");
            IOpenUrlA pInternetOpenUrlA = (IOpenUrlA)GetProcAddress(hWinInet, "InternetOpenUrlA");
            IQueryInfoA pHttpQueryInfoA = (IQueryInfoA)GetProcAddress(hWinInet, "HttpQueryInfoA");
            IClose pInternetCloseHandle = (IClose)GetProcAddress(hWinInet, "InternetCloseHandle");

            long long netTimeMs = 0;
            if (pInternetOpenA && pInternetOpenUrlA && pHttpQueryInfoA && pInternetCloseHandle) {
                PVOID hInt = pInternetOpenA("RHC_Agent", 1, NULL, NULL, 0);
                if (hInt) {
                    PVOID hUrl = pInternetOpenUrlA(hInt, "https://google.com", NULL, 0, 0x80000000 | 0x04000000, 0);
                    if (hUrl) {
                        SYSTEMTIME st; DWORD size = sizeof(st); DWORD index = 0;
                        if (pHttpQueryInfoA(hUrl, 0x40000015, &st, &size, &index)) {
                            FILETIME ft; SystemTimeToFileTime(&st, &ft);
                            ULARGE_INTEGER ull; ull.LowPart = ft.dwLowDateTime; ull.HighPart = ft.dwHighDateTime;
                            netTimeMs = (ull.QuadPart - 116444736000000000ULL) / 10000ULL;
                        }
                        pInternetCloseHandle(hUrl);
                    }
                    pInternetCloseHandle(hInt);
                }
            }
            FreeLibrary(hWinInet);
            return netTimeMs;
        }

        long long GetTimeMs() {
            long long localTime = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            long long netTime = GetNetworkTimeMs();
            long long currentTime = (netTime > 1600000000000LL) ? netTime : localTime;

            RHC::DatabaseManager db("rhc_state.db");
            long long lastKnown = std::stoll(db.getString("LAST_KNOWN_TIME", "0"));

            if (lastKnown == 0) {
                db.putString("LAST_KNOWN_TIME", std::to_string(currentTime));
                return currentTime;
            }

            if (currentTime < lastKnown) {
                currentTime = lastKnown + 1000; 
            } else if (netTime == 0 && (currentTime - lastKnown) > (24LL * 3600LL * 1000LL)) {
                currentTime = lastKnown + (24LL * 3600LL * 1000LL); 
            }

            db.putString("LAST_KNOWN_TIME", std::to_string(currentTime));
            return currentTime;
        }

        static void SetStatus(const std::wstring& text, Form::TextTag tag) {
            SetWindowLongPtrW(hStatusText, GWLP_USERDATA, tag);
            SetWindowTextW(hStatusText, text.c_str());
            InvalidateRect(hStatusText, NULL, TRUE);
        }

        void UpdateUI() {
            RHC::DatabaseManager db("rhc_state.db");
            long long unlockTime = std::stoll(db.getString("OVERRIDE_UNLOCK_TIME", "0"));
            std::string type = db.getString("OVERRIDE_TYPE", "");
            std::wstring what = type == "UNINSTALL" ? L"Uninstall" : L"Pause";
            long long now = GetTimeMs();
            SetWindowTextW(hBtnPause, L"Schedule pause"); SetWindowTextW(hBtnUninstall, L"Schedule uninstall");

            if (unlockTime > now) {
                // "Wed 9 Dec at 7:50 am"
                time_t timeT = unlockTime / 1000; tm* t = std::localtime(&timeT);
                wchar_t day[32] = {0}, when[64] = {0};
                wcsftime(day, 32, L"%a %d %b", t);
                if (day[4] == L'0') wmemmove(day + 4, day + 5, wcslen(day + 4));
                int hour12 = t->tm_hour % 12 == 0 ? 12 : t->tm_hour % 12;
                swprintf(when, 64, L"%ls at %d:%02d %ls", day, hour12, t->tm_min, t->tm_hour < 12 ? L"am" : L"pm");
                SetStatus(what + L" is scheduled. It unlocks " + when + L".", Form::TEXT);
                EnableWindow(hBtnPause, FALSE); EnableWindow(hBtnUninstall, FALSE); EnableWindow(hCombo, FALSE);
            } else if (unlockTime > 0 && now >= unlockTime) {
                SetStatus(what + L" is unlocked. You can do it now.", Form::ACCENT);
                EnableWindow(hCombo, FALSE);
                if (type == "PAUSE") { SetWindowTextW(hBtnPause, L"Pause now"); EnableWindow(hBtnPause, TRUE); EnableWindow(hBtnUninstall, FALSE); }
                else { SetWindowTextW(hBtnUninstall, L"Uninstall now"); EnableWindow(hBtnUninstall, TRUE); EnableWindow(hBtnPause, FALSE); }
            } else {
                SetStatus(L"Nothing is scheduled.", Form::MUTED);
                EnableWindow(hBtnPause, TRUE); EnableWindow(hBtnUninstall, TRUE); EnableWindow(hCombo, TRUE);
            }
        }

        void ExitCleanly() {
            Shell_NotifyIconW(NIM_DELETE, &nid);
            ExitProcess(0);
        }

        void ExecuteUninstall() {
            RHC::HostsBlocker::SyncHostsFile(std::vector<std::string>());
            RHC::TaskScheduler::RemoveTask();
            HKEY hKey;
            if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
                RegDeleteValueA(hKey, "RHC_Core"); RegDeleteValueA(hKey, "Sync_Service_Host"); RegCloseKey(hKey);
            }

            char path[MAX_PATH]; GetModuleFileNameA(NULL, path, MAX_PATH);
            std::string exePath(path);

            // Get directory containing the executable to resolve the absolute install dir
            size_t pos = exePath.find_last_of("\\/");
            std::string dir = (pos != std::string::npos) ? exePath.substr(0, pos + 1) : "";
            if (!dir.empty() && (dir.back() == '\\' || dir.back() == '/')) dir.pop_back();

            // Stop and remove the guardian service, its Add/Remove Programs
            // entry, and the whole install directory (exe, service exe, db,
            // icon, generated uninstall.exe) - not just the two files the
            // old flow deleted. This process already runs elevated
            // (app.manifest requests requireAdministrator), so no extra
            // "runas" prompt is needed here; the delay before this point is
            // what makes the exit legitimate, not a UAC gate.
            std::string cmd =
                "/c sc stop RHCGuardian & sc delete RHCGuardian"
                " & reg delete \"HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\RHC Momentum Shield\" /f"
                " & del \"%USERPROFILE%\\Desktop\\RHC Momentum Shield.lnk\""
                " & del \"%APPDATA%\\Microsoft\\Windows\\Start Menu\\Programs\\RHC Momentum Shield.lnk\""
                " & ping 127.0.0.1 -n 3 > nul"
                " & rmdir /s /q \"" + dir + "\"";
            ShellExecuteA(NULL, "open", "cmd.exe", cmd.c_str(), NULL, SW_HIDE); ExitCleanly();
        }

        void ScheduleOrExecute(const std::string& type) {
            RHC::DatabaseManager db("rhc_state.db");
            long long unlockTime = std::stoll(db.getString("OVERRIDE_UNLOCK_TIME", "0"));
            long long now = GetTimeMs();

            if (unlockTime > 0 && now >= unlockTime) {
                if (type == "UNINSTALL") ExecuteUninstall();
                if (type == "PAUSE") { db.putString("OVERRIDE_IS_PAUSED", "TRUE"); RHC::UI::CustomModal::Show(hwnd, L"Paused", L"RHC is paused. Open it again to turn protection back on."); ExitCleanly(); }
            } else {
                int sel = SendMessage(hCombo, CB_GETCURSEL, 0, 0); int days = 3;
                if (sel == 1) days = 5; else if (sel == 2) days = 7; else if (sel == 3) days = 14;
                int minDays = db.getInt("OVERRIDE_MIN_DAYS", 0);
                if (days < minDays) { RHC::UI::CustomModal::Show(hwnd, L"Error", L"The wait can't be shorter than the one you picked before."); return; }
                long long newUnlock = now + (days * 24LL * 60LL * 60LL * 1000LL);
                db.putString("OVERRIDE_UNLOCK_TIME", std::to_string(newUnlock)); db.putString("OVERRIDE_TYPE", type); db.putInt("OVERRIDE_MIN_DAYS", days);
                UpdateUI();
            }
        }

        LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            LRESULT handled = 0;
            if (Form::HandleMessage(hwnd, g_root, uMsg, wParam, lParam, handled)) return handled;
            switch (uMsg) {
                case WM_CREATE: {
                    HWND title = Form::Text(hwnd, L"System Override", Form::TitleFont(), Form::TEXT);
                    HWND desc = Form::Text(hwnd, L"Pause or uninstall RHC after a waiting period. Once it's set, the wait can't be made shorter.", Form::BodyFont(), Form::MUTED);
                    hStatusText = Form::Text(hwnd, L"", Form::BodyFont(), Form::MUTED);
                    HWND lblDelay = Form::Text(hwnd, L"WAIT", Form::CapsFont(), Form::MUTED);
                    hCombo = Form::Combo(hwnd, 3);
                    for (const wchar_t* item : { L"3 days", L"5 days", L"1 week", L"2 weeks" }) SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)item);
                    SendMessageW(hCombo, CB_SETCURSEL, 0, 0);
                    hBtnPause = Form::Button(hwnd, L"Schedule pause", 1, Theme::Secondary());
                    hBtnUninstall = Form::Button(hwnd, L"Schedule uninstall", 2, Theme::Danger());

                    std::string fieldH = "height: " + std::to_string(Form::FIELD_H) + "px;";
                    UINode* card = Form::Card(g_root);
                    Form::Add(card, title, "height: 26px;");
                    Form::Add(card, desc, "height: 40px; margin-top: 6px;");
                    Form::Add(card, hStatusText, "height: 20px; margin-top: 14px;");
                    Form::Add(card, lblDelay, "height: 16px; margin-top: 20px;");
                    Form::Add(card, hCombo, fieldH + " margin-top: 6px;");
                    UINode* buttons = Form::Add(card, NULL, "height: 38px; flex-direction: row; align-items: stretch; margin-top: 18px;");
                    Form::Add(buttons, hBtnPause, "flex-grow: 1; height: 38px; margin-right: 10px;");
                    Form::Add(buttons, hBtnUninstall, "flex-grow: 1; height: 38px;");
                    Form::Fit(hwnd, g_root, card, 420);
                    UpdateUI(); return 0;
                }
                case WM_COMMAND:
                    if (HIWORD(wParam) == BN_CLICKED) {
                        if (LOWORD(wParam) == 1) ScheduleOrExecute("PAUSE");
                        if (LOWORD(wParam) == 2) ScheduleOrExecute("UNINSTALL");
                    }
                    return 0;
                case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
            }
            return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        }

        void Initialize(HINSTANCE hInstance) {
            WNDCLASSW wc = {0}; wc.lpfnWndProc = WndProc; wc.hInstance = hInstance; wc.lpszClassName = L"RHC_Override";
            wc.hbrBackground = CreateSolidBrush(Palette::Bg); wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON)); RegisterClassW(&wc);
            // Sized to fit its card in WM_CREATE
            hwnd = CreateWindowExW(0, L"RHC_Override", L"System Override", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                                   CW_USEDEFAULT, CW_USEDEFAULT, Dpi::Scale(420), Dpi::Scale(300), NULL, NULL, hInstance, NULL);
            RHC::Utils::ApplyDarkTitleBar(hwnd);
        }
        void Show() { UpdateUI(); ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
        HWND GetWindowHandle() { return hwnd; }
    }
}
