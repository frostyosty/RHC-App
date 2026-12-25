#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#ifdef RHC_PREVIEW
#include <gdiplus.h>
#endif
#include <chrono>
#include <thread>
#include <vector>
#include <map>

// --- Modular Headers ---
#include "Globals.h"
#include "DesktopUtils.h"
#include "Guardian.h"
#include "DashboardUI.h"
#include "TrayUI.h"
#include "InstallerUI.h"
#include "ui/SmoothButton.h"
#include "ui/CustomModal.h"
#include "ui/Renderer.h"
#include "include/DatabaseManager.h"

// --- Unity Build Includes ---
#include "UIAScanner.h"
#include "HostsBlocker.h"
#include "SystemOverride.h"
#include "CrashReporter.h"
#include "NightfallUI.h"
#include "TaskSchedulerSetup.h"
#include "BlockPauses.h"
#include "ui/Dpi.h"
#include "ui/Palette.h"

// ==========================================
// GLOBAL VARIABLE DEFINITIONS
// ==========================================
HWND g_hMainWindow = NULL; 
HWND g_hDashboardWindow = NULL; 
HWND g_hMomentumText = NULL;

HWND g_hComboAppBlock = NULL;
HWND g_hEditAppTime = NULL;
HWND g_hEditWebBlock = NULL;
HWND g_hEditWebTime = NULL;

HWND g_hListBlocks = NULL;
HWND g_hListEarned = NULL; 
HWND g_hListSpent = NULL;

HWND g_hComboPhysical = NULL;
HWND g_hComboMental = NULL;
HWND g_hComboChores = NULL;
HWND g_hComboWork = NULL;

HWND g_hHoveredBtn = NULL; 
HWND g_hPressedBtn = NULL; 

std::wstring g_RedWallReason = L"";
NOTIFYICONDATAW nid = {};
HFONT g_hFontTitle, g_hFontNormal, g_hFontEmoji, g_hFontSmall, g_hFontGiant;

std::vector<TaskItem> g_Tasks = {
    {L"🪓 Chop Wood / Yardwork (45m)", 45, "physical"}, {L"🏃 Go for a Run (30m)", 30, "physical"},
    {L"🏋️ Weightlifting / Gym (60m)", 60, "physical"}, {L"🧘 Stretching / Yoga (20m)", 20, "physical"},
    {L"📚 Read a Book (30m)", 30, "mental"}, {L"🧠 Deep Work / Focus (60m)", 60, "work"},
    {L"🗣️ Learn a Language (20m)", 20, "mental"}, {L"🧊 Cold Exposure (10m)", 10, "health"},
    {L"🙏 Meditate / Pray (15m)", 15, "mental"}, {L"🧹 Clean the House (30m)", 30, "chores"},
    {L"🍳 Meal Prep / Cook (45m)", 45, "chores"}, {L"📞 Call Family / Friend (20m)", 20, "work"},
    {L"✍️ Journaling (15m)", 15, "mental"}, {L"🐕 Walk the Dog (30m)", 30, "physical"},
    {L"🛠️ Fix / Build Something (45m)", 45, "chores"}, {L"📖 Study / Homework (60m)", 60, "work"},
    {L"📅 Plan the Week (20m)", 20, "work"}, {L"💧 Hydrate & Reset (5m)", 5, "health"},
    {L"🎨 Creative Work (Art/Music) (45m)", 45, "work"}, {L"💤 Deep Nap / NSDR (20m)", 20, "health"}
};
std::map<std::string, std::vector<TaskItem>> g_CategorizedTasks;

static void BuildTaskCategories() {
    for (const auto& t : g_Tasks) {
        if (t.category == "physical" || t.category == "health") g_CategorizedTasks["Physical"].push_back(t);
        else if (t.category == "mental") g_CategorizedTasks["Mental"].push_back(t);
        else if (t.category == "chores") g_CategorizedTasks["Chores"].push_back(t);
        else g_CategorizedTasks["Work"].push_back(t);
    }
}

static void RegisterWindowClasses(HINSTANCE hInstance) {
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = RHC::TrayUI::WindowProc; wc.hInstance = hInstance; wc.lpszClassName = L"RHC_Native_UI";
    wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON)); RegisterClassW(&wc);

    WNDCLASSW dwc = {0};
    dwc.lpfnWndProc = RHC::DashboardUI::DashboardProc; dwc.hInstance = hInstance; dwc.lpszClassName = L"RHC_Dashboard";
    dwc.hbrBackground = CreateSolidBrush(RHC::UI::Palette::Bg); dwc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON)); RegisterClassW(&dwc);
}

