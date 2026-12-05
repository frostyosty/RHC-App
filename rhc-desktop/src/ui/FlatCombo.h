#pragma once
#include <windows.h>

namespace RHC {
    namespace UI {
        // Draws a combo box's closed face as a flat rounded field with a chevron, to match the
        // dashboard's text fields, instead of the light Windows 10 combo, and draws the rows of
        // its drop-down list dark. An editable combo (CBS_DROPDOWN) keeps its own edit box inside
        // the field, coloured by the parent's WM_CTLCOLOREDIT.
        namespace FlatCombo {
            // The combo must be CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, and its parent must pass its
            // WM_MEASUREITEM and WM_DRAWITEM here (each returns false for anything else)
            void Attach(HWND hCombo);
            // `fieldHeight` is the closed combo's full height in pixels
            bool OnMeasureItem(MEASUREITEMSTRUCT* mi, int fieldHeight);
            // Draws the rows of the open list: dark, the hovered one tinted green
            bool OnDrawItem(const DRAWITEMSTRUCT* di);
        }
    }
}
