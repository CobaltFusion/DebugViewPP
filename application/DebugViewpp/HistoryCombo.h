// application/DebugViewpp/HistoryCombo.h
#pragma once
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>
#include "CobaltFusion/AtlWinExt.h"
#include "Win32/Registry.h"
#include "Win32/Win32Lib.h"
#include "ThemedComboList.h"

namespace fusion {
namespace debugviewpp {

// What the combo boxes of the quick filter and of the find bar have in common: the history of what was typed, kept in the registry
// (the values "0", "1"... of the key, most recent first), and the list that offers, while the user types, the entries of the history
// that contain the text (case does not matter). The dialog owns the combo (CBS_DROPDOWN) and its timers: after a pause in the typing it
// calls ShowSuggestions, and it calls Remember on Enter, when an entry is chosen and when the combo loses the focus. How the list looks
// and opens (themes, slide-down, grip) is ThemedComboList's.
class CHistoryCombo
{
public:
    explicit CHistoryCombo(const wchar_t* registryPath) :
        m_registryPath(registryPath)
    {
    }

    void Attach(HWND combo)
    {
        m_combo = combo;
        m_list.Attach(m_combo);
        m_list.EnableGrip(kMaxRows, [this](int rows, bool final) {
            m_rows = rows;
            if (final)
                Save(); // the number of rows is kept
        });
        Load();
        Refill();
    }

    // true while the combo changes its own text: the notifications of that are not a change made by the user
    bool IsUpdating() const { return m_updating; }

    // the edit field inside the combo (the one that asks for its colors)
    HWND Edit() const
    {
        COMBOBOXINFO info = {sizeof(info)};
        ::GetComboBoxInfo(m_combo, &info);
        return info.hwndItem;
    }

    struct Keys
    {
        bool enterWithoutChoice = false; // Enter, and no entry is chosen in the list
        bool clickToOpen = false;        // a click in the field of a closed list: the list has to open (RequestOpen, then ApplyPendingList later)
    };

    // Call it for each message of the dialog. Up and Down move in the list: the text they put in the field is not something to look
    // suggestions up for.
    Keys TrackMessage(const MSG& msg)
    {
        Keys keys;
        if (msg.hwnd != m_combo && !::IsChild(m_combo, msg.hwnd))
            return keys;
        const bool upDown = msg.wParam == VK_UP || msg.wParam == VK_DOWN;
        CComboBox combo(m_combo);
        if (msg.message == WM_KEYDOWN && upDown)
            m_arrowNavigation = true;
        else if (msg.message == WM_KEYUP && upDown)
            m_arrowNavigation = false;
        else if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
            keys.enterWithoutChoice = !combo.GetDroppedState() || combo.GetCurSel() == CB_ERR;
        else if (msg.message == WM_LBUTTONDOWN && msg.hwnd == Edit())
            keys.clickToOpen = !combo.GetDroppedState() && !m_history.empty();
        return keys;
    }

    void RequestOpen() { m_openRequested = true; }

    // What has to wait until the combo has finished with its own message (the combo changes the text of its field when its list closes,
    // and it takes the click in the field first): the list opens if it was requested, otherwise it is filled again with the whole history.
    void ApplyPendingList()
    {
        CComboBox combo(m_combo);
        if (combo.GetDroppedState())
            return;
        if (!m_openRequested)
        {
            Refill();
            return;
        }
        m_openRequested = false;
        if (m_history.empty())
            return;
        const std::wstring text = Text();
        const DWORD selection = combo.GetEditSel();
        ::SetCursor(::LoadCursor(nullptr, IDC_ARROW)); // opening the list hides the cursor
        combo.ShowDropDown(TRUE);
        KeepTyped(text, selection);
    }

    bool ArrowNavigation() const { return m_arrowNavigation; }

    void CloseList()
    {
        CComboBox combo(m_combo);
        if (combo.GetDroppedState())
            combo.ShowDropDown(FALSE);
    }

    // the text goes first in the history, which is saved
    void Remember()
    {
        const std::wstring text = Text();
        if (text.empty())
            return;
        std::erase(m_history, text);
        m_history.insert(m_history.begin(), text);
        if (m_history.size() > kMaxHistory)
            m_history.resize(kMaxHistory);
        Save();
        if (!CComboBox(m_combo).GetDroppedState())
            Refill();
    }

    // The list holds the whole history (what the arrow of the combo opens). While the user types it holds only the entries that match,
    // see ShowSuggestions: it is filled again when it closes.
    void Refill()
    {
        CComboBox combo(m_combo);
        const std::wstring text = Text();
        const DWORD selection = combo.GetEditSel();
        m_updating = true; // emptying the list clears the text
        combo.ResetContent();
        for (const auto& entry : m_history)
            combo.AddString(entry.c_str());
        combo.SetWindowText(text.c_str());
        combo.SetEditSel(LOWORD(selection), HIWORD(selection));
        m_updating = false;
        combo.SetMinVisible((std::min)(static_cast<int>(m_history.size()), m_rows));
    }

