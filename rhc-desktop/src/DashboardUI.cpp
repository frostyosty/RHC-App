#include "DashboardUI.h"
#include "Globals.h"
#include "DesktopUtils.h"
#include "ui/SmoothButton.h"
#include "ui/CustomModal.h"
#include "ui/UINode.h"
#include "ui/FlexEngine.h"
#include "ui/CSSEngine.h"
#include "include/DatabaseManager.h"
#include "include/MomentumEngine.h"
#include "include/LeaderboardEngine.h"
#include "include/StringUtils.h"
#include "ui/Dpi.h"
#include "ui/Palette.h"
#include "ui/FlatCombo.h"
#include "ui/Renderer.h"
#include "ui/DoubleBuffer.h"
#include "BlockPauses.h"

#include <windows.h>
#include <algorithm>
#include <map>
#include <commctrl.h>
#include <uxtheme.h>
#include <gdiplus.h>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <iostream>

#define ID_BTN_FAV1 3001
#define ID_BTN_FAV2 3002
#define ID_BTN_FAV3 3003
#define ID_BTN_ADD_REDIRECT 3004
#define ID_BTN_BYPASS_HELP 3005
#define ID_BTN_REMOVE_BLOCK 3006
#define ID_LIST_REDIRECTS 3007
#define ID_BTN_PAUSE_BLOCK 3008

// What colour a static's text is, kept in its GWLP_USERDATA
#define TAG_TEXT 0
#define TAG_MUTED 1
#define TAG_ACCENT 2

namespace RHC {
    namespace SystemOverride { void Show(); }
    namespace NightfallUI { void Show(); }
    namespace HostsBlocker { void SyncHostsFile(const std::vector<std::string>& blockedDomains); }
}

namespace RHC {
    namespace DashboardUI {
        using namespace RHC::UI;

        HWND g_hBtnFav1 = NULL;
        HWND g_hBtnFav2 = NULL;
        HWND g_hBtnFav3 = NULL;
        
        HWND g_hComboRedirectTrigger = NULL;
        HWND g_hComboRedirectTarget = NULL;
        HWND g_hEditRedirectCustom = NULL;
        HWND g_hListRedirects = NULL;
        HWND g_hLblRecent = NULL;

        // The rounded field drawn around each text box and list, lit up while it has focus
        static std::map<HWND, UINode*> g_fieldOf;
        // What each row of the Active blocks list is a block on, for Remove
        static std::vector<std::string> g_blockTargets;
        // Height of a text box, combo or button row, at 100%
        static const int FIELD_H = 34;

        // Custom Flex Engine layouts hierarchy root node
        UINode* g_dashboardLayout = nullptr;

        // The laid-out content can be taller than the screen at high scaling, so the
        // dashboard scrolls: the tree is arranged at its full height, shifted up by g_dashScrollY.
        static int g_dashContentHeight = 0;
        static int g_dashScrollY = 0;

        // Full height of a column node whose children all have fixed heights
        static int MeasureColumnHeight(const UINode* n) {
            int h = n->style.padding.top + n->style.padding.bottom;
            for (const auto c : n->children) {
                h += std::max(0, c->layout.height) + c->style.margin.top + c->style.margin.bottom;
            }
            return h;
        }

        static void LayoutDashboard(HWND hwnd) {
            if (!g_dashboardLayout) return;
            RECT rc; GetClientRect(hwnd, &rc);
            SCROLLINFO si = { sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS, 0, g_dashContentHeight - 1, (UINT)rc.bottom,
                              std::clamp(g_dashScrollY, 0, std::max(0, g_dashContentHeight - (int)rc.bottom)) };
            g_dashScrollY = si.nPos;
            // Showing or hiding the scroll bar changes the client width, so measure again after
            SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
            GetClientRect(hwnd, &rc);

            RECT content = { 0, -g_dashScrollY, rc.right, g_dashContentHeight - g_dashScrollY };
            FlexEngine::Arrange(g_dashboardLayout, content);
            RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        }

        // Windows sends the wheel to the control under the mouse, and a closed combo
        // box uses it to change its selection - so scrolling the dashboard past a
        // task combo would quietly change what EXECUTE spends Momentum on. Closed
        // combos pass the wheel up to the dashboard instead.
        static LRESULT CALLBACK ComboWheelProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
            if (uMsg == WM_MOUSEWHEEL && !SendMessageW(hWnd, CB_GETDROPPEDSTATE, 0, 0)) {
                return SendMessageW(GetParent(hWnd), uMsg, wParam, lParam);
            }
            if (uMsg == WM_NCDESTROY) RemoveWindowSubclass(hWnd, ComboWheelProc, 1);
            return DefSubclassProc(hWnd, uMsg, wParam, lParam);
        }

        static void ScrollDashboardTo(HWND hwnd, int y) {
            RECT rc; GetClientRect(hwnd, &rc);
            y = std::clamp(y, 0, std::max(0, g_dashContentHeight - (int)rc.bottom));
            if (y == g_dashScrollY) return;
            g_dashScrollY = y;
            LayoutDashboard(hwnd);
        }

        // The page colour, then the cards and fields of the layout
        static void PaintBackdrop(HDC hdc, const RECT& rc) {
            static HBRUSH bg = CreateSolidBrush(Palette::Bg);
            FillRect(hdc, &rc, bg);
            if (g_dashboardLayout) Renderer::DrawNode(hdc, g_dashboardLayout);
        }

