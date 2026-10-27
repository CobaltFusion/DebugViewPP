// application/DebugViewpp/GridTheme.h
#pragma once
#include "atleverything.h"
#include "Grid.h"
#include "ThemeManager.h"
#include "DebugViewppLib/Colors.h"
#include "Win32/Win32Lib.h"
#include <algorithm>
#include <iterator>

namespace fusion {
namespace debugviewpp {

namespace GridThemeDetail {

constexpr UINT_PTR kHeaderSubclassId = 0x47524844; // 'GRHD'

// The header of a details list has no dark look that gives light text (the ItemsView theme gives a dark background and black text):
// in the dark theme it is painted here, with the check box of the first column when it has one (HDS_CHECKBOXES).
inline void PaintHeaderDark(HWND header, CDCHandle dc)
{
    CRect client;
    ::GetClientRect(header, &client);
    const COLORREF background = Colors::WindowBackground();
    dc.FillSolidRect(&client, background);

    const int dpi = static_cast<int>(Win32::GetDpiForWindow(header));
    const int margin = MulDiv(6, dpi, 96);
    const int box = MulDiv(13, dpi, 96);
    HFONT font = reinterpret_cast<HFONT>(::SendMessageW(header, WM_GETFONT, 0, 0));
    HGDIOBJ oldFont = font != nullptr ? ::SelectObject(dc, font) : nullptr;
    ::SetBkMode(dc, TRANSPARENT);
    ::SetTextColor(dc, Colors::Text());

    const int count = static_cast<int>(::SendMessageW(header, HDM_GETITEMCOUNT, 0, 0));
    for (int i = 0; i < count; ++i)
    {
        RECT item = {};
        if (::SendMessageW(header, HDM_GETITEMRECT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item)) == 0)
            continue;
        wchar_t text[256] = {};
        HDITEMW info = {};
        info.mask = HDI_TEXT | HDI_FORMAT;
        info.pszText = text;
        info.cchTextMax = static_cast<int>(std::size(text)) - 1;
        ::SendMessageW(header, HDM_GETITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&info));

        RECT textRect = item;
        ::InflateRect(&textRect, -(std::min)(margin, static_cast<int>(item.right - item.left) / 6), 0); // narrow columns (B, F)
        if ((info.fmt & HDF_CHECKBOX) != 0)
        {
            RECT checkRect = {item.left + margin, (item.top + item.bottom - box) / 2, item.left + margin + box, (item.top + item.bottom + box) / 2};
            HBRUSH frame = ::CreateSolidBrush(Colors::Text());
            ::FrameRect(dc, &checkRect, frame);
            ::DeleteObject(frame);
            if ((info.fmt & HDF_CHECKED) != 0)
            {
                HPEN pen = ::CreatePen(PS_SOLID, (std::max)(1, MulDiv(2, dpi, 96)), Colors::Text());
                HGDIOBJ oldPen = ::SelectObject(dc, pen);
                const int w = checkRect.right - checkRect.left;
                ::MoveToEx(dc, checkRect.left + w / 5, checkRect.top + w / 2, nullptr);
                ::LineTo(dc, checkRect.left + w * 2 / 5, checkRect.bottom - w / 4);
                ::LineTo(dc, checkRect.right - w / 5, checkRect.top + w / 4);
                ::SelectObject(dc, oldPen);
                ::DeleteObject(pen);
            }
            textRect.left = checkRect.right + margin / 2;
        }
        UINT align = DT_LEFT;
        switch (info.fmt & HDF_JUSTIFYMASK)
        {
        case HDF_CENTER: align = DT_CENTER; break;
        case HDF_RIGHT: align = DT_RIGHT; break;
        default: break;
        }
        ::DrawTextW(dc, text, -1, &textRect, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT line = {item.right - 1, item.top + 2, item.right, item.bottom - 2};
        dc.FillSolidRect(&line, Colors::Separator());
    }
    if (oldFont != nullptr)
        ::SelectObject(dc, oldFont);
}

inline LRESULT CALLBACK HeaderProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    switch (msg)
    {
    case WM_ERASEBKGND:
        if (ThemeManager::Get().IsDark())
            return 1; // painted in WM_PAINT
        break;
    case WM_PAINT:
        if (ThemeManager::Get().IsDark())
        {
            PAINTSTRUCT ps;
            HDC dc = ::BeginPaint(hwnd, &ps);
            PaintHeaderDark(hwnd, CDCHandle(dc));
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        break;
    case WM_NCDESTROY: ::RemoveWindowSubclass(hwnd, HeaderProc, id); break;
    default: break;
    }
    return ::DefSubclassProc(hwnd, msg, wParam, lParam);
}

constexpr UINT_PTR kListColorSubclassId = 0x4752434C; // 'GRCL'

// The drop-down list of an in-place editor (the Type column) asks the editor for its colors, and the editor does not answer: the list
// stays light. The grid answers (CPropertyGridImpl::OnCtlColor), the request is passed to it.
inline LRESULT CALLBACK ListColorProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
    if (msg == WM_CTLCOLORLISTBOX)
        return ::SendMessageW(::GetParent(hwnd), msg, wParam, lParam);
    if (msg == WM_NCDESTROY)
        ::RemoveWindowSubclass(hwnd, ListColorProc, id);
    return ::DefSubclassProc(hwnd, msg, wParam, lParam);
}

} // namespace GridThemeDetail