static HWND CreateMainWindows(HINSTANCE hInstance) {
    g_hMainWindow = CreateWindowExW(WS_EX_TOPMOST, L"RHC_Native_UI", L"RHC Red Wall", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, RHC::UI::Dpi::Scale(800), RHC::UI::Dpi::Scale(600), NULL, NULL, hInstance, NULL);
    g_hDashboardWindow = CreateWindowExW(0, L"RHC_Dashboard", L"Momentum Core", (WS_OVERLAPPEDWINDOW ^ WS_THICKFRAME ^ WS_MAXIMIZEBOX) | WS_VSCROLL | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, RHC::UI::Dpi::Scale(800), RHC::UI::Dpi::Scale(900), NULL, NULL, hInstance, NULL);
    RHC::Utils::ApplyDarkTitleBar(g_hMainWindow);
    RHC::Utils::ApplyDarkTitleBar(g_hDashboardWindow);
    return g_hDashboardWindow;
}

// --preview <folder>: draws the dashboard and the Red Wall with sample data into
// PNGs in <folder>, then exits. It never installs, registers startup, touches the
// hosts file or starts the Guardian, and its database is a throwaway one in
// %TEMP%, so it is safe to run on a dev machine to see the UI.
// Only preview.bat's build has it (RHC_PREVIEW): the released exe has no code that
// captures windows to image files, which antivirus scoring counts as spyware-like.
#ifdef RHC_PREVIEW
static bool SaveWindowPng(HWND hwnd, const std::wstring& path) {
    RECT rc; GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    PrintWindow(hwnd, mem, 2 /* PW_RENDERFULLCONTENT */);
    SelectObject(mem, old);

    bool ok = false;
    {
        Gdiplus::Bitmap image(bmp, NULL);
        UINT num = 0, size = 0;
        Gdiplus::GetImageEncodersSize(&num, &size);
        std::vector<BYTE> buf(size);
        auto* encoders = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
        Gdiplus::GetImageEncoders(num, size, encoders);
        for (UINT i = 0; i < num; i++) {
            if (wcscmp(encoders[i].MimeType, L"image/png") == 0) {
                ok = image.Save(path.c_str(), &encoders[i].Clsid, NULL) == Gdiplus::Ok;
                break;
            }
        }
    }
    DeleteObject(bmp); DeleteDC(mem); ReleaseDC(NULL, screen);
    return ok;
}

static void PumpFor(int ms) {
    DWORD until = GetTickCount() + ms;
    MSG msg;
    while ((int)(until - GetTickCount()) > 0) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        Sleep(10);
    }
}