        // One row of an owner-drawn list: "left\tright", the right part smaller and coloured by list
        static void DrawListRow(const DRAWITEMSTRUCT* di) {
            static HBRUSH field = CreateSolidBrush(Palette::Field);
            HDC hdc = di->hDC;
            RECT rc = di->rcItem;
            FillRect(hdc, &rc, field);
            if (di->itemID == (UINT)-1) return;

            if (di->itemState & ODS_SELECTED) {
                Gdiplus::Graphics g(hdc);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                Gdiplus::REAL x = (Gdiplus::REAL)rc.left + 1, y = (Gdiplus::REAL)rc.top + 1;
                Gdiplus::REAL w = (Gdiplus::REAL)(rc.right - rc.left) - 2, h = (Gdiplus::REAL)(rc.bottom - rc.top) - 2;
                Gdiplus::REAL d = Dpi::ScaleF(12.0f);
                Gdiplus::GraphicsPath path;
                path.AddArc(x, y, d, d, 180, 90); path.AddArc(x + w - d, y, d, d, 270, 90);
                path.AddArc(x + w - d, y + h - d, d, d, 0, 90); path.AddArc(x, y + h - d, d, d, 90, 90);
                path.CloseFigure();
                Gdiplus::SolidBrush tint(Gdiplus::Color(255, GetRValue(Palette::AccentTint), GetGValue(Palette::AccentTint), GetBValue(Palette::AccentTint)));
                g.FillPath(&tint, &path);
            }

            int len = (int)SendMessageW(di->hwndItem, LB_GETTEXTLEN, di->itemID, 0);
            if (len <= 0) return;
            std::wstring textAll(len + 1, L'\0');
            SendMessageW(di->hwndItem, LB_GETTEXT, di->itemID, (LPARAM)&textAll[0]);
            textAll.resize(len);
            size_t tab = textAll.find(L'\t');
            std::wstring left = textAll.substr(0, tab);
            std::wstring right = tab == std::wstring::npos ? L"" : textAll.substr(tab + 1);

            COLORREF rightColor = Palette::Muted;
            if (di->CtlID == ID_LIST_EARNED) rightColor = Palette::Accent;
            if (di->CtlID == ID_LIST_SPENT) rightColor = Palette::Danger;

            SetBkMode(hdc, TRANSPARENT);
            HGDIOBJ oldFont = SelectObject(hdc, g_hFontNormal);
            RECT rr = rc; rr.right -= Dpi::Scale(10);
            int rightW = 0;
            if (!right.empty()) {
                SelectObject(hdc, g_hFontSmall);
                RECT measure = { 0, 0, 0, 0 };
                DrawTextW(hdc, right.c_str(), -1, &measure, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
                rightW = std::min<int>(measure.right, (rc.right - rc.left) / 2);
                rr.left = rr.right - rightW;
                SetTextColor(hdc, rightColor);
                DrawTextW(hdc, right.c_str(), -1, &rr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(hdc, g_hFontNormal);
            }
            RECT lr = rc;
            lr.left += Dpi::Scale(10);
            lr.right -= Dpi::Scale(10) + (rightW ? rightW + Dpi::Scale(12) : 0);
            SetTextColor(hdc, Palette::Text);
            DrawTextW(hdc, left.c_str(), -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(hdc, oldFont);
        }

        // Lights a text box's or list's field up while it has the keyboard focus
        static void SetFieldFocus(HWND parent, HWND control, bool focused) {
            auto it = g_fieldOf.find(control);
            if (it == g_fieldOf.end()) return;
            it->second->style.borderColor = focused ? Palette::Accent : Palette::FieldBorder;
            InvalidateRect(parent, &it->second->calculatedBounds, FALSE);
        }

        std::vector<TaskItem> recentFavorites;
        std::vector<std::string> curRedirectTriggers;
        std::vector<std::string> curRedirectTargets = {
            "Pick a destination",
            "https://en.wikipedia.org/wiki/Special:Random",
            "https://khanacademy.org",
            "https://freecodecamp.org"
        };

        void SyncHostsFileFromDB() {
            RHC::DatabaseManager db("rhc_state.db");
            std::string webStr = db.getString("BLOCKLIST_WEB", "");
            std::vector<std::string> domains;
            auto entries = RHC::StringUtils::split(webStr, ',');
            for (const auto& entry : entries) {
                auto parts = RHC::StringUtils::split(entry, '|');
                if (!parts.empty() && !parts[0].empty()) {
                    if (parts.size() >= 4 && parts[3] != "None" && RHC::Utils::IsTimeAllowed(parts[3])) continue;
                    if (RHC::BlockPauses::IsPaused(db, parts[0])) continue;
                    domains.push_back(parts[0]);
                }
            }
            RHC::HostsBlocker::SyncHostsFile(domains);
        }

        void UpdateFavoritesUI() {
            RHC::DatabaseManager db("rhc_state.db");
            std::string rt = db.getString("RECENT_TASKS", "");
            recentFavorites.clear();
            
            auto parts = RHC::StringUtils::split(rt, ',');
            for (const auto& p : parts) {
                if(p.empty()) continue;
                auto details = RHC::StringUtils::split(p, '|');
                if(details.size() == 2) {
                    recentFavorites.push_back({ RHC::Utils::utf8_to_wstring(details[0]), std::stoi(details[1]), "" });
                }
            }
            
            ShowWindow(g_hBtnFav1, recentFavorites.size() > 0 ? SW_SHOW : SW_HIDE);
            ShowWindow(g_hBtnFav2, recentFavorites.size() > 1 ? SW_SHOW : SW_HIDE);
            ShowWindow(g_hBtnFav3, recentFavorites.size() > 2 ? SW_SHOW : SW_HIDE);
            SetWindowTextW(g_hLblRecent, recentFavorites.empty() ? L"RECENT  ·  WHAT YOU SPEND ON SHOWS UP HERE FOR ONE CLICK" : L"RECENT");

            if (recentFavorites.size() > 0) SetWindowTextW(g_hBtnFav1, recentFavorites[0].name.c_str());
            if (recentFavorites.size() > 1) SetWindowTextW(g_hBtnFav2, recentFavorites[1].name.c_str());
            if (recentFavorites.size() > 2) SetWindowTextW(g_hBtnFav3, recentFavorites[2].name.c_str());
        }

        static std::wstring MinutesText(const std::string& sign, const std::string& mins) {
            if (mins.empty() || mins == "0") return L"";
            return RHC::Utils::utf8_to_wstring(sign + mins + " min");
        }

        void RefreshLogsUI() {
            SendMessageW(g_hListEarned, LB_RESETCONTENT, 0, 0);
            SendMessageW(g_hListSpent, LB_RESETCONTENT, 0, 0);
            RHC::DatabaseManager db("rhc_state.db");
            
            for (const auto& entry : RHC::StringUtils::split(db.getString("MOMENTUM_EARNED_TODAY", ""), ',')) {
                auto parts = RHC::StringUtils::split(entry, '|');
                if (parts.size() >= 2) {
                    std::wstring txt = RHC::Utils::utf8_to_wstring(parts[0]) + L"\t" + MinutesText("+", parts[1]);
                    SendMessageW(g_hListEarned, LB_ADDSTRING, 0, (LPARAM)txt.c_str());
                }
            }

            for (const auto& entry : RHC::StringUtils::split(db.getString("MOMENTUM_SPENT_TODAY", ""), ',')) {
                auto parts = RHC::StringUtils::split(entry, '|');
                if (parts.size() >= 2) {
                    std::wstring txt = RHC::Utils::utf8_to_wstring(parts[0]) + L"\t" + MinutesText("\xE2\x88\x92", parts[1]);
                    SendMessageW(g_hListSpent, LB_ADDSTRING, 0, (LPARAM)txt.c_str());
                }
            }
            UpdateFavoritesUI();
        }

        void RefreshRedirectsUI() {
            SendMessageW(g_hComboRedirectTrigger, CB_RESETCONTENT, 0, 0);
            SendMessageW(g_hListRedirects, LB_RESETCONTENT, 0, 0);
            RHC::DatabaseManager db("rhc_state.db");
            
            curRedirectTriggers.clear();
            curRedirectTriggers.push_back("When this is blocked");
            
            auto parseTriggers = [](const std::string& str) {
                for (const auto& entry : RHC::StringUtils::split(str, ',')) {
                    if (!entry.empty()) curRedirectTriggers.push_back(RHC::StringUtils::split(entry, '|')[0]);
                }
            };
            parseTriggers(db.getString("BLOCKLIST_EXE", ""));
            parseTriggers(db.getString("BLOCKLIST_WEB", ""));
            
            for (const auto& t : curRedirectTriggers) SendMessageW(g_hComboRedirectTrigger, CB_ADDSTRING, 0, (LPARAM)RHC::Utils::utf8_to_wstring(t).c_str());
            SendMessageW(g_hComboRedirectTrigger, CB_SETCURSEL, 0, 0);

            for (const auto& r : RHC::StringUtils::split(db.getString("REDIRECTS", ""), ',')) {
                if (r.empty()) continue;
                auto parts = RHC::StringUtils::split(r, '|');
                if (parts.size() == 2) {
                    std::string target = parts[1];
                    size_t scheme = target.find("://");
                    if (scheme != std::string::npos) target = target.substr(scheme + 3);
                    SendMessageW(g_hListRedirects, LB_ADDSTRING, 0, (LPARAM)(RHC::Utils::utf8_to_wstring(parts[0]) + L"\topens " + RHC::Utils::utf8_to_wstring(target)).c_str());
                }
            }
        }

        void RefreshBlockListUI() {
            SendMessageW(g_hListBlocks, LB_RESETCONTENT, 0, 0);
            RHC::DatabaseManager db("rhc_state.db");
            
            std::string pendingDeletions = db.getString("PENDING_DELETIONS", "");
            long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();

            g_blockTargets.clear();
            auto parseAndAdd =[pendingDeletions, now, &db](const std::string& str, const std::string& kind) {
                for (const auto& entry : RHC::StringUtils::split(str, ',')) {
                    if (!entry.empty()) {
                        auto parts = RHC::StringUtils::split(entry, '|');
                        // "steam.exe<tab>App · defeated 3× · free 18:00-19:00 · pause Sat 20 Dec 7:00 pm · removing in 49h 59m"
                        std::string disp = parts[0] + "\t" + kind;
                        if (parts.size() >= 3) disp += " \xC2\xB7 defeated " + parts[2] + "\xC3\x97";
                        if (parts.size() >= 4 && !parts[3].empty() && parts[3] != "None") disp += " \xC2\xB7 free " + parts[3];
                        std::string pause = RHC::BlockPauses::Summary(db, parts[0]);
                        if (!pause.empty()) disp += " \xC2\xB7 " + pause;

                        // Parse remaining scheduled deletion timer if currently locked down
                        for (const auto& pending : RHC::StringUtils::split(pendingDeletions, ',')) {
                            auto pendingParts = RHC::StringUtils::split(pending, '|');
                            if (pendingParts.size() == 2 && RHC::StringUtils::toLower(pendingParts[0]) == RHC::StringUtils::toLower(parts[0])) {
                                long long unlockTime = std::stoll(pendingParts[1]);
                                if (now < unlockTime) {
                                    long long diff = unlockTime - now;
                                    long long hours = diff / 3600000;
                                    long long mins = (diff % 3600000) / 60000;
                                    disp += " \xC2\xB7 removing in " + std::to_string(hours) + "h " + std::to_string(mins) + "m";
                                } else {
                                    disp += " \xC2\xB7 ready to remove";
                                }
                            }
                        }

                        SendMessageW(g_hListBlocks, LB_ADDSTRING, 0, (LPARAM)RHC::Utils::utf8_to_wstring(disp).c_str());
                        g_blockTargets.push_back(parts[0]);
                    }
                }
            };
            parseAndAdd(db.getString("BLOCKLIST_EXE", ""), "App");
            parseAndAdd(db.getString("BLOCKLIST_WEB", ""), "Website");
            RefreshLogsUI();
            RefreshRedirectsUI();
        }

        void PopulateInstalledAppsCombo(HWND hCombo) {
            std::vector<std::string> apps = {"discord.exe", "steam.exe", "epicgameslauncher.exe", "telegram.exe", "whatsapp.exe", "spotify.exe"};
            const HKEY roots[] = { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER };
            const char* subkeys[] = { "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", "SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall" };
            for (int i=0; i<2; i++) {
                for (int j=0; j<2; j++) {
                    HKEY hKey;
                    if (RegOpenKeyExA(roots[i], subkeys[j], 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
                        char subKeyName[256]; DWORD subKeyNameSize = 256, index = 0;
                        while (RegEnumKeyExA(hKey, index++, subKeyName, &subKeyNameSize, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
                            subKeyNameSize = 256; HKEY hSubKey;
                            if (RegOpenKeyExA(hKey, subKeyName, 0, KEY_READ, &hSubKey) == ERROR_SUCCESS) {
                                char displayIcon[512]; DWORD iconSize = 512;
                                if (RegQueryValueExA(hSubKey, "DisplayIcon", NULL, NULL, (LPBYTE)displayIcon, &iconSize) == ERROR_SUCCESS) {
                                    std::string iconStr(displayIcon); size_t exePos = iconStr.find(".exe");
                                    if (exePos != std::string::npos) {
                                        size_t slashPos = iconStr.find_last_of("\\/", exePos);
                                        if (slashPos != std::string::npos) {
                                            std::string exeName = RHC::StringUtils::toLower(iconStr.substr(slashPos + 1, exePos - slashPos + 3));
                                            if (!exeName.empty() && exeName[0] == '"') exeName = exeName.substr(1);
                                            if (exeName.find("unin") == std::string::npos && exeName.find("setup") == std::string::npos) {
                                                bool exists = false; for (auto& a : apps) if (a == exeName) exists = true;
                                                if (!exists) apps.push_back(exeName);
                                            }
                                        }
                                    }
                                }
                                RegCloseKey(hSubKey);
                            }
                        }
                        RegCloseKey(hKey);
                    }
                }
            }
            for (const auto& a : apps) SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)RHC::Utils::utf8_to_wstring(a).c_str());
        }

        void AddBlockItem(bool isExe, const std::wstring& target, const std::wstring& timeRestr) {
            std::string utf8Target = RHC::Utils::wstring_to_utf8(target);
            std::string utf8Time = RHC::Utils::wstring_to_utf8(timeRestr);
            if (utf8Target.empty() || utf8Target == "None") return;
            if (utf8Time.empty() || utf8Time == "HH:MM-HH:MM") utf8Time = "None";

            RHC::DatabaseManager db("rhc_state.db");
            std::string key = isExe ? "BLOCKLIST_EXE" : "BLOCKLIST_WEB";
            std::string currentList = db.getString(key, "");
            auto entries = RHC::StringUtils::split(currentList, ',');
            
            bool found = false;
            std::string newList = "";
            std::string oldTime = "None";

            for (auto& entry : entries) {
                if (entry.empty()) continue;
                auto parts = RHC::StringUtils::split(entry, '|');
                if (RHC::StringUtils::toLower(parts[0]) == RHC::StringUtils::toLower(utf8Target)) {
                    found = true;
                    oldTime = (parts.size() >= 4) ? parts[3] : "None";

                    int oldDuration = RHC::Utils::GetAllowedWindowDuration(oldTime);
                    int newDuration = RHC::Utils::GetAllowedWindowDuration(utf8Time);

                    if (newDuration > oldDuration) {
                        RHC::Utils::ShowErrorModal(g_hDashboardWindow, L"Security Restriction", 
                            L"You can only DECREASE your allowed bypass window, not increase it!\n\n"
                            L"Current Allowed Limit: " + RHC::Utils::utf8_to_wstring(std::to_string(oldDuration)) + L" mins\n"
                            L"Attempted New Limit: " + RHC::Utils::utf8_to_wstring(std::to_string(newDuration)) + L" mins");
                        return;
                    }

                    std::string dateStr = (parts.size() > 1) ? parts[1] : "Today";
                    std::string defeatsStr = (parts.size() > 2) ? parts[2] : "0";
                    entry = parts[0] + "|" + dateStr + "|" + defeatsStr + "|" + utf8Time;
                }
                if (!newList.empty()) newList += ",";
                newList += entry;
            }

            if (found) {
                db.putString(key, newList);

                std::string logMsg = utf8Target + " hours updated from " + RHC::Utils::FormatTimeToAmPm(oldTime) + " --> " + RHC::Utils::FormatTimeToAmPm(utf8Time);
                std::string currentSpent = db.getString("MOMENTUM_SPENT_TODAY", "");
                std::string newLogEntry = logMsg + "|0|" + std::to_string(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
                db.putString("MOMENTUM_SPENT_TODAY", currentSpent.empty() ? newLogEntry : currentSpent + "," + newLogEntry);
            } else {
                auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
                std::stringstream ss; ss << std::put_time(std::localtime(&now), "%b %d");
                std::string newEntry = utf8Target + "|" + ss.str() + "|0|" + utf8Time;
                db.putString(key, currentList.empty() ? newEntry : currentList + "," + newEntry);
            }

            if(!isExe) SyncHostsFileFromDB();
            RefreshBlockListUI();
        }

        void UpdateDashboardText() {
            RHC::DatabaseManager db("rhc_state.db");
            std::wstring text = std::to_wstring(RHC::MomentumEngine::calculateCurrentMomentum(db)) + L" min";
            SetWindowTextW(g_hMomentumText, text.c_str());
        }

        void TrackOvercome(const std::string& target, const std::string& listKey, const std::string& firstTimeKey) {
            RHC::DatabaseManager db("rhc_state.db");
            std::string listStr = db.getString(listKey, "");
            auto entries = RHC::StringUtils::split(listStr, ',');
            std::string newList = ""; bool found = false;
            
            for (auto& entry : entries) {
                if (entry.empty()) continue;
                auto parts = RHC::StringUtils::split(entry, '|');
                if (RHC::StringUtils::toLower(parts[0]) == RHC::StringUtils::toLower(target)) {
                    found = true;
                    entry = parts[0] + "|" + (parts.size() > 1 ? parts[1] : "Today") + "|" + std::to_string((parts.size() > 2 ? std::stoi(parts[2]) : 0) + 1) + "|" + (parts.size() > 3 ? parts[3] : "None");
                }
                if (!newList.empty()) newList += ",";
                newList += entry;
            }
            
            if (found) {
                db.putString(listKey, newList);
                db.putInt("TOTAL_DEFEATS", db.getInt("TOTAL_DEFEATS", 0) + 1);
                RefreshBlockListUI();
                if (db.getInt(firstTimeKey, 0) == 0) {
                    db.putInt(firstTimeKey, 1);
                    RHC::MomentumEngine::addEarnedMomentum(db, target, false);
                    UpdateDashboardText();
                }
                RHC::LeaderboardEngine::submitScoreAsync(db, 0); 
            }
        }

        void ExecuteSpendTime(const TaskItem& task) {
            RHC::DatabaseManager db("rhc_state.db");
            if (RHC::MomentumEngine::spendMomentum(db, RHC::Utils::wstring_to_utf8(task.name), task.cost)) {
                if (task.category == "reading") db.putInt("TOTAL_READING", db.getInt("TOTAL_READING", 0) + task.cost);
                if (task.category == "physical") db.putInt("TOTAL_PHYSICAL", db.getInt("TOTAL_PHYSICAL", 0) + task.cost);
                
                std::string currentRt = db.getString("RECENT_TASKS", "");
                std::string newTaskStr = RHC::Utils::wstring_to_utf8(task.name) + "|" + std::to_string(task.cost);
                
                std::vector<std::string> uniques; uniques.push_back(newTaskStr);
                for (const auto& p : RHC::StringUtils::split(currentRt, ',')) {
                    if (p != newTaskStr && !p.empty() && uniques.size() < 3) uniques.push_back(p);
                }
                
                std::string newRt = "";
                for(auto& u : uniques) { if(!newRt.empty()) newRt += ","; newRt += u; }
                db.putString("RECENT_TASKS", newRt);

                RHC::LeaderboardEngine::submitScoreAsync(db, task.cost);
                RHC::UI::CustomModal::Show(g_hDashboardWindow, L"Success", L"Momentum Spent! Logged to Ledgers.");
                UpdateDashboardText();
                RefreshLogsUI();
            } else {
                RHC::UI::CustomModal::Show(g_hDashboardWindow, L"Error", L"Not enough Momentum. Overcome urges first!");
            }
        }

        void ProcessCategoryExecution(HWND hCombo) {
            wchar_t buf[256] = {0};
            int sel = SendMessageW(hCombo, CB_GETCURSEL, 0, 0);
            if (sel != CB_ERR) {
                SendMessageW(hCombo, CB_GETLBTEXT, sel, (LPARAM)buf);
            }
            std::wstring taskName = buf;
            for (const auto& t : g_Tasks) if (t.name == taskName) { ExecuteSpendTime(t); return; }
        }

        LRESULT CALLBACK DashboardProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            switch (uMsg) {
                case WM_CREATE: {
                    // Fonts. Segoe UI Emoji only where item names start with an emoji (task lists)
                    g_hFontGiant  = CreateFontW(Dpi::Scale(44), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                    g_hFontTitle  = CreateFontW(Dpi::Scale(17), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                    g_hFontNormal = CreateFontW(Dpi::Scale(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                    g_hFontEmoji  = CreateFontW(Dpi::Scale(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Emoji");
                    g_hFontSmall  = CreateFontW(Dpi::Scale(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                    static HFONT fontCaps   = CreateFontW(Dpi::Scale(12), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                    static HFONT fontButton = CreateFontW(Dpi::Scale(14), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

                    // Dark scroll bars for the dashboard and its lists (Windows 10 1809 and later)
                    SetWindowTheme(hwnd, L"DarkMode_Explorer", NULL);

                    // ---- Controls ----
                    auto text = [hwnd](const wchar_t* t, HFONT f, LONG_PTR tag, DWORD align = SS_LEFT) {
                        HWND h = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | align | SS_NOPREFIX | SS_ENDELLIPSIS, 0, 0, 0, 0, hwnd, NULL, NULL, NULL);
                        SendMessageW(h, WM_SETFONT, (WPARAM)f, FALSE);
                        SetWindowLongPtrW(h, GWLP_USERDATA, tag);
                        return h;
                    };
                    auto button = [hwnd](const wchar_t* t, int id, const Theme& theme) {
                        HWND h = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, hwnd, (HMENU)(UINT_PTR)id, NULL, NULL);
                        SendMessageW(h, WM_SETFONT, (WPARAM)fontButton, FALSE);
                        SmoothButton::Attach(h, theme);
                        return h;
                    };
                    auto edit = [hwnd](const wchar_t* cue) {
                        HWND h = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, NULL, NULL, NULL);
                        SendMessageW(h, WM_SETFONT, (WPARAM)g_hFontNormal, FALSE);
                        SendMessageW(h, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
                        return h;
                    };
                    auto combo = [hwnd](DWORD kind, int id, HFONT f) {
                        HWND h = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | kind, 0, 0, 0, Dpi::Scale(240), hwnd, (HMENU)(UINT_PTR)id, NULL, NULL);
                        SendMessageW(h, WM_SETFONT, (WPARAM)f, FALSE);
                        return h;
                    };
                    auto list = [hwnd](int id) {
                        HWND h = CreateWindowExW(0, L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOTIFY,
                                                 0, 0, 0, 0, hwnd, (HMENU)(UINT_PTR)id, NULL, NULL);
                        SendMessageW(h, WM_SETFONT, (WPARAM)g_hFontNormal, FALSE);
                        SetWindowTheme(h, L"DarkMode_Explorer", NULL);
                        return h;
                    };

                    // Momentum
                    HWND hLblMomentum = text(L"MOMENTUM AVAILABLE", fontCaps, TAG_MUTED);
                    g_hMomentumText = text(L"0 min", g_hFontGiant, TAG_ACCENT);
                    HWND hMomentumHint = text(L"Earned by resisting a block. Unspent minutes fade after two hours.", g_hFontSmall, TAG_MUTED);
                    HWND bOverride = button(L"System Override", ID_TRAY_OVERRIDE, Theme::Secondary());
                    HWND bNightfall = button(L"Nightfall Schedule", ID_TRAY_NIGHTFALL, Theme::Secondary());

                    // Spend
                    HWND hTitleSpend = text(L"Spend Momentum", g_hFontTitle, TAG_TEXT);
                    HWND hDescSpend = text(L"Did something worthwhile? Log it to spend the minutes you've earned.", g_hFontSmall, TAG_MUTED);
                    HWND bExecPhys = NULL, bExecMent = NULL, bExecWork = NULL, bExecChor = NULL;
                    auto buildCat = [&](int cID, int bID, const std::string& cat, HWND& outBtn) {
                        HWND hCombo = combo(CBS_DROPDOWNLIST, cID, g_hFontEmoji);
                        for (auto& t : g_CategorizedTasks[cat]) SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)t.name.c_str());
                        SendMessageW(hCombo, CB_SETCURSEL, 0, 0);
                        outBtn = button(L"Spend", bID, Theme::Primary());
                        return hCombo;
                    };
                    g_hComboPhysical = buildCat(ID_COMBO_PHYSICAL, ID_BTN_EXEC_PHYSICAL, "Physical", bExecPhys);
                    g_hComboMental   = buildCat(ID_COMBO_MENTAL, ID_BTN_EXEC_MENTAL, "Mental", bExecMent);
                    g_hComboWork     = buildCat(ID_COMBO_WORK, ID_BTN_EXEC_WORK, "Work", bExecWork);
                    g_hComboChores   = buildCat(ID_COMBO_CHORES, ID_BTN_EXEC_CHORES, "Chores", bExecChor);
                    g_hLblRecent = text(L"RECENT", fontCaps, TAG_MUTED);
                    g_hBtnFav1 = button(L"", ID_BTN_FAV1, Theme::Secondary());
                    g_hBtnFav2 = button(L"", ID_BTN_FAV2, Theme::Secondary());
                    g_hBtnFav3 = button(L"", ID_BTN_FAV3, Theme::Secondary());
                    SendMessageW(g_hBtnFav1, WM_SETFONT, (WPARAM)g_hFontEmoji, FALSE);
                    SendMessageW(g_hBtnFav2, WM_SETFONT, (WPARAM)g_hFontEmoji, FALSE);
                    SendMessageW(g_hBtnFav3, WM_SETFONT, (WPARAM)g_hFontEmoji, FALSE);

                    // Block
                    HWND hTitleBlock = text(L"Block an app or site", g_hFontTitle, TAG_TEXT);
                    HWND hDescBlock = text(L"Leave the bypass window empty to block it around the clock.", g_hFontSmall, TAG_MUTED);
                    HWND hLblBypass = text(L"BYPASS WINDOW", fontCaps, TAG_MUTED);
                    HWND hBtnHelp = button(L"?", ID_BTN_BYPASS_HELP, Theme::Secondary());
                    g_hComboAppBlock = combo(CBS_DROPDOWN | CBS_AUTOHSCROLL, 0, g_hFontNormal);
                    SendMessageW(g_hComboAppBlock, CB_SETCUEBANNER, 0, (LPARAM)L"App, e.g. steam.exe");
                    PopulateInstalledAppsCombo(g_hComboAppBlock);
                    g_hEditAppTime = edit(L"18:00-19:00");
                    HWND bAddApp = button(L"Block app", ID_BTN_ADD_APP, Theme::Primary());
                    g_hEditWebBlock = edit(L"Website, e.g. reddit.com");
                    g_hEditWebTime = edit(L"18:00-19:00");
                    HWND bAddWeb = button(L"Block site", ID_BTN_ADD_WEB, Theme::Primary());

                    // Active blocks
                    HWND hTitleBlocks = text(L"Active blocks", g_hFontTitle, TAG_TEXT);
                    g_hListBlocks = list(ID_LIST_BLOCKS);
                    HWND hHintRemove = text(L"Removing takes three days. Pauses are booked a day ahead.", g_hFontSmall, TAG_MUTED);
                    HWND bPauseBlock = button(L"Schedule pause", ID_BTN_PAUSE_BLOCK, Theme::Secondary());
                    HWND bRemoveBlock = button(L"Remove block", ID_BTN_REMOVE_BLOCK, Theme::Danger());

                    // Habit swaps
                    HWND hTitleSwaps = text(L"Habit swaps", g_hFontTitle, TAG_TEXT);
                    HWND hDescSwaps = text(L"When a block fires, open something better instead.", g_hFontSmall, TAG_MUTED);
                    g_hComboRedirectTrigger = combo(CBS_DROPDOWNLIST, 0, g_hFontNormal);
                    HWND hArrow = text(L"→", g_hFontTitle, TAG_MUTED, SS_CENTER);
                    g_hComboRedirectTarget = combo(CBS_DROPDOWNLIST, 0, g_hFontNormal);
                    for (const auto& t : curRedirectTargets) SendMessageW(g_hComboRedirectTarget, CB_ADDSTRING, 0, (LPARAM)RHC::Utils::utf8_to_wstring(t).c_str());
                    SendMessageW(g_hComboRedirectTarget, CB_SETCURSEL, 0, 0);
                    g_hEditRedirectCustom = edit(L"or your own URL / app");
                    HWND bAddRedirect = button(L"Add swap", ID_BTN_ADD_REDIRECT, Theme::Primary());
                    g_hListRedirects = list(ID_LIST_REDIRECTS);

                    // Today
                    HWND hTitleToday = text(L"Today", g_hFontTitle, TAG_TEXT);
                    HWND hTitleEarned = text(L"EARNED", fontCaps, TAG_MUTED);
                    HWND hTitleSpent = text(L"SPENT", fontCaps, TAG_MUTED);
                    g_hListEarned = list(ID_LIST_EARNED);
                    g_hListSpent = list(ID_LIST_SPENT);

                    HWND bDevConsole = button(L"Developer console", ID_BTN_DEV_CONSOLE, Theme::Ghost(Palette::Bg));
                    SendMessageW(bDevConsole, WM_SETFONT, (WPARAM)g_hFontSmall, FALSE);

                    for (HWND c : { g_hComboAppBlock, g_hComboRedirectTrigger, g_hComboRedirectTarget,
                                    g_hComboPhysical, g_hComboMental, g_hComboWork, g_hComboChores }) {
                        SetWindowSubclass(c, ComboWheelProc, 1, 0);
                        FlatCombo::Attach(c);
                    }

                    // ---- Layout: a column of cards ----
                    // No hwnd on the root: Arrange would SetWindowPos the dashboard itself to
                    // its own client rect (moving it to the screen corner and shrinking it)
                    g_dashboardLayout = new UINode();
                    CSSEngine::ParseInline("padding: 20px 20px 12px 20px; flex-direction: column; align-items: stretch;", g_dashboardLayout->style, g_dashboardLayout->layout);

                    auto add = [](UINode* parent, HWND h, const std::string& css) {
                        UINode* n = new UINode(h);
                        CSSEngine::ParseInline(css, n->style, n->layout);
                        parent->AddChild(n);
                        return n;
                    };
                    auto px = [](int v) { return std::to_string(v) + "px"; };
                    const std::string cardCss = "background: " + Palette::Css(Palette::Card) + "; border: 1px solid " + Palette::Css(Palette::CardBorder) +
                                                "; border-radius: 12px; flex-direction: column; align-items: stretch; margin-bottom: 14px;";
                    const std::string fieldCss = "background: " + Palette::Css(Palette::Field) + "; border: 1px solid " + Palette::Css(Palette::FieldBorder) +
                                                 "; border-radius: 8px; flex-direction: row; align-items: center;";
                    auto card = [&](HWND title, HWND desc) {
                        UINode* c = add(g_dashboardLayout, NULL, cardCss + " padding: 16px 18px 18px 18px;");
                        add(c, title, "height: 24px;");
                        if (desc) add(c, desc, "height: 18px; margin-top: 2px;");
                        return c;
                    };
                    auto row = [&](UINode* parent, int h, const std::string& extra = "") {
                        return add(parent, NULL, "height: " + px(h) + "; flex-direction: row; align-items: center; margin-top: 12px;" + extra);
                    };
                    // A text box or list inside a rounded field; the field lights up while it has focus
                    auto field = [&](UINode* parent, HWND h, const std::string& sizeCss, bool isList) {
                        UINode* f = add(parent, NULL, fieldCss + sizeCss + (isList ? " padding: 5px 4px;" : " padding: 0 12px;"));
                        add(f, h, isList ? "flex-grow: 1; align-self: stretch;" : "flex-grow: 1; height: 18px;");
                        g_fieldOf[h] = f;
                        return f;
                    };
                    auto fit = [](UINode* col) { col->layout.height = MeasureColumnHeight(col); };

                    // Momentum: the number, and the two settings windows beside it
                    UINode* hero = add(g_dashboardLayout, NULL, cardCss + " padding: 18px 20px; flex-direction: row; align-items: center; height: 124px;");
                    UINode* heroText = add(hero, NULL, "flex-grow: 1; height: 88px; flex-direction: column; margin-right: 16px;");
                    add(heroText, hLblMomentum, "height: 16px;");
                    add(heroText, g_hMomentumText, "height: 54px;");
                    add(heroText, hMomentumHint, "height: 18px;");
                    UINode* heroButtons = add(hero, NULL, "width: 190px; height: 82px; flex-direction: column;");
                    add(heroButtons, bOverride, "height: 36px; margin-bottom: 10px;");
                    add(heroButtons, bNightfall, "height: 36px;");

                    UINode* spend = card(hTitleSpend, hDescSpend);
                    for (auto pair : { std::make_pair(std::make_pair(g_hComboPhysical, bExecPhys), std::make_pair(g_hComboMental, bExecMent)),
                                       std::make_pair(std::make_pair(g_hComboWork, bExecWork), std::make_pair(g_hComboChores, bExecChor)) }) {
                        UINode* r = row(spend, FIELD_H);
                        add(r, pair.first.first, "flex-grow: 1; height: " + px(FIELD_H) + "; margin-right: 8px;");
                        add(r, pair.first.second, "width: 76px; height: " + px(FIELD_H) + "; margin-right: 18px;");
                        add(r, pair.second.first, "flex-grow: 1; height: " + px(FIELD_H) + "; margin-right: 8px;");
                        add(r, pair.second.second, "width: 76px; height: " + px(FIELD_H) + ";");
                    }
                    add(spend, g_hLblRecent, "height: 16px; margin-top: 16px;");
                    UINode* favs = row(spend, 36, " margin-top: 8px;");
                    add(favs, g_hBtnFav1, "flex-grow: 1; height: 36px; margin-right: 10px;");
                    add(favs, g_hBtnFav2, "flex-grow: 1; height: 36px; margin-right: 10px;");
                    add(favs, g_hBtnFav3, "flex-grow: 1; height: 36px;");
                    fit(spend);

                    UINode* block = card(hTitleBlock, hDescBlock);
                    UINode* labels = row(block, 18);
                    add(labels, NULL, "flex-grow: 1; height: 16px; margin-right: 8px;");
                    add(labels, hLblBypass, "width: 86px; height: 16px; margin-left: 2px; margin-right: 2px;");
                    add(labels, hBtnHelp, "width: 18px; height: 18px; margin-right: 30px;");
                    add(labels, NULL, "width: 110px; height: 16px;");
                    UINode* appRow = row(block, FIELD_H, " margin-top: 6px;");
                    add(appRow, g_hComboAppBlock, "flex-grow: 1; height: " + px(FIELD_H) + "; margin-right: 8px;");
                    field(appRow, g_hEditAppTime, "width: 130px; height: " + px(FIELD_H) + "; margin-right: 8px;", false);
                    add(appRow, bAddApp, "width: 110px; height: " + px(FIELD_H) + ";");
                    UINode* webRow = row(block, FIELD_H, " margin-top: 10px;");
                    field(webRow, g_hEditWebBlock, "flex-grow: 1; height: " + px(FIELD_H) + "; margin-right: 8px;", false);
                    field(webRow, g_hEditWebTime, "width: 130px; height: " + px(FIELD_H) + "; margin-right: 8px;", false);
                    add(webRow, bAddWeb, "width: 110px; height: " + px(FIELD_H) + ";");
                    fit(block);

                    UINode* blocks = card(hTitleBlocks, NULL);
                    field(blocks, g_hListBlocks, "height: 136px; margin-top: 12px;", true);
                    UINode* removeRow = row(blocks, FIELD_H);
                    add(removeRow, hHintRemove, "flex-grow: 1; height: 18px; margin-right: 12px;");
                    add(removeRow, bPauseBlock, "width: 140px; height: " + px(FIELD_H) + "; margin-right: 8px;");
                    add(removeRow, bRemoveBlock, "width: 130px; height: " + px(FIELD_H) + ";");
                    fit(blocks);

                    UINode* swaps = card(hTitleSwaps, hDescSwaps);
                    UINode* swapRow = row(swaps, FIELD_H);
                    add(swapRow, g_hComboRedirectTrigger, "flex-grow: 1; height: " + px(FIELD_H) + "; margin-right: 6px;");
                    add(swapRow, hArrow, "width: 22px; height: 22px; margin-right: 6px;");
                    add(swapRow, g_hComboRedirectTarget, "flex-grow: 1; height: " + px(FIELD_H) + "; margin-right: 8px;");
                    field(swapRow, g_hEditRedirectCustom, "width: 170px; height: " + px(FIELD_H) + "; margin-right: 8px;", false);
                    add(swapRow, bAddRedirect, "width: 96px; height: " + px(FIELD_H) + ";");
                    field(swaps, g_hListRedirects, "height: 76px; margin-top: 12px;", true);
                    fit(swaps);

                    UINode* today = card(hTitleToday, NULL);
                    UINode* ledgers = add(today, NULL, "height: 172px; flex-direction: row; align-items: stretch; margin-top: 12px;");
                    UINode* earnedCol = add(ledgers, NULL, "flex-grow: 1; flex-direction: column; margin-right: 14px;");
                    add(earnedCol, hTitleEarned, "height: 16px; margin-bottom: 6px;");
                    field(earnedCol, g_hListEarned, "height: 150px;", true);
                    UINode* spentCol = add(ledgers, NULL, "flex-grow: 1; flex-direction: column;");
                    add(spentCol, hTitleSpent, "height: 16px; margin-bottom: 6px;");
                    field(spentCol, g_hListSpent, "height: 150px;", true);
                    fit(today);

                    UINode* footer = add(g_dashboardLayout, NULL, "height: 30px; flex-direction: row; justify-content: center; align-items: center;");
                    add(footer, bDevConsole, "width: 170px; height: 28px;");

                    // Size the window to fit the layout, but no taller than the work area;
                    // if it's cut short, add room for the scroll bar and let it scroll.
                    g_dashContentHeight = MeasureColumnHeight(g_dashboardLayout);
                    RECT want = { 0, 0, RHC::UI::Dpi::Scale(784), g_dashContentHeight };
                    AdjustWindowRectEx(&want, GetWindowLong(hwnd, GWL_STYLE) & ~WS_VSCROLL, FALSE, GetWindowLong(hwnd, GWL_EXSTYLE));
                    RECT work; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
                    int winW = want.right - want.left;
                    int winH = want.bottom - want.top;
                    if (winH > work.bottom - work.top) {
                        winH = work.bottom - work.top;
                        winW += GetSystemMetrics(SM_CXVSCROLL);
                    }
                    RECT cur; GetWindowRect(hwnd, &cur);
                    int winX = std::clamp((int)cur.left, (int)work.left, std::max((int)work.left, (int)work.right - winW));
                    int winY = std::clamp((int)cur.top, (int)work.top, std::max((int)work.top, (int)work.bottom - winH));
                    SetWindowPos(hwnd, NULL, winX, winY, winW, winH, SWP_NOZORDER | SWP_NOACTIVATE);

                    // Arrange now as well: WM_SIZE won't fire if the size didn't change
                    LayoutDashboard(hwnd);

                    RefreshBlockListUI();
                    return 0;
                }
                case WM_ERASEBKGND:
                    return 1; // WM_PAINT fills everything
                case WM_PAINT: {
                    PAINTSTRUCT ps;
                    HDC hdcPaint = BeginPaint(hwnd, &ps);
                    RECT rc; GetClientRect(hwnd, &rc);
                    {
                        DoubleBuffer buffer(hdcPaint, &rc);
                        PaintBackdrop(buffer.getDC(), rc);
                    }
                    EndPaint(hwnd, &ps);
                    return 0;
                }
                case WM_PRINTCLIENT: {
                    // Buttons and combos ask for this to paint behind their rounded corners
                    RECT rc; GetClientRect(hwnd, &rc);
                    PaintBackdrop((HDC)wParam, rc);
                    return 0;
                }
                case WM_MEASUREITEM: {
                    auto* mi = (MEASUREITEMSTRUCT*)lParam;
                    if (mi->CtlType == ODT_LISTBOX) { mi->itemHeight = Dpi::Scale(30); return TRUE; }
                    if (FlatCombo::OnMeasureItem(mi, Dpi::Scale(FIELD_H))) return TRUE;
                    break;
                }
                case WM_DRAWITEM: {
                    auto* di = (DRAWITEMSTRUCT*)lParam;
                    if (di->CtlType == ODT_LISTBOX) { DrawListRow(di); return TRUE; }
                    if (FlatCombo::OnDrawItem(di)) return TRUE;
                    break;
                }
                case WM_SIZE: {
                    LayoutDashboard(hwnd);
                    return 0;
                }
                case WM_VSCROLL: {
                    RECT rc; GetClientRect(hwnd, &rc);
                    int y = g_dashScrollY;
                    switch (LOWORD(wParam)) {
                        case SB_LINEUP:   y -= RHC::UI::Dpi::Scale(40); break;
                        case SB_LINEDOWN: y += RHC::UI::Dpi::Scale(40); break;
                        case SB_PAGEUP:   y -= rc.bottom; break;
                        case SB_PAGEDOWN: y += rc.bottom; break;
                        case SB_TOP:      y = 0; break;
                        case SB_BOTTOM:   y = g_dashContentHeight; break;
                        case SB_THUMBTRACK:
                        case SB_THUMBPOSITION: {
                            SCROLLINFO si = { sizeof(si), SIF_TRACKPOS };
                            GetScrollInfo(hwnd, SB_VERT, &si);
                            y = si.nTrackPos;
                            break;
                        }
                    }
                    ScrollDashboardTo(hwnd, y);
                    return 0;
                }
                case WM_MOUSEWHEEL: {
                    // Reaches here when the control under the mouse doesn't scroll itself
                    int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                    ScrollDashboardTo(hwnd, g_dashScrollY - MulDiv(delta, RHC::UI::Dpi::Scale(60), WHEEL_DELTA));
                    return 0;
                }
                // Brushes made once: a brush per message leaks GDI handles
                case WM_CTLCOLORSTATIC: {
                    // Every label sits on a card; its tag says what colour its text is
                    static HBRUSH br = CreateSolidBrush(Palette::Card);
                    HDC hdc = (HDC)wParam;
                    LONG_PTR tag = GetWindowLongPtrW((HWND)lParam, GWLP_USERDATA);
                    SetTextColor(hdc, tag == TAG_MUTED ? Palette::Muted : tag == TAG_ACCENT ? Palette::Accent : Palette::Text);
                    SetBkColor(hdc, Palette::Card);
                    return (LRESULT)br;
                }
                case WM_CTLCOLORLISTBOX:
                case WM_CTLCOLOREDIT: {
                    static HBRUSH br = CreateSolidBrush(Palette::Field);
                    HDC hdc = (HDC)wParam;
                    SetTextColor(hdc, Palette::Text);
                    SetBkColor(hdc, Palette::Field);
                    return (LRESULT)br;
                }
                case WM_COMMAND: {
                    int id = LOWORD(wParam);
                    
                    switch (HIWORD(wParam)) {
                        case EN_SETFOCUS: case LBN_SETFOCUS: SetFieldFocus(hwnd, (HWND)lParam, true); break;
                        case EN_KILLFOCUS: case LBN_KILLFOCUS: SetFieldFocus(hwnd, (HWND)lParam, false); break;
                    }
                    if (lParam && HIWORD(wParam) >= CBN_SELCHANGE && HIWORD(wParam) <= CBN_SELENDCANCEL) {
                        // A combo's face shows its selection and focus: redraw it after either changes
                        wchar_t cls[16] = {0};
                        GetClassNameW((HWND)lParam, cls, 16);
                        if (lstrcmpiW(cls, L"COMBOBOX") == 0) InvalidateRect((HWND)lParam, NULL, FALSE);
                    }

                    if (id == ID_BTN_DEV_CONSOLE) {
                        if (!g_DebugMode) {
                            AllocConsole();
                            FILE* fp;
                            freopen_s(&fp, "CONOUT$", "w", stdout);
                            freopen_s(&fp, "CONOUT$", "w", stderr);
                            std::cout << "========================================" << std::endl;
                            std::cout << "  RHC DEVELOPER CONSOLE INITIALIZED" << std::endl;
                            std::cout << "========================================" << std::endl;
                            std::cout << "[INFO] Awaiting UI Automation Scans..." << std::endl;
                            g_DebugMode = true;
                        } else {
                            FreeConsole();
                            g_DebugMode = false;
                        }
                    }

                    if (id == ID_BTN_BYPASS_HELP) {
                        CustomModal::Show(hwnd, L"Bypass Window Info", 
                            L"You CAN access this app or website during this time.\n\n"
                            L"Cannot overwrite to extend the bypass window, but can overwrite it to be smaller.");
                        return 0;
                    }

                    if (id == ID_BTN_ADD_REDIRECT) {
                        int trigIdx = SendMessageW(g_hComboRedirectTrigger, CB_GETCURSEL, 0, 0);
                        int targIdx = SendMessageW(g_hComboRedirectTarget, CB_GETCURSEL, 0, 0);
                        // A URL or app typed in the box wins over the list
                        wchar_t buf[256] = {0}; GetWindowTextW(g_hEditRedirectCustom, buf, 256);
                        std::string custom = RHC::Utils::wstring_to_utf8(buf);
                        custom.erase(0, std::min(custom.size(), custom.find_first_not_of(" 	")));
                        while (!custom.empty() && (custom.back() == ' ' || custom.back() == '	')) custom.pop_back();
                        if (trigIdx <= 0) {
                            CustomModal::Show(hwnd, L"Pick a block", L"Choose which block this swap is for first.");
                        } else if (custom.empty() && targIdx <= 0) {
                            CustomModal::Show(hwnd, L"Pick a destination", L"Choose where to go instead, or type your own URL or app.");
                        } else {
                            std::string trig = curRedirectTriggers[trigIdx];
                            std::string targ = !custom.empty() ? custom : curRedirectTargets[targIdx];
                            SetWindowTextW(g_hEditRedirectCustom, L"");
                            {
                                RHC::DatabaseManager db("rhc_state.db");
                                std::string cur = db.getString("REDIRECTS", "");
                                std::string newEntry = trig + "|" + targ;
                                db.putString("REDIRECTS", cur.empty() ? newEntry : cur + "," + newEntry);
                                RefreshRedirectsUI();
                            }
                        }
                    }

                    if (id == ID_BTN_PAUSE_BLOCK) {
                        int sel = SendMessageW(g_hListBlocks, LB_GETCURSEL, 0, 0);
                        if (sel == LB_ERR || sel < 0 || sel >= (int)g_blockTargets.size()) {
                            CustomModal::Show(hwnd, L"Select a block", L"Pick the block you want to pause from the list first.");
                        } else {
                            RHC::BlockPauses::Show(g_blockTargets[sel]);
                        }
                    }

                    if (id == ID_BTN_REMOVE_BLOCK) {
                        int sel = SendMessageW(g_hListBlocks, LB_GETCURSEL, 0, 0);
                        if (sel == LB_ERR) {
                            CustomModal::Show(hwnd, L"Select a block", L"Pick the block you want to remove from the list first.");
                        } else if (sel >= 0 && sel < (int)g_blockTargets.size()) {
                            std::string target = g_blockTargets[sel];
                            std::wstring line = RHC::Utils::utf8_to_wstring(target);
                            RHC::DatabaseManager db("rhc_state.db");
                            std::string pending = db.getString("PENDING_DELETIONS", "");
                            long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                            
                            bool found = false;
                            long long unlockTime = 0;
                            std::string newPending = "";

                            for (const auto& p : RHC::StringUtils::split(pending, ',')) {
                                if (p.empty()) continue;
                                auto pParts = RHC::StringUtils::split(p, '|');
                                if (pParts.size() == 2 && RHC::StringUtils::toLower(pParts[0]) == RHC::StringUtils::toLower(target)) {
                                    found = true;
                                    unlockTime = std::stoll(pParts[1]);
                                } else {
                                    if (!newPending.empty()) newPending += ",";
                                    newPending += p;
                                }
                            }

                            if (!found) {
                                // Schedule 3-day deletion lock-in countdown
                                long long targetUnlock = now + (3LL * 24LL * 60LL * 60LL * 1000LL);
                                std::string entry = target + "|" + std::to_string(targetUnlock);
                                db.putString("PENDING_DELETIONS", pending.empty() ? entry : pending + "," + entry);
                                CustomModal::Show(hwnd, L"Delayed Removal Initiated", L"Lock-in scheduled! " + line + L" will be unlocked and removed in exactly 3 days.");
                            } else {
                                if (now >= unlockTime) {
                                    // Deletion complete - execute removal from database lists
                                    db.putString("PENDING_DELETIONS", newPending);
                                    
                                    auto deleteFromList = [&db](const std::string& key, const std::string& targetVal) {
                                        std::string listStr = db.getString(key, "");
                                        std::string newList = "";
                                        for (const auto& entry : RHC::StringUtils::split(listStr, ',')) {
                                            if (entry.empty()) continue;
                                            auto parts = RHC::StringUtils::split(entry, '|');
                                            if (parts.size() >= 1 && RHC::StringUtils::toLower(parts[0]) == RHC::StringUtils::toLower(targetVal)) continue;
                                            if (!newList.empty()) newList += ",";
                                            newList += entry;
                                        }
                                        db.putString(key, newList);
                                    };
                                    deleteFromList("BLOCKLIST_EXE", target);
                                    deleteFromList("BLOCKLIST_WEB", target);
                                    RHC::BlockPauses::CancelAll(db, target);
                                    
                                    SyncHostsFileFromDB();
                                    CustomModal::Show(hwnd, L"Block Removed", L"Block on " + line + L" has been removed successfully.");
                                } else {
                                    long long diff = unlockTime - now;
                                    long long hours = diff / 3600000;
                                    long long mins = (diff % 3600000) / 60000;
                                    CustomModal::Show(hwnd, L"Removal Locked", L"Cannot remove yet. This block remains locked for another " + std::to_wstring(hours) + L" hours and " + std::to_wstring(mins) + L" minutes.");
                                }
                            }
                            RefreshBlockListUI();
                        }
                    }

                    if (id == ID_TRAY_OVERRIDE) RHC::SystemOverride::Show();
                    if (id == ID_TRAY_NIGHTFALL) RHC::NightfallUI::Show();
                    
                    if (id == ID_BTN_ADD_APP) {
                        wchar_t target[256], timeBuf[256]; 
                        GetWindowTextW(g_hComboAppBlock, target, 256); GetWindowTextW(g_hEditAppTime, timeBuf, 256);
                        
                        std::wstring timeStr(timeBuf);
                        std::wstring errMsg;
                        if (!RHC::Utils::ValidateTimeFormat(timeStr, errMsg)) {
                            RHC::Utils::ShowErrorModal(hwnd, L"Format Error", errMsg);
                        } else {
                            AddBlockItem(true, target, timeBuf); 
                            SetWindowTextW(g_hComboAppBlock, L""); 
                            SetWindowTextW(g_hEditAppTime, L"");
                        }
                    }
                    if (id == ID_BTN_ADD_WEB) {
                        wchar_t target[256], timeBuf[256]; 
                        GetWindowTextW(g_hEditWebBlock, target, 256); GetWindowTextW(g_hEditWebTime, timeBuf, 256);
                        
                        std::wstring timeStr(timeBuf);
                        std::wstring errMsg;
                        if (!RHC::Utils::ValidateTimeFormat(timeStr, errMsg)) {
                            RHC::Utils::ShowErrorModal(hwnd, L"Format Error", errMsg);
                        } else {
                            AddBlockItem(false, target, timeBuf); 
                            SetWindowTextW(g_hEditWebBlock, L""); 
                            SetWindowTextW(g_hEditWebTime, L"");
                        }
                    }

                    if (id == ID_BTN_EXEC_PHYSICAL) ProcessCategoryExecution(g_hComboPhysical);
                    if (id == ID_BTN_EXEC_MENTAL) ProcessCategoryExecution(g_hComboMental);
                    if (id == ID_BTN_EXEC_WORK) ProcessCategoryExecution(g_hComboWork);
                    if (id == ID_BTN_EXEC_CHORES) ProcessCategoryExecution(g_hComboChores);

                    if (id == ID_BTN_FAV1 && recentFavorites.size() > 0) ExecuteSpendTime(recentFavorites[0]);
                    if (id == ID_BTN_FAV2 && recentFavorites.size() > 1) ExecuteSpendTime(recentFavorites[1]);
                    if (id == ID_BTN_FAV3 && recentFavorites.size() > 2) ExecuteSpendTime(recentFavorites[2]);

                    return 0;
                }
                case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
                case WM_DESTROY: {
                    if (g_dashboardLayout) {
                        delete g_dashboardLayout;
                        g_dashboardLayout = nullptr;
                    }
                    g_fieldOf.clear();
                    return 0;
                }
            }
            return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        }
    }
}
