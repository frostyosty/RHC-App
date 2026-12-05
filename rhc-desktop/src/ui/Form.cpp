#include "Form.h"
#include "CSSEngine.h"
#include "FlexEngine.h"
#include "Renderer.h"
#include "DoubleBuffer.h"
#include "FlatCombo.h"
#include "Palette.h"
#include "Dpi.h"
#include <commctrl.h>
#include <map>

namespace RHC {
    namespace UI {
        namespace Form {
            // Which field node each edit sits in, per window, for the focus ring
            static std::map<HWND, UINode*> g_fieldOf;

            static HFONT MakeFont(int px, int weight) {
                return CreateFontW(Dpi::Scale(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            }
            HFONT TitleFont() { static HFONT f = MakeFont(19, FW_SEMIBOLD); return f; }
            HFONT BodyFont()  { static HFONT f = MakeFont(15, FW_NORMAL); return f; }
            HFONT SmallFont() { static HFONT f = MakeFont(13, FW_NORMAL); return f; }
            HFONT CapsFont()  { static HFONT f = MakeFont(12, FW_SEMIBOLD); return f; }
            static HFONT ButtonFont() { static HFONT f = MakeFont(14, FW_SEMIBOLD); return f; }

            HWND Text(HWND parent, const wchar_t* text, HFONT font, TextTag tag) {
                HWND h = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0, parent, NULL, NULL, NULL);
                SendMessageW(h, WM_SETFONT, (WPARAM)font, FALSE);
                SetWindowLongPtrW(h, GWLP_USERDATA, tag);
                return h;
            }

            HWND Button(HWND parent, const wchar_t* text, int id, const Theme& theme) {
                HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, parent, (HMENU)(UINT_PTR)id, NULL, NULL);
                SendMessageW(h, WM_SETFONT, (WPARAM)ButtonFont(), FALSE);
                SmoothButton::Attach(h, theme);
                return h;
            }

            HWND Edit(HWND parent, const wchar_t* text, const wchar_t* cue) {
                HWND h = CreateWindowExW(0, L"EDIT", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, parent, NULL, NULL, NULL);
                SendMessageW(h, WM_SETFONT, (WPARAM)BodyFont(), FALSE);
                if (cue) SendMessageW(h, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
                return h;
            }

            HWND Combo(HWND parent, int id) {
                HWND h = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                                         0, 0, 0, Dpi::Scale(200), parent, (HMENU)(UINT_PTR)id, NULL, NULL);
                SendMessageW(h, WM_SETFONT, (WPARAM)BodyFont(), FALSE);
                FlatCombo::Attach(h);
                return h;
            }

            UINode* Add(UINode* parent, HWND h, const std::string& css) {
                UINode* n = new UINode(h);
                CSSEngine::ParseInline(css, n->style, n->layout);
                parent->AddChild(n);
                return n;
            }

            UINode* Field(UINode* parent, HWND edit, const std::string& sizeCss) {
                UINode* f = Add(parent, NULL, "background: " + Palette::Css(Palette::Field) + "; border: 1px solid " + Palette::Css(Palette::FieldBorder) +
                                              "; border-radius: 8px; flex-direction: row; align-items: center; padding: 0 12px; " + sizeCss);
                Add(f, edit, "flex-grow: 1; height: 18px;");
                g_fieldOf[edit] = f;
                return f;
            }

            UINode* Card(UINode*& root) {
                root = new UINode(); // no hwnd: Arrange would move the window itself
                CSSEngine::ParseInline("padding: 16px; flex-direction: column; align-items: stretch;", root->style, root->layout);
                return Add(root, NULL, "background: " + Palette::Css(Palette::Card) + "; border: 1px solid " + Palette::Css(Palette::CardBorder) +
                                       "; border-radius: 12px; padding: 18px 20px 20px 20px; flex-direction: column; align-items: stretch;");
            }

            // Height of a column whose children all have fixed heights
            static int ColumnHeight(const UINode* n) {
                int h = n->style.padding.top + n->style.padding.bottom;
                for (const auto c : n->children) h += std::max(0, c->layout.height) + c->style.margin.top + c->style.margin.bottom;
                return h;
            }

