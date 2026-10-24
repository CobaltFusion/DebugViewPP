// Rescaling of a modeless child dialog (the find dialog and the filter bar in the rebar) when the DPI of the window changes.
// The pixel positions that CDialogResize keeps as the layout of reference are those of the DPI the dialog was created at. Windows
// itself rescales a child dialog on a DPI change (font, size, controls) on the versions that do it (measured on Windows 11: the
// font and the controls were already scaled when this runs, scaling them again gave double sized controls): this is detected with
// the font of the dialog, and then only the reference layout is updated.
// Template fonts are 8 points.

#pragma once

#include "Win32/Win32Lib.h"

namespace fusion {
namespace debugviewpp {

// font: the font owned by the dialog (its previous one is deleted). TDialog derives from CDialogImpl and CDialogResize.
template <class TDialog>
void RescaleDialogForDpi(TDialog& dlg, CFont& font, UINT oldDpi, UINT newDpi)
{
    LOGFONT dialogFont = {};
    if (HFONT current = dlg.GetFont())
        ::GetObject(current, sizeof(dialogFont), &dialogFont);
    const bool scaledBySystem = dialogFont.lfHeight != 0 && -dialogFont.lfHeight >= MulDiv(8, static_cast<int>(newDpi), 72) - 1;

    if (!scaledBySystem)
    {
        // the dialog itself keeps the font of its template (WM_SETFONT does not change what WM_GETFONT gives), so the current font is the one we set
        LOGFONT lf = dialogFont;
        if (!font.IsNull())
            ::GetObject(font.m_hFont, sizeof(lf), &lf);
        lf.lfHeight = Win32::ScaleBetweenDpi(lf.lfHeight, oldDpi, newDpi);
        CFont scaled;
        scaled.CreateFontIndirect(&lf);
        if (!scaled.IsNull())
        {
            for (HWND child = ::GetWindow(dlg, GW_CHILD); child != nullptr; child = ::GetWindow(child, GW_HWNDNEXT))
                ::SendMessage(child, WM_SETFONT, reinterpret_cast<WPARAM>(scaled.m_hFont), FALSE);
            if (!font.IsNull())
                font.DeleteObject();
            font.Attach(scaled.Detach());
        }

        // the controls: CDialogResize does not touch the top and the height of a control, and only the right edge or the position of the others
        for (HWND child = ::GetWindow(dlg, GW_CHILD); child != nullptr; child = ::GetWindow(child, GW_HWNDNEXT))
        {
            CRect rect;
            ::GetWindowRect(child, &rect);
            ::MapWindowPoints(nullptr, dlg, reinterpret_cast<LPPOINT>(&rect), 2);
            rect = Win32::ScaleRectBetweenDpi(rect, oldDpi, newDpi);
            ::SetWindowPos(child, nullptr, rect.left, rect.top, rect.Width(), rect.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    // the layout of reference of CDialogResize, in pixels at the old DPI
    for (int i = 0; i < dlg.m_arrData.GetSize(); ++i)
        dlg.m_arrData[i].m_rect = Win32::ScaleRectBetweenDpi(dlg.m_arrData[i].m_rect, oldDpi, newDpi);
    dlg.m_sizeDialog.cx = Win32::ScaleBetweenDpi(dlg.m_sizeDialog.cx, oldDpi, newDpi);
    dlg.m_sizeDialog.cy = Win32::ScaleBetweenDpi(dlg.m_sizeDialog.cy, oldDpi, newDpi);
    if (dlg.m_ptMinTrackSize.x != -1 && dlg.m_ptMinTrackSize.y != -1)
    {
        dlg.m_ptMinTrackSize.x = Win32::ScaleBetweenDpi(dlg.m_ptMinTrackSize.x, oldDpi, newDpi);
        dlg.m_ptMinTrackSize.y = Win32::ScaleBetweenDpi(dlg.m_ptMinTrackSize.y, oldDpi, newDpi);
    }

    // the new size of the dialog; the rebar band gives it its final width, the controls follow
    if (!scaledBySystem)
    {
        CRect rect;
        dlg.GetWindowRect(&rect);
        const int cx = Win32::ScaleBetweenDpi(rect.Width(), oldDpi, newDpi);
        const int cy = Win32::ScaleBetweenDpi(rect.Height(), oldDpi, newDpi);
        dlg.SetWindowPos(nullptr, 0, 0, cx, cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    CRect client;
    dlg.GetClientRect(&client);
    dlg.DlgResize_UpdateLayout(client.Width(), client.Height());
}

} // namespace debugviewpp
} // namespace fusion
