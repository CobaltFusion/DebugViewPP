// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "atleverything.h"
#include "Win32/Window.h"
#include "Win32/Win32Lib.h"
#include "CobaltFusion/UndoRedoStack.h"
#include "CobaltFusion/AtlWinExt.h"
#include "CobaltFusion/stringbuilder.h"
#include "DebugViewppLib/LogFile.h"
#include "FilterDlg.h"
#include "DropTargetSupport.h"
#include "Win32/Com.h"
#include "QuickFilterState.h"
#include "ThemeManager.h"

#include "DebugViewppLib/SessionConfig.h"

#include <vector>
#include <deque>

namespace fusion {
namespace debugviewpp {

class CMainFrame;

struct SelectionInfo
{
    SelectionInfo();
    SelectionInfo(int beginLine, int endLine, int count);

    int beginLine = 0;
    int endLine = 0;
    int count = 0;
};

struct TextColor
{
    TextColor(COLORREF back, COLORREF fore);

    COLORREF back;
    COLORREF fore;
};

struct Highlight
{
    Highlight(int id, int begin, int end, const TextColor& color);

    int id;
    int begin;
    int end;
    TextColor color;
};

struct LogLine
{
    explicit LogLine(int line);

    bool bookmark;
    int line;
};

struct Column
{
    enum type
    {
        Bookmark = 0,
        Line,
        Date,
        Time,
        Pid,
        Process,
        Message,
        Count
    };
};

struct ItemData
{
    ItemData();

    std::wstring text[Column::Count];
    TextColor color;
    std::vector<Highlight> highlights;
};

struct ColumnInfo
{
    bool enable;
    LVCOLUMN column;
};

std::vector<ColumnConfig> MakeColumnConfigs(const std::vector<ColumnInfo>& columns);

class CMyHeaderCtrl : public CWindowImpl<CMyHeaderCtrl, CHeaderCtrl>
{
public:
    BEGIN_MSG_MAP_EX(CMyHeaderCtrl)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MSG_WM_PAINT(OnPaint)
        REFLECTED_NOTIFY_CODE_HANDLER_EX(HDN_BEGINTRACK, BlockColumn0)
        REFLECTED_NOTIFY_CODE_HANDLER_EX(HDN_ENDTRACK, OnEndDrag)
    END_MSG_MAP()

    // Fond de l'en-tete en theme sombre (comble la marge non couverte par les items,
    // ex. a droite de la derniere colonne, avant que OnPaint ne redessine tout).
    // MSG_WM_ERASEBKGND (atlcrack.h) force SetMsgHandled(TRUE) avant l'appel —
    // SetMsgHandled(FALSE) explicite est indispensable en Light pour laisser
    // l'effacement natif se produire (meme lecon que le bug WM_DRAWITEM de la
    // status bar, Task 6).
    BOOL OnEraseBkgnd(CDCHandle dc)
    {
        if (!ThemeManager::Get().IsDark())
        {
            SetMsgHandled(FALSE);
            return FALSE;
        }
        CRect rc;
        GetClientRect(&rc);
        dc.FillSolidRect(&rc, Colors::WindowBackground());
        return TRUE;
    }

