#include "BlockPauses.h"
#include "Globals.h"
#include "DesktopUtils.h"
#include "DashboardUI.h"
#include "SystemOverride.h"
#include "include/StringUtils.h"
#include "ui/CustomModal.h"
#include "ui/Form.h"
#include "ui/Palette.h"
#include "ui/Dpi.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cwchar>
#include <mutex>
using RHC::UI::Dpi;
using RHC::UI::Theme;
using RHC::UI::UINode;
namespace Form = RHC::UI::Form;
namespace Palette = RHC::UI::Palette;

namespace RHC {
    namespace BlockPauses {
        static const char* KEY = "BLOCK_PAUSES";
        static const long long HOUR_MS = 3600000LL;

        static long long LocalNowMs() {
            return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        }

        // The clock checked against the internet, so a clock set forward doesn't start a pause early.
        // It asks online at most every 10 minutes, or again as soon as the PC's clock jumps; offline
        // it goes by the PC's clock
        static long long TrustedNowMs() {
            static std::mutex m;
            static bool checked = false;
            static long long offset = 0, localAtCheck = 0;
            static ULONGLONG tickAtCheck = 0;
            std::lock_guard<std::mutex> lock(m);
            long long local = LocalNowMs();
            ULONGLONG tick = GetTickCount64();
            long long expected = localAtCheck + (long long)(tick - tickAtCheck);
            bool clockJumped = checked && (local - expected > 120000 || expected - local > 120000);
            if (!checked || clockJumped || tick - tickAtCheck > 10ULL * 60 * 1000) {
                long long net = RHC::SystemOverride::GetNetworkTimeMs();
                offset = net > 1600000000000LL ? net - local : 0;
                checked = true; localAtCheck = local; tickAtCheck = tick;
            }
            return local + offset;
        }

        static bool SameTarget(const std::string& a, const std::string& b) {
            return RHC::StringUtils::toLower(a) == RHC::StringUtils::toLower(b);
        }

        std::vector<Pause> Load(DatabaseManager& db) {
            std::vector<Pause> out;
            long long now = LocalNowMs();
            for (const auto& entry : RHC::StringUtils::split(db.getString(KEY, ""), ',')) {
                auto parts = RHC::StringUtils::split(entry, '|');
                if (parts.size() != 3 || parts[0].empty()) continue;
                try {
                    Pause p{ parts[0], std::stoll(parts[1]), std::stoll(parts[2]) };
                    if (p.endMs > now && p.endMs > p.startMs) out.push_back(p);
                } catch (...) {}
            }
            std::sort(out.begin(), out.end(), [](const Pause& a, const Pause& b) { return a.startMs < b.startMs; });
            return out;
        }

        static void Save(DatabaseManager& db, const std::vector<Pause>& pauses) {
            std::string s;
            for (const auto& p : pauses) {
                if (!s.empty()) s += ",";
                s += p.target + "|" + std::to_string(p.startMs) + "|" + std::to_string(p.endMs);
            }
            db.putString(KEY, s);
        }

        bool IsPaused(DatabaseManager& db, const std::string& target) {
            auto pauses = Load(db);
            auto inPause = [&](long long now) {
                for (const auto& p : pauses) if (SameTarget(p.target, target) && now >= p.startMs && now < p.endMs) return true;
                return false;
            };
            // The PC's clock first, which costs nothing; only a pause it says has started gets checked online
            return inPause(LocalNowMs()) && inPause(TrustedNowMs());
        }

        void CancelAll(DatabaseManager& db, const std::string& target) {
            auto pauses = Load(db);
            pauses.erase(std::remove_if(pauses.begin(), pauses.end(), [&](const Pause& p) { return SameTarget(p.target, target); }), pauses.end());
            Save(db, pauses);
        }

        static tm LocalTm(long long ms) {
            time_t t = (time_t)(ms / 1000);
            tm out = *std::localtime(&t);
            return out;
        }

        // "7:00 pm"
        static std::string Clock(long long ms) {
            tm t = LocalTm(ms);
            char buf[32];
            snprintf(buf, sizeof(buf), "%d:%02d %s", t.tm_hour % 12 == 0 ? 12 : t.tm_hour % 12, t.tm_min, t.tm_hour < 12 ? "am" : "pm");
            return buf;
        }

