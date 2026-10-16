// (C) Copyright Intrasec 2026.
#include "IconSetNameDlg.h"

#include <uxtheme.h>
#include "DebugViewppLib/Colors.h"

namespace fusion {
namespace debugviewpp {

CIconSetNameDlg::CIconSetNameDlg(std::wstring initialName, ToolbarIconSet::Roots roots) :
    m_name(std::move(initialName)),
    m_roots(std::move(roots))
{
}

BOOL CIconSetNameDlg::OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
{
    CenterWindow(GetParent());
    SendDlgItemMessage(IDC_ICONSET_NAME, EM_SETLIMITTEXT, ToolbarIconSet::kMaxNameLength, 0);
    SetDlgItemText(IDC_ICONSET_NAME, m_name.c_str());
    RefreshThemeResources();
    OnNameChanged(EN_CHANGE, IDC_ICONSET_NAME, GetDlgItem(IDC_ICONSET_NAME));
    GotoDlgCtrl(GetDlgItem(IDC_ICONSET_NAME));
    SendDlgItemMessage(IDC_ICONSET_NAME, EM_SETSEL, 0, -1);
    return FALSE; // focus set explicitly
}

void CIconSetNameDlg::OnDestroy()
{
    if (m_darkBrush)
    {
        DeleteObject(m_darkBrush);
        m_darkBrush = nullptr;
    }
}

std::wstring CIconSetNameDlg::GetEnteredName() const
{
    CWindow edit(GetDlgItem(IDC_ICONSET_NAME));
    const int length = edit.GetWindowTextLength();
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    const int copied = edit.GetWindowText(text.data(), length + 1);
    text.resize(static_cast<size_t>(copied));
    return text;
}

void CIconSetNameDlg::OnNameChanged(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    const auto check = ToolbarIconSet::ValidateNewSetName(GetEnteredName(), m_roots);
    const wchar_t* message = L"";
    if (check == ToolbarIconSet::NameCheck::Invalid)
        message = L"Invalid name. Use letters, digits, spaces and - _ . ( ) + (64 characters at most).";
    else if (check == ToolbarIconSet::NameCheck::AlreadyExists)
        message = L"This name already exists.";
    SetDlgItemText(IDC_ICONSET_MESSAGE, message);
    ::EnableWindow(GetDlgItem(IDOK), check == ToolbarIconSet::NameCheck::Ok);
}

void CIconSetNameDlg::OnOk(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
{
    const auto name = GetEnteredName();
    if (ToolbarIconSet::ValidateNewSetName(name, m_roots) != ToolbarIconSet::NameCheck::Ok)
        return; // OK is disabled in that case; guards the Enter key
    m_name = name;
    EndDialog(nID);
}

void CIconSetNameDlg::OnCancel(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
{
    EndDialog(nID);
}

void CIconSetNameDlg::RecreateThemeBrush()
{
    if (m_darkBrush)
    {
        DeleteObject(m_darkBrush);
        m_darkBrush = nullptr;
    }
    if (IsWindow())
        m_darkBrush = CreateSolidBrush(Colors::ChromeBackground());
}

void CIconSetNameDlg::RefreshThemeResources()
{
    RecreateThemeBrush();
    const ThemeKind kind = ThemeManager::Get().Kind();
    const bool dark = (kind == ThemeKind::Dark);

    ThemeManager::Get().Compat().SetTitleBarDark(m_hWnd, dark);

    HWND hEdit = GetDlgItem(IDC_ICONSET_NAME);
    if (::IsWindow(hEdit))
    {
        ThemeManager::Get().Compat().ApplyToControl(hEdit, NativeControlRole::Edit, kind);
        // same as FindDlg: the themed border of a small WS_BORDER EDIT is drawn almost white in the dark theme
        ::SetWindowTheme(hEdit, dark ? L"" : nullptr, dark ? L"" : nullptr);
    }
    for (int id : {IDOK, IDCANCEL})
    {
        HWND hBtn = GetDlgItem(id);
        if (::IsWindow(hBtn))
            ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
    }
    Invalidate();
}

BOOL CIconSetNameDlg::OnEraseBkgnd(CDCHandle dc)
{
    if (ThemeManager::Get().IsDark() && m_darkBrush)
    {
        CRect rc;
        GetClientRect(&rc);
        dc.FillRect(&rc, m_darkBrush);
        return TRUE;
    }
    SetMsgHandled(FALSE); // light theme: the default dialog background
    return FALSE;
}

LRESULT CIconSetNameDlg::OnCtlColor(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/)
{
    if (!ThemeManager::Get().IsDark() || !m_darkBrush)
    {
        SetMsgHandled(FALSE);
        return 0;
    }
    CDCHandle dc(reinterpret_cast<HDC>(wParam));
    dc.SetTextColor(Colors::Text());
    dc.SetBkColor(Colors::ChromeBackground());
    return reinterpret_cast<LRESULT>(m_darkBrush);
}

LRESULT CIconSetNameDlg::OnButtonCustomDraw(LPNMHDR pnmh)
{
    const int id = static_cast<int>(pnmh->idFrom);
    if ((id != IDOK && id != IDCANCEL) || !ThemeManager::Get().IsDark())
    {
        SetMsgHandled(FALSE);
        return CDRF_DODEFAULT;
    }

    LPNMCUSTOMDRAW pcd = reinterpret_cast<LPNMCUSTOMDRAW>(pnmh);
    if (pcd->dwDrawStage != CDDS_PREPAINT)
        return CDRF_DODEFAULT;

    CDCHandle dc(pcd->hdc);
    CRect rc(pcd->rc);
    const bool pressed = (pcd->uItemState & CDIS_SELECTED) != 0;
    const bool hot = (pcd->uItemState & CDIS_HOT) != 0;
    const bool disabled = (pcd->uItemState & CDIS_DISABLED) != 0;
    const COLORREF face = pressed ? RGB(40, 40, 40) : hot ? RGB(65, 65, 65) : RGB(51, 51, 51);

    dc.FillSolidRect(&rc, face);
    CPen pen;
    pen.CreatePen(PS_SOLID, 1, Colors::Separator());
    HPEN hOldPen = dc.SelectPen(pen);
    HBRUSH hOldBrush = dc.SelectStockBrush(NULL_BRUSH);
    dc.Rectangle(&rc);
    dc.SelectPen(hOldPen);
    dc.SelectBrush(hOldBrush);

    WCHAR text[64] = {};
    ::GetWindowTextW(pcd->hdr.hwndFrom, text, 64);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(disabled ? RGB(120, 120, 120) : Colors::Text());
    dc.DrawText(text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (pcd->uItemState & CDIS_FOCUS)
    {
        CRect focusRc(rc);
        focusRc.DeflateRect(3, 3);
        ::DrawFocusRect(pcd->hdc, &focusRc);
    }
    return CDRF_SKIPDEFAULT;
}

} // namespace debugviewpp
} // namespace fusion