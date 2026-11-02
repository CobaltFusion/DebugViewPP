// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <array>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <memory>

#include "atleverything.h"

namespace WTL {
using ATL::CString;
}

#include <atlcom.h>

#pragma warning(push, 3)
#pragma warning(disable : 4838)

#include "CustomTabCtrl.h"
#include "DotNetTabCtrl.h"
#include "TabbedFrame.h"
#pragma warning(pop)

#include "CobaltFusion/AtlWinExt.h"
#include "CobaltFusion/ExecutorClient.h"
#include "DebugViewppLib/DBWinBuffer.h"
#include "DebugViewppLib/DBWinReader.h"
#include "DebugViewppLib/KernelReader.h"
#include "DebugViewppLib/LineBuffer.h"
#include "DebugViewppLib/LogSources.h"
#include "DebugViewppLib/FileWriter.h"
#include "CLogViewTabItem2.h"
#include "FindDlg.h"
#include "FilterBar.h"
#include "RunDlg.h"
#include "LogView.h"
#include "ThemeManager.h"
#include "DebugViewppLib/ToolbarIconSet.h"
#include "ThemeMessages.h"
#include "SingleInstance.h"
#include "DebugViewppLib/Colors.h"

namespace fusion {
namespace debugviewpp {

struct SelectionInfo;
class DbgviewReader;

using SelectedTabItem = CLogViewTabItem;

void RemoveDriver();

// Superclasse CMultiPaneStatusBarCtrl pour intercepter WM_ERASEBKGND : sans cela, le
// fond de la status bar (marges entre panes, zone du sizegrip) reste au gris clair par
// defaut de COMCTL32 en theme sombre — SetWindowTheme(DarkMode_Explorer) et
// AllowDarkModeForWindow n'ont aucun effet sur ce fond, seul WM_DRAWITEM est intercepte
// pour les panes elles-memes (voir CMainFrame::OnDrawItem).
class CDarkStatusBarCtrl : public CMultiPaneStatusBarCtrlImpl<CDarkStatusBarCtrl>
{
public:
    DECLARE_WND_SUPERCLASS(_T("WTL_DarkMultiPaneStatusBar"), GetWndClassName())

    BEGIN_MSG_MAP(CDarkStatusBarCtrl)
        MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
        CHAIN_MSG_MAP(CMultiPaneStatusBarCtrlImpl<CDarkStatusBarCtrl>)
    END_MSG_MAP()

    LRESULT OnEraseBkgnd(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled)
    {
        if (!ThemeManager::Get().IsDark())
        {
            bHandled = FALSE; // conserve le rendu Light natif inchange
            return 0;
        }
        CDCHandle dc(reinterpret_cast<HDC>(wParam));
        CRect rc;
        GetClientRect(&rc);
        dc.FillSolidRect(&rc, Colors::ChromeBackground());
        return 1;
    }
};

// Sous-classe le ReBar (fenêtre native brute créée via CreateWindowEx(REBARCLASSNAME, ...)
// dans atlframe.h, pas une classe C++ à nous — donc pas de sur-classement possible comme
// pour CDarkStatusBarCtrl) pour intercepter WM_ERASEBKGND : sans cela, le chrome propre du
// ReBar (marges entre bandes, zone de légende) reste au gris clair par defaut de COMCTL32
// en theme sombre — RB_SETBKCOLOR est documenté comme sans effet quand les styles visuels
// sont actifs, et SetWindowTheme(hwnd, L"", L"") ne suffit pas a faire prendre ce fond.
class CDarkRebarSubclass : public CWindowImpl<CDarkRebarSubclass>
{
public:
    BEGIN_MSG_MAP(CDarkRebarSubclass)
        MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
        NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnToolbarCustomDraw)
    END_MSG_MAP()

    LRESULT OnEraseBkgnd(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& /*bHandled*/)
    {
        // Uniformise aussi la gouttière en Light (chrome ReBar natif gris/lavande
        // sous style visuel, distinct du blanc du reste de l'appli) — sans risque
        // pour les boutons/cases à cocher : ce sont des HWND enfants séparés qui se
        // redessinent eux-mêmes par-dessus via leur propre style visuel.
        CDCHandle dc(reinterpret_cast<HDC>(wParam));
        CRect rc;
        GetClientRect(&rc);
        COLORREF bkColor = ThemeManager::Get().IsDark() ? Colors::ChromeBackground() : ::GetSysColor(COLOR_WINDOW);
        dc.FillSolidRect(&rc, bkColor);
        return 1;
    }