            void Fit(HWND hwnd, UINode* root, UINode* card, int width) {
                card->layout.height = ColumnHeight(card);
                RECT want = { 0, 0, Dpi::Scale(width), ColumnHeight(root) };
                AdjustWindowRectEx(&want, GetWindowLong(hwnd, GWL_STYLE), FALSE, GetWindowLong(hwnd, GWL_EXSTYLE));
                SetWindowPos(hwnd, NULL, 0, 0, want.right - want.left, want.bottom - want.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                RECT rc; GetClientRect(hwnd, &rc);
                FlexEngine::Arrange(root, rc);
            }

            static void PaintBackdrop(HDC hdc, const RECT& rc, UINode* root) {
                static HBRUSH bg = CreateSolidBrush(Palette::Bg);
                FillRect(hdc, &rc, bg);
                if (root) Renderer::DrawNode(hdc, root);
            }

            bool HandleMessage(HWND hwnd, UINode* root, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result) {
                switch (msg) {
                    case WM_ERASEBKGND: result = 1; return true;
                    case WM_SIZE: {
                        RECT rc; GetClientRect(hwnd, &rc);
                        if (root) FlexEngine::Arrange(root, rc);
                        return false;
                    }
                    case WM_PAINT: {
                        PAINTSTRUCT ps;
                        HDC hdcPaint = BeginPaint(hwnd, &ps);
                        RECT rc; GetClientRect(hwnd, &rc);
                        {
                            DoubleBuffer buffer(hdcPaint, &rc);
                            PaintBackdrop(buffer.getDC(), rc, root);
                        }
                        EndPaint(hwnd, &ps);
                        result = 0; return true;
                    }
                    case WM_PRINTCLIENT: {
                        // Buttons and combos ask for this to paint behind their rounded corners
                        RECT rc; GetClientRect(hwnd, &rc);
                        PaintBackdrop((HDC)wParam, rc, root);
                        result = 0; return true;
                    }
                    case WM_CTLCOLORSTATIC: {
                        // Labels sit on the card; their tag says what colour their text is
                        static HBRUSH br = CreateSolidBrush(Palette::Card);
                        LONG_PTR tag = GetWindowLongPtrW((HWND)lParam, GWLP_USERDATA);
                        SetTextColor((HDC)wParam, tag == MUTED ? Palette::Muted : tag == ACCENT ? Palette::Accent : Palette::Text);
                        SetBkColor((HDC)wParam, Palette::Card);
                        result = (LRESULT)br; return true;
                    }
                    case WM_CTLCOLOREDIT:
                    case WM_CTLCOLORLISTBOX: {
                        static HBRUSH br = CreateSolidBrush(Palette::Field);
                        SetTextColor((HDC)wParam, Palette::Text);
                        SetBkColor((HDC)wParam, Palette::Field);
                        result = (LRESULT)br; return true;
                    }
                    case WM_MEASUREITEM:
                        if (FlatCombo::OnMeasureItem((MEASUREITEMSTRUCT*)lParam, Dpi::Scale(FIELD_H))) { result = TRUE; return true; }
                        return false;
                    case WM_DRAWITEM:
                        if (FlatCombo::OnDrawItem((const DRAWITEMSTRUCT*)lParam)) { result = TRUE; return true; }
                        return false;
                    case WM_COMMAND: {
                        // Light a field while its text box has focus; redraw a combo's face after it changes
                        HWND ctl = (HWND)lParam;
                        WORD code = HIWORD(wParam);
                        auto it = g_fieldOf.find(ctl);
                        if (it != g_fieldOf.end() && (code == EN_SETFOCUS || code == EN_KILLFOCUS)) {
                            it->second->style.borderColor = code == EN_SETFOCUS ? Palette::Accent : Palette::FieldBorder;
                            InvalidateRect(hwnd, &it->second->calculatedBounds, FALSE);
                        }
                        if (ctl && code >= CBN_SELCHANGE && code <= CBN_SELENDCANCEL) {
                            wchar_t cls[16] = {0};
                            GetClassNameW(ctl, cls, 16);
                            if (lstrcmpiW(cls, L"COMBOBOX") == 0) InvalidateRect(ctl, NULL, FALSE);
                        }
                        return false; // the window still handles its own commands
                    }
                }
                return false;
            }
        }
    }
}