        // "Sat 20 Dec"
        static std::string Day(long long ms) {
            tm t = LocalTm(ms);
            char buf[32];
            strftime(buf, sizeof(buf), "%a %d %b", &t);
            std::string s = buf;
            if (s.size() > 4 && s[4] == '0') s.erase(4, 1);
            return s;
        }

        // Midnight at the start of the day `days` after the one `ms` falls on, in local time
        static long long DayStartMs(long long ms, int days) {
            tm t = LocalTm(ms);
            t.tm_mday += days; t.tm_hour = 0; t.tm_min = 0; t.tm_sec = 0; t.tm_isdst = -1;
            return (long long)mktime(&t) * 1000LL;
        }

        static std::string Describe(const Pause& p, long long now) {
            if (now >= p.startMs) return "now, until " + Clock(p.endMs);
            return Day(p.startMs) + ", " + Clock(p.startMs) + " to " + Clock(p.endMs);
        }

        std::string Summary(DatabaseManager& db, const std::string& target) {
            long long now = LocalNowMs();
            std::vector<Pause> mine;
            for (const auto& p : Load(db)) if (SameTarget(p.target, target)) mine.push_back(p);
            if (mine.empty()) return "";
            const Pause& first = mine.front();
            std::string s = now >= first.startMs ? "paused until " + Clock(first.endMs)
                                                 : "pause " + Day(first.startMs) + " " + Clock(first.startMs);
            if (mine.size() > 1) s += " (+" + std::to_string(mine.size() - 1) + ")";
            return s;
        }

        // ---- The booking window ----
        static HWND hwnd = NULL, hTarget = NULL, hDay = NULL, hStart = NULL, hLength = NULL, hBooked = NULL;
        static UINode* g_root = NULL;
        static std::string g_target;
        static const int ID_BOOK = 1, ID_CANCEL = 2, ID_DAY = 10, ID_START = 11, ID_LENGTH = 12;
        static const int LENGTH_MINUTES[] = { 30, 60, 120, 180, 240, 360, 480, 720 };
        static const wchar_t* LENGTH_NAMES[] = { L"30 minutes", L"1 hour", L"2 hours", L"3 hours", L"4 hours", L"6 hours", L"8 hours", L"12 hours" };

        static void FillDays() {
            int keep = (int)SendMessageW(hDay, CB_GETCURSEL, 0, 0);
            SendMessageW(hDay, CB_RESETCONTENT, 0, 0);
            long long now = LocalNowMs();
            for (int d = 1; d <= MAX_DAYS_AHEAD; d++) {
                std::string day = Day(DayStartMs(now, d));
                std::wstring label = RHC::Utils::utf8_to_wstring(d == 1 ? "Tomorrow, " + day : day);
                SendMessageW(hDay, CB_ADDSTRING, 0, (LPARAM)label.c_str());
            }
            SendMessageW(hDay, CB_SETCURSEL, keep >= 0 && keep < MAX_DAYS_AHEAD ? keep : 0, 0);
        }

        static void ShowBooked() {
            RHC::DatabaseManager db("rhc_state.db");
            long long now = LocalNowMs();
            std::string lines;
            int count = 0, shown = 0;
            for (const auto& p : Load(db)) {
                if (!SameTarget(p.target, g_target)) continue;
                count++;
                if (shown < 3) { lines += (lines.empty() ? "" : "\n") + Describe(p, now); shown++; }
            }
            if (count > shown) lines += " (and " + std::to_string(count - shown) + " more)";
            SetWindowLongPtrW(hBooked, GWLP_USERDATA, count ? Form::TEXT : Form::MUTED);
            SetWindowTextW(hBooked, count ? RHC::Utils::utf8_to_wstring(lines).c_str() : L"Nothing booked yet.");
            InvalidateRect(hBooked, NULL, TRUE);
        }

