// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "LogView.h"

#include "CobaltFusion/AtlWinExt.h"
#include "CobaltFusion/stringbuilder.h"
#include "CobaltFusion/dbgstream.h"
#include "CobaltFusion/fusionassert.h"
#include "CobaltFusion/Str.h"
#include "Win32/Registry.h"
#include "DebugViewppLib/Conversions.h"
#include "DebugViewppLib/FileIO.h"
#include "resource.h"
#include "MainFrame.h"
#include "RenameProcessDlg.h"
#include "ThemeManager.h"
#include "DarkModeCompatibility.h"
#include "DarkMessageBox.h"
#include "DebugViewppLib/ProcessInfo.h"
//#include "VersionHelpers.h"  // IsWindows10OrGreater ??

#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib") // SetWindowTheme
#include "CobaltFusion/StringUtil.h"

#include <iomanip>
#include <limits>
#include <array>
#include <unordered_set>
#include <algorithm>
#include <numeric>
#include <utility>

namespace fusion {
namespace debugviewpp {

unsigned GetTextAlign(const HDITEM& item)
{
    switch (item.fmt & HDF_JUSTIFYMASK)
    {
    case HDF_LEFT: return DT_LEFT;
    case HDF_CENTER: return DT_CENTER;
    case HDF_RIGHT: return DT_RIGHT;
    default: break;
    }
    return HDF_LEFT;
}

// Returns the number of characters, starting at 'first', that fit entirely within maxExtent pixels and sets
// usedWidth to their width. The text is measured in chunks because GDI text functions fail when the extent of
// a single string exceeds 32767 device units.
size_t CountFittingChars(HDC hdc, const std::wstring& text, size_t first, int maxExtent, int& usedWidth)
{
    constexpr size_t chunkSize = 512;
    usedWidth = 0;
    size_t count = 0;
    while (first + count < text.size() && usedWidth < maxExtent)
    {
        const wchar_t* chunk = text.c_str() + first + count;
        const int chunkLength = static_cast<int>(std::min(chunkSize, text.size() - first - count));
        int fit = 0;
        SIZE size = {};
        if (GetTextExtentExPointW(hdc, chunk, chunkLength, maxExtent - usedWidth, &fit, nullptr, &size) == 0)
        {
            break;
        }
        if (fit < chunkLength)
        {
            SIZE fitSize = {};
            if (fit > 0 && GetTextExtentPoint32W(hdc, chunk, fit, &fitSize) != 0)
            {
                usedWidth += fitSize.cx;
            }
            count += fit;
            break;
        }
        usedWidth += size.cx;
        count += chunkLength;
    }
    return count;
}

SIZE GetTextSize(CDCHandle dc, const std::wstring& text, int length)
{
    constexpr int chunkSize = 512;
    SIZE size = {0};
    for (int pos = 0; pos < length; pos += chunkSize)
    {
        SIZE chunk = {0};
        dc.GetTextExtent(text.c_str() + pos, std::min(chunkSize, length - pos), &chunk);
        size.cx += chunk.cx;
        size.cy = std::max(size.cy, chunk.cy);
    }
    return size;
}

void ExtTextOut(HDC hdc, const POINT& pt, const RECT& rect, const std::wstring& text)
{
    ::ExtTextOutW(hdc, pt.x, pt.y, ETO_CLIPPED | ETO_OPAQUE, &rect, text.c_str(), static_cast<UINT>(text.size()), nullptr);
}

// DrawText costs 20 to 30 us for the short texts of the other columns (it parses its flags and measures the text more than once).
// One measure and one ExtTextOut do the same when the text fits; DrawText still does the ellipsis when it does not.
void DrawColumnText(HDC hdc, RECT rect, const std::wstring& text, unsigned align)
{
    const int length = static_cast<int>(text.size());
    SIZE size = {};
    if (GetTextExtentPoint32W(hdc, text.c_str(), length, &size) != 0 && size.cx <= rect.right - rect.left)
    {
        int x = rect.left;
        if (align == DT_CENTER)
        {
            x += (rect.right - rect.left - size.cx) / 2;
        }
        else if (align == DT_RIGHT)
        {
            x = rect.right - size.cx;
        }
        ::ExtTextOutW(hdc, x, rect.top + (rect.bottom - rect.top - size.cy) / 2, ETO_CLIPPED, &rect, text.c_str(), static_cast<UINT>(length), nullptr);
        return;
    }
    ::DrawTextW(hdc, text.c_str(), length, &rect, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

int GetTextOffset(HDC hdc, const std::string& s, int xPos)
{
    auto exp = TabsToSpaces(s);
    int nFit = 0;
    SIZE size = {};
    if (GetTextExtentExPointA(hdc, exp.c_str(), static_cast<int>(exp.size()), xPos, &nFit, nullptr, &size) == 0)
    {
        return 0;
    }
    return SkipTabOffset(s, nFit);
}

int GetTextOffset(HDC hdc, const std::wstring& s, int xPos)
{
    if (xPos <= 0)
    {
        return 0;
    }
    auto exp = TabsToSpaces(s);
    int width = 0;
    const auto nFit = CountFittingChars(hdc, exp, 0, xPos, width);
    return SkipTabOffset(s, static_cast<int>(nFit));
}

void AddEllipsis(HDC hdc, std::wstring& text, int width)
{
    static const std::wstring ellipsis(L"...");
    int pos = GetTextOffset(hdc, text, width);
    if (pos >= 0 && pos < static_cast<int>(text.size()))
    {
        pos = GetTextOffset(hdc, text, width - GetTextSize(hdc, ellipsis, static_cast<int>(ellipsis.size())).cx);
        text = text.substr(0, pos) + ellipsis;
    }
}

SelectionInfo::SelectionInfo()

{
}

SelectionInfo::SelectionInfo(int beginLine, int endLine, int count) :
    beginLine(beginLine),
    endLine(endLine),
    count(count)
{
}

TextColor::TextColor(COLORREF back, COLORREF fore) :
    back(back),
    fore(fore)
{
}

Highlight::Highlight(int id, int begin, int end, const TextColor& color) :
    id(id),
    begin(begin),
    end(end),
    color(color)
{
}

LogLine::LogLine(int line) :
    bookmark(false),
    line(line)
{
}

ItemData::ItemData() :
    color(Colors::WindowBackground(), Colors::Text())
{
}

BEGIN_MSG_MAP2(CLogView)
    MSG_WM_CREATE(OnCreate)
    // OnClose messages are sent only to top-level windows
    MSG_WM_CONTEXTMENU(OnContextMenu)
    MSG_WM_SETCURSOR(OnSetCursor)
    MSG_WM_LBUTTONDOWN(OnLButtonDown)
    MSG_WM_MOUSEMOVE(OnMouseMove)
    MSG_WM_LBUTTONUP(OnLButtonUp)
    MSG_WM_TIMER(OnTimer)
    MSG_WM_SIZE(OnSize)
    MSG_WM_ERASEBKGND(OnEraseBkgnd)
    MSG_WM_KEYDOWN(OnKeyDown)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(NM_CLICK, OnClick)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(NM_DBLCLK, OnDblClick)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(LVN_ITEMCHANGED, OnItemChanged)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(LVN_GETDISPINFO, OnGetDispInfo)
    NOTIFY_CODE_HANDLER_EX(TTN_GETDISPINFO, OnToolTipGetDispInfo)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(LVN_INCREMENTALSEARCH, OnIncrementalSearch)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(LVN_ODCACHEHINT, OnOdCacheHint)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(LVN_BEGINDRAG, OnBeginDrag)
    REFLECTED_NOTIFY_CODE_HANDLER_EX(NM_CUSTOMDRAW, OnCustomDraw)
    COMMAND_ID_HANDLER_EX(ID_VIEW_CLEAR, OnViewClear)
    COMMAND_ID_HANDLER_EX(ID_VIEW_EXCLUDE_LINES, OnViewExcludeLines)
    COMMAND_ID_HANDLER_EX(ID_VIEW_RESET, OnViewReset)
    COMMAND_ID_HANDLER_EX(ID_VIEW_RESET_TO_LINE, OnViewResetToLine)
    COMMAND_ID_HANDLER_EX(ID_VIEW_SELECTALL, OnViewSelectAll)
    COMMAND_ID_HANDLER_EX(ID_VIEW_COPY, OnViewCopy)
    COMMAND_ID_HANDLER_EX(ID_VIEW_COPY_MESSAGES, OnViewCopyMessages)
    COMMAND_ID_HANDLER_EX(ID_VIEW_SCROLL, OnViewAutoScroll)
    COMMAND_ID_HANDLER_EX(ID_VIEW_SCROLL_STOP, OnViewAutoScrollStop)
    COMMAND_ID_HANDLER_EX(ID_VIEW_TIME, OnViewTime)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESSCOLORS, OnViewProcessColors);
    COMMAND_ID_HANDLER_EX(ID_VIEW_HIDE_HIGHLIGHT, OnEscapeKey)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FIND_NEXT, OnViewFindNext)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FIND_PREVIOUS, OnViewFindPrevious)
    COMMAND_ID_HANDLER_EX(ID_VIEW_NEXT_PROCESS, OnViewNextProcess)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PREVIOUS_PROCESS, OnViewPreviousProcess)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESS_HIGHLIGHT, OnViewProcessHighlight)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESS_RENAME, OnViewProcessRename)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESS_INCLUDE, OnViewProcessInclude)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESS_EXCLUDE, OnViewProcessExclude)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESS_TRACK, OnViewProcessTrack)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESS_ONCE, OnViewProcessOnce)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PROCESS_KILL, OnViewProcessKill)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_HIGHLIGHT, OnViewFilterHighlight)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_UNDO, OnViewFilterUndo)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_REDO, OnViewFilterRedo)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_INCLUDE, OnViewFilterInclude)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_EXCLUDE, OnViewFilterExclude)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_TOKEN, OnViewFilterToken)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_TRACK, OnViewFilterTrack)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_ONCE, OnViewFilterOnce)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER_CLEAR, OnViewFilterClear)
    COMMAND_ID_HANDLER_EX(ID_VIEW_BOOKMARK, OnViewBookmark)
    COMMAND_ID_HANDLER_EX(ID_VIEW_NEXT_BOOKMARK, OnViewNextBookmark)
    COMMAND_ID_HANDLER_EX(ID_VIEW_PREVIOUS_BOOKMARK, OnViewPreviousBookmark)
    COMMAND_ID_HANDLER_EX(ID_VIEW_CLEAR_BOOKMARKS, OnViewClearBookmarks)
    COMMAND_RANGE_HANDLER_EX(ID_VIEW_COLUMN_FIRST, ID_VIEW_COLUMN_LAST, OnViewColumn)
    CHAIN_MSG_MAP_ALT(COwnerDraw<CLogView>, 1)
    CHAIN_MSG_MAP(CDoubleBufferImpl<CLogView>) //DrMemory: GDI USAGE ERROR: DC 0x3e011cca that contains selected object being deleted

    // Provides a default handler that will receive reflected messages; the handler will properly pass unhandled messages to DefWindowProc.
    DEFAULT_REFLECTION_HANDLER()
END_MSG_MAP()

bool CLogView::IsColumnViewed(int nID) const
{
    return m_columns[nID - ID_VIEW_COLUMN_FIRST].enable;
}

void CLogView::OnKeyDown(UINT nChar, UINT /*nRepCnt*/, UINT /*nFlags*/)
{
    bool shift = GetKeyState(VK_SHIFT) < 0;
    bool ctrl = GetKeyState(VK_CONTROL) < 0;
    if (nChar == 'C')
    {
        if (shift && ctrl)
        {
            CopyMessagesToClipboard();
        }
        else if (ctrl)
        {
            Copy();
        }
    }
    else if (nChar == 'Z' && ctrl)
    {
        // not an accelerator of the main window: that would also take Ctrl+Z from the Find box
        if (shift)
        {
            RedoFilterChange();
        }
        else
        {
            UndoFilterChange();
        }
    }
    else if (nChar == 'Y' && ctrl)
    {
        RedoFilterChange();
    }
    else if (nChar == VK_RETURN && m_mainFrame.SendEnterToProcesses())
    {
        // handled: programs that are run by DebugView++ and wait for an Enter (like a batch file with 'pause') get it
    }
    else
    {
        SetMsgHandled(win32::False);
    }
}