static int RunPreview(HINSTANCE hInstance, std::wstring outDir) {
    g_PreviewMode = true;
    if (outDir.empty()) outDir = L".";
    wchar_t full[MAX_PATH]; GetFullPathNameW(outDir.c_str(), MAX_PATH, full, NULL); outDir = full;
    CreateDirectoryW(outDir.c_str(), NULL);

    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    std::wstring work = std::wstring(tmp) + L"rhc_preview";
    CreateDirectoryW(work.c_str(), NULL);
    SetCurrentDirectoryW(work.c_str());
    DeleteFileW(L"rhc_state.db");
    {
        RHC::DatabaseManager db("rhc_state.db");
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        std::string t = std::to_string(now - 20 * 60000);
        db.putString("BLOCKLIST_EXE", "steam.exe|Nov 20|3|None,discord.exe|Nov 22|1|18:00-19:00");
        db.putString("BLOCKLIST_WEB", "youtube.com|Nov 18|12|None,reddit.com|Nov 18|4|None");
        db.putString("PENDING_DELETIONS", "discord.exe|" + std::to_string(now + 50LL * 3600000LL));
        db.putString("REDIRECTS", "youtube.com|https://freecodecamp.org");
        db.putString("BLOCK_PAUSES", "steam.exe|" + std::to_string(now + 30LL * 3600000LL) + "|" + std::to_string(now + 33LL * 3600000LL) +
                                     ",steam.exe|" + std::to_string(now + 54LL * 3600000LL) + "|" + std::to_string(now + 56LL * 3600000LL));
        db.putString("MOMENTUM_EARNED_TODAY", "youtube.com|18|" + t + ",steam.exe|14|" + t);
        db.putString("MOMENTUM_SPENT_TODAY", "Go for a Run (30m)|30|" + t);
        db.putInt("SLEEP_MOMENTUM_BONUS", 45);
        db.putString("RECENT_TASKS", "🏃 Go for a Run (30m)|30,📚 Read a Book (30m)|30");
        db.putInt("FIRST_LAUNCH", 1);
    }

    InitCommonControls();
    RHC::UI::Renderer::Initialize();
    BuildTaskCategories();
    RegisterWindowClasses(hInstance);
    CreateMainWindows(hInstance);

    RHC::DashboardUI::UpdateDashboardText();
    ShowWindow(g_hDashboardWindow, SW_SHOWNOACTIVATE);
    PumpFor(600);
    SaveWindowPng(g_hDashboardWindow, outDir + L"\\dashboard.png");
    SendMessageW(g_hDashboardWindow, WM_VSCROLL, SB_BOTTOM, 0);
    PumpFor(300);
    SaveWindowPng(g_hDashboardWindow, outDir + L"\\dashboard_bottom.png");
    ShowWindow(g_hDashboardWindow, SW_HIDE);

    g_RedWallReason = L"Web Blocked: youtube.com";
    ShowWindow(g_hMainWindow, SW_SHOWNOACTIVATE);
    PumpFor(400);
    SaveWindowPng(g_hMainWindow, outDir + L"\\redwall.png");
    g_RedWallReason = L"Nightfall";
    InvalidateRect(g_hMainWindow, NULL, TRUE);
    PumpFor(300);
    SaveWindowPng(g_hMainWindow, outDir + L"\\nightfall.png");
    ShowWindow(g_hMainWindow, SW_HIDE);

    RHC::NightfallUI::Initialize(hInstance);
    HWND nightfall = RHC::NightfallUI::GetWindowHandle();
    ShowWindow(nightfall, SW_SHOWNOACTIVATE);
    PumpFor(400);
    SaveWindowPng(nightfall, outDir + L"\\nightfall_settings.png");
    ShowWindow(nightfall, SW_HIDE);

    // System Override with nothing scheduled, a pause waiting, and an uninstall that's unlocked
    RHC::SystemOverride::Initialize(hInstance);
    HWND overrideWnd = RHC::SystemOverride::GetWindowHandle();
    ShowWindow(overrideWnd, SW_SHOWNOACTIVATE);
    PumpFor(400);
    SaveWindowPng(overrideWnd, outDir + L"\\override.png");
    {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        RHC::DatabaseManager db("rhc_state.db");
        db.putString("OVERRIDE_UNLOCK_TIME", std::to_string(now + 3LL * 24 * 3600000LL)); db.putString("OVERRIDE_TYPE", "PAUSE");
        RHC::SystemOverride::UpdateUI();
        PumpFor(300);
        SaveWindowPng(overrideWnd, outDir + L"\\override_waiting.png");
        db.putString("OVERRIDE_UNLOCK_TIME", std::to_string(now - 60000LL)); db.putString("OVERRIDE_TYPE", "UNINSTALL");
        RHC::SystemOverride::UpdateUI();
        PumpFor(300);
        SaveWindowPng(overrideWnd, outDir + L"\\override_ready.png");
    }

    // Booking a pause for one block, with two already booked
    RHC::BlockPauses::Initialize(hInstance);
    HWND pauseWnd = RHC::BlockPauses::GetWindowHandle();
    RHC::BlockPauses::Show("steam.exe");
    PumpFor(400);
    SaveWindowPng(pauseWnd, outDir + L"\\block_pause.png");
    DestroyWindow(pauseWnd);

    DestroyWindow(overrideWnd);
    DestroyWindow(nightfall);
    DestroyWindow(g_hMainWindow);
    DestroyWindow(g_hDashboardWindow);
    RHC::UI::Renderer::Shutdown();
    return 0;
}
#endif // RHC_PREVIEW