// The property grid (the grids of the filter and the source dialogs) and its in-place editors follow the theme: the colors of the
// palette in the dark theme, the system colors otherwise. Call it when the grid is created and from OnThemeApplied().
inline void ApplyGridTheme(CPropertyGridCtrl& grid)
{
    auto& theme = ThemeManager::Get();
    if (theme.IsDark())
    {
        grid.SetColors({Colors::WindowBackground(), Colors::Text(), Colors::SelectionBackground(), Colors::SelectionText(),
            Colors::ButtonFaceDisabled(), Colors::TextDisabled(), Colors::Separator()});
    }
    else
    {
        grid.SetColors({::GetSysColor(COLOR_WINDOW), ::GetSysColor(COLOR_WINDOWTEXT), ::GetSysColor(COLOR_HIGHLIGHT),
            ::GetSysColor(COLOR_HIGHLIGHTTEXT), ::GetSysColor(COLOR_BTNFACE), ::GetSysColor(COLOR_GRAYTEXT), ::GetSysColor(COLOR_BTNFACE)});
    }
    if (grid.IsWindow())
    {
        theme.Compat().ApplyToControl(grid, NativeControlRole::ListView, theme.Kind());
        theme.Compat().ApplyToControl(grid.GetHeader(), NativeControlRole::Header, theme.Kind());
        ::SetWindowSubclass(grid.GetHeader(), GridThemeDetail::HeaderProc, GridThemeDetail::kHeaderSubclassId, 0);
        grid.GetHeader().Invalidate();
    }

    grid.OnInplaceCreated = [](HWND editor)
    {
        auto& current = ThemeManager::Get();
        wchar_t className[64] = {};
        ::GetClassNameW(editor, className, static_cast<int>(std::size(className)));
        if (_wcsicmp(className, L"Edit") == 0 || _wcsicmp(className, L"WTL_InplacePropertyEdit") == 0) // the superclass of the text editor
            current.Compat().ApplyToControl(editor, NativeControlRole::Edit, current.Kind());
        else if (_wcsicmp(className, L"ComboBox") == 0)
            ::SetWindowTheme(editor, current.IsDark() ? L"DarkMode_CFD" : nullptr, current.IsDark() ? L"Combobox" : nullptr);
        else if (_wcsicmp(className, L"Button") == 0)
            current.Compat().ApplyToControl(editor, NativeControlRole::Button, current.Kind());
        else if (_wcsnicmp(className, L"WTL_InplaceProperty", 19) == 0)
            ::SetWindowSubclass(editor, GridThemeDetail::ListColorProc, GridThemeDetail::kListColorSubclassId, 0);
    };
}

} // namespace debugviewpp
} // namespace fusion