    // Fond + texte de toutes les colonnes en theme sombre, dessines entierement a la
    // main via un handler WM_PAINT direct (BeginPaint/EndPaint), PAS via NM_CUSTOMDRAW.
    // Confirme empiriquement (plusieurs marqueurs de debug temporaires, retires) :
    // 1. Poser SetTextColor/SetBkColor sur le HDC de NM_CUSTOMDRAW puis renvoyer
    //    CDRF_DODEFAULT (technique generique documentee par Microsoft pour Header,
    //    cf. brief) n'a AUCUN effet visuel ici, que le header reste associe a
    //    "DarkMode_Explorer" (rendu via DrawThemeBackground/DrawThemeText, qui
    //    ignorent le DC) ou que ce theme soit retire (le rendu "classique" qui prend
    //    le relais peint sa propre face 3D COLOR_BTNFACE + texte noir, tout aussi
    //    indifferent au DC).
    // 2. Renvoyer CDRF_NOTIFYITEMDRAW a CDDS_PREPAINT pour dessiner item par item
    //    (technique standard pour ListView/TreeView/Toolbar, cf. doc Microsoft "About
    //    Custom Draw") ne fonctionne PAS pour ce controle Header : aucune notification
    //    CDDS_ITEMPREPAINT n'est jamais recue (seul CDDS_PREPAINT arrive).
    // 3. Un dessin manuel complet de toutes les colonnes DANS CDDS_PREPAINT (avec
    //    CDRF_SKIPDEFAULT) est bien execute — verifie par GetPixel() juste apres le
    //    FillSolidRect, qui confirme la bonne couleur DANS le HDC fourni par la
    //    notification — mais reste SANS AUCUN EFFET sur le rendu final a l'ecran
    //    (verifie par capture d'ecran reelle avec confirmation WindowFromPoint que le
    //    pixel appartient bien a notre fenetre, pas a une fenetre superposee). Le HDC
    //    fourni par NM_CUSTOMDRAW pour ce controle semble etre un tampon distinct de
    //    celui reellement blite a l'ecran (double-buffering interne de comctl32 v6
    //    pour les controles avec visual styles), rendant NM_CUSTOMDRAW inutilisable
    //    ici pour modifier le rendu visible, quelle que soit la valeur renvoyee.
    // Un WM_PAINT gere directement (BeginPaint/EndPaint sur le HDC reel de la fenetre,
    // sans jamais appeler le traitement par defaut) contourne ce probleme.
    void OnPaint(CDCHandle dcIn)
    {
        if (!ThemeManager::Get().IsDark())
        {
            SetMsgHandled(FALSE);
            return;
        }

        if (dcIn.IsNull())
        {
            CPaintDC paintDc(m_hWnd);
            PaintHeaderDark(CDCHandle(paintDc.m_hDC));
        }
        else
        {
            PaintHeaderDark(dcIn);
        }
    }