void CLogView::OnViewColumn(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
{
    SyncColumns(); // UpdateColumns recreates the columns, keep the width and order the user gave them
    auto& column = m_columns[nID - ID_VIEW_COLUMN_FIRST];
    column.enable = !column.enable;
    UpdateColumns();
}

CLogView::CLogView(std::wstring name, CMainFrame& mainFrame, LogFile& logFile, LogFilter filter) :
    m_name(std::move(name)),
    m_mainFrame(mainFrame),
    m_logFile(logFile),
    m_filter(std::move(filter)),
    m_firstLine(0),
    m_timeOrigin(0.0),
    m_clockTime(false),
    m_processColors(false),
    m_autoScrollDown(true),
    m_autoScrollStop(true),
    m_dirty(false),
    m_changed(false),
    m_hBookmarkIcon(static_cast<HICON>(LoadImage(_Module.GetResourceInstance(), MAKEINTRESOURCE(IDR_BOOKMARK), IMAGE_ICON, 0, 0, LR_DEFAULTCOLOR))),
    m_hBeamCursor(LoadCursor(nullptr, IDC_IBEAM)),
    m_dragStart(0, 0),
    m_dragEnd(0, 0),
    m_dragging(false),
    m_scrollX(0)
{
}

void CLogView::OnException() const
{
    FUSION_REPORT_EXCEPTION("Unknown Exception");
}

void CLogView::OnException(const std::exception& ex)
{
    FUSION_REPORT_EXCEPTION(ex.what());
}

// These are called several times for every item that is drawn, so they use the map made by UpdateColumns instead of asking the list.
int CLogView::ColumnToSubItem(Column::type iColumn) const
{
    const auto it = std::find(m_subItemColumns.begin(), m_subItemColumns.end(), iColumn);
    return it == m_subItemColumns.end() ? 0 : static_cast<int>(it - m_subItemColumns.begin());
}

Column::type CLogView::SubItemToColumn(int iSubItem) const
{
    if (iSubItem >= 0 && iSubItem < static_cast<int>(m_subItemColumns.size()))
    {
        return m_subItemColumns[iSubItem];
    }

    LVCOLUMN column;
    column.mask = LVCF_SUBITEM;
    GetColumn(iSubItem, &column);
    return static_cast<Column::type>(column.iSubItem);
}

// The user can change the width and the order of the columns in the header, m_columns is what is saved (and used to create
// the columns again) so it has to be updated from the columns. The order of a column that is shown is its position in the header,
// the order of a column that is not shown does not change.
void CLogView::SyncColumns()
{
    const int columns = GetHeader().GetItemCount();
    for (int i = 0; i < columns; ++i)
    {
        LVCOLUMN column = {};
        column.mask = LVCF_SUBITEM | LVCF_WIDTH | LVCF_ORDER;
        if (GetColumn(i, &column) == 0 || column.iSubItem < 0 || column.iSubItem >= static_cast<int>(m_columns.size()))
        {
            continue;
        }

        auto& info = m_columns[column.iSubItem];
        info.column.cx = column.cx;
        info.column.iOrder = column.iOrder;
    }
}

void CLogView::OnDpiChanged(UINT oldDpi, UINT newDpi)
{
    SyncColumns(); // use the widths the user gave the columns
    for (auto& item : m_columns)
    {
        item.column.cx = Win32::ScaleBetweenDpi(item.column.cx, oldDpi, newDpi);
    }
    UpdateColumns();
    // The height of the header follows its font and the metrics of the DPI: give it the (already scaled) font of the list and lay the
    // list out again (SetFont does) now that the columns and the size of the view are the new ones.
    GetHeader().SetFont(GetFont());
    SetFont(GetFont());
    Invalidate();
}

void CLogView::UpdateColumns()
{
    int columns = GetHeader().GetItemCount();
    for (int i = 0; i < columns; ++i)
    {
        DeleteColumn(0);
    }

    // insert in the order of the columns, then move them, the order of a column can not be set before the columns it is
    // ordered between exist (and the order of a column that is not shown is not part of the order of those that are).
    std::vector<ColumnInfo*> shown;
    for (auto& item : m_columns)
    {
        if (item.enable)
        {
            shown.push_back(&item);
        }
    }

    int col = 0;
    m_subItemColumns.clear();
    m_subItemX.clear();
    for (auto* pItem : shown)
    {
        LVCOLUMN column = pItem->column;
        column.mask &= ~static_cast<UINT>(LVCF_ORDER);
        InsertColumn(col++, &column);
        m_subItemColumns.push_back(static_cast<Column::type>(pItem->column.iSubItem));
    }

    std::vector<int> order(shown.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&shown](int a, int b) { return shown[a]->column.iOrder < shown[b]->column.iOrder; });
    if (!order.empty())
    {
        SetColumnOrderArray(static_cast<int>(order.size()), order.data());
    }
}

ColumnInfo MakeColumn(Column::type column, const wchar_t* name, int format, int width)
{
    auto info = ColumnInfo();
    info.enable = true;
    info.column.iSubItem = column;
    info.column.iOrder = column;
    info.column.pszText = const_cast<wchar_t*>(name);
    info.column.fmt = format;
    info.column.cx = width;
    info.column.mask = LVCF_SUBITEM | LVCF_ORDER | LVCF_TEXT | LVCF_FMT | LVCF_WIDTH;
    return info;
}

LRESULT CLogView::OnCreate(const CREATESTRUCT* /*pCreate*/)
{
    DefWindowProc();

    // The colors of the theme are set by RefreshThemeResources, which runs after the creation: until then the list has the system colors (white).
    if (ThemeManager::Get().IsDark())
    {
        SetBkColor(Colors::WindowBackground());
        SetTextBkColor(Colors::WindowBackground());
        SetTextColor(Colors::Text());
    }

    m_hdr.SubclassWindow(GetHeader());

    // the tooltip with the whole message, the text is requested (TTN_GETDISPINFO) when the tooltip is about to be shown.
    // It covers the whole window (TTF_SUBCLASS makes it follow the mouse), what is shown depends on the item under the mouse.
    m_toolTip.Create(m_hWnd, nullptr, nullptr, TTS_NOPREFIX | TTS_ALWAYSTIP);
    m_toolTip.SetMaxTipWidth(::GetSystemMetrics(SM_CXSCREEN) / 2); // required for multiple lines
    CRect everywhere(0, 0, 32000, 32000);
    CToolInfo toolInfo(TTF_SUBCLASS, m_hWnd, 1, &everywhere, LPSTR_TEXTCALLBACK);
    m_toolTip.AddTool(&toolInfo);
    const UINT dpi = Win32::GetDpiForWindow(*this); // the default width of the columns is in pixels at 96 DPI
    m_columns.push_back(MakeColumn(Column::Bookmark, L"", LVCFMT_RIGHT, Win32::ScaleToDpi(20, dpi)));
    m_columns.push_back(MakeColumn(Column::Line, L"Line", LVCFMT_RIGHT, Win32::ScaleToDpi(60, dpi)));
    m_columns.push_back(MakeColumn(Column::Date, L"Date", LVCFMT_RIGHT, Win32::ScaleToDpi(90, dpi)));
    m_columns.back().enable = false; // Default no Date column
    m_columns.push_back(MakeColumn(Column::Time, L"Time", LVCFMT_RIGHT, Win32::ScaleToDpi(90, dpi)));
    m_columns.push_back(MakeColumn(Column::Pid, L"PID", LVCFMT_RIGHT, Win32::ScaleToDpi(60, dpi)));
    m_columns.push_back(MakeColumn(Column::Process, L"Process", LVCFMT_LEFT, Win32::ScaleToDpi(140, dpi)));
    m_columns.push_back(MakeColumn(Column::Message, L"Message", LVCFMT_LEFT, Win32::ScaleToDpi(1500, dpi)));
    UpdateColumns();

    if (m_linesCopied)
    {
        SetItemCountEx(static_cast<int>(m_logLines.size()), LVSICF_NOSCROLL);
        EndUpdate();
    }
    else
    {
        ApplyFilters();
    }

    m_pDropTargetSupport = Win32::CreateComObject<DropTargetSupport>();
    m_pDropTargetSupport->Register(*this);
    m_pDropTargetSupport->SubscribeToDropped([this](const std::wstring& uri) {
        m_mainFrame.OnDropped(uri);
    });
    return 0;
}

CLogView::~CLogView()
{
    m_pDropTargetSupport->Unregister();
}

bool Contains(const RECT& rect, const POINT& pt)
{
    return pt.x >= rect.left && pt.x < rect.right && pt.y >= rect.top && pt.y < rect.bottom;
}

BOOL CLogView::OnSetCursor(CWindow /*wnd*/, UINT /*nHitTest*/, UINT /*message*/)
{
    POINT pt = Win32::GetMessagePos();
    ScreenToClient(&pt);

    RECT client;
    GetClientRect(&client);
    if (!Contains(client, pt))
    {
        SetMsgHandled(win32::False);
        return FALSE;
    }

    LVHITTESTINFO info;
    info.flags = 0;
    info.pt = pt;
    SubItemHitTest(&info);
    if ((info.flags & LVHT_ONITEM) != 0 && info.iSubItem == ColumnToSubItem(Column::Message))
    {
        ::SetCursor(m_hBeamCursor);
        return TRUE;
    }

    SetMsgHandled(win32::False);
    return FALSE;
}

int CLogView::TextHighlightHitTest(int iItem, const POINT& pt)
{
    int pos = GetTextIndex(iItem, pt.x);
    auto highlights = GetItemData(iItem).highlights;
    auto it = highlights.begin();
    while (it != highlights.end() && it->end <= pos)
    {
        ++it;
    }
    if (it != highlights.end() && it->begin <= pos)
    {
        return it->id;
    }
    return 0;
}

std::vector<std::string> CLogView::GetSelectedMessages() const
{
    std::vector<std::string> messages;
    int item = -1;
    while ((item = GetNextItem(item, LVNI_ALL | LVNI_SELECTED)) >= 0)
    {
        messages.push_back(Str(GetColumnText(item, Column::Message)));
    }
    return messages;
}

void CLogView::OnContextMenu(HWND /*hWnd*/, CPoint pt)
{
    if ((pt == CPoint(-1, -1)) != 0)
    {
        RECT rect = GetItemRect(GetNextItem(-1, LVNI_ALL | LVNI_FOCUSED), LVIR_LABEL);
        pt = CPoint(rect.left, rect.bottom - 1);
    }
    else
    {
        ScreenToClient(&pt);
    }

    HDHITTESTINFO hdrInfo;
    hdrInfo.flags = 0;
    hdrInfo.pt = pt;
    GetHeader().HitTest(&hdrInfo);

    LVHITTESTINFO info;
    info.flags = 0;
    info.pt = pt;
    SubItemHitTest(&info);

    int menuId = 0;
    if ((hdrInfo.flags & HHT_ONHEADER) != 0)
    {
        menuId = IDR_HEADER_CONTEXTMENU;
    }
    else if ((info.flags & LVHT_ONITEM) != 0)
    {
        switch (SubItemToColumn(info.iSubItem))
        {
        case Column::Process:
            menuId = IDR_PROCESS_CONTEXTMENU;
            break;
        case Column::Message:
            menuId = TextHighlightHitTest(info.iItem, pt) == 1 ? IDR_HIGHLIGHT_CONTEXTMENU : IDR_VIEW_CONTEXTMENU;
            break;
        default:
            menuId = IDR_VIEW_CONTEXTMENU;
            break;
        }
    }
    else
    {
        // the empty area of the list (no line to click, for example when the filters hide every line): still offers Clear filter
        menuId = IDR_EMPTYLIST_CONTEXTMENU;
    }

    CMenu menuContext;
    menuContext.LoadMenu(menuId);
    CMenuHandle menuPopup(menuContext.GetSubMenu(0));
    if (!HasActiveIncludeExclude(m_filter))
    {
        menuPopup.EnableMenuItem(ID_VIEW_FILTER_CLEAR, MF_BYCOMMAND | MF_GRAYED); // fails without effect in the menus that do not have the entry
    }
    ClientToScreen(&pt);
    m_mainFrame.ApplyMenuIcons(menuPopup);
    menuPopup.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, m_mainFrame);
}

bool iswordchar(wint_t c)
{
    return (iswalnum(c) != 0) || c == L'_';
}

LRESULT CLogView::OnClick(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMITEMACTIVATE*>(pnmh);

    LVHITTESTINFO info;
    info.flags = 0;
    info.pt = nmhdr.ptAction;
    SubItemHitTest(&info);
    if ((info.flags & LVHT_ONITEM) != 0 && info.iSubItem == ColumnToSubItem(Column::Bookmark))
    {
        ToggleBookmark(info.iItem);
    }

    return 0;
}

