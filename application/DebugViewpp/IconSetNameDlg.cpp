// (C) Copyright Intrasec 2026.
#include "IconSetNameDlg.h"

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
    OnNameChanged(EN_CHANGE, IDC_ICONSET_NAME, GetDlgItem(IDC_ICONSET_NAME));
    GotoDlgCtrl(GetDlgItem(IDC_ICONSET_NAME));
    SendDlgItemMessage(IDC_ICONSET_NAME, EM_SETSEL, 0, -1);
    return FALSE; // focus set explicitly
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

} // namespace debugviewpp
} // namespace fusion