    void PaintHeaderDark(CDCHandle dc)
    {
        CRect clip;
        GetClientRect(&clip);
        dc.FillSolidRect(&clip, Colors::WindowBackground());

        // the font of the header (the DC has the system one, a small font that does not follow the DPI)
        HFONT oldFont = GetFont() != nullptr ? dc.SelectFont(GetFont()) : nullptr;
        const int margin = MulDiv(6, static_cast<int>(Win32::GetDpiForWindow(m_hWnd)), 96);
        int count = GetItemCount();
        for (int i = 0; i < count; ++i)
        {
            CRect itemRect;
            if (!GetItemRect(i, &itemRect))
                continue;

            wchar_t text[256] = {};
            HDITEM item = {};
            item.mask = HDI_TEXT | HDI_FORMAT;
            item.pszText = text;
            item.cchTextMax = _countof(text) - 1;
            GetItem(i, &item);

            unsigned align = DT_LEFT;
            switch (item.fmt & HDF_JUSTIFYMASK)
            {
            case HDF_CENTER: align = DT_CENTER; break;
            case HDF_RIGHT:  align = DT_RIGHT;  break;
            default: break;
            }

            CRect textRect(itemRect);
            textRect.DeflateRect(margin, 0);
            dc.SetTextColor(Colors::Text());
            dc.SetBkMode(TRANSPARENT);
            dc.DrawText(text, -1, &textRect, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        if (oldFont != nullptr)
            dc.SelectFont(oldFont);

        Windows10Workaround();
    }

    // on windows 10 listview headers are missing depth, we manually draw them to compensate
    void Windows10Workaround()
    {
        CDC dc(GetDC());
        RECT rect;
        dc.GetClipBox(&rect);

        CPen graypen(CreatePen(PS_SOLID, 1, Colors::Separator()));
        dc.SelectPen(graypen);
        dc.MoveTo(rect.left, rect.bottom - 2);
        dc.LineTo(rect.right, rect.bottom - 2);
    }

    void TriggerHeaderRedraw()
    {
        GetParent().Invalidate();
    }

    LRESULT OnEndDrag(NMHDR* pnmh)
    {
        TriggerHeaderRedraw();
        return BlockColumn0(pnmh);
    }

    LRESULT BlockColumn0(NMHDR* pnmh)
    {
        auto& nmhdr = *reinterpret_cast<NMHEADER*>(pnmh);
        if (nmhdr.iItem == 0)
        {
            return TRUE;
        }

        HDHITTESTINFO info;
        info.pt = Win32::GetMessagePos();
        ScreenToClient(&info.pt);
        return static_cast<LRESULT>(HitTest(&info) < 1);
    }
};


class CLogView : public CDoubleBufferWindowImpl<CLogView, CListViewCtrl,
                     CWinTraitsOR<
                         LVS_OWNERDRAWFIXED | LVS_REPORT | LVS_OWNERDATA | LVS_NOSORTHEADER | LVS_SHOWSELALWAYS,
                         LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_HEADERDRAGDROP>>,
                 public COwnerDraw<CLogView>,
                 public ExceptionHandler<CLogView, std::exception>
{
public:
    CLogView(std::wstring name, CMainFrame& mainFrame, LogFile& logFile, LogFilter logFilter = LogFilter());
    ~CLogView() override;
    DECLARE_WND_SUPERCLASS(nullptr, CListViewCtrl::GetWndClassName())

    LRESULT DoPaint(CDCHandle dc);
    // The window was restored or shown again: its surface has no content until the next paint, see OnEraseBkgnd.
    void ArmDarkFill();

    std::wstring GetName() const;
    void SetName(const std::wstring& name);
    void SetFont(HFONT hFont);

    // Makes this view show the same lines as the other view, without filtering the log buffer again, for a view that is a copy of the
    // other (#284). Only for a view that has the same filters (and uses the same log file), call it before the window is created.
    void CopyLinesFrom(const CLogView& source);
    // Undo and redo the changes of the filters of this view (adding filters with Ctrl+E, Ctrl+I, ..., and the filter dialog)
    void UndoFilterChange();
    void RedoFilterChange();
    // the window is on a monitor with another scaling, the columns have the same size relative to the font
    void OnDpiChanged(UINT oldDpi, UINT newDpi);
    bool GetAutoScroll() const;
    void SetAutoScroll(bool enable);
    bool GetAutoScrollStop() const;
    void SetAutoScrollStop(bool enable);
    // the width and order of the columns as they are now (the user can change them in the header)
    const std::vector<ColumnInfo>& GetColumns();
    void ReadColumns(const std::vector<ColumnConfig>& columns, UINT savedDpi = 0); // savedDpi: the DPI of the widths (0: the one of the window)
    void Clear();
    int GetFocusLine() const;
    void SetFocusLine(int line);
    void Add(int beginIndex, int line, const Message& msg);
    void TrimToHistory(int beginIndex);
    void BeginUpdate();
    bool EndUpdate();
    void ClearSelection();
    void StopTracking();
    void StopScrolling();
    bool ScrollToIndex(int index, bool center);
    void ScrollDown();

    bool IsColumnViewed(int nID) const;
    bool GetClockTime() const;
    void SetClockTime(bool clockTime);
    void SetViewProcessColors(bool value);
    bool GetViewProcessColors() const;
    bool GetBookmark() const;
    void SelectAll();
    void Copy();

    std::wstring GetHighlightText() const;
    void SetHighlightText(std::wstring_view text);
    bool FindNext(std::wstring_view text);
    bool FindPrevious(std::wstring_view text);

    LogFilter GetFilters() const;
    void SetFilters(const LogFilter& filter);

    void SetQuickFilter(const QuickFilterState& state);
    QuickFilterState GetQuickFilter() const;

    using CListViewCtrl::GetItemText;
    std::wstring GetLineAsText(int item) const;
    std::wstring GetItemWText(int item, int subItem) const;

    void LoadSettings(CRegKey& reg);
    void SaveSettings(CRegKey& reg);
    void Save(const std::wstring& fileName) const;
    void SaveSelection(const std::wstring& fileName) const;

    SelectionInfo GetViewRange() const;
    SelectionInfo GetSelectedRange() const;

    void MeasureItem(MEASUREITEMSTRUCT* pMeasureItemStruct) const;
    void DrawItem(DRAWITEMSTRUCT* pDrawItemStruct) const;
    void DeleteItem(DELETEITEMSTRUCT* lParam);
    void ResetToLine(int line);
    void CopyToClipboard(std::wstring_view str);
    void CopyMessagesToClipboard();
    std::wstring GetSelectedMessagesAsWString() const;

    void RefreshThemeResources();

private:
    DECLARE_MSG_MAP()

    void OnException() const;
    void OnException(const std::exception& ex);
    LRESULT OnCreate(const CREATESTRUCT* pCreate);
    void OnContextMenu(HWND hWnd, CPoint pt);
    void OnLButtonDown(UINT flags, CPoint point);
    void OnMouseMove(UINT flags, CPoint point);
    void OnSize(UINT type, CSize size);
    BOOL OnEraseBkgnd(CDCHandle dc);
    bool m_darkFillPending = true; // the surface of the list has no content yet (first display, restore of the window): see OnEraseBkgnd
    CSize m_clientSize; // the client size at the last WM_SIZE, to know the area a resize adds
    void OnLButtonUp(UINT nFlags, CPoint point);
    void OnTimer(UINT_PTR nIDEvent);
    BOOL OnSetCursor(CWindow wnd, UINT nHitTest, UINT message);
    LRESULT OnGetDispInfo(NMHDR* pnmh);
    LRESULT OnToolTipGetDispInfo(NMHDR* pnmh);
    int GetMessageItemAt(CPoint point);
    LRESULT OnClick(NMHDR* pnmh);
    LRESULT OnDblClick(NMHDR* pnmh);
    LRESULT OnItemChanged(NMHDR* pnmh);
    LRESULT OnIncrementalSearch(NMHDR* pnmh);
    LRESULT OnOdCacheHint(NMHDR* pnmh);
    LRESULT OnBeginDrag(NMHDR* pnmh);
    void OnViewClear(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewReset(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewResetToLine(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewExcludeLines(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewSelectAll(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewCopyMessages(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewCopy(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewAutoScroll(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewAutoScrollStop(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewTime(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewProcessColors(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnEscapeKey(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFindNext(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFindPrevious(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewNextProcess(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewPreviousProcess(UINT uNotifyCode, int nID, CWindow wndCtl);
    void AddProcessFilter(FilterType::type filterType, COLORREF bgColor = RGB(255, 255, 255), COLORREF fgColor = RGB(0, 0, 0));
    void OnViewProcessRename(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewProcessHighlight(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewProcessInclude(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewProcessExclude(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewProcessTrack(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewProcessOnce(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewProcessKill(UINT uNotifyCode, int nID, CWindow wndCtl);
    void AddMessageFilter(FilterType::type filterType, COLORREF bgColor = RGB(255, 255, 255), COLORREF fgColor = RGB(0, 0, 0));
    void OnViewFilterHighlight(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilterInclude(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilterExclude(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilterToken(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilterTrack(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilterOnce(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilterClear(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewBookmark(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewNextBookmark(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewPreviousBookmark(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewClearBookmarks(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewColumn(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
    LRESULT OnCustomDraw(NMHDR* pnmh);

    std::vector<std::string> GetSelectedMessages() const;
    std::wstring GetSelectedLines() const;
    void UpdateColumns();
    void SyncColumns();
    int ColumnToSubItem(Column::type column) const;
    Column::type SubItemToColumn(int iSubItem) const;
    int GetTextIndex(int iItem, int xPos) const;
    int GetTextIndex(CDCHandle dc, int iItem, int xPos) const;
    int TextHighlightHitTest(int iItem, const POINT& pt);
    std::wstring GetColumnText(int iItem, Column::type column) const;
    std::wstring GetColumnText(const Message& msg, int iItem, Column::type column) const;
    RECT GetItemRect(int iItem, unsigned code) const;
    RECT GetSubItemRect(int iItem, int iSubItem, unsigned code) const;
    void DrawItem(CDCHandle dc, int iItem, unsigned iItemState) const;
    Highlight GetSelectionHighlight(CDCHandle dc, int iItem) const;
    std::vector<Highlight> GetHighlights(std::wstring_view text) const;
    void DrawBookmark(CDCHandle dc, int iItem) const;
    RECT GetCachedSubItemRect(const RECT& itemRect, int iItem, int iSubItem) const;
    void DrawSubItem(CDCHandle dc, const RECT& itemRect, int iItem, int iSubItem, int margin, const ItemData& data) const;

    ItemData GetItemData(int iItem) const;

    std::vector<int> GetBookmarks() const;
    void ToggleBookmark(int iItem);
    void FindBookmark(int direction);

    template <typename Predicate>
    int FindLine(Predicate pred, int direction) const;

    enum class FindResult
    {
        NotFound,
        Found,
        AlreadyThere // the only match is the focused line
    };
    bool Find(std::wstring_view text, int direction);
    FindResult DoFind(std::wstring_view text, int direction);
    bool FindProcess(int direction);
    void ApplyFilters();
    bool IsClearMessage(const Message& msg) const;
    bool IsBeepMessage(const Message& msg) const;
    bool IsIncluded(const Message& msg);
    bool IsIncluded(std::string_view processName, std::string_view text);
    bool MatchFilterType(FilterType::type type, const Message& msg) const;
    TextColor GetTextColor(const Message& msg) const;
    void ResetFilters();
    bool RebuildQuickFilters(); // returns false if regex is invalid (keeps old cache)

    std::wstring m_name;
    CMainFrame& m_mainFrame;
    LogFile& m_logFile;
    LogFilter m_filter;
    MatchColors m_matchColors;
    CMyHeaderCtrl m_hdr;
    std::vector<ColumnInfo> m_columns;
    std::vector<Column::type> m_subItemColumns; // the column of every column of the list (the index is the sub item), set by UpdateColumns
    mutable std::vector<std::pair<int, int>> m_subItemX; // left and right of every column relative to the item, valid during one paint
    // asked from the list and the header once per paint instead of once per item (a message each), -1 = not asked yet, reset by DoPaint
    mutable int m_paintFirstColumnWidth = -1;
    mutable int m_paintSubItemCount = -1;
    mutable int m_paintBitmapMargin = -1;
    int m_firstLine;
    double m_timeOrigin; // the offset time (not the clock time) is shown relative to this, the time of the line the view was reset to
    std::deque<LogLine> m_logLines;
    bool m_clockTime;
    bool m_processColors;
    bool m_autoScrollDown;
    bool m_autoScrollStop;
    bool m_dirty;
    bool m_changed;
    std::function<void()> m_stop;
    std::function<bool()> m_track;
    Win32::HIcon m_hBookmarkIcon;
    std::wstring m_highlightText;
    HCURSOR m_hBeamCursor;
    CPoint m_dragStart;
    CPoint m_dragEnd;
    bool m_dragging;
    int m_scrollX;
    CToolTipCtrl m_toolTip;
    std::wstring m_toolTipText; // the text the tooltip points to
    int m_toolTipItem = -1;
    int m_toolTipMaxWidth = 0; // in pixels, follows the monitor the list is on
    bool m_linesCopied = false; // the lines are copied from another view, they do not have to be filtered when the window is created
    UndoRedoStack<LogFilter> m_filterHistory;
    void RememberFilters(); // call before the filters are changed
    void OnViewFilterUndo(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilterRedo(UINT uNotifyCode, int nID, CWindow wndCtl);
    std::wstring m_dispInfoText;
    Win32::ComObjectPtr<DropTargetSupport> m_pDropTargetSupport;

    QuickFilterState m_quickFilterState;
    std::vector<Filter> m_quickFilters;   // cached; rebuilt by RebuildQuickFilters()
};

} // namespace debugviewpp
} // namespace fusion
