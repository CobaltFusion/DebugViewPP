// application/DebugViewpp/FontPickerDlg.h
#pragma once
#include "atleverything.h"
#include "DarkDialog.h"
#include "resource.h"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

namespace fusion {
namespace debugviewpp {

// The font of the log views. The ChooseFont dialog of the system has owner drawn lists that stay light in the dark theme (they are
// painted with the system colors), so this dialog replaces it: font name, size, bold, italic and a sample.
// The size is converted with the DPI of the window (what the views use), not with the one of the screen.
class CFontPickerDlg : public CDarkDialogImpl<CFontPickerDlg>
{
public:
    enum
    {
        IDD = IDD_FONTPICKER
    };

    CFontPickerDlg(const LOGFONT& initial, UINT dpi) :
        m_lf(initial),
        m_dpi(dpi)
    {
    }

    const LOGFONT& GetLogFont() const
    {
        return m_lf;
    }

    BEGIN_MSG_MAP_EX(CFontPickerDlg)
        CHAIN_MSG_MAP(CDarkDialogImpl<CFontPickerDlg>)
        MSG_WM_INITDIALOG(OnInitDialog)
        COMMAND_HANDLER_EX(IDC_FONTPICKER_FACES, LBN_SELCHANGE, OnChanged)
        COMMAND_HANDLER_EX(IDC_FONTPICKER_SIZES, LBN_SELCHANGE, OnChanged)
        COMMAND_ID_HANDLER_EX(IDC_FONTPICKER_BOLD, OnChanged)
        COMMAND_ID_HANDLER_EX(IDC_FONTPICKER_ITALIC, OnChanged)
        COMMAND_ID_HANDLER_EX(IDOK, OnOk)
        COMMAND_ID_HANDLER_EX(IDCANCEL, OnCancel)
    END_MSG_MAP()

private:
    static int CALLBACK EnumFace(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM param)
    {
        if (lf->lfFaceName[0] != L'@') // the vertical variants of the East Asian fonts
            reinterpret_cast<std::set<std::wstring>*>(param)->insert(lf->lfFaceName);
        return 1;
    }

    BOOL OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/)
    {
        m_faces.Attach(GetDlgItem(IDC_FONTPICKER_FACES));
        m_sizes.Attach(GetDlgItem(IDC_FONTPICKER_SIZES));

        std::set<std::wstring> faces;
        LOGFONTW query = {};
        query.lfCharSet = DEFAULT_CHARSET;
        CClientDC dc(nullptr);
        ::EnumFontFamiliesExW(dc, &query, &EnumFace, reinterpret_cast<LPARAM>(&faces), 0);
        for (const auto& face : faces)
            m_faces.AddString(face.c_str());
        m_faces.SelectString(-1, m_lf.lfFaceName); // none selected when the face is not installed: OK keeps the current one

        const int points = (std::max)(1, MulDiv(static_cast<int>(std::abs(m_lf.lfHeight)), 72, static_cast<int>(m_dpi)));
        std::vector<int> sizes = {6, 7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72};
        if (std::find(sizes.begin(), sizes.end(), points) == sizes.end())
        {
            sizes.push_back(points);
            std::sort(sizes.begin(), sizes.end());
        }
        for (int size : sizes)
        {
            const int index = m_sizes.AddString(std::to_wstring(size).c_str());
            m_sizes.SetItemData(index, static_cast<DWORD_PTR>(size));
            if (size == points)
                m_sizes.SetCurSel(index);
        }

        CheckDlgButton(IDC_FONTPICKER_BOLD, m_lf.lfWeight >= FW_BOLD ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(IDC_FONTPICKER_ITALIC, m_lf.lfItalic != 0 ? BST_CHECKED : BST_UNCHECKED);

        CenterWindow(GetParent());
        UpdateSample();
        return TRUE;
    }

    // The font that the dialog describes now.
    LOGFONT Selected() const
    {
        LOGFONT lf = m_lf;
        const int face = m_faces.GetCurSel();
        if (face != LB_ERR && m_faces.GetTextLen(face) < LF_FACESIZE)
            m_faces.GetText(face, lf.lfFaceName);
        const int size = m_sizes.GetCurSel();
        if (size != LB_ERR)
            lf.lfHeight = -MulDiv(static_cast<int>(m_sizes.GetItemData(size)), static_cast<int>(m_dpi), 72);
        lf.lfWeight = IsDlgButtonChecked(IDC_FONTPICKER_BOLD) == BST_CHECKED ? FW_BOLD : FW_NORMAL;
        lf.lfItalic = IsDlgButtonChecked(IDC_FONTPICKER_ITALIC) == BST_CHECKED ? TRUE : FALSE;
        return lf;
    }

    void UpdateSample()
    {
        LOGFONT lf = Selected();
        // the sample box is 22 dialog units high: a big font is shown at the size that fits
        const int maxHeight = MulDiv(24, static_cast<int>(m_dpi), 72);
        lf.lfHeight = -(std::min)(static_cast<int>(std::abs(lf.lfHeight)), maxHeight);
        if (!m_sampleFont.IsNull())
            m_sampleFont.DeleteObject();
        m_sampleFont.CreateFontIndirect(&lf);
        GetDlgItem(IDC_FONTPICKER_PREVIEW).SetFont(m_sampleFont);
    }

    void OnChanged(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
    {
        UpdateSample();
    }

    void OnOk(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
    {
        m_lf = Selected();
        EndDialog(nID);
    }

    void OnCancel(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
    {
        EndDialog(nID);
    }

    LOGFONT m_lf;
    UINT m_dpi;
    CListBox m_faces;
    CListBox m_sizes;
    CFont m_sampleFont;
};

} // namespace debugviewpp
} // namespace fusion