    // DarkMode_Explorer (applique dans OnThemeRefresh) rend correctement le fond de
    // cette toolbar au repos/desactive, mais son survol/appui retombe sur l'accent
    // bleu clair natif Windows 11 (RGB 229,243,255) — confirme par echantillonnage
    // de pixels, pas par simple inspection visuelle. Ce theme prive ne propose pas
    // de variante hot-track pour la classe Toolbar : seul un dessin manuel du fond
    // pour les etats hot/presse/coche contourne ce defaut. TBCDRF_NOBACKGROUND est
    // necessaire pour empecher le controle de re-peindre son propre fond (bleu)
    // par-dessus le notre ; cote effet de bord, sous theme visuel actif, il supprime
    // aussi le dessin de l'icone — d'ou le blit manuel via la image list du bouton.
    LRESULT OnToolbarCustomDraw(int /*idCtrl*/, LPNMHDR pnmh, BOOL& bHandled)
    {
        LPNMCUSTOMDRAW pcd = reinterpret_cast<LPNMCUSTOMDRAW>(pnmh);
        if (pcd->dwDrawStage == CDDS_PREPAINT)
            return CDRF_NOTIFYITEMDRAW;

        if (pcd->dwDrawStage != CDDS_ITEMPREPAINT)
        {
            bHandled = FALSE;
            return CDRF_DODEFAULT;
        }

        bool pressed = (pcd->uItemState & CDIS_SELECTED) != 0;
        bool hot = (pcd->uItemState & CDIS_HOT) != 0;
        bool checked = (pcd->uItemState & CDIS_CHECKED) != 0;
        if (!ThemeManager::Get().IsDark() || (!pressed && !hot && !checked))
        {
            bHandled = FALSE;
            return CDRF_DODEFAULT; // etat normal/desactive, ou theme clair : deja correct
        }

        // Palette et forme calquees sur une reference produit (tuile de navigation dark) :
        // survol = lift neutre discret, coche = teinte bleutee plus claire que le fond
        // (survol "ajoute de la lumiere", jamais plus sombre), coins arrondis sans trait
        // de contour distinct (juste un remplissage, pas de pen) sauf l'appui, qui reste
        // plus sombre (effet "enfonce").
        COLORREF face = RGB(55, 80, 108); // coche seul, non survole (defaut)
        if (pressed)
            face = RGB(32, 32, 34);
        else if (hot && checked)
            face = RGB(68, 95, 125);
        else if (hot)
            face = RGB(70, 70, 74);

        CDCHandle dc(pcd->hdc);
        CRect rc(pcd->rc);
        CBrush brush;
        brush.CreateSolidBrush(face);
        HBRUSH hOldBrush = dc.SelectBrush(brush);
        HPEN hOldPen = dc.SelectStockPen(NULL_PEN);
        dc.RoundRect(rc.left, rc.top, rc.right, rc.bottom, 6, 6);
        dc.SelectBrush(hOldBrush);
        dc.SelectPen(hOldPen);

        HWND hwndToolbar = pnmh->hwndFrom;
        int index = static_cast<int>(::SendMessage(hwndToolbar, TB_COMMANDTOINDEX, pcd->dwItemSpec, 0));
        TBBUTTON tbb = {};
        if (index >= 0 && ::SendMessage(hwndToolbar, TB_GETBUTTON, index, reinterpret_cast<LPARAM>(&tbb)))
        {
            HIMAGELIST himl = reinterpret_cast<HIMAGELIST>(::SendMessage(hwndToolbar, TB_GETIMAGELIST, 0, 0));
            if (himl != nullptr && tbb.iBitmap >= 0)
            {
                int cx = 0;
                int cy = 0;
                ImageList_GetIconSize(himl, &cx, &cy);
                int x = rc.left + (rc.Width() - cx) / 2;
                int y = rc.top + (rc.Height() - cy) / 2;
                ImageList_Draw(himl, tbb.iBitmap, pcd->hdc, x, y, ILD_TRANSPARENT);
            }
        }

        return CDRF_DODEFAULT | TBCDRF_NOBACKGROUND;
    }
};

// Sur-classe CCommandBarCtrl (menu + boutons de la barre de menu, dessinés entièrement par
// WTL, pas par le rendu de menu natif Windows) pour forcer la couleur du texte en theme
// sombre. Sur ce systeme, m_bFlatMenus (CCommandBarCtrlImplBase, pilote par le parametre
// systeme SPI_GETFLATMENU, hors du controle de ce projet) est actif : pour l'etat normal
// (actif, non survole, non desactive), CCommandBarCtrlImpl<T>::OnParentCustomDraw (atlctrlw.h)
// appelle deja _ParentCustomDrawHelper avec clrText jamais explicitement fixe (reste au noir
// par defaut COMCTL32) et pose bHandled=TRUE — donc un override subordonne a `!bHandled` ne
// s'execute jamais. On rejoue cet etat precis nous-memes (memes conditions CDIS_* que la base)
// avec Colors::Text(), et on delegue tout le reste (Light, survol, desactive — deja corrects
// via COLOR_HIGHLIGHTTEXT / COLOR_GRAYTEXT) a l'implementation de base, inchangee.
// Un BEGIN_MSG_MAP/ALT_MSG_MAP(1) propre est indispensable : le NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, ...)
// genere par la macro dans la classe de base appelle OnParentCustomDraw(...) de facon non-virtuelle,
// resolue a la compilation dans la portee de CCommandBarCtrlImpl<T> — le masquage de nom seul (sans
// redeclarer la map ici) ne suffit pas a faire dispatcher vers notre override.
class CDarkCommandBarCtrl : public CCommandBarCtrlImpl<CDarkCommandBarCtrl>
{
public:
    // Called after WTL has set its own menu bitmaps on a popup (it overwrites every item that is not a toolbar command), to put the icons of the icon set.
    std::function<void(HMENU)> m_onMenuPopup;
    UINT m_dpi = 0; // 0: the DPI of the window

    BEGIN_MSG_MAP(CDarkCommandBarCtrl)
        MESSAGE_HANDLER(WM_INITMENUPOPUP, OnInitMenuPopupIcons)
        CHAIN_MSG_MAP(CCommandBarCtrlImpl<CDarkCommandBarCtrl>)
        ALT_MSG_MAP(1)
            MESSAGE_HANDLER(WM_INITMENUPOPUP, OnInitMenuPopupIcons)
            NOTIFY_CODE_HANDLER(NM_CUSTOMDRAW, OnParentCustomDraw)
            CHAIN_MSG_MAP_ALT(CCommandBarCtrlImpl<CDarkCommandBarCtrl>, 1)
        ALT_MSG_MAP(2)
            CHAIN_MSG_MAP_ALT(CCommandBarCtrlImpl<CDarkCommandBarCtrl>, 2)
        ALT_MSG_MAP(3)
            CHAIN_MSG_MAP_ALT(CCommandBarCtrlImpl<CDarkCommandBarCtrl>, 3)
    END_MSG_MAP()

    // The menu font of WTL comes from SystemParametersInfo, which gives the values of the system DPI: after a live change of the
    // scaling (or on a monitor with another scaling) it is the font of the old scaling. Called by WTL on creation and when the
    // settings change: the font of the DPI of the window (m_dpi when it is set) replaces it, and the bar is resized to it.
    void GetSystemSettings()
    {
        CCommandBarCtrlImpl<CDarkCommandBarCtrl>::GetSystemSettings();
        NONCLIENTMETRICSW metrics = {};
        if (!Win32::GetNonClientMetricsForDpi(m_dpi != 0 ? m_dpi : Win32::GetDpiForWindow(m_hWnd), metrics))
            return;
        LOGFONT current = {};
        if (m_fontMenu.m_hFont != nullptr)
            m_fontMenu.GetLogFont(current);
        if (current.lfHeight != metrics.lfMenuFont.lfHeight || lstrcmp(current.lfFaceName, metrics.lfMenuFont.lfFaceName) != 0)
        {
            HFONT font = ::CreateFontIndirectW(&metrics.lfMenuFont);
            if (font == nullptr)
                return;
            if (m_fontMenu.m_hFont != nullptr)
                m_fontMenu.DeleteObject();
            m_fontMenu.Attach(font);
            SetFont(m_fontMenu);
            AddStrings(_T("NS\0")); // for proper item height, as WTL does
            AutoSize();
        }
        // also when the font is the one WTL just set from the system settings: the widths of the buttons (the titles of the menus, BTNS_AUTOSIZE) are not recomputed for the new font, setting their text again does it
        const int buttons = GetButtonCount();
        for (int i = 0; i < buttons; ++i)
        {
            TBBUTTON button = {};
            TCHAR text[_nMaxMenuItemTextLength] = {};
            if (!GetButton(i, &button) || GetButtonText(button.idCommand, text) < 0)
                continue;
            TBBUTTONINFO info = {sizeof(info), TBIF_TEXT};
            info.pszText = text;
            SetButtonInfo(button.idCommand, &info);
        }
    }

