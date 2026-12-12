#include "Guardian.h"
#include "Globals.h"
#include "DesktopUtils.h"
#include "DashboardUI.h"
#include "UIAScanner.h"
#include "SystemOverride.h"
#include "NightfallUI.h"
#include "BlockPauses.h"
#include "include/ShieldRuleEngine.h"
#include "include/DatabaseManager.h"
#include "include/MomentumEngine.h"
#include "include/StringUtils.h"
#include <windows.h>
#include <thread>
#include <chrono>
#include <iostream>

namespace RHC {
    // The taskbar, its tray overflow and the desktop. Their text is other windows' titles
    static bool IsShellWindow(HWND hwnd) {
        wchar_t cls[64] = {0};
        GetClassNameW(hwnd, cls, 64);
        for (const wchar_t* shell : { L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"NotifyIconOverflowWindow",
                                      L"TopLevelWindowForOverflowXamlIsland", L"Progman", L"WorkerW" }) {
            if (lstrcmpiW(cls, shell) == 0) return true;
        }
        return false;
    }

    std::string getRedirect(const std::string& trigger) {
        RHC::DatabaseManager db("rhc_state.db");
        std::string redirects = db.getString("REDIRECTS", "");
        for (const auto& r : RHC::StringUtils::split(redirects, ',')) {
            auto parts = RHC::StringUtils::split(r, '|');
            if (parts.size() == 2 && RHC::StringUtils::toLower(trigger).find(RHC::StringUtils::toLower(parts[0])) != std::string::npos) return parts[1];
        }
        return "";
    }

    void GuardianThread() {
        CoInitializeEx(NULL, COINIT_MULTITHREADED);
        RHC::ShieldRuleEngine ruleEngine;
        { 
            RHC::DatabaseManager db("rhc_state.db"); 
            if (db.getString("OVERRIDE_IS_PAUSED", "") == "TRUE") { db.putString("OVERRIDE_IS_PAUSED", ""); CoUninitialize(); return; } 
            RHC::MomentumEngine::resetDailyIfNeeded(db); 
            RHC::DashboardUI::SyncHostsFileFromDB(); 
        }

        int syncCounter = 0;
        // One connection for the whole loop instead of opening the file every second. It holds no cache,
        // so it still sees what the dashboard writes
        RHC::DatabaseManager db("rhc_state.db");
        // The foreground window's text is read again when the window or its title changes, and otherwise
        // every 5 s: reading it asks the app for every element on screen, so once a second was costly
        HWND lastScanHwnd = NULL; std::wstring lastScanTitle; RHC::UIAScanner::Scan lastScan;
        auto lastScanAt = std::chrono::steady_clock::now();
        // The page's address, from the last scan when the address bar wasn't being typed in
        HWND settledHwnd = NULL; std::wstring settledTitle; std::string settledUrl;
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            
            // --- PAUSE SCANNING WHILE WINDOWS IS SUSPENDED/SLEEPING ---
            if (g_SystemIsSleeping) {
                std::this_thread::sleep_for(std::chrono::milliseconds(4000)); 
                continue;
            }

            if (syncCounter++ >= 60) { RHC::DashboardUI::SyncHostsFileFromDB(); syncCounter = 0; }

            int nfStart = db.getInt("NIGHTFALL_START", -1);
            int nfEnd = db.getInt("NIGHTFALL_END", -1);
            
            if (nfStart != -1 && nfEnd != -1 && nfStart != nfEnd) {
                time_t t = time(nullptr); tm* now = localtime(&t);
                int currentMins = now->tm_hour * 60 + now->tm_min;
                bool isNightfall = (nfStart < nfEnd) ? (currentMins >= nfStart && currentMins <= nfEnd) : (currentMins >= nfStart || currentMins <= nfEnd);
                
                int warnStart = nfStart - 5; if (warnStart < 0) warnStart += 1440;
                bool isWarn = (warnStart < nfStart) ? (currentMins >= warnStart && currentMins < nfStart) : (currentMins >= warnStart || currentMins < nfStart);
                
                if (isNightfall) {
                    RHC::NightfallUI::UpdateOverlay(2, 0);
                } else if (isWarn) {
                    int currSecs = currentMins * 60 + now->tm_sec; int wStartSecs = warnStart * 60;
                    int diff = currSecs - wStartSecs; if (diff < 0) diff += 86400;
                    int alpha = (diff * 255) / 300; if (alpha > 240) alpha = 240;
                    RHC::NightfallUI::UpdateOverlay(1, alpha);
                } else { RHC::NightfallUI::UpdateOverlay(0, 0); }
            } else { RHC::NightfallUI::UpdateOverlay(0, 0); }

            HWND hwnd = GetForegroundWindow();
            if (!hwnd) continue;
            // Never scan our own windows (the dashboard, its pop-ups and drop-down lists, the
            // Red Wall) or the taskbar and desktop: they show other windows' titles and the
            // blocklist itself, so they'd block you from the app you use to manage blocks
            DWORD pid = 0; GetWindowThreadProcessId(hwnd, &pid);
            if (pid == GetCurrentProcessId() || IsShellWindow(hwnd)) continue;

            wchar_t title[512]; GetWindowTextW(hwnd, title, sizeof(title)/sizeof(wchar_t));
            std::wstring wtitle(title);

            HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_TERMINATE, FALSE, pid);
            bool isAppBlocked = false; std::wstring blockedExeName = L""; std::string u8Exe = "";