void CLogView::OnLButtonDown(UINT flags, CPoint point)
{
    if ((flags & MK_SHIFT) == 0 || m_highlightText.empty())
    {
        SetMsgHandled(win32::False);
        return;
    }

    LVHITTESTINFO info;
    info.flags = 0;
    info.pt = point;
    SubItemHitTest(&info);
    if ((info.flags & LVHT_ONITEM) == 0 || info.iSubItem != ColumnToSubItem(Column::Message))
    {
        SetMsgHandled(win32::False);
        return;
    }

    CClientDC dc(*this);
    Win32::GdiObjectSelection font(dc, GetFont());

    int x0 = GetSubItemRect(info.iItem, info.iSubItem, LVIR_BOUNDS).left + GetHeader().GetBitmapMargin();
    auto line = TabsToSpaces(GetItemWText(info.iItem, ColumnToSubItem(Column::Message)));
    int pos = 0;
    int min = 1000 * 1000;
    bool found = false;
    int highlightTextSize = static_cast<int>(m_highlightText.size());
    for (;;)
    {
        pos = static_cast<int>(line.find(m_highlightText, pos));
        if (pos == -1)
        {
            break;
        }

        int x1 = x0 + GetTextSize(dc.m_hDC, line, pos).cx;
        int x2 = x0 + GetTextSize(dc.m_hDC, line, pos + highlightTextSize).cx;
        if (std::abs(point.x - x1) < min)
        {
            min = std::abs(point.x - x1);
            m_dragStart = CPoint(x2, point.y);
        }
        if (std::abs(point.x - x2) < min)
        {
            min = std::abs(point.x - x2);
            m_dragStart = CPoint(x1, point.y);
        }

        pos += highlightTextSize;
        found = true;
    }
    if (!found)
    {
        SetMsgHandled(win32::False);
        return;
    }

    StopTracking();

    SetCapture();
    m_dragging = true;
    m_dragEnd = point;
    m_dragStart.x += GetScrollPos(SB_HORZ);
    m_dragEnd.x += GetScrollPos(SB_HORZ);
    Invalidate();
}

// The double buffer swallows WM_ERASEBKGND (nothing is drawn until the next WM_PAINT). When the window is restored from the taskbar the
// system erases every window at once but the list paints later, so its area stays white in between: in the dark theme it is filled at once,
// but only until the first paint. Filling at every erase shows the dark background on the screen before each repaint, and the lines
// disappear for a moment (measured: a blank list for 1 or 2 frames when the autoscroll is switched on again).
BOOL CLogView::OnEraseBkgnd(CDCHandle dc)
{
    if (!m_darkFillPending || !ThemeManager::Get().IsDark())
    {
        SetMsgHandled(FALSE); // MSG_WM_ERASEBKGND sets it to TRUE before the call
        return FALSE;
    }

    CRect clip;
    dc.GetClipBox(&clip);
    dc.FillSolidRect(&clip, Colors::WindowBackground());
    return TRUE;
}

// The surface of the list has no content again when the window is restored or shown again: the main frame tells the views
// (a child window is not told by WM_SHOWWINDOW when its parent is restored from the taskbar, measured).
void CLogView::ArmDarkFill()
{
    m_darkFillPending = true;
}

// The area a list gains when it grows is shown white until the list paints it, which is after the window that holds it was shown
// (measured: 7 resizes out of 8 had a white frame). Fill just that area, at once, with the background of the theme.
void CLogView::OnSize(UINT /*type*/, CSize size)
{
    SetMsgHandled(win32::False);
    const CSize old = m_clientSize;
    m_clientSize = size;
    if (!ThemeManager::Get().IsDark() || old.cx == 0 || (size.cx <= old.cx && size.cy <= old.cy))
    {
        return;
    }

    CClientDC dc(m_hWnd);
    const COLORREF color = Colors::WindowBackground();
    if (size.cx > old.cx)
    {
        dc.FillSolidRect(old.cx, 0, size.cx - old.cx, size.cy, color);
    }
    if (size.cy > old.cy)
    {
        dc.FillSolidRect(0, old.cy, size.cx, size.cy - old.cy, color);
    }
}

void CLogView::OnMouseMove(UINT /*flags*/, CPoint point)
{
    SetMsgHandled(win32::False);

    // half the width of the monitor the list is on (its size and DPI can differ from the primary one); set here, before the tooltip is
    // shown, because changing it while the tooltip asks for its text does not work
    MONITORINFO monitor = {sizeof(monitor)};
    if (::GetMonitorInfo(::MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &monitor))
    {
        // the tooltip scales the maximum width with the DPI of the window (measured: 2211 px for 1280 at 168 DPI), so give it the one at 96 DPI
        const int width = MulDiv((monitor.rcMonitor.right - monitor.rcMonitor.left) / 2, 96, static_cast<int>(Win32::GetDpiForWindow(m_hWnd)));
        if (width != m_toolTipMaxWidth)
        {
            m_toolTipMaxWidth = width;
            m_toolTip.SetMaxTipWidth(m_toolTipMaxWidth);
        }
    }

    // the tooltip shows the message of the item below the mouse, hide it when the mouse moves to another item so it is requested again
    const int item = GetMessageItemAt(point);
    if (item != m_toolTipItem)
    {
        m_toolTipItem = item;
        m_toolTip.Pop();
    }

    if (!m_dragging)
    {
        return;
    }

    m_dragEnd = point;
    m_dragEnd.x += GetScrollPos(SB_HORZ);
    Invalidate();

    RECT rect;
    GetClientRect(&rect);
    if (point.x < rect.left + 32)
    {
        if (m_scrollX == 0)
        {
            SetTimer(1, 25, nullptr);
        }
        m_scrollX = -8;
    }
    else if (point.x > rect.right - 32)
    {
        if (m_scrollX == 0)
        {
            SetTimer(1, 25, nullptr);
        }
        m_scrollX = +8;
    }
    else
    {
        if (m_scrollX != 0)
        {
            KillTimer(1);
            m_scrollX = 0;
        }
    }
}

void CLogView::OnLButtonUp(UINT /*flags*/, CPoint point)
{
    SetMsgHandled(win32::False);

    if (m_scrollX != 0)
    {
        KillTimer(1);
    }

    if (!m_dragging)
    {
        return;
    }

    m_dragging = false;

    auto dragStart = m_dragStart;
    dragStart.x -= GetScrollPos(SB_HORZ);

    if (abs(point.x - dragStart.x) <= GetSystemMetrics(SM_CXDRAG) &&
        abs(point.y - dragStart.y) <= GetSystemMetrics(SM_CYDRAG))
    {
        return;
    }

    LVHITTESTINFO info;
    info.flags = 0;
    info.pt = dragStart;
    SubItemHitTest(&info);
    int x1 = std::min(dragStart.x, point.x);
    int x2 = std::max(dragStart.x, point.x);
    m_dragStart = CPoint();
    m_dragEnd = CPoint();
    ReleaseCapture();
    Invalidate();

    if ((info.flags & LVHT_ONITEM) == 0 || SubItemToColumn(info.iSubItem) != Column::Message)
    {
        return;
    }

    int begin = GetTextIndex(info.iItem, x1);
    int end = GetTextIndex(info.iItem, x2);
    SetHighlightText(TabsToSpaces(GetItemWText(info.iItem, ColumnToSubItem(Column::Message))).substr(begin, end - begin));
}

void CLogView::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent != 1)
    {
        return;
    }

    Scroll(CSize(m_scrollX, 0));
}

void CLogView::MeasureItem(MEASUREITEMSTRUCT* pMeasureItemStruct) const
{
    CClientDC dc(*this);

    Win32::GdiObjectSelection font(dc, GetFont());
    TEXTMETRIC metric;
    dc.GetTextMetrics(&metric);
    pMeasureItemStruct->itemHeight = metric.tmHeight;
}

void CLogView::DrawItem(DRAWITEMSTRUCT* pDrawItemStruct) const
{
    DrawItem(pDrawItemStruct->hDC, pDrawItemStruct->itemID, pDrawItemStruct->itemState);
}

void CLogView::DeleteItem(DELETEITEMSTRUCT* lParam)
{
    COwnerDraw<CLogView>::DeleteItem(lParam);
}

int CLogView::GetTextIndex(int iItem, int xPos) const
{
    CClientDC dc(*this);
    Win32::GdiObjectSelection font(dc, GetFont());
    return GetTextIndex(dc.m_hDC, iItem, xPos);
}

int CLogView::GetTextIndex(CDCHandle dc, int iItem, int xPos) const
{
    auto rect = GetSubItemRect(0, ColumnToSubItem(Column::Message), LVIR_BOUNDS);
    int x0 = rect.left + GetHeader().GetBitmapMargin();

    auto text = GetItemWText(iItem, ColumnToSubItem(Column::Message));
    return GetTextOffset(dc, text, xPos - x0);
}

LRESULT CLogView::OnDblClick(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMITEMACTIVATE*>(pnmh);

    if (SubItemToColumn(nmhdr.iSubItem) != Column::Message || nmhdr.iItem < 0 || static_cast<size_t>(nmhdr.iItem) >= m_logLines.size())
    {
        return 0;
    }

    int nFit = GetTextIndex(nmhdr.iItem, nmhdr.ptAction.x);
    auto text = TabsToSpaces(GetItemWText(nmhdr.iItem, ColumnToSubItem(Column::Message)));

    int begin = nFit;
    while (begin > 0)
    {
        if (!iswordchar(text[begin - 1]))
        {
            break;
        }
        --begin;
    }
    int end = nFit;
    while (end < static_cast<int>(text.size()))
    {
        if (!iswordchar(text[end]))
        {
            break;
        }
        ++end;
    }
    SetHighlightText(std::wstring(text.begin() + begin, text.begin() + end));
    return 0;
}

LRESULT CLogView::OnItemChanged(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMLISTVIEW*>(pnmh);

    if ((nmhdr.uNewState & LVIS_FOCUSED) == 0 ||
        nmhdr.iItem < 0 ||
        static_cast<size_t>(nmhdr.iItem) >= m_logLines.size())
    {
        return 0;
    }

    if (m_autoScrollStop)
    {
        m_autoScrollDown = nmhdr.iItem == GetItemCount() - 1;
    }

    //this breaks F3/ShiftF3 //  SetHighlightText(L"");
    return 0;
}

RECT CLogView::GetItemRect(int iItem, unsigned code) const
{
    RECT rect = {}; // stays empty when there is no such item (-1 without focus, for example)
    CListViewCtrl::GetItemRect(iItem, &rect, code);
    return rect;
}

RECT CLogView::GetSubItemRect(int iItem, int iSubItem, unsigned code) const
{
    RECT rect;
    CListViewCtrl::GetSubItemRect(iItem, iSubItem, code, &rect);
    if (iSubItem == 0)
    {
        rect.right = rect.left + GetColumnWidth(0);
    }
    return rect;
}

void InsertHighlight(std::vector<Highlight>& highlights, const Highlight& highlight)
{
    // if nothing is selected, this still gets called, so ignore the call in that case
    if (highlight.begin == highlight.end)
    {
        return;
    }

    // create a new vector that is two larger
    std::vector<Highlight> newHighlights;
    newHighlights.reserve(highlights.size() + 2);

    // add the highlight between existing, possibly partially overlapping highlights
    auto it = highlights.begin();
    while (it != highlights.end() && it->begin < highlight.begin)
    {
        newHighlights.push_back(*it);
        ++it;
    }

    while (it != highlights.end() && it->end <= highlight.end)
    {
        ++it;
    }

    newHighlights.push_back(highlight);

    while (it != highlights.end())
    {
        newHighlights.push_back(*it);
        ++it;
    }

    highlights.swap(newHighlights);
}

void InsertHighlight(std::vector<Highlight>& highlights, std::wstring_view text, std::wstring match, TextColor color)
{
    if (match.empty())
    {
        return; // nothing to highlight
    }

    size_t pos = 0;
    for (;;)
    {
        const size_t found = IFind(text, match, pos);
        if (found == std::wstring_view::npos)
        {
            break;
        }
        int begin = ExpandedTabOffset(text, static_cast<int>(found));
        int end = ExpandedTabOffset(text, static_cast<int>(found + match.size()));
        InsertHighlight(highlights, Highlight(1, begin, end, color));
        pos = found + match.size(); // the next match is after this one
    }
}

