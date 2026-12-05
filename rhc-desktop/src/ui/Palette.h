#pragma once
#include <windows.h>
#include <string>
#include <cstdio>

namespace RHC {
    namespace UI {
        // The desktop app's colours, in one place so every window matches: a near-black
        // page, slightly lighter cards on it, darker fields in the cards, and one green
        // accent for the things you act on (and for Momentum itself).
        namespace Palette {
            const COLORREF Bg          = RGB(15, 16, 19);
            const COLORREF Card        = RGB(24, 26, 31);
            const COLORREF CardBorder  = RGB(38, 41, 48);
            const COLORREF Field       = RGB(32, 35, 41);
            const COLORREF FieldBorder = RGB(52, 56, 65);
            const COLORREF FieldHover  = RGB(40, 44, 51);
            const COLORREF Text        = RGB(236, 238, 241);
            const COLORREF Muted       = RGB(148, 154, 166);
            const COLORREF Faint       = RGB(98, 104, 116);
            const COLORREF Accent      = RGB(52, 211, 153);  // the Momentum figure, focus rings
            const COLORREF AccentFill  = RGB(5, 150, 105);   // primary buttons
            const COLORREF AccentHover = RGB(16, 185, 129);
            const COLORREF AccentPress = RGB(4, 120, 87);
            const COLORREF AccentTint  = RGB(22, 52, 44);    // a selected row
            const COLORREF Danger      = RGB(248, 113, 113);
            const COLORREF DangerFill  = RGB(58, 26, 29);
            const COLORREF DangerHover = RGB(86, 33, 37);
            const COLORREF DangerEdge  = RGB(110, 40, 44);

            // "#rrggbb", for the CSS strings the layout engine reads
            inline std::string Css(COLORREF c) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", GetRValue(c), GetGValue(c), GetBValue(c));
                return buf;
            }
        }
    }
}