            if (hProcess) {
                wchar_t exePath[MAX_PATH]; DWORD size = MAX_PATH;
                if (QueryFullProcessImageNameW(hProcess, 0, exePath, &size)) {
                    std::wstring path(exePath); std::wstring exeName = (path.find_last_of(L"\\/") != std::wstring::npos) ? path.substr(path.find_last_of(L"\\/") + 1) : path;
                    u8Exe = RHC::StringUtils::toLower(RHC::Utils::wstring_to_utf8(exeName));
                    for(auto& blocked : RHC::StringUtils::split(db.getString("BLOCKLIST_EXE", ""), ',')) {
                        auto parts = RHC::StringUtils::split(blocked, '|');
                        if (!parts.empty() && u8Exe == RHC::StringUtils::toLower(parts[0])) {
                            isAppBlocked = true; 
                            if (parts.size() >= 4 && parts[3] != "None" && RHC::Utils::IsTimeAllowed(parts[3])) isAppBlocked = false;
                            if (isAppBlocked && RHC::BlockPauses::IsPaused(db, parts[0])) isAppBlocked = false;
                            if (isAppBlocked) { blockedExeName = exeName; TerminateProcess(hProcess, 0); break; }
                        }
                    }
                }
                CloseHandle(hProcess);
            }

            if (isAppBlocked) {
                RHC::DashboardUI::TrackOvercome(u8Exe, "BLOCKLIST_EXE", "FIRST_OVERCOME_EXE_" + u8Exe);
                std::string redirectTarget = getRedirect(u8Exe);
                if (!redirectTarget.empty()) { ShellExecuteA(NULL, "open", redirectTarget.c_str(), NULL, NULL, SW_SHOW); continue; }
                g_RedWallReason = L"App Blocked: " + blockedExeName;
                ShowWindow(g_hMainWindow, SW_RESTORE); SetForegroundWindow(g_hMainWindow); BringWindowToTop(g_hMainWindow); InvalidateRect(g_hMainWindow, NULL, TRUE);
                SetTimer(g_hMainWindow, 1, 3000, NULL); continue; 
            }

            auto scanNow = std::chrono::steady_clock::now();
            if (hwnd != lastScanHwnd || wtitle != lastScanTitle || scanNow - lastScanAt >= std::chrono::seconds(5)) {
                lastScan = RHC::UIAScanner::ScanWindow(hwnd);
                lastScanHwnd = hwnd; lastScanTitle = wtitle; lastScanAt = scanNow;
            }
            const std::string& scannedText = lastScan.text;
            // While you type in the address bar it holds your typing or the browser's guess at
            // it (type "y" and it fills in youtube.com), not the page you're on, so the page
            // keeps the address it had before you clicked in. A new tab has a new title and
            // starts with none
            if (!lastScan.addressFocused) { settledHwnd = hwnd; settledTitle = wtitle; settledUrl = lastScan.url; }
            const std::string pageUrl = (hwnd == settledHwnd && wtitle == settledTitle) ? settledUrl : "";
            std::string host = RHC::ShieldRuleEngine::hostOf(pageUrl);
            if (g_DebugMode) {
                std::cout << "\n[SCAN] Active App: " << u8Exe << std::endl;
                std::cout << "[SCAN] Window Title: " << RHC::Utils::wstring_to_utf8(wtitle) << std::endl;
                std::cout << "[SCAN] Address Bar: " << lastScan.addressText << (lastScan.addressFocused ? " (typing)" : "") << " (site: " << (host.empty() ? "none" : host) << ")" << std::endl;
                std::cout << "[SCAN] Extracted Text: " << scannedText.substr(0, 300) << "..." << std::endl;
            }