    // an entry was chosen in the list: its text goes in the field. false when nothing is chosen.
    bool ChooseSuggestion()
    {
        CComboBox combo(m_combo);
        const int index = combo.GetCurSel();
        if (index == CB_ERR)
            return false;
        std::wstring item(static_cast<size_t>(combo.GetLBTextLen(index)), L'\0');
        combo.GetLBText(index, item.data());
        SetText(item);
        return true;
    }

    // The list shows the entries that contain the text and opens if it is not open. Nothing happens when the focus has left the field
    // (another tab, for instance) since the last key.
    void ShowSuggestions()
    {
        CComboBox combo(m_combo);
        const HWND focus = ::GetFocus();
        if (focus != m_combo && !::IsChild(m_combo, focus))
            return;

        const std::wstring text = Text();
        const DWORD selection = combo.GetEditSel();
        const auto lower = [](std::wstring s) {
            std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
            return s;
        };
        const std::wstring needle = lower(text);

        m_updating = true; // emptying the list clears the text: putting it back is not a change made by the user
        combo.ResetContent();
        int count = 0;
        bool onlyTheText = true;
        if (!needle.empty())
        {
            for (const auto& entry : m_history)
            {
                if (lower(entry).find(needle) == std::wstring::npos)
                    continue;
                combo.AddString(entry.c_str());
                ++count;
                onlyTheText = onlyTheText && entry == text;
            }
        }
        combo.SetWindowText(text.c_str());
        combo.SetEditSel(LOWORD(selection), HIWORD(selection));
        m_updating = false;

        if (count == 0 || onlyTheText)
        {
            CloseList();
            return;
        }
        combo.SetMinVisible((std::min)(count, m_rows));
        if (!combo.GetDroppedState())
        {
            ::SetCursor(::LoadCursor(nullptr, IDC_ARROW)); // opening the list hides the cursor
            combo.ShowDropDown(TRUE);
            KeepTyped(text, selection);
        }
    }

private:
    static constexpr size_t kMaxHistory = 30;
    static constexpr int kMaxRows = 30;
    // opening the list selects the first entry that starts like the text and completes the field with it: keep what was typed
    void KeepTyped(const std::wstring& text, DWORD selection)
    {
        CComboBox combo(m_combo);
        m_updating = true;
        combo.SetCurSel(-1);
        combo.SetWindowText(text.c_str());
        combo.SetEditSel(LOWORD(selection), HIWORD(selection));
        m_updating = false;
    }

    std::wstring Text() const
    {
        const int length = ::GetWindowTextLengthW(m_combo);
        std::wstring text(static_cast<size_t>(length), L'\0');
        ::GetWindowTextW(m_combo, text.data(), length + 1);
        return text;
    }

    void SetText(const std::wstring& text)
    {
        m_updating = true;
        ::SetWindowTextW(m_combo, text.c_str());
        m_updating = false;
    }

    void Load()
    {
        CRegKey reg;
        if (reg.Open(HKEY_CURRENT_USER, m_registryPath, KEY_READ) != ERROR_SUCCESS)
            return;
        for (size_t i = 0; i < kMaxHistory; ++i)
        {
            const std::wstring entry = Win32::RegGetStringValue(reg, std::to_wstring(i).c_str(), L"");
            if (!entry.empty())
                m_history.push_back(entry);
        }
        m_rows = (std::max)(1, (std::min)(kMaxRows, static_cast<int>(Win32::RegGetDWORDValue(reg, L"Rows", static_cast<DWORD>(m_rows)))));
    }

    void Save() const
    {
        CRegKey reg;
        if (reg.Create(HKEY_CURRENT_USER, m_registryPath) != ERROR_SUCCESS)
            return;
        for (size_t i = 0; i < kMaxHistory; ++i)
        {
            const std::wstring name = std::to_wstring(i);
            if (i < m_history.size())
                reg.SetStringValue(name.c_str(), m_history[i].c_str());
            else
                reg.DeleteValue(name.c_str());
        }
        reg.SetDWORDValue(L"Rows", static_cast<DWORD>(m_rows));
    }

    const wchar_t* m_registryPath;
    HWND m_combo = nullptr;
    bool m_updating = false;
    bool m_arrowNavigation = false;
    bool m_openRequested = false;
    ThemedComboList m_list; // how the list looks and opens
    int m_rows = 10;         // the most rows the list shows (the user changes it with the grip)
    std::vector<std::wstring> m_history; // most recent first
};

} // namespace debugviewpp
} // namespace fusion