// ==========================================
// APPLICATION ENTRY POINT
// ==========================================
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // --open: you opened it yourself (the Start menu and desktop shortcuts pass it), so show the
    // dashboard. The scheduled task and the service start it without, in the tray
    bool openDashboard = false;
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv) {
            for (int i = 1; i < argc; i++) {
                if (wcscmp(argv[i], L"--open") == 0) openDashboard = true;
                // The uninstaller's (installer.nsi), once the service is stopped: takes RHC's
                // lines out of the hosts file and does nothing else
                if (wcscmp(argv[i], L"--clear-hosts") == 0) {
                    LocalFree(argv);
                    RHC::HostsBlocker::SyncHostsFile(std::vector<std::string>());
                    return 0;
                }
#ifdef RHC_PREVIEW
                if (wcscmp(argv[i], L"--preview") == 0) {
                    std::wstring out = (i + 1 < argc) ? argv[i + 1] : L".";
                    LocalFree(argv);
                    return RunPreview(hInstance, out);
                }
#endif
            }
            LocalFree(argv);
        }
    }

    // Self-install/uninstall check must run before anything else - in
    // particular before TaskScheduler::EnsureTask() below, which would
    // otherwise register whatever temporary path this exe was launched
    // from (e.g. a Downloads folder) instead of the installed copy.
    if (RHC::InstallerUI::CheckAndInstall(hInstance)) return 0;

    // Single-instance guard. The scheduled task and the service watchdog
    // can both try to launch the GUI around the same moment (e.g. at
    // logon, or right after a kill); without this they'd stack duplicate
    // windows. If one is already up, surface it and exit.
    CreateMutexW(NULL, FALSE, L"Global\\RHCMomentumShieldSingleton");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // The running one checks its tray icon is still there, and with --open shows the dashboard
        // (opening the app is how you reach it when the icon has gone missing). Restoring its
        // window, as this used to, showed the Red Wall
        HWND existing = FindWindowW(L"RHC_Native_UI", NULL);
        if (existing) {
            DWORD pid = 0; GetWindowThreadProcessId(existing, &pid);
            if (openDashboard) AllowSetForegroundWindow(pid);
            PostMessageW(existing, WM_RHC_SHOW_DASHBOARD, openDashboard ? 1 : 0, 0);
        }
        return 0;
    }

    RHC::CrashReporter::Initialize();
    // Register/heal the logon + unlock + wake-from-sleep scheduled task: the
    // app's only autostart (with the service's relaunch). Done after the
    // install check above: by here we're the installed exe, not a temp copy.
    // Idempotent, so re-running each launch self-heals it.
    RHC::TaskScheduler::EnsureTask();
    InitCommonControls();
    RHC::UI::Renderer::Initialize(); 

    // Build the Categorized Map for the dynamic UI
    BuildTaskCategories();
    RegisterWindowClasses(hInstance);
    CreateMainWindows(hInstance);

    RHC::SystemOverride::Initialize(hInstance); RHC::NightfallUI::Initialize(hInstance); RHC::BlockPauses::Initialize(hInstance);

    RHC::TrayUI::InstallTrayIcon(hInstance);

    { 
        RHC::DatabaseManager db("rhc_state.db"); 
        if (db.getInt("FIRST_LAUNCH", 0) == 0) { 
            db.putInt("FIRST_LAUNCH", 1); 
            RHC::DashboardUI::UpdateDashboardText();

            // Aggressively steal foreground window focus on initial install
            ShowWindow(g_hDashboardWindow, SW_RESTORE); 
            SetWindowPos(g_hDashboardWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
            SetWindowPos(g_hDashboardWindow, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
            SetForegroundWindow(g_hDashboardWindow);
            
            // ✅ COMPLIANCE FIX: Use standard FlashWindowEx instead of Thread Hijacking
            FLASHWINFO fwi = {0};
            fwi.cbSize = sizeof(FLASHWINFO);
            fwi.hwnd = g_hDashboardWindow;
            fwi.dwFlags = FLASHW_ALL | FLASHW_TIMERNOFG;
            fwi.uCount = 5;
            fwi.dwTimeout = 0;
            FlashWindowEx(&fwi);
            RHC::UI::CustomModal::Show(g_hDashboardWindow, L"Momentum Core Initialized", L"Welcome to the Momentum Core.");
        } else if (openDashboard) {
            PostMessageW(g_hMainWindow, WM_RHC_SHOW_DASHBOARD, 1, 0);
        }
    }

    std::thread guardian(RHC::GuardianThread); guardian.detach();
    MSG msg = {0};
    while (GetMessage(&msg, NULL, 0, 0)) {
        HWND hActive = GetActiveWindow();
        if (hActive && IsDialogMessageW(hActive, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    RHC::UI::Renderer::Shutdown();
    return 0;
}