// For every byte of the UTF-8 text, the index of the character it is part of in the UTF-16 text (and one more for the end).
std::vector<int> Utf8ToWideIndex(const std::string& utf8)
{
    std::vector<int> index;
    index.reserve(utf8.size() + 1);
    int wide = 0;
    int current = 0;
    for (unsigned char c : utf8)
    {
        if ((c & 0xC0) != 0x80) // not a continuation byte: the start of a character
        {
            current = wide;
            wide += c >= 0xF0 ? 2 : 1; // characters outside the BMP are 2 wide characters
        }
        index.push_back(current);
    }
    index.push_back(wide);
    return index;
}

std::vector<Highlight> CLogView::GetHighlights(std::wstring_view text) const
{
    std::vector<Highlight> highlights;

    // the filters work on UTF-8, the text of the view is UTF-16: search in the UTF-8 text, the positions are converted back
    std::string narrow;
    std::vector<int> wideIndex;

    int highlightId = 1;

    // Quick Token filter: highest priority, uses the compiled filter in m_quickFilters (no recompilation)
    bool hasQuickToken = false;
    for (auto& f : m_quickFilters)
    {
        if (f.enable && f.filterType == FilterType::Token)
        {
            hasQuickToken = true;
            break;
        }
    }
    if (hasQuickToken && !m_quickFilterState.text.empty())
    {
        for (auto& quickFilter : m_quickFilters)
        {
            if (!quickFilter.enable || quickFilter.filterType != FilterType::Token)
            {
                continue;
            }

            if (wideIndex.empty())
            {
                narrow = Str(text).str();
                wideIndex = Utf8ToWideIndex(narrow);
            }

            int id = ++highlightId;
            COLORREF bg = RGB(173, 216, 230);
            COLORREF fg = RGB(0, 0, 0);
            quickFilter.re.ForEachMatch(narrow, [&](const RegexMatch& match) {
                int beginIndex = ExpandedTabOffset(text, wideIndex[match.Position()]);
                int endIndex = ExpandedTabOffset(text, wideIndex[match.Position() + match.Length()]);
                InsertHighlight(highlights, Highlight(id, beginIndex, endIndex, TextColor(bg, fg)));
            });
        }
    }

    for (auto& filter : m_filter.messageFilters)
    {
        if (!filter.enable || filter.filterType != FilterType::Token)
        {
            continue;
        }

        if (wideIndex.empty())
        {
            narrow = Str(text).str();
            wideIndex = Utf8ToWideIndex(narrow);
        }

        int id = ++highlightId;
        filter.re.ForEachMatch(narrow, [&](const RegexMatch& match) {
            size_t first = 0;
            size_t count = 1;
            if (match.size() > 1 && filter.matchType == MatchType::RegexGroups)
            {
                first = 1;
                count = match.size();
            }
            for (size_t i = first; i < count; ++i)
            {
                if (!match.Matched(i))
                {
                    continue;
                }
                int beginIndex = ExpandedTabOffset(text, wideIndex[match.Position(i)]);
                int endIndex = ExpandedTabOffset(text, wideIndex[match.Position(i) + match.Length(i)]);

                if (filter.bgColor == Colors::Auto)
                {
                    auto itc = m_matchColors.find(ToLower(std::string(match.Group(i)))); // the keys are in lower case, see MatchKey
                    if (itc != m_matchColors.end())
                    {
                        InsertHighlight(highlights, Highlight(id, beginIndex, endIndex, TextColor(Colors::Adapt(itc->second), Colors::TextOn(Colors::Adapt(itc->second)))));
                    }
                }
                else
                {
                    InsertHighlight(highlights, Highlight(id, beginIndex, endIndex, TextColor(filter.bgColor, filter.fgColor)));
                }
            }
        });
    }

    InsertHighlight(highlights, text, m_highlightText, TextColor(Colors::FindHighlightBackground(), Colors::FindHighlightText()));

    return highlights;
}

// Very long lines are wider than GDI can draw (32767 device units) and would not be drawn at all.
// Only the part of the text that is actually visible is needed, so cut the text down to that part.
// On return 'rect' starts where the remaining text starts, and 'highlights' are relative to the remaining text.
void ClipTextToVisibleRange(HDC hdc, RECT& rect, std::wstring& text, std::vector<Highlight>& highlights)
{
    constexpr size_t minLengthToClip = 512;
    if (text.size() < minLengthToClip)
    {
        return;
    }

    RECT clip = rect;
    const int clipType = GetClipBox(hdc, &clip);
    if (clipType == ERROR || clipType == NULLREGION)
    {
        clip = rect;
    }

    const int visibleLeft = std::max(rect.left, clip.left);
    const int visibleRight = std::min(rect.right, clip.right);
    if (visibleRight <= visibleLeft)
    {
        text.clear();
        highlights.clear();
        return;
    }

    int skippedWidth = 0;
    const size_t skipped = CountFittingChars(hdc, text, 0, visibleLeft - rect.left, skippedWidth);

    // when the text is cut at the right edge of the column, keep one extra character so AddEllipsis sees the overflow
    int visibleWidth = 0;
    size_t length = CountFittingChars(hdc, text, skipped, visibleRight - (rect.left + skippedWidth), visibleWidth);
    if (visibleRight == rect.right && skipped + length < text.size())
    {
        ++length;
    }

    text = text.substr(skipped, length);
    rect.left += skippedWidth;

    const int offset = static_cast<int>(skipped);
    const int size = static_cast<int>(text.size());
    std::vector<Highlight> clipped;
    for (auto& highlight : highlights)
    {
        if (highlight.end <= offset || highlight.begin >= offset + size)
        {
            continue;
        }
        clipped.emplace_back(highlight.id, std::max(highlight.begin - offset, 0), std::min(highlight.end - offset, size), highlight.color);
    }
    highlights = std::move(clipped);
}

void DrawHighlightedText(HDC hdc, const RECT& columnRect, std::wstring text, std::vector<Highlight> highlights, const Highlight& selection)
{
    RECT rect = columnRect;
    InsertHighlight(highlights, selection);
    ClipTextToVisibleRange(hdc, rect, text, highlights);

    // shortcut: a text of n characters is no wider than n times the widest character, so it is not measured when that fits
    // (a glyph from a fallback font can be wider than tmMaxCharWidth: the text is then only clipped, without the ellipsis)
    const int columnWidth = rect.right - rect.left;
    TEXTMETRICW metrics = {};
    if (GetTextMetricsW(hdc, &metrics) == 0 || static_cast<long long>(text.size()) * metrics.tmMaxCharWidth > columnWidth)
    {
        AddEllipsis(hdc, text, columnWidth);
    }

    int textSize = static_cast<int>(text.size());
    int height = GetTextSize(hdc, text, textSize).cy;
    POINT pos = {rect.left, rect.top + (rect.bottom - rect.top - height) / 2};
    RECT rcHighlight = rect;
    for (auto& highlight : highlights)
    {
        if (textSize < highlight.end)
        {
            continue;
        }

        rcHighlight.right = rect.left + GetTextSize(hdc, text, highlight.begin).cx;
        ExtTextOut(hdc, pos, rcHighlight, text);

        rcHighlight.left = rcHighlight.right;
        rcHighlight.right = rect.left + GetTextSize(hdc, text, highlight.end).cx;
        {
            Win32::ScopedTextColor txtcol(hdc, highlight.color.fore);
            Win32::ScopedBkColor bkcol(hdc, highlight.color.back);
            ExtTextOut(hdc, pos, rcHighlight, text);
        }
        rcHighlight.left = rcHighlight.right;
    }
    rcHighlight.right = rect.right;
    ExtTextOut(hdc, pos, rcHighlight, text);
}

void CLogView::DrawBookmark(CDCHandle dc, int iItem) const
{
    if (!m_logLines[iItem].bookmark)
    {
        return;
    }
    RECT rect = GetSubItemRect(iItem, 0, LVIR_BOUNDS);
    const int iconSize = Win32::ScaleToDpi(16, Win32::GetDpiForWindow(*this)); // the icon is 16x16 pixels at 96 DPI
    dc.DrawIconEx(rect.left /* + GetHeader().GetBitmapMargin() */, rect.top + (rect.bottom - rect.top - iconSize) / 2, m_hBookmarkIcon.get(), iconSize, iconSize, 0, nullptr, DI_NORMAL | DI_COMPAT);
}

ItemData CLogView::GetItemData(int iItem) const
{
    ItemData data;
    // the texts come from the log file directly: asking the list for them (LVM_GETITEMTEXT) costs a notification round trip each
    const Message msg = m_logFile[m_logLines[iItem].line];
    // only the columns that are shown (the date, for one, is formatted for nothing otherwise)
    for (auto column : {Column::Line, Column::Date, Column::Time, Column::Pid, Column::Process})
    {
        if (m_columns[column].enable)
        {
            data.text[column] = GetColumnText(msg, iItem, column);
        }
    }
    auto text = TabsToSpaces(msg.text);
    data.highlights = GetHighlights(WStr(msg.text).str());
    data.text[Column::Message] = WStr(text).str();
    data.color = GetTextColor(msg);
    return data;
}

Highlight CLogView::GetSelectionHighlight(CDCHandle dc, int iItem) const
{
    // no drag: nothing to ask the list for (this is called for every item of every paint)
    if (!m_dragging)
    {
        return Highlight(0, 0, 0, TextColor(0, 0));
    }

    auto rect = GetSubItemRect(iItem, ColumnToSubItem(Column::Message), LVIR_BOUNDS);
    auto dragStart = m_dragStart;
    dragStart.x -= GetScrollPos(SB_HORZ);
    auto dragEnd = m_dragEnd;
    dragEnd.x -= GetScrollPos(SB_HORZ);
    if (!Contains(rect, dragStart))
    {
        return Highlight(0, 0, 0, TextColor(0, 0));
    }

    int x1 = std::min(dragStart.x, dragEnd.x);
    int x2 = std::max(dragStart.x, dragEnd.x);

    int begin = GetTextIndex(dc, iItem, x1);
    int end = GetTextIndex(dc, iItem, x2);
    return Highlight(0, begin, end, TextColor(Colors::DragSelectionBackground(), Colors::DragSelectionText()));
}

// The columns are at the same place in every item of a paint (DoPaint forgets them): they are measured once, from the first item
// drawn, instead of one LVM_GETSUBITEMRECT for every column of every item.
RECT CLogView::GetCachedSubItemRect(const RECT& itemRect, int iItem, int iSubItem) const
{
    if (m_subItemX.size() != m_subItemColumns.size())
    {
        m_subItemX.clear();
        for (int i = 0; i < static_cast<int>(m_subItemColumns.size()); ++i)
        {
            const RECT rect = GetSubItemRect(iItem, i, LVIR_BOUNDS);
            m_subItemX.emplace_back(rect.left - itemRect.left, rect.right - itemRect.left);
        }
    }

    RECT rect = itemRect;
    rect.left = itemRect.left + m_subItemX[iSubItem].first;
    rect.right = itemRect.left + m_subItemX[iSubItem].second;
    return rect;
}

void CLogView::DrawSubItem(CDCHandle dc, const RECT& itemRect, int iItem, int iSubItem, int margin, const ItemData& data) const
{
    auto column = SubItemToColumn(iSubItem);
    const auto& text = data.text[column];
    RECT rect = GetCachedSubItemRect(itemRect, iItem, iSubItem);
    rect.left += margin;
    rect.right -= margin;
    if (column == Column::Message)
    {
        return DrawHighlightedText(dc, rect, text, data.highlights, GetSelectionHighlight(dc, iItem));
    }

    // the alignment is the one the column was created with (the header is not asked for it, that is a message for every item and column)
    unsigned align = DT_LEFT;
    switch (m_columns[column].column.fmt & LVCFMT_JUSTIFYMASK)
    {
    case LVCFMT_CENTER: align = DT_CENTER; break;
    case LVCFMT_RIGHT: align = DT_RIGHT; break;
    default: break;
    }
    DrawColumnText(dc, rect, text, align);
}