            // Blocked sites go by the site in the address bar, not by text on the page: a search
            // for anything turns up YouTube links, and a shop's footer links to its YouTube
            // channel, and neither is you on YouTube. Windows with no address bar aren't checked
            // here; the hosts file still blocks the domain for every app.
            bool isWebBlocked = false;
            std::string blockedWebDomain = "";
            for (auto& blocked : RHC::StringUtils::split(db.getString("BLOCKLIST_WEB", ""), ',')) {
                auto parts = RHC::StringUtils::split(blocked, '|');
                if (!parts.empty() && RHC::ShieldRuleEngine::hostMatchesDomain(host, parts[0])) {
                    if (parts.size() >= 4 && parts[3] != "None" && RHC::Utils::IsTimeAllowed(parts[3])) continue;
                    if (RHC::BlockPauses::IsPaused(db, parts[0])) continue;
                    std::string domain = RHC::StringUtils::toLower(parts[0]);
                    if (domain.find("www.") == 0) domain = domain.substr(4);
                    isWebBlocked = true; blockedWebDomain = domain; break;
                }
            }

            if (isWebBlocked) {
                RHC::DashboardUI::TrackOvercome(blockedWebDomain, "BLOCKLIST_WEB", "FIRST_OVERCOME_WEB_" + blockedWebDomain);
                RHC::Utils::InjectEvadeAction();
                std::string redirectTarget = getRedirect(blockedWebDomain);
                if (!redirectTarget.empty()) { ShellExecuteA(NULL, "open", redirectTarget.c_str(), NULL, NULL, SW_SHOW); continue; }
                g_RedWallReason = L"Web Blocked: " + RHC::Utils::utf8_to_wstring(blockedWebDomain);
                ShowWindow(g_hMainWindow, SW_RESTORE); SetForegroundWindow(g_hMainWindow); BringWindowToTop(g_hMainWindow); InvalidateRect(g_hMainWindow, NULL, TRUE);
                SetTimer(g_hMainWindow, 1, 3000, NULL); continue; 
            }

            RHC::ShieldResult result = { RHC::ShieldAction::ALLOW, "" };
            // A search or address that is itself explicit ("porn" typed in, pornhub.com) blocks
            // before the page has even loaded, as on Android
            if (ruleEngine.isExplicitAddress(lastScan.addressText)) {
                result = { RHC::ShieldAction::BLOCK_CONTENT, "Explicit search: " + lastScan.addressText.substr(0, 60) };
            } else if (ruleEngine.isExplicitAddress(pageUrl)) {
                result = { RHC::ShieldAction::BLOCK_CONTENT, "Explicit site: " + (host.empty() ? pageUrl.substr(0, 60) : host) };
            } else {
                result = ruleEngine.evaluateScreenText(scannedText, db, host, RHC::Utils::wstring_to_utf8(wtitle));
            }
            if (result.action == RHC::ShieldAction::BLOCK_CONTENT) {
                RHC::Utils::InjectEvadeAction();
                std::string redirectTarget = getRedirect(result.reason);
                if (!redirectTarget.empty()) { ShellExecuteA(NULL, "open", redirectTarget.c_str(), NULL, NULL, SW_SHOW); continue; }
                g_RedWallReason = RHC::Utils::utf8_to_wstring(result.reason);
                ShowWindow(g_hMainWindow, SW_RESTORE); SetForegroundWindow(g_hMainWindow); BringWindowToTop(g_hMainWindow); InvalidateRect(g_hMainWindow, NULL, TRUE);
                SetTimer(g_hMainWindow, 1, 3000, NULL);
            }
        }
        CoUninitialize();
    }
}
