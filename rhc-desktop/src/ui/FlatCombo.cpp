#include "FlatCombo.h"
#include "DoubleBuffer.h"
#include "Dpi.h"
#include "Palette.h"
#include <commctrl.h>
#include <uxtheme.h>
#include <gdiplus.h>
#include <string>

namespace RHC {
    namespace UI {
        namespace FlatCombo {
            static const UINT_PTR SUBCLASS_ID = 0x464C4154; // 'FLAT'

            static void Paint(HWND hWnd, HDC hdcPaint) {
                RECT rc; GetClientRect(hWnd, &rc);
                DoubleBuffer buffer(hdcPaint, &rc);
                HDC hdc = buffer.getDC();

                // The card behind the rounded corners
                DrawThemeParentBackground(hWnd, hdc, &rc);

                bool focused = GetFocus() == hWnd || IsChild(hWnd, GetFocus()) || SendMessageW(hWnd, CB_GETDROPPEDSTATE, 0, 0);
                bool enabled = IsWindowEnabled(hWnd) != FALSE;
                {
                    Gdiplus::Graphics g(hdc);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

                    Gdiplus::REAL w = (Gdiplus::REAL)(rc.right - rc.left) - 1.0f;
                    Gdiplus::REAL h = (Gdiplus::REAL)(rc.bottom - rc.top) - 1.0f;
                    Gdiplus::REAL d = Dpi::ScaleF(8.0f) * 2.0f;
                    if (d > w) d = w;
                    if (d > h) d = h;
                    Gdiplus::GraphicsPath path;
                    path.AddArc(0.5f, 0.5f, d, d, 180, 90);
                    path.AddArc(0.5f + w - d, 0.5f, d, d, 270, 90);
                    path.AddArc(0.5f + w - d, 0.5f + h - d, d, d, 0, 90);
                    path.AddArc(0.5f, 0.5f + h - d, d, d, 90, 90);
                    path.CloseFigure();

                    COLORREF fill = Palette::Field, edge = focused ? Palette::Accent : Palette::FieldBorder;
                    Gdiplus::SolidBrush body(Gdiplus::Color(255, GetRValue(fill), GetGValue(fill), GetBValue(fill)));
                    g.FillPath(&body, &path);
                    Gdiplus::Pen border(Gdiplus::Color(255, GetRValue(edge), GetGValue(edge), GetBValue(edge)), 1.0f);
                    g.DrawPath(&border, &path);

                    // Chevron
                    Gdiplus::REAL cx = (Gdiplus::REAL)rc.right - Dpi::ScaleF(16.0f);
                    Gdiplus::REAL cy = (Gdiplus::REAL)(rc.top + rc.bottom) / 2.0f;
                    Gdiplus::REAL s = Dpi::ScaleF(4.0f);
                    Gdiplus::Pen chevron(Gdiplus::Color(255, GetRValue(Palette::Muted), GetGValue(Palette::Muted), GetBValue(Palette::Muted)), Dpi::ScaleF(1.5f));
                    chevron.SetStartCap(Gdiplus::LineCapRound); chevron.SetEndCap(Gdiplus::LineCapRound);
                    Gdiplus::PointF pts[3] = { {cx - s, cy - s / 2}, {cx, cy + s / 2}, {cx + s, cy - s / 2} };
                    g.DrawLines(&chevron, pts, 3);
                }

                // An editable combo's own edit box draws its text; a drop-down list's is ours
                if ((GetWindowLongPtrW(hWnd, GWL_STYLE) & 3) == CBS_DROPDOWNLIST) {
                    std::wstring text;
                    int sel = (int)SendMessageW(hWnd, CB_GETCURSEL, 0, 0);
                    if (sel != CB_ERR) {
                        int len = (int)SendMessageW(hWnd, CB_GETLBTEXTLEN, sel, 0);
                        if (len > 0) {
                            text.resize(len + 1);
                            SendMessageW(hWnd, CB_GETLBTEXT, sel, (LPARAM)&text[0]);
                            text.resize(len);
                        }
                    }
                    HFONT font = (HFONT)SendMessageW(hWnd, WM_GETFONT, 0, 0);
                    HGDIOBJ old = font ? SelectObject(hdc, font) : NULL;
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, enabled ? Palette::Text : Palette::Faint);
                    RECT tr = rc;
                    tr.left += Dpi::Scale(12);
                    tr.right -= Dpi::Scale(30);
                    DrawTextW(hdc, text.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                    if (old) SelectObject(hdc, old);
                }
            }

