#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "include/DatabaseManager.h"

namespace RHC {
    // Time off from one block, booked ahead: "let discord.exe through on Saturday from 7 pm to 9 pm".
    // Saved in BLOCK_PAUSES as "target|startMs|endMs,..." (ms since the epoch). The blocklist
    // entries themselves don't change, so a pause never loosens the block outside its own hours.
    //
    // What keeps it from being a way around a block in the moment:
    //  - a pause has to start at least MIN_NOTICE_HOURS after you book it,
    //  - it lasts at most MAX_HOURS, one pause per block per day, booked up to MAX_DAYS_AHEAD,
    //  - booking checks the time online (as System Override does), and so does the Guardian
    //    before it lets a block through, so setting the clock forward doesn't start one early.
    // Cancelling only makes things stricter, so you can cancel a pause any time, even mid-way.
    namespace BlockPauses {
        const int MIN_NOTICE_HOURS = 24;
        const int MAX_HOURS = 12;
        const int MAX_DAYS_AHEAD = 14;

        struct Pause { std::string target; long long startMs; long long endMs; };

        // The pauses not over yet, soonest first
        std::vector<Pause> Load(DatabaseManager& db);
        // Whether `target` (as it's written in the blocklist) is in a pause right now
        bool IsPaused(DatabaseManager& db, const std::string& target);
        // For the block list: "paused until 9:00 pm" or "pause Sat 20 Dec 7:00 pm", or "" for none
        std::string Summary(DatabaseManager& db, const std::string& target);
        // Drops every pause booked for `target` (when it's cancelled, or the block is removed)
        void CancelAll(DatabaseManager& db, const std::string& target);

        // The booking window for one block
        void Initialize(HINSTANCE hInstance);
        void Show(const std::string& target);
        HWND GetWindowHandle();
    }
}