void CLogView::DrawItem(CDCHandle dc, int iItem, unsigned /*iItemState*/) const
{
    auto rect = GetItemRect(iItem, LVIR_BOUNDS);
    const RECT itemRect = rect;
    auto data = GetItemData(iItem);

    bool selected = GetItemState(iItem, LVIS_SELECTED) == LVIS_SELECTED;
    //bool focused = GetItemState(iItem, LVIS_FOCUSED) == LVIS_FOCUSED;
    auto bkColor = selected ? Colors::SelectionBackground() : data.color.back;
    auto txColor = selected ? Colors::SelectionText() : data.color.fore;

    if (m_paintFirstColumnWidth < 0)
    {
        m_paintFirstColumnWidth = GetColumnWidth(0);
    }
    rect.left += m_paintFirstColumnWidth;
    dc.FillSolidRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, bkColor);

    Win32::ScopedBkColor bcol(dc, bkColor);
    Win32::ScopedTextColor tcol(dc, txColor);

    if (m_paintSubItemCount < 0)
    {
        m_paintSubItemCount = GetHeader().GetItemCount();
        m_paintBitmapMargin = GetHeader().GetBitmapMargin();
    }
    const int subitemCount = m_paintSubItemCount;
    const int margin = m_paintBitmapMargin;
    DrawBookmark(dc, iItem);
    for (int i = 1; i < subitemCount; ++i)
    {
        DrawSubItem(dc, itemRect, iItem, i, margin, data);
    }
    //if (focused)
    //    dc.DrawFocusRect(&rect);
}

std::wstring CLogView::GetColumnText(int iItem, Column::type column) const
{
    return GetColumnText(m_logFile[m_logLines[iItem].line], iItem, column);
}

std::wstring CLogView::GetColumnText(const Message& msg, int iItem, Column::type column) const
{
    switch (column)
    {
    case Column::Line: return std::to_wstring(iItem + 1ULL);
    case Column::Date: return WStr(GetDateText(msg.systemTime));
    case Column::Time: return WStr(m_clockTime ? GetTimeText(msg.systemTime) : GetTimeText(msg.time - m_timeOrigin));
    case Column::Pid: return std::to_wstring(msg.processId + 0ULL);
    case Column::Process: return WStr(msg.processName);
    case Column::Message: return WStr(msg.text);
    default: break;
    }
    return L"";
}

LRESULT CLogView::OnGetDispInfo(NMHDR* pnmh)
{
    auto pDispInfo = reinterpret_cast<NMLVDISPINFO*>(pnmh);
    LVITEM& item = pDispInfo->item;
    if ((item.mask & LVIF_TEXT) == 0 || item.iItem >= static_cast<int>(m_logLines.size()))
    {
        return 0;
    }

    m_dispInfoText = GetColumnText(item.iItem, SubItemToColumn(item.iSubItem));
    item.pszText = &m_dispInfoText[0];
    return 0;
}

// returns the item when the point is over the message column of an item, otherwise -1
int CLogView::GetMessageItemAt(CPoint point)
{
    LVHITTESTINFO info = {};
    info.pt = point;
    SubItemHitTest(&info);
    if ((info.flags & LVHT_ONITEM) == 0 || info.iSubItem != ColumnToSubItem(Column::Message) || info.iItem >= static_cast<int>(m_logLines.size()))
    {
        return -1;
    }
    return info.iItem;
}

// Shows the whole message in a tooltip when the mouse is over the message column (like Sysinternals DebugView does).
// The tooltip of a listview (LVN_GETINFOTIP) is only shown for the first column, so a tooltip control is used.
LRESULT CLogView::OnToolTipGetDispInfo(NMHDR* pnmh)
{
    // the listview has tooltips of its own (using a different font), that send TTN_GETDISPINFO to this window too, leave those alone,
    // otherwise they show the message as well.
    if (pnmh->hwndFrom != m_toolTip.m_hWnd)
    {
        SetMsgHandled(win32::False);
        return 0;
    }

    CPoint point;
    ::GetCursorPos(&point);
    ScreenToClient(&point);

    const int item = GetMessageItemAt(point);
    m_toolTipText.clear(); // an empty text shows no tooltip
    if (item >= 0)
    {
        // only when the message is not entirely visible: it contains an EOL or is wider than the column
        const std::string& raw = m_logFile[m_logLines[item].line].text;
        bool needed = raw.find_first_of("\r\n") != std::string::npos;
        if (!needed)
        {
            const auto text = WStr(TabsToSpaces(raw)).str();
            CClientDC dc(m_hWnd);
            const HFONT oldFont = dc.SelectFont(GetFont());
            const RECT rect = GetSubItemRect(item, ColumnToSubItem(Column::Message), LVIR_BOUNDS);
            const int margin = GetHeader().GetBitmapMargin();
            const int width = GetTextSize(dc.m_hDC, text, static_cast<int>(text.size())).cx;
            dc.SelectFont(oldFont);
            // the message column is much wider than the list (long messages are reached by scrolling), what limits the text is the visible part
            CRect client;
            GetClientRect(&client);
            needed = rect.left + margin + width > (std::min)(static_cast<int>(rect.right) - margin, static_cast<int>(client.right));
        }
        if (needed)
        {
            // the tooltip wraps the text itself (see SetMaxTipWidth), so no line length is imposed
            m_toolTipText = MakeInfoTipText(WStr(raw).str(), std::numeric_limits<size_t>::max(), 100000);
        }
    }

    auto pInfo = reinterpret_cast<NMTTDISPINFOW*>(pnmh);
    pInfo->lpszText = m_toolTipText.data();
    return 0;
}

SelectionInfo CLogView::GetSelectedRange() const
{
    int first = GetNextItem(-1, LVNI_SELECTED);
    if (first < 0)
    {
        return SelectionInfo();
    }

    int item = first;
    int last = first;
    do
    {
        last = item;
        item = GetNextItem(item, LVNI_SELECTED);
    } while (item > 0);

    return SelectionInfo(m_logLines[first].line, m_logLines[last].line, last - first + 1);
}

SelectionInfo CLogView::GetViewRange() const
{
    if (m_logLines.empty())
    {
        return SelectionInfo();
    }

    return SelectionInfo(m_logLines.front().line, m_logLines.back().line, static_cast<int>(m_logLines.size()));
}

bool Contains(const std::string& text, const std::string& substring)
{
    return !substring.empty() && IContains(text, substring); // an empty text is never found
}

LRESULT CLogView::OnIncrementalSearch(NMHDR* pnmh)
{
    Win32::ScopedCursor cursor(::LoadCursor(nullptr, IDC_WAIT));
    auto& nmhdr = *reinterpret_cast<NMLVFINDITEM*>(pnmh);

    std::string text(Str(nmhdr.lvfi.psz).str());
    //    int line = nmhdr.iStart; // Does not work as specified...
    int line = std::max(GetNextItem(-1, LVNI_FOCUSED), 0);
    while (line != static_cast<int>(m_logLines.size()))
    {
        if (Contains(m_logFile[m_logLines[line].line].text, text))
        {
            SetHighlightText(nmhdr.lvfi.psz);
            nmhdr.lvfi.lParam = line;
            return 0;
        }
        ++line;
    }

    nmhdr.lvfi.lParam = LVNSCH_ERROR;
    return 0;
}

LRESULT CLogView::OnOdCacheHint(NMHDR* pnmh)
{
    [[maybe_unused]] auto& nmhdr = *reinterpret_cast<NMLVCACHEHINT*>(pnmh);
    return 0;
}

LRESULT CLogView::OnBeginDrag(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMLISTVIEW*>(pnmh);

    LVHITTESTINFO info;
    info.flags = 0;
    info.pt = nmhdr.ptAction;
    SubItemHitTest(&info);
    if ((info.flags & LVHT_ONITEM) == 0 || info.iSubItem != ColumnToSubItem(Column::Message))
    {
        SetMsgHandled(win32::False);
        return 0;
    }

    StopTracking();

    SetCapture();
    m_dragging = true;
    m_dragStart = nmhdr.ptAction;
    m_dragStart.x += GetScrollPos(SB_HORZ);
    m_dragEnd = nmhdr.ptAction;
    m_dragEnd.x += GetScrollPos(SB_HORZ);

    return 0;
}

void CLogView::OnViewClear(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    Clear();
}

void CLogView::OnViewReset(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    ResetToLine(0);
}

void CLogView::OnViewResetToLine(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    int begin = GetNextItem(-1, LVNI_FOCUSED);
    if (begin < 0)
    {
        return;
    }
    ResetToLine(m_logLines[begin].line);
}

void CLogView::ResetToLine(int line)
{
    StopTracking();
    m_firstLine = line;

    // the offset time is relative to the first line of the view: after 'Reset View to this line' that line is at 0.000000 (#282),
    // after 'Reset View' (line 0) the offsets are again those of the log buffer
    m_timeOrigin = (line > 0 && line >= m_logFile.BeginIndex() && line < m_logFile.EndIndex()) ? m_logFile[line].time : 0.0;
    ApplyFilters();
}

void CLogView::OnViewExcludeLines(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    auto messages = GetSelectedMessages();
    int size = std::min(100, static_cast<int>(messages.size()));
    if (size > 0)
    {
        RememberFilters();
    }
    for (int i = 0; i < size; ++i)
    {
        m_filter.messageFilters.emplace_back(messages[i], MatchType::Simple, FilterType::Exclude, RGB(255, 255, 255), RGB(0, 0, 0)).temporary = true;
    }
    ApplyFilters();
}

void CLogView::OnViewSelectAll(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    SelectAll();
}

void CLogView::OnViewCopyMessages(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CopyMessagesToClipboard();
}

void CLogView::OnViewCopy(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    Copy();
}

void CLogView::OnViewAutoScroll(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    SetAutoScroll(!GetAutoScroll());
}

void CLogView::OnViewAutoScrollStop(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    SetAutoScrollStop(!GetAutoScrollStop());
}

void CLogView::OnViewTime(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    SetClockTime(!GetClockTime());
}

void CLogView::OnViewProcessColors(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    SetViewProcessColors(!GetViewProcessColors());
}

void CLogView::OnEscapeKey(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    SetHighlightText(L"");
    StopScrolling();
}

void CLogView::OnViewFindNext(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    if (!m_highlightText.empty())
    {
        FindNext(m_highlightText);
    }
}

void CLogView::OnViewFindPrevious(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    if (!m_highlightText.empty())
    {
        FindPrevious(m_highlightText);
    }
}

bool CLogView::FindProcess(int direction)
{
    int begin = GetNextItem(-1, LVNI_FOCUSED);
    if (begin < 0)
    {
        return false;
    }

    auto processName = m_logFile[m_logLines[begin].line].processName;
    int line = FindLine([processName, this](const LogLine& line) { return m_logFile[line.line].processName == processName; }, direction);
    if (line < 0 || line == begin)
    {
        return false;
    }

    StopTracking();
    ScrollToIndex(line, true);
    return true;
}

void CLogView::OnViewNextProcess(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FindProcess(+1);
}

void CLogView::OnViewPreviousProcess(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FindProcess(-1);
}

void CLogView::AddProcessFilter(FilterType::type filterType, COLORREF bgColor, COLORREF fgColor)
{
    std::unordered_set<std::string> names;
    int item = -1;
    while ((item = GetNextItem(item, LVNI_ALL | LVNI_SELECTED)) >= 0)
    {
        names.insert(m_logFile[m_logLines[item].line].processName);
    }

    if (!names.empty())
    {
        RememberFilters();
    }
    for (auto& name : names)
    {
        m_filter.processFilters.emplace_back(Str(name), MatchType::Simple, filterType, bgColor, fgColor).temporary = true;
    }

    ApplyFilters();
}

void CLogView::OnViewProcessRename(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    int item = GetNextItem(-1, LVNI_ALL | LVNI_SELECTED);
    if (item >= 0)
    {
        auto name = m_logFile[m_logLines[item].line].processName;
        std::wstring wname = WStr(name);
        CRenameProcessDlg dlg(wname);
        if (dlg.DoModal(::GetAncestor(m_hWnd, GA_ROOT)) == IDOK)
        {
            std::string newName = Str(dlg.GetName());
            //m_logFile[m_logLines[item].line].processName = newName;
            // todo: loop through m_logFile and change all processes with ProcessID -> new name
            // but also new lines from that PID should get this name....
        }
    }
}

void CLogView::OnViewProcessHighlight(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddProcessFilter(FilterType::Highlight, GetRandomBackColor());
}

void CLogView::OnViewProcessInclude(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddProcessFilter(FilterType::Include);
}

void CLogView::OnViewProcessExclude(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddProcessFilter(FilterType::Exclude);
}

void CLogView::OnViewProcessTrack(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddProcessFilter(FilterType::Track, GetRandomBackColor());
}