        static void Book() {
            int di = (int)SendMessageW(hDay, CB_GETCURSEL, 0, 0);
            int si = (int)SendMessageW(hStart, CB_GETCURSEL, 0, 0);
            int li = (int)SendMessageW(hLength, CB_GETCURSEL, 0, 0);
            if (di < 0 || si < 0 || li < 0 || g_target.empty()) return;

            long long local = LocalNowMs();
            tm t = LocalTm(local);
            t.tm_mday += di + 1; t.tm_hour = si / 2; t.tm_min = (si % 2) * 30; t.tm_sec = 0; t.tm_isdst = -1;
            long long start = (long long)mktime(&t) * 1000LL;
            long long end = start + LENGTH_MINUTES[li] * 60000LL;
            std::wstring what = RHC::Utils::utf8_to_wstring(g_target);

            // Checked online like System Override, and never earlier than the PC's own clock
            long long now = std::max(RHC::SystemOverride::GetTimeMs(), local);
            if (start < now + MIN_NOTICE_HOURS * HOUR_MS) {
                long long earliest = now + MIN_NOTICE_HOURS * HOUR_MS;
                RHC::UI::CustomModal::Show(hwnd, L"Too soon",
                    L"A pause has to be booked at least a day ahead. The earliest one can start is " +
                    RHC::Utils::utf8_to_wstring(Day(earliest) + " at " + Clock(earliest)) + L".");
                return;
            }

            RHC::DatabaseManager db("rhc_state.db");
            auto pauses = Load(db);
            long long day = DayStartMs(start, 0);
            for (const auto& p : pauses) {
                if (!SameTarget(p.target, g_target)) continue;
                if (DayStartMs(p.startMs, 0) == day) {
                    RHC::UI::CustomModal::Show(hwnd, L"One a day", what + L" already has a pause that day. Cancel it first to book a different one.");
                    return;
                }
                if (start < p.endMs && p.startMs < end) {
                    RHC::UI::CustomModal::Show(hwnd, L"Overlaps", L"That runs into another pause booked for " + what + L".");
                    return;
                }
            }

            pauses.push_back({ g_target, start, end });
            Save(db, pauses);
            ShowBooked();
            RHC::DashboardUI::RefreshBlockListUI();
            RHC::UI::CustomModal::Show(hwnd, L"Pause booked",
                what + L" is let through on " + RHC::Utils::utf8_to_wstring(Day(start) + " from " + Clock(start) + " to " + Clock(end)) + L".");
        }

        static void Cancel() {
            RHC::DatabaseManager db("rhc_state.db");
            std::wstring what = RHC::Utils::utf8_to_wstring(g_target);
            bool any = false;
            for (const auto& p : Load(db)) if (SameTarget(p.target, g_target)) any = true;
            if (!any) { RHC::UI::CustomModal::Show(hwnd, L"Nothing booked", L"There are no pauses booked for " + what + L"."); return; }
            CancelAll(db, g_target);
            ShowBooked();
            RHC::DashboardUI::RefreshBlockListUI();
            RHC::UI::CustomModal::Show(hwnd, L"Pauses cancelled", what + L" is blocked again around the clock.");
        }

