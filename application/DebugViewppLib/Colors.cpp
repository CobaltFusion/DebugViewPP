// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

// #include "stdafx.h"
#include <cstdlib>
#include "DebugViewppLib/Colors.h"
#include "DebugViewppLib/ThemePalette.h"
#include "CobaltFusion/Math.h"

namespace fusion {
namespace debugviewpp {

namespace Colors {

extern const COLORREF Auto = 0x80808080;

// Palette courante — initialisée Light (valides avant tout Refresh). Thread UI uniquement :
// lue et écrite depuis le thread UI (Refresh() est appelé par ThemeManager, jamais depuis le
// thread d'écoute de LogSources) — ne pas y accéder depuis un thread d'arrière-plan sans
// ajouter une synchronisation.
static ThemePalette s_current;
static ThemeKind s_kind = ThemeKind::Light;

SystemColors ReadSystemColors()
{
    SystemColors c;
    c.window        = GetSysColor(COLOR_WINDOW);
    c.windowText    = GetSysColor(COLOR_WINDOWTEXT);
    c.highlight     = GetSysColor(COLOR_HIGHLIGHT);
    c.highlightText = GetSysColor(COLOR_HIGHLIGHTTEXT);
    c.grayText      = GetSysColor(COLOR_GRAYTEXT);
    c.buttonFace    = GetSysColor(COLOR_BTNFACE);
    c.buttonText    = GetSysColor(COLOR_BTNTEXT);
    c.buttonShadow  = GetSysColor(COLOR_BTNSHADOW);
    return c;
}

void Refresh(ThemeKind kind)
{
    // Unique point de construction de la palette
    s_kind = kind;
    s_current = BuildThemePalette(kind, ReadSystemColors());
}

const ThemePalette& Current() { return s_current; }

// Accesseurs inline — ne pas dupliquer de valeur
COLORREF WindowBackground()      { return s_current.windowBackground; }
COLORREF ChromeBackground()      { return s_current.chromeBackground; }
COLORREF Text()                  { return s_current.text; }
COLORREF SelectionBackground()   { return s_current.selectionBackground; }
COLORREF SelectionText()         { return s_current.selectionText; }
COLORREF FindHighlightBackground() { return s_current.findBackground; }
COLORREF FindHighlightText()       { return s_current.findText; }
COLORREF DragSelectionBackground() { return s_current.dragSelectionBackground; }
COLORREF DragSelectionText()     { return s_current.dragSelectionText; }
COLORREF QuickFilterBackground() { return s_current.quickFilterBackground; }
COLORREF QuickFilterText()       { return s_current.quickFilterText; }
COLORREF RegexErrorBackground()  { return s_current.regexErrorBackground; }
COLORREF RegexErrorText()        { return s_current.regexErrorText; }
COLORREF Separator()             { return s_current.separator; }
COLORREF ButtonFace()            { return s_current.buttonFace; }
COLORREF ButtonFaceHot()         { return s_current.buttonFaceHot; }
COLORREF ButtonFacePressed()     { return s_current.buttonFacePressed; }
COLORREF ButtonFaceDisabled()    { return s_current.buttonFaceDisabled; }
COLORREF TextDisabled()          { return s_current.textDisabled; }

// Luminance percue (formule YIQ, ponderation standard R/G/B) : seuil 128 sur 255,
// pas de gamma-correction (contrairement a la luminance relative WCAG) — suffisant
// pour un simple choix noir/blanc, coherent avec les calculs de couleur maison deja
// presents dans ce fichier (HsvToRgb/GetRandomColor ci-dessous).
COLORREF ContrastingText(COLORREF background)
{
    int luma = (GetRValue(background) * 299 + GetGValue(background) * 587 + GetBValue(background) * 114) / 1000;
    return luma >= 128 ? RGB(0, 0, 0) : RGB(255, 255, 255);
}

static bool IsDarkPalette()
{
    return s_kind == ThemeKind::Dark; // not HighContrast: its colors are the system ones and must not be adapted
}

COLORREF Adapt(COLORREF color)
{
    if (!IsDarkPalette())
    {
        return color;
    }

    // the colors are light, make them dark but keep the hue
    constexpr int percentage = 40;
    return RGB(GetRValue(color) * percentage / 100, GetGValue(color) * percentage / 100, GetBValue(color) * percentage / 100);
}

COLORREF TextOn(COLORREF background)
{
    if (!IsDarkPalette())
    {
        return Text();
    }

    const int brightness = (GetRValue(background) * 299 + GetGValue(background) * 587 + GetBValue(background) * 114) / 1000;
    return brightness > 140 ? RGB(0, 0, 0) : RGB(240, 240, 240);
}

} // namespace Colors

COLORREF HsvToRgb(double h, double s, double v)
{
    int hi = FloorTo<int>(h * 6);
    double f = h * 6 - hi;
    int vi = FloorTo<int>(256 * v);
    int pi = FloorTo<int>(256 * v * (1 - s));
    int qi = FloorTo<int>(256 * v * (1 - f * s));
    int ti = FloorTo<int>(256 * v * (1 - (1 - f) * s));
    switch (hi)
    {
    case 0: return RGB(vi, ti, pi);
    case 1: return RGB(qi, vi, pi);
    case 2: return RGB(pi, vi, ti);
    case 3: return RGB(pi, qi, vi);
    case 4: return RGB(ti, pi, vi);
    case 5: return RGB(vi, pi, qi);
    default: break;
    }
    return 0;
}

COLORREF GetRandomColor(double s, double v)
{
    [[maybe_unused]] static bool randomize = (std::srand(GetTickCount()), true);
    static const double ratio = (1 + std::sqrt(5.)) / 2 - 1;
    // use golden ratio
    static double h = static_cast<double>(std::rand()) / (RAND_MAX + 1);

    h += ratio;
    if (h >= 1)
    {
        h = h - 1;
    }
    return HsvToRgb(h, s, v);
}

COLORREF GetRandomBackColor()
{
    return GetRandomColor(0.5, 0.95);
}

COLORREF GetRandomTextColor()
{
    return GetRandomColor(0.9, 0.7);
}

COLORREF GetRandomProcessColor()
{
    return GetRandomColor(0.20, 0.95);
}

} // namespace debugviewpp
} // namespace fusion
