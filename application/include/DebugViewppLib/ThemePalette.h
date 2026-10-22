#pragma once
#include <windows.h>
#include <cstdint>

namespace fusion {
namespace debugviewpp {

enum class ThemeKind : std::uint8_t { Light, Dark, HighContrast };

struct SystemColors
{
    COLORREF window        = RGB(255,255,255);
    COLORREF windowText    = RGB(  0,  0,  0);
    COLORREF highlight     = RGB(  0,120,215);
    COLORREF highlightText = RGB(255,255,255);
    COLORREF grayText      = RGB(109,109,109);
    COLORREF buttonFace    = RGB(240,240,240);
    COLORREF buttonText    = RGB(  0,  0,  0);
    COLORREF buttonShadow  = RGB(160,160,160);
};

struct ThemePalette
{
    COLORREF windowBackground      = RGB(255,255,255);
    COLORREF chromeBackground      = RGB(255,255,255); // barres d'outils/ReBar/status bar — "au-dessus" du contenu
    COLORREF text                  = RGB(  0,  0,  0);
    COLORREF selectionBackground   = RGB(  0,120,215);
    COLORREF selectionText         = RGB(255,255,255);
    COLORREF findBackground        = RGB(255,255, 55);
    COLORREF findText              = RGB(  0,  0,  0);
    COLORREF dragSelectionBackground = RGB(128,255,255);
    COLORREF dragSelectionText     = RGB(  0,  0,  0);
    COLORREF quickFilterBackground = RGB(144,238,144);
    COLORREF quickFilterText       = RGB(  0,  0,  0);
    COLORREF regexErrorBackground  = RGB(255,100,100);
    COLORREF regexErrorText        = RGB( 10, 10, 10);
    COLORREF separator             = RGB(208,212,208);
    // push buttons of the dialogs
    COLORREF buttonFace            = RGB(240,240,240);
    COLORREF buttonFaceHot         = RGB(240,240,240);
    COLORREF buttonFacePressed     = RGB(240,240,240);
    COLORREF buttonFaceDisabled    = RGB(240,240,240);
    COLORREF buttonText            = RGB(  0,  0,  0);
    COLORREF textDisabled          = RGB(109,109,109);
};

// Unique fabrique — Colors::Refresh et les tests utilisent cette fonction
ThemePalette BuildThemePalette(ThemeKind kind, const SystemColors& systemColors);

// Formule WCAG 2.1 sRGB — pour les tests
double ContrastRatio(COLORREF foreground, COLORREF background);

// ReadSystemColors() vit dans Colors.h (DebugViewppLib) — pas ici : ce fichier ne
// doit contenir aucun appel Win32 (GetSysColor etc.) pour rester purement testable.

} // namespace debugviewpp
} // namespace fusion
