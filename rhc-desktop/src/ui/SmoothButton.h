#pragma once
#include <windows.h>
#include <map>
#include "Easing.h"
#include "Palette.h"

namespace RHC {
    namespace UI {
        struct Theme {
            COLORREF bgNormal = RGB(40, 44, 51);
            COLORREF bgHover  = RGB(52, 57, 66);
            COLORREF bgPress  = RGB(30, 33, 39);
            COLORREF textNormal = Palette::Text;
            COLORREF textHover  = RGB(255, 255, 255);
            COLORREF borderNormal = RGB(58, 63, 73);
            COLORREF borderHover  = RGB(84, 91, 104);
            float radius = 8.0f;

            // A filled green button for the main action in a group
            static Theme Primary() {
                Theme t;
                t.bgNormal = Palette::AccentFill; t.bgHover = Palette::AccentHover; t.bgPress = Palette::AccentPress;
                t.textNormal = RGB(255, 255, 255); t.textHover = RGB(255, 255, 255);
                t.borderNormal = Palette::AccentFill; t.borderHover = Palette::Accent;
                return t;
            }
            // Grey, for everything else
            static Theme Secondary() { return Theme(); }
            // For actions that take something away
            static Theme Danger() {
                Theme t;
                t.bgNormal = Palette::DangerFill; t.bgHover = Palette::DangerHover; t.bgPress = Palette::DangerFill;
                t.textNormal = Palette::Danger; t.textHover = RGB(254, 202, 202);
                t.borderNormal = Palette::DangerEdge; t.borderHover = Palette::Danger;
                return t;
            }
            // Text only, on the given background, until hovered
            static Theme Ghost(COLORREF bg) {
                Theme t;
                t.bgNormal = bg; t.bgHover = Palette::Field; t.bgPress = bg;
                t.textNormal = Palette::Muted; t.textHover = Palette::Text;
                t.borderNormal = bg; t.borderHover = Palette::FieldBorder;
                return t;
            }
        };

        struct AnimState {
            Theme theme;
            COLORREF currentBg;
            COLORREF currentBorder;
            float progress; // 0.0f to 1.0f

            bool isHovered;
            bool isPressed;
            bool isAnimating;
        };

        class SmoothButton {
        private:
            static std::map<HWND, AnimState> states;
            static LRESULT CALLBACK SubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

        public:
            // Call this on your standard Win32 Buttons to transform them into smooth animated engine components
            static void Attach(HWND hWnd, Theme customTheme = Theme());
        };
    }
}