        static LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            LRESULT handled = 0;
            if (Form::HandleMessage(hwnd, g_root, uMsg, wParam, lParam, handled)) return handled;
            switch (uMsg) {
                case WM_CREATE: {
                    HWND title = Form::Text(hwnd, L"Pause a block", Form::TitleFont(), Form::TEXT);
                    hTarget = Form::Text(hwnd, L"", Form::BodyFont(), Form::ACCENT);
                    HWND desc = Form::Text(hwnd, L"Book time off from this block at least a day ahead: up to 12 hours, one pause a day. You can cancel any time.", Form::BodyFont(), Form::MUTED);
                    HWND lblDay = Form::Text(hwnd, L"DAY", Form::CapsFont(), Form::MUTED);
                    HWND lblStart = Form::Text(hwnd, L"STARTS", Form::CapsFont(), Form::MUTED);
                    HWND lblLength = Form::Text(hwnd, L"FOR", Form::CapsFont(), Form::MUTED);
                    hDay = Form::Combo(hwnd, ID_DAY);
                    hStart = Form::Combo(hwnd, ID_START);
                    for (int i = 0; i < 48; i++) {
                        int h = i / 2;
                        wchar_t buf[16];
                        swprintf(buf, 16, L"%d:%02d %ls", h % 12 == 0 ? 12 : h % 12, (i % 2) * 30, h < 12 ? L"am" : L"pm");
                        SendMessageW(hStart, CB_ADDSTRING, 0, (LPARAM)buf);
                    }
                    SendMessageW(hStart, CB_SETCURSEL, 36, 0); // 6:00 pm
                    hLength = Form::Combo(hwnd, ID_LENGTH);
                    for (const wchar_t* name : LENGTH_NAMES) SendMessageW(hLength, CB_ADDSTRING, 0, (LPARAM)name);
                    SendMessageW(hLength, CB_SETCURSEL, 2, 0); // 2 hours
                    HWND lblBooked = Form::Text(hwnd, L"BOOKED", Form::CapsFont(), Form::MUTED);
                    hBooked = Form::Text(hwnd, L"", Form::BodyFont(), Form::MUTED);
                    HWND book = Form::Button(hwnd, L"Book pause", ID_BOOK, Theme::Primary());
                    HWND cancel = Form::Button(hwnd, L"Cancel pauses", ID_CANCEL, Theme::Secondary());

                    std::string fieldH = "height: " + std::to_string(Form::FIELD_H) + "px;";
                    std::string colH = "height: " + std::to_string(Form::FIELD_H + 22) + "px;";
                    UINode* card = Form::Card(g_root);
                    Form::Add(card, title, "height: 26px;");
                    Form::Add(card, hTarget, "height: 22px; margin-top: 2px;");
                    Form::Add(card, desc, "height: 40px; margin-top: 6px;");
                    UINode* pick = Form::Add(card, NULL, colH + " flex-direction: row; align-items: stretch; margin-top: 16px;");
                    struct Col { HWND label; HWND combo; int grow; bool last; };
                    for (const Col& c : { Col{ lblDay, hDay, 5, false }, Col{ lblStart, hStart, 3, false }, Col{ lblLength, hLength, 3, true } }) {
                        UINode* col = Form::Add(pick, NULL, "flex-grow: " + std::to_string(c.grow) + "; " + colH + " flex-direction: column;" + (c.last ? "" : " margin-right: 10px;"));
                        Form::Add(col, c.label, "height: 16px; margin-bottom: 6px;");
                        Form::Add(col, c.combo, fieldH);
                    }
                    Form::Add(card, lblBooked, "height: 16px; margin-top: 18px;");
                    Form::Add(card, hBooked, "height: 62px; margin-top: 6px;");
                    UINode* buttons = Form::Add(card, NULL, "height: 38px; flex-direction: row; align-items: stretch; margin-top: 12px;");
                    Form::Add(buttons, book, "flex-grow: 1; height: 38px; margin-right: 10px;");
                    Form::Add(buttons, cancel, "flex-grow: 1; height: 38px;");
                    Form::Fit(hwnd, g_root, card, 460);
                    return 0;
                }
                case WM_COMMAND:
                    if (HIWORD(wParam) == BN_CLICKED) {
                        if (LOWORD(wParam) == ID_BOOK) Book();
                        if (LOWORD(wParam) == ID_CANCEL) Cancel();
                    }
                    return 0;
                case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
            }
            return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        }

        void Initialize(HINSTANCE hInstance) {
            WNDCLASSW wc = {0}; wc.lpfnWndProc = WndProc; wc.hInstance = hInstance; wc.lpszClassName = L"RHC_BlockPause";
            wc.hbrBackground = CreateSolidBrush(Palette::Bg); wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APPICON)); RegisterClassW(&wc);
            // Sized to fit its card in WM_CREATE
            hwnd = CreateWindowExW(0, L"RHC_BlockPause", L"Pause a block", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                                   CW_USEDEFAULT, CW_USEDEFAULT, Dpi::Scale(460), Dpi::Scale(400), NULL, NULL, hInstance, NULL);
            RHC::Utils::ApplyDarkTitleBar(hwnd);
        }

        void Show(const std::string& target) {
            g_target = target;
            SetWindowTextW(hTarget, RHC::Utils::utf8_to_wstring(target).c_str());
            FillDays();
            ShowBooked();
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
        }

        HWND GetWindowHandle() { return hwnd; }
    }
}
