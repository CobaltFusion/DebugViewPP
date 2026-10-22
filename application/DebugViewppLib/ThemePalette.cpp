#include "DebugViewppLib/ThemePalette.h"
#include <cmath>
#include <algorithm>

namespace fusion {
namespace debugviewpp {

// ReadSystemColors() est implementee dans Colors.cpp (Task 2), pas ici : ce fichier
// ne fait aucun appel Win32, ce qui le rend testable sans mock (voir Task 1 tests).

// Light and high contrast: the buttons keep the system look, there is no hot or pressed face of their own.
static void SetSystemButtonColors(ThemePalette& p, const SystemColors& s)
{
    p.buttonFace         = s.buttonFace;
    p.buttonFaceHot      = s.buttonFace;
    p.buttonFacePressed  = s.buttonFace;
    p.buttonFaceDisabled = s.buttonFace;
    p.buttonText         = s.buttonText;
    p.textDisabled       = s.grayText;
}

ThemePalette BuildThemePalette(ThemeKind kind, const SystemColors& s)
{
    ThemePalette p;
    if (kind == ThemeKind::HighContrast)
    {
        p.windowBackground        = s.window;
        p.chromeBackground        = s.window;
        p.text                    = s.windowText;
        p.selectionBackground     = s.highlight;
        p.selectionText           = s.highlightText;
        p.findBackground          = s.highlight;
        p.findText                = s.highlightText;
        p.dragSelectionBackground  = s.highlight;
        p.dragSelectionText        = s.highlightText;
        p.quickFilterBackground   = s.highlight;
        p.quickFilterText         = s.highlightText;
        p.regexErrorBackground    = s.highlight;
        p.regexErrorText          = s.highlightText;
        // Séparateur : 3:1 minimum avec window (WCAG 2.1, non-text). Les couleurs HC
        // viennent d'un thème OS arbitraire choisi par l'utilisateur : si buttonShadow
        // n'atteint pas ce seuil pour ce thème précis, se rabattre sur windowText, dont
        // le contraste avec window est lui garanti par la définition même du mode HC.
        p.separator               = (ContrastRatio(s.buttonShadow, s.window) >= 3.0) ? s.buttonShadow : s.windowText;
        SetSystemButtonColors(p, s);
    }
    else if (kind == ThemeKind::Dark)
    {
        p.windowBackground        = RGB( 30,  30,  30);
        // Legerement plus clair que le contenu — hierarchie d'elevation (principe
        // Material : plus clair = plus proche/au-dessus), evite le rendu plat "tout
        // noir" quand chrome et contenu partagent exactement la meme teinte.
        p.chromeBackground        = RGB( 45,  45,  48);
        p.text                    = RGB(220, 220, 220);
        p.selectionBackground     = RGB( 40,  80, 140); // ~5.84:1 avec RGB(220,220,220)
        p.selectionText           = RGB(220, 220, 220);
        p.findBackground          = RGB(160, 140,   0); // texte noir ~4.8:1
        p.findText                = RGB( 10,  10,  10);
        p.dragSelectionBackground  = RGB( 30, 100, 145); // ~6.4:1 avec blanc pur
        p.dragSelectionText        = RGB(255, 255, 255);
        p.quickFilterBackground   = RGB( 30, 100,  30); // ~5.4:1 avec blanc
        p.quickFilterText         = RGB(220, 220, 220);
        p.regexErrorBackground    = RGB(255, 100, 100); // ~6.84:1 avec texte noir
        p.regexErrorText          = RGB( 10,  10,  10);
        p.separator               = RGB(110, 110, 110); // >3:1 avec RGB(30,30,30)
        p.buttonFace              = RGB( 51,  51,  51);
        p.buttonFaceHot           = RGB( 65,  65,  65);
        p.buttonFacePressed       = RGB( 40,  40,  40);
        p.buttonFaceDisabled      = RGB( 35,  35,  35);
        p.buttonText              = p.text;
        p.textDisabled            = RGB(120, 120, 120);
    }
    else // Light
    {
        p.windowBackground        = s.window;
        p.chromeBackground        = s.window;
        p.text                    = s.windowText;
        p.selectionBackground     = s.highlight;
        p.selectionText           = s.highlightText;
        p.findBackground          = RGB(255, 255,  55);
        p.findText                = RGB(  0,   0,   0);
        p.dragSelectionBackground  = RGB(128, 255, 255);
        p.dragSelectionText        = RGB(  0,   0,   0);
        p.quickFilterBackground   = RGB(144, 238, 144);
        p.quickFilterText         = RGB(  0,   0,   0);
        p.regexErrorBackground    = RGB(255, 100, 100);
        p.regexErrorText          = RGB( 10,  10,  10);
        p.separator               = RGB(208, 212, 208);
        SetSystemButtonColors(p, s);
    }
    return p;
}

static double LinearizeChannel(BYTE c)
{
    double s = c / 255.0;
    return (s <= 0.04045) ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
}

static double RelativeLuminance(COLORREF color)
{
    return 0.2126 * LinearizeChannel(GetRValue(color))
         + 0.7152 * LinearizeChannel(GetGValue(color))
         + 0.0722 * LinearizeChannel(GetBValue(color));
}

double ContrastRatio(COLORREF fg, COLORREF bg)
{
    double L1 = RelativeLuminance(fg);
    double L2 = RelativeLuminance(bg);
    if (L1 < L2) std::swap(L1, L2);
    return (L1 + 0.05) / (L2 + 0.05);
}

} // namespace debugviewpp
} // namespace fusion