            // An editable combo puts its edit box at the top left of the face: centre it
            // vertically and give it the same left inset as a text field's text
            static void PlaceEdit(HWND hWnd) {
                COMBOBOXINFO info = { sizeof(info) };
                if (!GetComboBoxInfo(hWnd, &info) || !info.hwndItem || info.hwndItem == hWnd) return;
                RECT rc; GetClientRect(hWnd, &rc);
                HDC hdc = GetDC(info.hwndItem);
                HGDIOBJ old = SelectObject(hdc, (HFONT)SendMessageW(info.hwndItem, WM_GETFONT, 0, 0));
                TEXTMETRICW tm; GetTextMetricsW(hdc, &tm);
                SelectObject(hdc, old);
                ReleaseDC(info.hwndItem, hdc);
                int h = tm.tmHeight + 2;
                int x = Dpi::Scale(12);
                int w = (rc.right - rc.left) - x - Dpi::Scale(32);
                if (w > 0) SetWindowPos(info.hwndItem, NULL, x, (rc.bottom - rc.top - h) / 2, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            }

            static LRESULT CALLBACK Proc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
                switch (uMsg) {
                    case WM_PAINT: {
                        PAINTSTRUCT ps;
                        HDC hdc = BeginPaint(hWnd, &ps);
                        Paint(hWnd, hdc);
                        EndPaint(hWnd, &ps);
                        return 0;
                    }
                    case WM_PRINTCLIENT:
                        Paint(hWnd, (HDC)wParam);
                        return 0;
                    case WM_ERASEBKGND:
                        return 1;
                    case WM_SIZE: {
                        LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
                        PlaceEdit(hWnd);
                        return r;
                    }
                    case WM_SETFOCUS:
                    case WM_KILLFOCUS:
                    case WM_ENABLE:
                    case WM_LBUTTONDOWN:
                    case WM_LBUTTONUP:
                    case WM_KEYDOWN:
                    case WM_CHAR:
                    case CB_SETCURSEL:
                    case CB_RESETCONTENT:
                    case CB_SHOWDROPDOWN: {
                        // These can draw the stock face straight onto the screen, outside WM_PAINT
                        LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
                        InvalidateRect(hWnd, NULL, FALSE);
                        return r;
                    }
                    case WM_NCDESTROY:
                        RemoveWindowSubclass(hWnd, Proc, SUBCLASS_ID);
                        break;
                }
                return DefSubclassProc(hWnd, uMsg, wParam, lParam);
            }

            void Attach(HWND hCombo) {
                SetWindowSubclass(hCombo, Proc, SUBCLASS_ID, 0);
                PlaceEdit(hCombo);
                InvalidateRect(hCombo, NULL, TRUE);
            }

            bool OnMeasureItem(MEASUREITEMSTRUCT* mi, int fieldHeight) {
                if (mi->CtlType != ODT_COMBOBOX) return false;
                // Item -1 is the closed face, which is that plus the combo's 3px frame top and bottom
                mi->itemHeight = mi->itemID == (UINT)-1 ? fieldHeight - 6 : Dpi::Scale(30);
                return true;
            }

            bool OnDrawItem(const DRAWITEMSTRUCT* di) {
                if (di->CtlType != ODT_COMBOBOX) return false;
                if (di->itemState & ODS_COMBOBOXEDIT) {
                    // The closed face: ours is drawn in WM_PAINT
                    InvalidateRect(di->hwndItem, NULL, FALSE);
                    return true;
                }
                static HBRUSH field = CreateSolidBrush(Palette::Field);
                static HBRUSH hover = CreateSolidBrush(Palette::AccentTint);
                RECT rc = di->rcItem;
                FillRect(di->hDC, &rc, (di->itemState & ODS_SELECTED) ? hover : field);
                if (di->itemID == (UINT)-1) return true;

                int len = (int)SendMessageW(di->hwndItem, CB_GETLBTEXTLEN, di->itemID, 0);
                if (len <= 0) return true;
                std::wstring text(len + 1, L'\0');
                SendMessageW(di->hwndItem, CB_GETLBTEXT, di->itemID, (LPARAM)&text[0]);
                text.resize(len);
                HFONT font = (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0);
                HGDIOBJ old = font ? SelectObject(di->hDC, font) : NULL;
                SetBkMode(di->hDC, TRANSPARENT);
                SetTextColor(di->hDC, (di->itemState & ODS_SELECTED) ? Palette::Accent : Palette::Text);
                rc.left += Dpi::Scale(12);
                rc.right -= Dpi::Scale(8);
                DrawTextW(di->hDC, text.c_str(), -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                if (old) SelectObject(di->hDC, old);
                return true;
            }
        }
    }
}