void CLogView::OnViewProcessKill(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    // the processes of the selected lines, once each (pid and name: the pid alone could have been reused since the line was logged)
    std::vector<std::pair<DWORD, std::wstring>> processes;
    int item = -1;
    while ((item = GetNextItem(item, LVNI_ALL | LVNI_SELECTED)) >= 0)
    {
        const auto message = m_logFile[m_logLines[item].line];
        auto process = std::make_pair(message.processId, WStr(message.processName).str());
        if (std::find(processes.begin(), processes.end(), process) == processes.end())
        {
            processes.push_back(std::move(process));
        }
    }
    if (processes.empty())
    {
        return;
    }

    std::wstring question = L"Terminate the following process(es)? Unsaved data of these processes is lost.\n";
    for (const auto& process : processes)
    {
        question += L"\n" + process.second + L"  (pid " + std::to_wstring(process.first) + L")";
    }
    if (DarkMessageBox::Show(*this, question.c_str(), L"Kill process", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
    {
        return;
    }

    std::wstring report;
    for (const auto& process : processes)
    {
        DWORD error = 0;
        const auto label = process.second + L"  (pid " + std::to_wstring(process.first) + L"): ";
        switch (ProcessInfo::Terminate(process.first, process.second, &error))
        {
        case TerminateResult::Terminated:
            break;
        case TerminateResult::NotRunning:
            report += L"\n" + label + L"not running anymore";
            break;
        case TerminateResult::NameMismatch:
            report += L"\n" + label + L"the pid now belongs to another program, nothing was done";
            break;
        case TerminateResult::Refused:
            report += L"\n" + label + L"this process cannot be killed from here";
            break;
        case TerminateResult::Failed:
            report += L"\n" + label + L"failed, " + (error == ERROR_ACCESS_DENIED ? std::wstring(L"access denied (run DebugView++ as administrator)") : L"error " + std::to_wstring(error));
            break;
        }
    }
    if (!report.empty())
    {
        DarkMessageBox::Show(*this, (L"Not every process was terminated:\n" + report).c_str(), L"Kill process", MB_ICONWARNING | MB_OK);
    }
}

void CLogView::OnViewProcessOnce(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddProcessFilter(FilterType::Once, GetRandomBackColor());
}

void CLogView::AddMessageFilter(FilterType::type filterType, COLORREF bgColor, COLORREF fgColor)
{
    if (m_highlightText.empty())
    {
        return;
    }

    RememberFilters();
    m_filter.messageFilters.emplace_back(Str(m_highlightText), MatchType::Simple, filterType, bgColor, fgColor).temporary = true;
    ApplyFilters();
}

void CLogView::OnViewFilterHighlight(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddMessageFilter(FilterType::Highlight, GetRandomBackColor());
}

void CLogView::OnViewFilterInclude(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddMessageFilter(FilterType::Include);
}

void CLogView::OnViewFilterExclude(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddMessageFilter(FilterType::Exclude);
}

void CLogView::OnViewFilterToken(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddMessageFilter(FilterType::Token, Colors::WindowBackground(), GetRandomTextColor());
}

void CLogView::OnViewFilterTrack(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddMessageFilter(FilterType::Track, GetRandomBackColor());
}

void CLogView::OnViewFilterOnce(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddMessageFilter(FilterType::Once, GetRandomBackColor());
}

// Removes every enabled Include and Exclude filter of the view (not the quick filter, not the other types); Undo brings them back.
void CLogView::OnViewFilterClear(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    if (!HasActiveIncludeExclude(m_filter))
    {
        return;
    }

    RememberFilters();
    RemoveActiveIncludeExclude(m_filter);
    ApplyFilters();
}

bool CLogView::GetBookmark() const
{
    int item = GetNextItem(-1, LVIS_FOCUSED);
    return item >= 0 && m_logLines[item].bookmark;
}

void CLogView::ToggleBookmark(int iItem)
{
    m_logLines[iItem].bookmark = !m_logLines[iItem].bookmark;
    auto rect = GetSubItemRect(iItem, 0, LVIR_BOUNDS);
    InvalidateRect(&rect);
}

void CLogView::OnViewBookmark(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    int item = GetNextItem(-1, LVIS_FOCUSED);
    if (item < 0)
    {
        return;
    }

    ToggleBookmark(item);
}

void CLogView::FindBookmark(int direction)
{
    int line = FindLine([](const LogLine& line) { return line.bookmark; }, direction);
    if (line >= 0)
    {
        ScrollToIndex(line, false);
    }
}

void CLogView::OnViewNextBookmark(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FindBookmark(+1);
}

void CLogView::OnViewPreviousBookmark(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FindBookmark(-1);
}

void CLogView::OnViewClearBookmarks(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    for (auto& line : m_logLines)
    {
        line.bookmark = false;
    }
    Invalidate();
}

#ifndef _WIN64
LRESULT CLogView::OnCustomDraw(NMHDR*)
{
    return CDRF_DODEFAULT;
}
#else
LRESULT CLogView::OnCustomDraw(NMHDR* pnmh)
{
    auto lplvcd = reinterpret_cast<LPNMLVCUSTOMDRAW>(pnmh);
    if (lplvcd->nmcd.dwDrawStage == CDDS_PREPAINT)
    {
        return CDRF_NOTIFYPOSTPAINT;
    }

    if (lplvcd->nmcd.dwDrawStage == CDDS_POSTPAINT)
    {
        m_hdr.Windows10Workaround();
    }
    return CDRF_SKIPDEFAULT;
}
#endif

LRESULT CLogView::DoPaint(CDCHandle dc)
{
    m_subItemX.clear();
    m_paintFirstColumnWidth = m_paintSubItemCount = m_paintBitmapMargin = -1;
    RECT rect;
    dc.GetClipBox(&rect);
    m_darkFillPending = false; // the surface has content now
    dc.FillSolidRect(&rect, Colors::WindowBackground());
    DefWindowProc(WM_PAINT, reinterpret_cast<WPARAM>(dc.m_hDC), 0);
    return CDRF_SKIPPOSTPAINT;
}

std::wstring CLogView::GetName() const
{
    return m_name;
}

void CLogView::SetName(const std::wstring& name)
{
    m_name = name;
}

void CLogView::SetFont(HFONT hFont)
{
    CListViewCtrl::SetFont(hFont);
    GetHeader().Invalidate();

    // Trigger WM_MEASUREPOS
    // See: http://www.codeproject.com/Articles/1401/Changing-Row-Height-in-an-owner-drawn-Control
    CRect rect;
    GetWindowRect(&rect);
    WINDOWPOS wp;
    wp.hwnd = *this;
    wp.cx = rect.Width();
    wp.cy = rect.Height();
    wp.flags = SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOOWNERZORDER | SWP_NOZORDER;
    SendMessage(WM_WINDOWPOSCHANGED, 0, reinterpret_cast<LPARAM>(&wp));
}

bool CLogView::GetAutoScroll() const
{
    return m_autoScrollDown;
}

void CLogView::SetAutoScroll(bool enable)
{
    m_autoScrollDown = enable;
    if (enable)
    {
        ScrollDown();
    }
}

bool CLogView::GetAutoScrollStop() const
{
    return m_autoScrollStop;
}

void CLogView::SetAutoScrollStop(bool enable)
{
    m_autoScrollStop = enable;
}

const std::vector<ColumnInfo>& CLogView::GetColumns()
{
    SyncColumns();
    return m_columns;
}

void CLogView::Clear()
{
    m_firstLine = m_logFile.EndIndex();
    if (m_logFile.EndIndex() == 0)
    {
        m_timeOrigin = 0.0; // the log was cleared, its timer starts again
    }
    SetItemCount(0);
    m_dirty = false;
    m_logLines.clear();
    m_highlightText.clear();
    if (m_autoScrollStop)
    {
        m_autoScrollDown = true;
    }

    ResetFilters();
}

int CLogView::GetFocusLine() const
{
    int item = GetNextItem(-1, LVNI_FOCUSED);
    if (item < 0)
    {
        return -1;
    }

    return m_logLines[item].line;
}

void CLogView::SetFocusLine(int line)
{
    auto it = std::upper_bound(m_logLines.begin(), m_logLines.end(), line, [](int line, const LogLine& logLine) { return line < logLine.line; });
    ScrollToIndex(static_cast<int>(it - m_logLines.begin() - 1), false);
}

// The lines that were removed from the log file (history size) can not be shown anymore, this has to be done also
// when the message itself is not shown, or the lines would refer to messages that are no longer there.
void CLogView::TrimToHistory(int beginIndex)
{
    auto it = m_logLines.begin();
    while (it != m_logLines.end() && it->line < beginIndex)
    {
        ++it;
    }
    if (it != m_logLines.begin())
    {
        m_logLines.erase(m_logLines.begin(), it);
        m_dirty = true;
        m_changed = true;
    }
}

void CLogView::Add(int beginIndex, int line, const Message& msg)
{
    if (IsClearMessage(msg))
    {
        Clear();
    }

    TrimToHistory(beginIndex);

    if (!IsIncluded(msg))
    {
        return;
    }

    if (IsBeepMessage(msg))
    {
        MessageBeep(0xFFFFFFFF); // A simple beep. If the sound card is not available, the sound is generated using the speaker.
    }

    m_dirty = true;
    m_changed = true;

    int viewline = static_cast<int>(m_logLines.size());

    LogLine logline(line);
    logline.bookmark = MatchFilterType(FilterType::Bookmark, msg);
    m_logLines.push_back(logline);

    if (m_autoScrollDown && MatchFilterType(FilterType::Stop, msg))
    {
        m_stop = [this, viewline]() {
            StopScrolling();
            ScrollToIndex(viewline, true);
        };
        return;
    }

    if (MatchFilterType(FilterType::Track, msg))
    {
        m_autoScrollDown = false;
        m_track = [this, viewline]() {
            return ScrollToIndex(viewline, true);
        };
    }
}

void CLogView::BeginUpdate()
{
    m_changed = false;
}

bool CLogView::EndUpdate()
{
    if (m_dirty)
    {
        SetItemCountEx(static_cast<int>(m_logLines.size()), LVSICF_NOSCROLL);
        if (m_autoScrollDown)
        {
            ScrollDown();
        }

        m_dirty = false;
    }

    if (m_stop)
    {
        m_stop();
        m_stop = nullptr;
    }
    if (m_track)
    {
        if (m_track())
        {
            // nolonger track item after it has correctly centered
            StopTracking();
        }
    }
    return m_changed;
}

void CLogView::StopTracking()
{
    m_track = nullptr;
}

void CLogView::StopScrolling()
{
    m_autoScrollDown = false;
    for (auto& filter : m_filter.messageFilters)
    {
        if (filter.filterType == FilterType::Track)
        {
            filter.enable = false;
        }
    }
    for (auto& filter : m_filter.processFilters)
    {
        if (filter.filterType == FilterType::Track)
        {
            filter.enable = false;
        }
    }
    StopTracking();
}

void CLogView::ClearSelection()
{
    int item = -1;
    for (;;)
    {
        item = GetNextItem(item, LVNI_SELECTED);
        if (item < 0)
        {
            break;
        }
        SetItemState(item, 0, LVIS_SELECTED);
    }
}

// returns false if centering was requested but not executed
//         because there where not enough lines below the requested index
//           and it can be usefull to call ScrollToIndex again when more lines are available
bool CLogView::ScrollToIndex(int index, bool center)
{
    if (index < 0 || index >= static_cast<int>(m_logLines.size()))
    {
        return true;
    }

    ClearSelection();
    SetItemState(index, LVIS_FOCUSED | LVIS_SELECTED, LVIS_FOCUSED | LVIS_SELECTED);

    int paddingLines = GetCountPerPage() / 2;
    int minTopIndex = std::max(0, index - paddingLines);

    // this ensures the line is visible and not at the top of the view
    // if it does not need to be, also when coming from a higher index
    EnsureVisible(minTopIndex, 0);
    EnsureVisible(index, 0);

    if (index > paddingLines)
    {
        // if there are more items above the index then half a page, then centering may be possible.
        if (center)
        {
            int maxBottomIndex = std::min<int>(static_cast<int>(m_logLines.size() - 1), index + paddingLines);
            EnsureVisible(maxBottomIndex, 0);
            return (maxBottomIndex == (index + paddingLines));
        }
    }
    return true;
}

void CLogView::ScrollDown()
{
    ScrollToIndex(static_cast<int>(m_logLines.size() - 1), false);
}

bool CLogView::GetClockTime() const
{
    return m_clockTime;
}

void CLogView::SetClockTime(bool clockTime)
{
    m_clockTime = clockTime;
    Invalidate(0);
}

void CLogView::SetViewProcessColors(bool value)
{
    m_processColors = value;
    Invalidate(0);
}

bool CLogView::GetViewProcessColors() const
{
    return m_processColors;
}

void CLogView::SelectAll()
{
    int lines = GetItemCount();
    for (int i = 0; i < lines; ++i)
    {
        SetItemState(i, LVIS_SELECTED, LVIS_SELECTED);
    }
}

std::wstring CLogView::GetItemWText(int item, int subItem) const
{
    CComBSTR bstr;
    GetItemText(item, subItem, bstr.m_str);
    return std::wstring(bstr.m_str, bstr.m_str + bstr.Length());
}

std::wstring CLogView::GetLineAsText(int item) const
{
    return GetColumnText(item, Column::Line) + L"\t" + GetColumnText(item, Column::Time) + L"\t" + GetColumnText(item, Column::Pid) + L"\t" + GetColumnText(item, Column::Process) + L"\t" + GetColumnText(item, Column::Message);
}

Win32::HGlobal MakeGlobalString(std::string_view str)
{
    Win32::HGlobal handle(GlobalAlloc(GMEM_MOVEABLE, str.size() + 1));
    Win32::GlobalLock<char> lock(handle);

    memcpy(lock.Ptr(), str.data(), str.size());
    lock.Ptr()[str.size()] = '\0';
    return handle;
}

Win32::HGlobal MakeGlobalWideString(std::wstring_view str)
{
    auto charbytes = str.size() * sizeof(str[0]);
    auto allocsize = (str.size() + 1) * sizeof(str[0]);
    Win32::HGlobal handle(GlobalAlloc(GMEM_MOVEABLE, allocsize));
    Win32::GlobalLock<wchar_t> lock(handle);
    memcpy(lock.Ptr(), str.data(), charbytes);
    lock.Ptr()[str.size()] = '\0';
    return handle;
}

void CLogView::CopyToClipboard(std::wstring_view str)
{
    if (OpenClipboard() != 0)
    {
        EmptyClipboard();
        auto gstr = MakeGlobalWideString(str);
        SetClipboardData(CF_UNICODETEXT, gstr.release());
        CloseClipboard();
    }
}

void CLogView::CopyMessagesToClipboard()
{
    CopyToClipboard(GetSelectedMessagesAsWString());
}

std::wstring CLogView::GetSelectedLines() const
{
    std::wostringstream ss;
    int item = -1;
    while ((item = GetNextItem(item, LVNI_ALL | LVNI_SELECTED)) >= 0)
    {
        ss << GetLineAsText(item) << "\r\n";
    }
    return ss.str();
}

std::wstring CLogView::GetSelectedMessagesAsWString() const
{
    std::wostringstream ss;
    int item = -1;
    while ((item = GetNextItem(item, LVNI_ALL | LVNI_SELECTED)) >= 0)
    {
        ss << GetColumnText(item, Column::Message) << "\r\n";
    }
    return ss.str();
}

void CLogView::Copy()
{
    if (m_highlightText.empty())
    {
        CopyToClipboard(GetSelectedLines());
    }
    else
    {
        CopyToClipboard(m_highlightText);
    }
}

std::wstring CLogView::GetHighlightText() const
{
    return m_highlightText;
}

void CLogView::SetHighlightText(std::wstring_view text)
{
    if (m_highlightText != text)
    {
        m_highlightText = text;
        Invalidate(0);
        // Do NOT steal focus here — the caller decides whether to focus the list view
    }
}

template <typename Predicate>
int CLogView::FindLine(Predicate pred, int direction) const
{
    SetCursor(::LoadCursor(nullptr, IDC_ARROW));
    Win32::ScopedCursor cursor(::LoadCursor(nullptr, IDC_WAIT));

    int begin = std::max(GetNextItem(-1, LVNI_FOCUSED), 0);
    int line = begin;

    if (m_logLines.empty())
    {
        return -1;
    }

    auto size = static_cast<int>(m_logLines.size());
    do
    {
        line += direction;
        if (line < 0)
        {
            line += size;
        }

        if (line >= size)
        {
            line -= size;
        }

        if (pred(m_logLines[line]))
        {
            return static_cast<int>(line);
        }
    } while (line != begin);

    return -1;
}

// returns true if the text was found on another line, the status bar shows what is going on, because a search can take a while
bool CLogView::Find(std::wstring_view text, int direction)
{
    const std::wstring searched(text);
    m_mainFrame.SetSearchStatus(L"Searching", searched);
    const auto result = DoFind(text, direction);
    m_mainFrame.SetSearchStatus(result == FindResult::NotFound ? L"Not found" : L"Found", searched);
    return result == FindResult::Found;
}

CLogView::FindResult CLogView::DoFind(std::wstring_view text, int direction)
{
    StopTracking();

    int line = FindLine([text, this](const LogLine& line) { return Contains(m_logFile[line.line].text, Str(text)); }, direction);
    if (line < 0)
    {
        return FindResult::NotFound;
    }

    bool sameLine = GetItemState(line, LVIS_FOCUSED) != 0;
    if (!sameLine)
    {
        ScrollToIndex(line, true);
    }

    if (sameLine && text == m_highlightText)
    {
        return FindResult::AlreadyThere;
    }

    SetHighlightText(text);
    return FindResult::Found;
}

bool CLogView::FindNext(std::wstring_view text)
{
    return Find(text, +1);
}

bool CLogView::FindPrevious(std::wstring_view text)
{
    return Find(text, -1);
}

std::vector<ColumnConfig> MakeColumnConfigs(const std::vector<ColumnInfo>& columns)
{
    std::vector<ColumnConfig> result;
    for (int i = 0; i < Column::Count; ++i)
    {
        const ColumnInfo& col = columns[i];
        ColumnConfig config;
        config.index = i;
        config.enable = col.enable;
        config.width = col.column.cx;
        config.order = col.column.iOrder;
        result.push_back(config);
    }
    return result;
}

void CLogView::ReadColumns(const std::vector<ColumnConfig>& columns, UINT savedDpi)
{
    const UINT dpi = Win32::GetDpiForWindow(*this);
    for (const auto& config : columns)
    {
        if (config.index >= 0 && static_cast<size_t>(config.index) < m_columns.size())
        {
            ColumnInfo& col = m_columns[config.index];
            if (config.enable)
            {
                col.enable = *config.enable;
            }
            if (config.width)
            {
                col.column.cx = Win32::ScaleBetweenDpi(*config.width, savedDpi, dpi); // savedDpi 0: as it is
            }
            if (config.order)
            {
                col.column.iOrder = *config.order;
            }
        }
    }
    UpdateColumns();
}

void CLogView::LoadSettings(CRegKey& reg)
{
    SetName(Win32::RegGetStringValue(reg));
    SetAutoScrollStop(Win32::RegGetDWORDValue(reg, L"AutoScrollStop", 1) != 0);
    SetClockTime(Win32::RegGetDWORDValue(reg, L"ClockTime", 1) != 0);
    SetViewProcessColors(Win32::RegGetDWORDValue(reg, L"ShowProcessColors", 0) != 0);

    // The widths are saved in pixels: they are the ones of the DPI of the window when they were saved (older versions did not save it,
    // the widths are then taken as they are).
    const UINT dpi = Win32::GetDpiForWindow(*this);
    const UINT savedDpi = Win32::RegGetDWORDValue(reg, L"ColumnsDpi", dpi);
    std::vector<ColumnInfo> columns;
    for (int i = 0; i < Column::Count; ++i)
    {
        CRegKey regColumn;
        if (regColumn.Open(reg, WStr(wstringbuilder() << L"Columns\\Column" << i)) != ERROR_SUCCESS)
        {
            break;
        }

        ColumnInfo column = m_columns[i];
        column.enable = Win32::RegGetDWORDValue(regColumn, L"Enable", static_cast<DWORD>(column.enable)) != 0;
        column.column.cx = Win32::ScaleBetweenDpi(static_cast<int>(Win32::RegGetDWORDValue(regColumn, L"Width", static_cast<DWORD>(Win32::ScaleBetweenDpi(column.column.cx, dpi, savedDpi)))), savedDpi, dpi);
        column.column.iOrder = Win32::RegGetDWORDValue(regColumn, L"Order", column.column.iOrder);
        columns.push_back(column);
    }
    if (columns.size() == m_columns.size())
    {
        m_columns.swap(columns);
    }

    CRegKey regFilters;
    if (regFilters.Open(reg, L"MessageFilters") == ERROR_SUCCESS)
    {
        LoadFilterSettings(m_filter.messageFilters, regFilters);
    }
    if (regFilters.Open(reg, L"ProcessFilters") == ERROR_SUCCESS)
    {
        LoadFilterSettings(m_filter.processFilters, regFilters);
    }

    // Restore the quick filter options, not its text: a typed filter must not survive a restart
    DWORD qfFlags = Win32::RegGetDWORDValue(reg, L"QuickFilterFlags", 0);
    m_quickFilterState.exclude   = (qfFlags & (1u << 0)) != 0;
    m_quickFilterState.highlight = (qfFlags & (1u << 1)) != 0;
    m_quickFilterState.token     = (qfFlags & (1u << 2)) != 0;
    m_quickFilterState.track     = (qfFlags & (1u << 3)) != 0;
    m_quickFilterState.stop      = (qfFlags & (1u << 4)) != 0;
    RebuildQuickFilters(); // ignore error — visual indicator set by FilterBar after SyncFilterBarFromCurrentView

    ApplyFilters();
    UpdateColumns();
}

void CLogView::SaveSettings(CRegKey& reg)
{
    SyncColumns();
    reg.SetDWORDValue(L"AutoScrollStop", static_cast<DWORD>(GetAutoScrollStop()));
    reg.SetDWORDValue(L"ClockTime", static_cast<DWORD>(GetClockTime()));
    reg.SetDWORDValue(L"ShowProcessColors", static_cast<DWORD>(GetViewProcessColors()));

    reg.SetDWORDValue(L"ColumnsDpi", Win32::GetDpiForWindow(*this)); // the widths below are in pixels at this DPI
    int i = 0;
    for (auto& col : m_columns)
    {
        CRegKey regColumn;
        regColumn.Create(reg, WStr(wstringbuilder() << L"Columns\\Column" << i));
        regColumn.SetDWORDValue(L"Enable", static_cast<DWORD>(col.enable));
        regColumn.SetDWORDValue(L"Width", col.column.cx);
        regColumn.SetDWORDValue(L"Order", col.column.iOrder);
        ++i;
    }

    CRegKey regFilters;
    if (regFilters.Create(reg, L"MessageFilters") == ERROR_SUCCESS)
    {
        SaveFilterSettings(m_filter.messageFilters, regFilters);
    }
    if (regFilters.Create(reg, L"ProcessFilters") == ERROR_SUCCESS)
    {
        SaveFilterSettings(m_filter.processFilters, regFilters);
    }

    // Quick filter options only; its text is deliberately not persisted
    DWORD qfFlags = 0;
    if (m_quickFilterState.exclude)   qfFlags |= (1u << 0);
    if (m_quickFilterState.highlight) qfFlags |= (1u << 1);
    if (m_quickFilterState.token)     qfFlags |= (1u << 2);
    if (m_quickFilterState.track)     qfFlags |= (1u << 3);
    if (m_quickFilterState.stop)      qfFlags |= (1u << 4);
    reg.SetDWORDValue(L"QuickFilterFlags", qfFlags);
}

void CLogView::SaveSelection(const std::wstring& fileName) const
{
    if (!m_highlightText.empty())
    {
        return; // token selection is invalid input for SaveSelection
    }

    std::ofstream fs;
    OpenLogFile(fs, fileName);


    int item = -1;
    while ((item = GetNextItem(item, LVNI_ALL | LVNI_SELECTED)) >= 0)
    {
        int line = m_logLines[item].line;
        const Message& msg = m_logFile[line];
        WriteLogFileMessage(fs, msg.time, msg.systemTime, msg.processId, msg.processName, msg.text);
    }

    fs.close();
    if (!fs)
    {
        Win32::ThrowLastError(fileName);
    }
}

void CLogView::Save(const std::wstring& filename) const
{
    std::ofstream fs;
    OpenLogFile(fs, filename);

    int lines = GetItemCount();
    for (int i = 0; i < lines; ++i)
    {
        int line = m_logLines[i].line;
        const Message& msg = m_logFile[line];
        WriteLogFileMessage(fs, msg.time, msg.systemTime, msg.processId, msg.processName, msg.text);
    }

    fs.close();
    if (!fs)
    {
        Win32::ThrowLastError(filename);
    }
}

LogFilter CLogView::GetFilters() const
{
    return m_filter;
}

void CLogView::SetFilters(const LogFilter& filter)
{
    StopTracking();
    RememberFilters();
    m_filter = filter;
    ApplyFilters();
}

// Filtering the whole log buffer is the expensive part of creating a view (every message is read and matched with every filter),
// a copy of a view that has the same filters can have the result of that of the other view.
void CLogView::CopyLinesFrom(const CLogView& source)
{
    ATLASSERT(&m_logFile == &source.m_logFile);
    m_filter = source.m_filter; // with the state of the filters, for example if a 'once' filter matched already
    m_matchColors = source.m_matchColors;
    m_quickFilterState = source.m_quickFilterState; // the copied lines are already filtered by it
    m_quickFilters = source.m_quickFilters;
    m_firstLine = source.m_firstLine;
    m_timeOrigin = source.m_timeOrigin;
    m_logLines = source.m_logLines;
    m_linesCopied = true;
}

void CLogView::RememberFilters()
{
    m_filterHistory.Push(m_filter);
}

void CLogView::UndoFilterChange()
{
    StopTracking();
    if (!m_filterHistory.Undo(m_filter))
    {
        MessageBeep(MB_ICONASTERISK); // nothing to undo
        return;
    }
    ApplyFilters();
}

void CLogView::RedoFilterChange()
{
    StopTracking();
    if (!m_filterHistory.Redo(m_filter))
    {
        MessageBeep(MB_ICONASTERISK);
        return;
    }
    ApplyFilters();
}

void CLogView::OnViewFilterUndo(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    UndoFilterChange();
}

void CLogView::OnViewFilterRedo(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    RedoFilterChange();
}

std::vector<int> CLogView::GetBookmarks() const
{
    std::vector<int> bookmarks;
    for (auto& line : m_logLines)
    {
        if (line.bookmark)
        {
            bookmarks.push_back(line.line);
        }
    }
    return bookmarks;
}

void CLogView::ResetFilters()
{
    for (auto& filter : m_filter.messageFilters)
    {
        if (filter.filterType == FilterType::Once)
            filter.matched = false;
    }
    for (auto& filter : m_filter.processFilters)
    {
        if (filter.filterType == FilterType::Once)
            filter.matched = false;
    }
    for (auto& filter : m_quickFilters)
    {
        if (filter.filterType == FilterType::Once)
            filter.matched = false;
    }
    m_matchColors.clear();
}

void CLogView::ApplyFilters()
{
    ResetFilters();
    ClearSelection();

    int focusItem = GetNextItem(-1, LVIS_FOCUSED);
    SetItemState(focusItem, 0, LVIS_FOCUSED);
    int focusLine = focusItem < 0 ? -1 : m_logLines[focusItem].line;

    auto bookmarks = GetBookmarks();
    auto itBookmark = bookmarks.begin();

    std::deque<LogLine> logLines;
    //    logLines.reserve(m_logLines.size());
    int count = m_logFile.EndIndex();
    int line = std::max(m_firstLine, m_logFile.BeginIndex()); // lines can be removed because of the history size
    int item = 0;
    focusItem = -1;
    while (line < count)
    {
        if (IsIncluded(m_logFile.ProcessName(line), m_logFile.Text(line)))
        {
            logLines.emplace_back(LogLine(line));
            if (itBookmark != bookmarks.end() && *itBookmark == line)
            {
                logLines.back().bookmark = true;
                ++itBookmark;
            }

            if (line <= focusLine)
            {
                focusItem = item;
            }

            ++item;
        }
        ++line;
    }

    m_logLines.swap(logLines);
    SetItemCountEx(static_cast<int>(m_logLines.size()), LVSICF_NOSCROLL);
    ScrollToIndex(focusItem, false);
    SetItemState(focusItem, LVIS_FOCUSED, LVIS_FOCUSED);
    EndUpdate();
}

bool FilterSupportsColor(FilterType::type value)
{
    switch (value)
    {
    case FilterType::Highlight:
    case FilterType::Track:
    case FilterType::Stop:
    case FilterType::Once:
        return true;
    default: break;
    }
    return false;
}

std::vector<Filter> MoveHighlighFiltersToFront(std::vector<Filter> filters)
{
    std::stable_partition(filters.begin(), filters.end(), [](const Filter& f) { return f.filterType == FilterType::Highlight; });
    return filters;
}

TextColor CLogView::GetTextColor(const Message& msg) const
{
    // Priority 1: Quick Highlight (highest priority)
    for (auto& filter : m_quickFilters)
    {
        if (filter.enable && filter.filterType == FilterType::Highlight &&
            filter.re.Search(msg.text))
        {
            return TextColor(filter.bgColor, filter.fgColor);
        }
    }

    // Priority 2: Dialog message Highlight
    auto messageFilters = MoveHighlighFiltersToFront(m_filter.messageFilters);
    for (auto& filter : messageFilters)
    {
        RegexMatch match;
        if (filter.enable && FilterSupportsColor(filter.filterType) && filter.re.Search(msg.text, match))
        {
            if (filter.bgColor == Colors::Auto)
            {
                auto it = m_matchColors.find(MatchKey(match, filter.matchType));
                if (it != m_matchColors.end())
                {
                    return TextColor(Colors::Adapt(it->second), Colors::TextOn(Colors::Adapt(it->second)));
                }
            }
            else
            {
                return TextColor(filter.bgColor, filter.fgColor);
            }
        }
    }

    // Priority 3: Dialog process Highlight
    auto processFilters = MoveHighlighFiltersToFront(m_filter.processFilters);
    for (auto& filter : processFilters)
    {
        if (filter.enable && FilterSupportsColor(filter.filterType) && filter.re.Search(msg.processName))
        {
            return TextColor(filter.bgColor, filter.fgColor);
        }
    }

    // Priority 4: Process color / Default
    if (m_processColors)
    {
        const auto background = Colors::Adapt(msg.color);
        return TextColor(background, Colors::TextOn(background));
    }
    return TextColor(Colors::WindowBackground(), Colors::Text());
}

bool CLogView::IsClearMessage(const Message& msg) const
{
    using debugviewpp::MatchFilterType;
    return MatchFilterType(m_filter.messageFilters, FilterType::Clear, msg.text);
}

bool CLogView::IsBeepMessage(const Message& msg) const
{
    using debugviewpp::MatchFilterType;
    return MatchFilterType(m_filter.messageFilters, FilterType::Beep, msg.text) || MatchFilterType(m_filter.processFilters, FilterType::Beep, msg.text);
}

bool CLogView::IsIncluded(const Message& msg)
{
    return IsIncluded(msg.processName, msg.text);
}

bool CLogView::IsIncluded(std::string_view processName, std::string_view text)
{
    using debugviewpp::IsIncluded;

    // Quick filter first, AND semantics (visibility filter only): it keeps no state, whereas the dialog filters mark a Once filter as
    // seen, which a line hidden by the quick filter must not do.
    if (!m_quickFilters.empty())
    {
        for (auto& f : m_quickFilters)
        {
            if (!f.enable)
                continue;
            if (f.filterType != FilterType::Include && f.filterType != FilterType::Exclude)
                continue;
            bool matched = f.re.Search(text);
            if (f.filterType == FilterType::Exclude && matched)
                return false;
            if (f.filterType == FilterType::Include && !matched)
                return false;
        }
    }

    // Dialog filters
    return IsIncluded(m_filter.processFilters, processName, m_matchColors) &&
           IsIncluded(m_filter.messageFilters, text, m_matchColors);
}

bool CLogView::MatchFilterType(FilterType::type type, const Message& msg) const
{
    using debugviewpp::MatchFilterType;
    if (MatchFilterType(m_filter.messageFilters, type, msg.text) ||
        MatchFilterType(m_filter.processFilters, type, msg.processName))
        return true;
    // Also check quick filters for Track/Stop
    return MatchFilterType(m_quickFilters, type, msg.text);
}

// Converts "mot1 AND mot2 AND mot3" → "(?=.*mot1)(?=.*mot2)(?=.*mot3)"
// Leaves plain text or existing regex patterns unchanged.
static std::string ConvertAndSyntax(const std::string& text)
{
    // Split on " AND " (case-insensitive for the keyword)
    std::string upper = text;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char c) { return static_cast<char>(::toupper(c)); });

    const std::string sep = " AND ";
    std::vector<std::string> terms;
    size_t pos = 0;
    size_t upperPos = 0;
    while (true)
    {
        size_t found = upper.find(sep, upperPos);
        if (found == std::string::npos)
        {
            terms.push_back(text.substr(pos));
            break;
        }
        terms.push_back(text.substr(pos, found - pos));
        pos = found + sep.size();
        upperPos = found + sep.size();
    }

    if (terms.size() <= 1)
        return text; // no AND — pass through

    // (?m)^ tries each line start once instead of every position: the same result (a term can only be found on its own line) but much faster (37x measured with a plain ^)
    std::string result = "(?m)^";
    for (auto& term : terms)
    {
        if (!term.empty())
            result += "(?=.*" + term + ")";
    }
    return result;
}