    // The window moved to a monitor with another scaling (or the scaling changed): dpi is the new one.
    void SetDpi(UINT dpi)
    {
        m_dpi = dpi;
        GetSystemSettings();
    }

    // The popups of the menu bar are tracked by this window, the context menus by the frame: the message arrives here in both cases.
    LRESULT OnInitMenuPopupIcons(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
    {
        LRESULT lRet = CCommandBarCtrlImpl<CDarkCommandBarCtrl>::OnInitMenuPopup(uMsg, wParam, lParam, bHandled);
        if (bHandled && !HIWORD(lParam) && m_onMenuPopup)
            m_onMenuPopup(reinterpret_cast<HMENU>(wParam));
        return lRet;
    }

    LRESULT OnParentCustomDraw(int idCtrl, LPNMHDR pnmh, BOOL& bHandled)
    {
        LRESULT lRet = CCommandBarCtrlImpl<CDarkCommandBarCtrl>::OnParentCustomDraw(idCtrl, pnmh, bHandled);

        if (ThemeManager::Get().IsDark() && pnmh->hwndFrom == this->m_hWnd)
        {
            LPNMTBCUSTOMDRAW lpTBCustomDraw = reinterpret_cast<LPNMTBCUSTOMDRAW>(pnmh);
            if (lpTBCustomDraw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
            {
                bool bDisabled = (lpTBCustomDraw->nmcd.uItemState & CDIS_DISABLED) == CDIS_DISABLED;
                bool bHotOrSelected = (lpTBCustomDraw->nmcd.uItemState & (CDIS_HOT | CDIS_SELECTED)) != 0;
                if (!bDisabled && !bHotOrSelected)
                {
                    lpTBCustomDraw->clrText = Colors::Text();
                    _ParentCustomDrawHelper(lpTBCustomDraw);
                    lRet = CDRF_SKIPDEFAULT;
                    bHandled = TRUE;
                }
            }
        }

        return lRet;
    }
};

// Sur-classe CDotNetTabCtrl (bande d'onglets de vues, bibliotheque tierce "WTL Tabbing
// Framework" de Daniel Bowen, application/Libraries/TabbingFramework/DotNetTabCtrl.h) pour
// forcer le fond et la couleur du texte des onglets inactifs en theme sombre. Contrairement
// a CDarkCommandBarCtrl (Task 7), m_hbrBackground/m_clrTextInactiveTab sont de simples
// membres de donnees protected, lus directement par le code de dessin de la classe de base
// (DotNetTabCtrl.h:781) — pas de piege de resolution non-virtuelle ici, une simple
// reaffectation suffit.
class CDarkTabCtrl : public CDotNetTabCtrlImpl<CDarkTabCtrl, SelectedTabItem>
{
public:
    // typedef : la virgule des arguments template couperait les arguments de la macro CHAIN_MSG_MAP.
    typedef CDotNetTabCtrlImpl<CDarkTabCtrl, SelectedTabItem> baseClass;

    BEGIN_MSG_MAP(CDarkTabCtrl)
        MESSAGE_HANDLER(WM_SETTINGCHANGE, OnDarkSettingChange)
        MESSAGE_HANDLER(WM_SYSCOLORCHANGE, OnDarkSettingChange)
        MESSAGE_HANDLER(WM_ERASEBKGND, OnDarkEraseBkgnd)
        CHAIN_MSG_MAP(baseClass)
    END_MSG_MAP()

    // The base class draws into a double buffer and does not erase: a new surface (the window restored after a long time minimized)
    // shows white until the tabs have painted. Only the area to repaint (the clip box of the DC) is filled.
    LRESULT OnDarkEraseBkgnd(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled)
    {
        if (!ThemeManager::Get().IsDark())
        {
            bHandled = FALSE;
            return 0;
        }
        CDCHandle dc(reinterpret_cast<HDC>(wParam));
        CRect rc;
        dc.GetClipBox(&rc);
        dc.FillSolidRect(&rc, Colors::WindowBackground());
        return 1;
    }

    // La classe de base recree m_hbrBackground depuis COLOR_BTNFACE (blanc en theme
    // clair) a chaque WM_SETTINGCHANGE/WM_SYSCOLORCHANGE (DotNetTabCtrl.h, OnSettingChange),
    // ce qui laissait la bande derriere les onglets blanche apres tout broadcast systeme
    // (ex. WM_SETTINGCHANGE emis par explorer.exe). On re-applique donc le theme sombre
    // juste apres le traitement de la base.
    LRESULT OnDarkSettingChange(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
    {
        CDotNetTabCtrlImpl<CDarkTabCtrl, SelectedTabItem>::OnSettingChange(uMsg, wParam, lParam, bHandled);
        if (m_dpi != 0)
            ApplyDpiFont(); // the base class takes the font of the system DPI
        if (ThemeManager::Get().IsDark())
            RefreshThemeColors();
        bHandled = TRUE;
        return 0;
    }

    // The tab font (the icon title font, as in the base class) is the one of the DPI of the window, not of the system DPI that
    // SystemParametersInfo gives (stale after a live change of the scaling). The caller recomputes the height of the tab area.
    void SetDpi(UINT dpi)
    {
        m_dpi = dpi;
        ApplyDpiFont();
    }

    void ApplyDpiFont()
    {
        LOGFONTW font = {};
        if (!Win32::GetIconTitleFontForDpi(m_dpi, font))
            return;
        if (!m_font.IsNull())
            m_font.DeleteObject();
        if (!m_fontSel.IsNull())
            m_fontSel.DeleteObject();
        m_font.CreateFontIndirect(&font);
        if (CTCS_BOLDSELECTEDTAB == (GetStyle() & CTCS_BOLDSELECTEDTAB))
            font.lfWeight = FW_BOLD;
        m_fontSel.CreateFontIndirect(&font);
        UpdateLayout();
        Invalidate();
    }

    void RefreshThemeColors()
    {
        if (!m_hbrBackground.IsNull())
            m_hbrBackground.DeleteObject();

        bool dark = ThemeManager::Get().IsDark();
        m_hbrBackground.CreateSolidBrush(dark ? Colors::WindowBackground() : ::GetSysColor(COLOR_WINDOW));
        m_clrTextInactiveTab = dark ? Colors::Text() : ::GetSysColor(COLOR_GRAYTEXT);
        m_clrSelectedTab = dark ? RGB(51, 51, 51) : ::GetSysColor(COLOR_BTNFACE);

        if (IsWindow())
            Invalidate();
    }

    UINT TabDpi() const { return m_dpi != 0 ? m_dpi : Win32::GetDpiForWindow(m_hWnd); }

    // The close button is a 15 pixel square at 96 DPI in the base class (it does not use a system metric) and its cross has fixed
    // margins and a one pixel pen: here they follow the DPI.
    void CalcSize_CloseButton(LPRECT prcTabItemArea)
    {
        const int size = MulDiv(15, static_cast<int>(TabDpi()), 96);
        if ((prcTabItemArea->right - prcTabItemArea->left) < size)
        {
            ::SetRectEmpty(&this->m_rcCloseButton);
            return;
        }
        this->m_rcCloseButton = *prcTabItemArea;
        if (CTCS_BOTTOM == (this->GetStyle() & CTCS_BOTTOM))
        {
            this->m_rcCloseButton.top += 3;
            this->m_rcCloseButton.right -= 3;
        }
        else
        {
            this->m_rcCloseButton.top += 1;
            this->m_rcCloseButton.bottom -= 2;
            this->m_rcCloseButton.right -= 2;
        }
        this->m_rcCloseButton.top = (this->m_rcCloseButton.bottom + this->m_rcCloseButton.top - size) / 2;
        this->m_rcCloseButton.bottom = this->m_rcCloseButton.top + size;
        this->m_rcCloseButton.left = this->m_rcCloseButton.right - size;
        if (this->m_tooltip.IsWindow())
            this->m_tooltip.SetToolRect(this->m_hWnd, static_cast<UINT>(this->ectcToolTip_Close), &this->m_rcCloseButton);
        prcTabItemArea->right = this->m_rcCloseButton.left; // the tabs get the rest
    }

    void DrawCloseButton(LPNMCTCCUSTOMDRAW lpNMCustomDraw)
    {
        CDCHandle dc(lpNMCustomDraw->nmcd.hdc);
        const int dpi = static_cast<int>(TabDpi());
        const int one = (std::max)(1, MulDiv(1, dpi, 96));
        const int sp = MulDiv(4, dpi, 96);

        CPen penButtons;
        penButtons.CreatePen(PS_SOLID, one, lpNMCustomDraw->clrTextInactive);
        CBrush brushArrow;
        brushArrow.CreateSolidBrush(lpNMCustomDraw->clrTextInactive);
        CPenHandle penOld = dc.SelectPen(penButtons);
        CBrushHandle brushOld = dc.SelectBrush(brushArrow);

        RECT rcX = this->m_rcCloseButton;
        const bool pressed = this->ectcMouseDownL_CloseButton == (this->m_dwState & this->ectcMouseDown);
        if (pressed && this->ectcMouseOver_CloseButton == (this->m_dwState & this->ectcMouseOver))
            ::OffsetRect(&rcX, one, one);

        dc.MoveTo(rcX.left + sp - one, rcX.top + sp);
        dc.LineTo(rcX.right - sp - one, rcX.bottom - sp);
        dc.MoveTo(rcX.left + sp, rcX.top + sp);
        dc.LineTo(rcX.right - sp, rcX.bottom - sp);

        dc.MoveTo(rcX.left + sp - one, rcX.bottom - sp - one);
        dc.LineTo(rcX.right - sp - one, rcX.top + sp - one);
        dc.MoveTo(rcX.left + sp, rcX.bottom - sp - one);
        dc.LineTo(rcX.right - sp, rcX.top + sp - one);

        if (pressed)
        {
            if (this->ectcMouseOver_CloseButton == (this->m_dwState & this->ectcMouseOver))
                dc.DrawEdge(&this->m_rcCloseButton, BDR_SUNKENOUTER, BF_RECT);
        }
        else if (this->ectcHotTrack_CloseButton == (this->m_dwState & this->ectcHotTrack))
        {
            dc.DrawEdge(&this->m_rcCloseButton, BDR_RAISEDINNER, BF_RECT);
        }

        dc.SelectBrush(brushOld);
        dc.SelectPen(penOld);
    }

    UINT m_dpi = 0; // 0: not set, the base class takes the font of the system

    // Neutralise les biseaux 3D clairs (bordure de l'onglet actif, filet de separation
    // entre onglets inactifs, bandeau de jonction bas) pour un rendu plat coherent avec
    // le fond sombre — compromis visuel inspire de l'Explorateur de fichiers Windows 11
    // (pas de vrais coins arrondis/animations, hors de portee de ce controle GDI/comctl32).
    // Pas de piege CRTP : InitializeDrawStruct est appelee via pT->InitializeDrawStruct(...)
    // (CustomTabCtrl.h:3888), un appel de methode CRTP standard qui resout correctement
    // vers cette redefinition sans avoir besoin de redeclarer de message map.
    void InitializeDrawStruct(LPNMCTCCUSTOMDRAW lpNMCustomDraw)
    {
        CDotNetTabCtrlImpl<CDarkTabCtrl, SelectedTabItem>::InitializeDrawStruct(lpNMCustomDraw);

        if (!ThemeManager::Get().IsDark())
            return;

        lpNMCustomDraw->clrTextSelected = Colors::Text();
        lpNMCustomDraw->clrBtnFace = Colors::WindowBackground();
        lpNMCustomDraw->clrBtnHighlight = Colors::WindowBackground();
        lpNMCustomDraw->clrBtnShadow = Colors::Separator();
        // clrBtnText delibegrement laisse a Colors::Text() (deja fixe indirectement par
        // le comportement par defaut sur ce champ precis) : il sert aussi de couleur de
        // texte pour les boutons fermer/defilement dans DrawBackground (DotNetTabCtrl.h:319),
        // le laisser clair les garde lisibles. Consequence acceptee : un liseret d'1px reste
        // visible sur un bord de l'onglet actif (DrawItem_TabSelected, DotNetTabCtrl.h:454) —
        // compromis, pas un vrai borderless.
    }

    // Onglets fermables (donc pas le "+", qui n'a pas de bouton de fermeture — cf. MainFrame.cpp
    // AddPlusTab, SetCanClose(false)) : la largeur naturelle actuelle (texte + padding) devient un
    // plancher minimum ; un texte plus long fait grandir l'onglet au-dela, jamais l'inverse. Le "+"
    // garde une largeur fixe carree (= hauteur de l'onglet), independante du texte/plancher : une
    // largeur "naturelle" brute (texte 1 caractere + padding) s'est averee trop etroite pour que ce
    // controle la peigne correctement (invisible bien que cliquable). Copie de UpdateLayout_ScrollToFit
    // d'origine (CustomTabCtrl.h:2306), seul le calcul de la largeur finale change. Pas de piege CRTP :
    // appelee via pT->UpdateLayout_ScrollToFit(...) (CustomTabCtrl.h:2283/2303), meme mecanisme de
    // resolution que InitializeDrawStruct ci-dessus.
    void UpdateLayout_ScrollToFit(RECT rcTabItemArea)
    {
        WTL::CClientDC dc(this->m_hWnd);
        HFONT hOldFont = dc.SelectFont(this->GetFont());

        int height = rcTabItemArea.bottom - rcTabItemArea.top;
        // Plancher exprime en DIP (96 DPI de reference) puis mis a l'echelle du DPI reel,
        // pour rester coherent avec le texte mesure via dc/GetFont() ci-dessous qui, lui,
        // suit deja le DPI via la police du controle.
        const int kMinClosableTabWidth = MulDiv(100, dc.GetDeviceCaps(LOGPIXELSX), 96);

        // Reposition tabs
        size_t nCount = this->m_Items.GetCount();
        int xpos = this->m_settings.iIndent;
        for (size_t i = 0; i < nCount; ++i)
        {
            TItem* pItem = this->m_Items[i];
            ATLASSERT(pItem != NULL);
            if (pItem)
            {
                int width;
                if (!pItem->CanClose())
                {
                    width = height;
                }
                else
                {
                    int naturalWidth = 0;
                    if (pItem->UsingText())
                    {
                        RECT rcText = {0};
                        _CSTRING_NS::CString sText = pItem->GetText();
                        dc.DrawText(sText, sText.GetLength(), &rcText, DT_SINGLELINE | DT_CALCRECT);
                        naturalWidth = (rcText.right - rcText.left) + (this->m_settings.iPadding * 2);
                    }
                    width = (naturalWidth < kMinClosableTabWidth) ? kMinClosableTabWidth : naturalWidth;
                }
                RECT rc = {xpos, 0, xpos + width, height};
                pItem->SetRect(rc);
                xpos += (rc.right - rc.left) + this->m_settings.iMargin;
            }
        }
        if ((this->m_iCurSel >= 0) && ((size_t)this->m_iCurSel < nCount))
        {
            TItem* pItem = this->m_Items[this->m_iCurSel];
            ATLASSERT(pItem != NULL);
            if (pItem)
            {
                pItem->InflateRect(this->m_settings.iSelMargin, 0);
            }
        }

        dc.SelectFont(hOldFont);
    }

    // Piege CRTP reel (contrairement aux deux methodes ci-dessus) : sans CTCS_SCROLL
    // (MainFrame.cpp, CreateTabWindow), CustomTabCtrl.h:2283 appelle pT->UpdateLayout_Default(...),
    // mais UpdateLayout_Default (CustomTabCtrl.h:2303) appelle ensuite UpdateLayout_ScrollToFit(...)
    // SANS pT-> : appel non qualifie, non virtuel, resolu statiquement vers la version de la classe
    // de base — l'override ci-dessus n'etait donc jamais execute. Ce relais, appele via pT-> depuis
    // l'appelant, restaure le dispatch vers UpdateLayout_ScrollToFit de CDarkTabCtrl.
    void UpdateLayout_Default(RECT rcTabItemArea)
    {
        UpdateLayout_ScrollToFit(rcTabItemArea);
    }

    // Pas de piege CRTP : ContinueItemDrag (CustomTabCtrl.h:1210, aussi appele
    // depuis CancelItemDrag) appelle deja pT->MoveItem(...), donc cette
    // redefinition est correctement resolue sans relais supplementaire.
    // Empeche un drag de deplacer un onglet reel sur/au-dela du "+" (toujours
    // le dernier onglet, non fermable) : sans ce garde, ContinueItemDrag peut
    // cibler l'emplacement du "+" via son hit-test et le repousser en
    // avant-dernier, cassant l'invariant GetViewCount() == GetItemCount() - 1
    // dont dependent AddPlusTab/OnSelChanging/OnBeginTabDrag (MainFrame.cpp).
    BOOL MoveItem(size_t nFromIndex, size_t nToIndex, bool bUpdateSelection = true, bool bNotify = true)
    {
        size_t nCount = this->m_Items.GetCount();
        if (nCount > 0)
        {
            size_t lastIndex = nCount - 1;
            TItem* pLast = this->m_Items[lastIndex];
            if (pLast && !pLast->CanClose() && (nToIndex >= lastIndex || nFromIndex >= lastIndex))
                return FALSE;
        }
        return CDotNetTabCtrlImpl<CDarkTabCtrl, SelectedTabItem>::MoveItem(nFromIndex, nToIndex, bUpdateSelection, bNotify);
    }

    // Pas de piege CRTP : appelee via pT->DrawItem_ImageAndText(...) (DotNetTabCtrl.h:828),
    // meme mecanisme que les overrides ci-dessus. Copie de la version d'origine
    // (DotNetTabCtrl.h:537) : seule la couleur de texte du "+" change. Contrairement aux
    // onglets reels, son glyphe doit rester net et lisible (noir/blanc pur selon le theme),
    // pas attenue comme le texte des onglets inactifs (clrTextInactive/COLOR_GRAYTEXT).
    void DrawItem_ImageAndText(DWORD /*dwStyle*/, LPNMCTCCUSTOMDRAW lpNMCustomDraw, int nIconVerticalCenter, RECT& rcTab, RECT& rcText)
    {
        WTL::CDCHandle dc(lpNMCustomDraw->nmcd.hdc);
        bool bHighlighted = (CDIS_MARKED == (lpNMCustomDraw->nmcd.uItemState & CDIS_MARKED));
        bool bSelected = (CDIS_SELECTED == (lpNMCustomDraw->nmcd.uItemState & CDIS_SELECTED));
        bool bHot = (CDIS_HOT == (lpNMCustomDraw->nmcd.uItemState & CDIS_HOT));
        int nItem = (int)lpNMCustomDraw->nmcd.dwItemSpec;

        TItem* pItem = this->GetItem(nItem);

        HFONT hOldFont = NULL;
        if (bSelected)
        {
            hOldFont = dc.SelectFont(lpNMCustomDraw->hFontSelected);
        }
        else
        {
            hOldFont = dc.SelectFont(lpNMCustomDraw->hFontInactive);
        }

        COLORREF crPrevious = 0;
        if (pItem && !pItem->CanClose())
        {
            crPrevious = dc.SetTextColor(ThemeManager::Get().IsDark() ? RGB(255, 255, 255) : RGB(0, 0, 0));
        }
        else if (bHighlighted)
        {
            crPrevious = dc.SetTextColor(lpNMCustomDraw->clrHighlightText);
        }
        else if (bHot)
        {
            crPrevious = dc.SetTextColor(lpNMCustomDraw->clrHighlightHotTrack);
        }
        else if (bSelected)
        {
            crPrevious = dc.SetTextColor(lpNMCustomDraw->clrTextSelected);
        }
        else
        {
            crPrevious = dc.SetTextColor(lpNMCustomDraw->clrTextInactive);
        }

        if (pItem && !pItem->CanClose())
        {
            // The "+" tab is drawn as two bars centered in the tab and on the line of the text of the other tabs: the heavy cross of a font
            // sits low in its box and DT_LEFT puts it to the left of the padding. Both lengths are even, so the bars are centered on a point.
            TEXTMETRIC metric = {};
            dc.GetTextMetrics(&metric);
            const int dpi = dc.GetDeviceCaps(LOGPIXELSX);
            const int length = (std::max)(static_cast<int>(metric.tmHeight) * 6 / 10, ::MulDiv(9, dpi, 96)) & ~1;
            const int thickness = (std::max)(2, ::MulDiv(2, dpi, 96)) & ~1;
            const int cx = (rcTab.left + rcTab.right) / 2;
            const int cy = (rcText.top + rcText.bottom) / 2;
            const COLORREF color = dc.GetTextColor();
            dc.FillSolidRect(cx - length / 2, cy - thickness / 2, length, thickness, color);
            dc.FillSolidRect(cx - thickness / 2, cy - length / 2, thickness, length, color);
            dc.SetTextColor(crPrevious);
            dc.SelectFont(hOldFont);
            return;
        }

        rcText.left += this->m_settings.iMargin;
        rcText.right -= this->m_settings.iMargin;
        if (pItem->UsingImage() && !this->m_imageList.IsNull())
        {
            IMAGEINFO ii = {0};
            int nImageIndex = pItem->GetImageIndex();
            this->m_imageList.GetImageInfo(nImageIndex, &ii);

            if ((ii.rcImage.right - ii.rcImage.left) < (rcTab.right - rcTab.left))
            {
                int nImageHalfHeight = (ii.rcImage.bottom - ii.rcImage.top) / 2;
                this->m_imageList.Draw(dc, nImageIndex, rcText.left, nIconVerticalCenter - nImageHalfHeight + this->m_nFontSizeTextTopOffset, ILD_NORMAL);
            }

            rcText.left += (ii.rcImage.right - ii.rcImage.left);
        }

        if (rcText.left + this->m_nMinWidthToDisplayText < rcText.right)
        {
            ::InflateRect(&rcText, -this->m_settings.iPadding, 0);

            _CSTRING_NS::CString sText = pItem->GetText();
            dc.DrawText(sText, sText.GetLength(), &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
        }

        dc.SetTextColor(crPrevious);
        dc.SelectFont(hOldFont);
    }
};

class CMainFrame : public CTabbedFrameImpl<CMainFrame, CDarkTabCtrl>,
                   public CUpdateUI<CMainFrame>,
                   public ExceptionHandler<CMainFrame, std::exception>,
                   public CMessageFilter,
                   public CIdleHandler
{
public:
    using TabbedFrame = CTabbedFrameImpl<CMainFrame, CDarkTabCtrl>;

    CMainFrame();
    ~CMainFrame() override;

    DECLARE_FRAME_WND_CLASS(nullptr, IDR_MAINFRAME)

    BEGIN_UPDATE_UI_MAP(CMainFrame)
        UPDATE_ELEMENT(ID_LOG_PAUSE, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
        UPDATE_ELEMENT(ID_LOG_DISPLAY_PAUSE, UPDUI_TOOLBAR)
        UPDATE_ELEMENT(ID_LOG_GLOBAL, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_LOG_KERNEL, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_LOG_KERNEL_VERBOSE, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_LOG_KERNEL_PASSTHROUGH, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_VIEW_SCROLL, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
        UPDATE_ELEMENT(ID_VIEW_SCROLL_STOP, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
        UPDATE_ELEMENT(ID_VIEW_TIME, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
        UPDATE_ELEMENT(ID_VIEW_PROCESSCOLORS, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_VIEW_BOOKMARK, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
        UPDATE_ELEMENT(ID_VIEW_COLUMN_LINE, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_VIEW_COLUMN_DATE, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_VIEW_COLUMN_TIME, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_VIEW_COLUMN_PID, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_VIEW_COLUMN_PROCESS, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_OPTIONS_LINKVIEWS, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
        UPDATE_ELEMENT(ID_OPTIONS_AUTONEWLINE, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_OPTIONS_PROCESS_PREFIX, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_OPTIONS_ALWAYSONTOP, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_OPTIONS_HIDE, UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_OPTIONS_THEME_AUTO,  UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_OPTIONS_THEME_DARK,  UPDUI_MENUPOPUP)
        UPDATE_ELEMENT(ID_OPTIONS_THEME_LIGHT, UPDUI_MENUPOPUP)
    END_UPDATE_UI_MAP()

    void SetLogging();
    void LoadConfiguration(const std::wstring& fileName);
    void SaveConfiguration(const std::wstring& fileName);
    void Load(const std::wstring& fileName, bool keeptailing);
    void Load(HANDLE hFile);
    void Load(std::istream& file, const std::string& name, FILETIME fileTime);
    void SetSelectTabByName(const std::wstring& tabName);
    void SetDelay(std::chrono::milliseconds delay);
    void CapturePipe(HANDLE hPipe);
    bool FindNext(const std::wstring& text);
    bool FindPrevious(const std::wstring& text);
    void OnQuickFilterChanged();
    void SyncFilterBarFromCurrentView();
    // shows 'Searching', 'Found' or 'Not found' followed by the text in the status bar, immediately (a search blocks the user interface)
    void SetSearchStatus(const wchar_t* state, const std::wstring& text);
    UINT GetDpi() const { return m_dpi; }
    // sets the icons of the icon set (or the built-in ones) on the items of the menu and its submenus, see ApplyIconSet
    void ApplyMenuIcons(HMENU menu) const;
    // sends an Enter to the stdin of the processes that are being run by DebugView++ (#293), returns false if there are none
    bool SendEnterToProcesses();
    void OnDropped(std::wstring uri);

    // Return the command which should be used to show the window, it is
    // restored from the registry when creating it.
    int GetShowCommand() const { return m_showCmd; }

    // Persistance theme — appelable depuis DebugView++.cpp avant CMainFrame::CreateEx
    ThemeOverride LoadThemeOverride() const;
    void SaveThemeOverride(ThemeOverride value);

private:
    enum
    {
        WM_FIRST = WM_APP,
        WM_SYSTEMTRAYICON,
    };
    static constexpr UINT_PTR kResumeTooltipTimer = 100;
    static constexpr UINT_PTR kWhatsNewTimer = 101;
    static constexpr UINT WM_ICONSET_IMPORTED = WM_APP + 3; // posted by the icon-set import worker thread (LPARAM = outcome, owned by the receiver)

    DECLARE_MSG_MAP()

    BOOL PreTranslateMessage(MSG* pMsg) override;
    BOOL OnIdle() override;

    void OnException();
    void OnException(const std::exception& ex);
    LRESULT OnCreate(const CREATESTRUCT* pCreate);
    void OnClose();
    void OnDestroy();
    LRESULT OnQueryEndSession(WPARAM wParam, LPARAM lParam);
    LRESULT OnEndSession(WPARAM wParam, LPARAM lParam);
    bool OnUpdate();
    void OnTimer(UINT_PTR nIDEvent);
    bool OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
    void ProcessLines(const Lines& lines);

    int LogFontSizeFromPointSize(int fontSize);
    int LogFontSizeToPointSize(int logFontSize);
    void OnDpiChanged(UINT dpiX, UINT dpiY, PRECT pRect);

    std::wstring GetSelectionInfoText(const std::wstring& label, const SelectionInfo& selection) const;
    SelectionInfo GetLogFileRange() const;
    void UpdateUI();
    void UpdateStatusBar();
    void LoadWindowPlacement();
    bool LoadSettings();
    void SaveSettings();

    bool IsPaused() const;
    void Pause();
    void Resume();
    void UpdateTitle();
    bool GetAlwaysOnTop() const;
    void SetAlwaysOnTop(bool value);

    void AddFilterView();
    void AddFilterView(const std::wstring& name, const LogFilter& filter = LogFilter());
    void AddFilterView(std::shared_ptr<CLogView> logview);
    void AddMessage(const Message& message);

    void ClearLog();
    void SaveLogFile(const std::wstring& fileName);
    void SaveViewFile(const std::wstring& fileName);
    void SaveViewSelection(const std::wstring& fileName);

    void OnContextMenu(HWND /*hWnd*/, CPoint pt);
    LRESULT OnSysCommand(UINT nCommand, CPoint /*unused*/);
    void OnSize(UINT type, CSize size);
    void OnShowWindow(BOOL show, UINT status);
    void ArmViewsDarkFill(); // the views have no content after a restore: see CLogView::OnEraseBkgnd
    bool m_wasMinimized = false;
    LRESULT OnSystemTrayIcon(UINT /*unused*/, WPARAM wParam, LPARAM lParam);
    LRESULT OnScRestore(UINT /*unused*/, INT /*unused*/, HWND /*unused*/);
    LRESULT OnScClose(UINT /*unused*/, INT /*unused*/, HWND /*unused*/);
    LRESULT OnActivateInstance(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
    LRESULT OnBeginTabDrag(NMHDR* pnmh);
    LRESULT OnChangeTab(NMHDR* pnmh);
    LRESULT OnCloseTab(NMHDR* pnmh);
    LRESULT OnDeleteTab(NMHDR* pnmh);
    void OnFileNewTab(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileOpen(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileRun(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileSaveLog(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileExit(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileSaveView(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileSaveViewSelection(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileLoadConfiguration(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnFileSaveConfiguration(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLinkViews(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnAutoNewline(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnProcessPrefix(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnHide(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnAlwaysOnTop(UINT uNotifyCode, int nID, CWindow wndCtl);

    // Thème
    void OnOptionsThemeAuto (UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnOptionsThemeDark (UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnOptionsThemeLight(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnSettingChange(UINT uFlags, LPCTSTR lpszSection);
    void OnThemeChanged();
    void OnSysColorChange();
    void OnActivateApp(BOOL fActivate, DWORD dwThreadId);
    LRESULT OnThemeRefresh(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
    void ApplyRebarTheme();
    void OnDrawItem(UINT nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct);
    void SetStatusBarPaneText(int paneIndex, const std::wstring& text);
    void RecreateStatusBarBrush();

    // Jeux d'icones de la toolbar
    ToolbarIconSet::Roots GetIconSetRoots() const;
    void LoadIconSetSetting();
    void SaveIconSetSetting();
    bool ApplyIconSet(const std::wstring& name);
    void ApplyDefaultIconSet();
    void ApplyApplicationIcon(const std::optional<std::filesystem::path>& iconDir);
    void DestroyApplicationIcons();
    HICON m_appIconBig = nullptr;   // icones de l'application en place (fenetre, barre des taches, zone de notification), detruites au remplacement
    HICON m_appIconSmall = nullptr;
    bool BuildIcons(const std::optional<std::filesystem::path>& iconDir);
    int IconPixelSize() const;
    void FitToolbarBand();
    void FitRebarBands();
    void ScaleRebarBands(UINT oldDpi, UINT newDpi);
    void ApplyDpiToChrome(UINT oldDpi, bool rescaleBands = true);
    void ReapplyIconSet();
    void DestroyMenuBitmaps();
    void DestroyIconSetImages();
    LRESULT OnInitMenuPopup(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
    void OnIconSetDefault(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnIconSetRange(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnIconSetAddArchive(UINT uNotifyCode, int nID, CWindow wndCtl);
    LRESULT OnIconSetImported(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);

    void OnLogClear(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogCrop(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogPause(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogDisplayPause(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnHelpWhatsNew(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogGlobal(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogKernel(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogKernelVerbose(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogKernelPassThrough(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogHistory(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnLogDebugviewAgent(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFind(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFont(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewFilter(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewClose(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnViewDuplicate(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnSources(UINT uNotifyCode, int nID, CWindow wndCtl);
    void OnAppAbout(UINT uNotifyCode, int nID, CWindow wndCtl);

    int GetViewCount() const;
    CLogView& GetView(int i);
    CLogView& GetView();
    void SetLogFont();
    void SetTitle(const std::wstring& title = L"");
    void HandleDroppedFile(const std::wstring& file);
    void Run(const std::wstring& pathName = L"");
    void UpdateLogSources(const std::vector<SourceInfo>& sources);
    void AddLogSource(const SourceInfo& info);
    void CloseView(int i);
    void AddPlusTab();
    LRESULT OnSelChanging(NMHDR* pnmh);

    void WriteDriverFromResource();
    void RemoveDriver();

    CDarkCommandBarCtrl m_cmdBar;
    CFont m_uiFont; // the font of the rebar and the status bar at the DPI of the window
    HWND m_hWndMainToolBar = nullptr; // toolbar d'icones (Open/Save/Pause/...), bande du ReBar distincte de m_hWndToolBar (le ReBar lui-meme)
    CDarkStatusBarCtrl m_statusBar;
    HBRUSH m_statusBarBrush = nullptr;
    HIMAGELIST m_builtinImages = nullptr;  // liste d'images creee par WTL pour la toolbar (propriete de la frame)
    HIMAGELIST m_customImages = nullptr;   // liste d'images en place dans la toolbar (a la taille IconPixelSize, jeu actif ou icones embarquees mises a l'echelle)
    std::map<UINT, HBITMAP> m_menuBitmaps; // cache des icones des menus : id de commande -> DIB 32 bits alpha premultiplie (proprietaire)
    std::wstring m_requestedIconSet;       // jeu demande (registre) ; vide = Default
    std::wstring m_appliedIconSet;         // jeu reellement en place ; vide = Default
    ThemeKind m_iconSetKind = ThemeKind::Light; // mode pour lequel le jeu en place a ete resolu (variantes dark/light)
    HMENU m_iconSetMenu = nullptr;         // popup View > Themes > Icon Set
    std::vector<std::wstring> m_menuIconSets; // jeux listes a la derniere ouverture du menu
    bool m_importing = false;
    struct IconSetImportJob // state shared with the detached worker thread
    {
        std::filesystem::path archive;
        ToolbarIconSet::Roots roots;
        std::wstring name;
        std::vector<std::wstring> expected;
        std::vector<std::wstring> optional; // menu icons
        std::atomic<bool> cancel{false};
        HWND hwnd = nullptr;
    };
    std::shared_ptr<IconSetImportJob> m_importJob;
    CDarkRebarSubclass m_rebarSubclass;
    std::array<std::wstring, 5> m_statusBarPaneText;
    std::array<bool, 5> m_statusBarPaneOwnerDraw{}; // reflete, par pane, le style SBT_OWNERDRAW deja applique
    UINT m_dpi = Win32::DefaultDpi; // the DPI of the monitor the window is on, it changes when the window is moved to another monitor
    std::wstring m_searchStatus;          // text of the default pane after a search, valid as long as the highlighted text is m_searchStatusHighlight
    std::wstring m_searchStatusHighlight;

    LogFile m_logFile;
    std::unique_ptr<FileWriter> m_logWriter;
    int m_filterNr = 1;
    CFindDlg m_findDlg;
    CFilterBar m_filterBar;
    Win32::HFont m_hFont;
    bool m_linkViews = false;
    bool m_hide = false;
    bool m_tryGlobal = false;
    bool m_tryKernel = false;
    CRunDlg m_runDlg;
    std::wstring m_logFileName;
    std::wstring m_txtFileName;
    std::wstring m_configFileName;
    size_t m_initialPrivateBytes;
    NOTIFYICONDATA m_notifyIconData;
    LOGFONT m_logfont;
    std::wstring m_applicationName;
    DBWinReader* m_pLocalReader = nullptr;
    DBWinReader* m_pGlobalReader = nullptr;
    std::chrono::milliseconds m_delay{0}; // delay for the process calling OutputDebugString
    KernelReader* m_pKernelReader = nullptr;
    bool m_verboseKernelMessage = false;
    bool m_passthroughMode = false;
    bool m_plusTabAdded = false;
    bool m_displayPaused = false;
    bool m_showWhatsNew = false;
    CToolTipCtrl m_floatTip;
    std::wstring m_floatTipText;
    DbgviewReader* m_pDbgviewReader = nullptr;
    std::vector<SourceInfo> m_sourceInfos;
    std::unique_ptr<GuiExecutorClient> m_GuiExecutorClient;
    LogSources m_logSources;
    Win32::JobObject m_jobs;
    Win32::Handle m_httpMonitorHandle;
    std::deque<Lines> m_incomingMessages;
    bool m_updateContinuationPending = false; // a follow-up of OnUpdate is scheduled, see OnUpdate
    int m_showCmd = SW_SHOWDEFAULT;
    std::string m_driverLocation = GetDebugviewDriverLocation();
};

} // namespace debugviewpp
} // namespace fusion
