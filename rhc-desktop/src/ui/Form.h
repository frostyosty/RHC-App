#pragma once
#include <windows.h>
#include <string>
#include "UINode.h"
#include "SmoothButton.h"

namespace RHC {
    namespace UI {
        // The pieces of a small settings window in the dashboard's style (System Override,
        // Nightfall): one card on the page colour, labels, rounded fields, flat combos and
        // buttons, laid out with the flex engine. A window builds its controls and tree in
        // WM_CREATE, calls Fit, then passes every message to HandleMessage first.
        namespace Form {
            enum TextTag { TEXT = 0, MUTED = 1, ACCENT = 2 };
            const int FIELD_H = 34; // a field, combo or button row, at 100%

            HFONT TitleFont();
            HFONT BodyFont();
            HFONT SmallFont();
            HFONT CapsFont();

            HWND Text(HWND parent, const wchar_t* text, HFONT font, TextTag tag);
            HWND Button(HWND parent, const wchar_t* text, int id, const Theme& theme);
            HWND Edit(HWND parent, const wchar_t* text, const wchar_t* cue);
            HWND Combo(HWND parent, int id); // a flat drop-down list

            // A child node with its CSS; `h` may be NULL for a spacer or a container
            UINode* Add(UINode* parent, HWND h, const std::string& css);
            // A text box inside a rounded field that lights up while it has focus
            UINode* Field(UINode* parent, HWND edit, const std::string& sizeCss);
            // The window's root: the page, with one card filling it
            UINode* Card(UINode*& root);
            // Sets each column node's height from its children and sizes the window's client
            // area to `width` (at 100%) by the card's height
            void Fit(HWND hwnd, UINode* root, UINode* card, int width);

            // Paints the page and card, colours labels and fields, draws flat combos and lights
            // fields on focus. Returns true when it handled the message, with `result` set
            bool HandleMessage(HWND hwnd, UINode* root, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result);
        }
    }
}