// Same logic for wstring
bool CLogView::RebuildQuickFilters()
{
    if (m_quickFilterState.IsEmpty())
    {
        m_quickFilters.clear();
        return true;
    }

    std::string narrowText = Str(m_quickFilterState.text).str();
    narrowText = ConvertAndSyntax(narrowText);

    try
    {
        // Transactional: build all new filters before replacing
        std::vector<Filter> newFilters;

        // Visibility filter (always when text is non-empty) — case-insensitive
        FilterType::type visType = m_quickFilterState.exclude ? FilterType::Exclude : FilterType::Include;
        newFilters.emplace_back(narrowText, MatchType::Regex, visType,
            RGB(255, 255, 255), RGB(0, 0, 0));

        if (m_quickFilterState.highlight)
            // Light green — distinct from Find (yellow) and from Token (light blue)
            newFilters.emplace_back(narrowText, MatchType::Regex, FilterType::Highlight,
                Colors::QuickFilterBackground(), Colors::QuickFilterText());

        if (m_quickFilterState.token)
            newFilters.emplace_back(narrowText, MatchType::Regex, FilterType::Token,
                RGB(173, 216, 230), RGB(0, 0, 0));

        if (m_quickFilterState.track)
            newFilters.emplace_back(narrowText, MatchType::Regex, FilterType::Track,
                RGB(255, 255, 255), RGB(0, 0, 0));

        if (m_quickFilterState.stop)
            newFilters.emplace_back(narrowText, MatchType::Regex, FilterType::Stop,
                RGB(255, 255, 255), RGB(0, 0, 0));

        // Commit atomically
        m_quickFilters = std::move(newFilters);
    }
    catch (const RegexError&)
    {
        // Keep existing cache; caller signals error indicator
        return false;
    }
    return true;
}

void CLogView::SetQuickFilter(const QuickFilterState& newState)
{
    if (newState == m_quickFilterState)
        return;

    bool visibilityChanged = (newState.text != m_quickFilterState.text ||
                              newState.exclude != m_quickFilterState.exclude);
    bool renderingChanged = (newState.highlight != m_quickFilterState.highlight ||
                             newState.token != m_quickFilterState.token ||
                             newState.track != m_quickFilterState.track ||
                             newState.stop != m_quickFilterState.stop);

    m_quickFilterState = newState;

    if (!RebuildQuickFilters())
        return; // invalid regex — keep old cache, nothing to update

    if (visibilityChanged)
        ApplyFilters();
    else if (renderingChanged)
        Invalidate(FALSE);
}

QuickFilterState CLogView::GetQuickFilter() const
{
    return m_quickFilterState;
}

void CLogView::RefreshThemeResources()
{
    // Interdits : ApplyFilters(), SyncFilterBarFromCurrentView(), RebuildQuickFilters()

    // Couleurs Quick Filter sans reconstruire les regex. m_quickFilters est un cache
    // ephemere reconstruit a chaque frappe par RebuildQuickFilters() (jamais persiste) :
    // muter bgColor/fgColor ici ne touche aucune couleur utilisateur sauvegardee.
    for (auto& filter : m_quickFilters)
    {
        if (filter.filterType == FilterType::Highlight)
        {
            filter.bgColor = Colors::QuickFilterBackground();
            filter.fgColor = Colors::QuickFilterText();
        }
    }

    ThemeKind kind = ThemeManager::Get().Kind();
    ThemeManager::Get().Compat().ApplyToControl(m_hWnd, NativeControlRole::ListView, kind);
    if (m_hdr.IsWindow())
        ThemeManager::Get().Compat().ApplyToControl(m_hdr.m_hWnd, NativeControlRole::Header, kind);

    SetBkColor(Colors::WindowBackground());
    SetTextBkColor(Colors::WindowBackground());
    SetTextColor(Colors::Text());

    Invalidate();
}

} // namespace debugviewpp
} // namespace fusion
