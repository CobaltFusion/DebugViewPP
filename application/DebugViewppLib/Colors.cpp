// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

// #include "stdafx.h"
#include <cmath>
#include <cstdlib>
#include <unordered_map>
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
static std::unordered_map<COLORREF, COLORREF> s_adapted; // Adapt() results of the current theme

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
    s_adapted.clear();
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

// Oklab conversions (Bjorn Ottosson, public domain)
struct Oklab
{
    double L, a, b;
};

static double SrgbToLinear(int c)
{
    const double v = c / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

static double LinearToSrgb(double v)
{
    return v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
}

static Oklab ToOklab(COLORREF c)
{
    const double r = SrgbToLinear(GetRValue(c)), g = SrgbToLinear(GetGValue(c)), b = SrgbToLinear(GetBValue(c));
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return {0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
        1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
        0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
}

// returns false when the color is outside the sRGB gamut (out is then clipped)
static bool FromOklab(const Oklab& c, COLORREF& out)
{
    const double l = std::pow(c.L + 0.3963377774 * c.a + 0.2158037573 * c.b, 3);
    const double m = std::pow(c.L - 0.1055613458 * c.a - 0.0638541728 * c.b, 3);
    const double s = std::pow(c.L - 0.0894841775 * c.a - 1.2914855480 * c.b, 3);
    const double rgb[3] = {4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
        -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
        -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s};
    constexpr double eps = 1e-4;
    bool inGamut = true;
    int v[3];
    for (int i = 0; i < 3; ++i)
    {
        inGamut = inGamut && rgb[i] >= -eps && rgb[i] <= 1 + eps;
        v[i] = static_cast<int>(std::lround(255 * LinearToSrgb((std::min)((std::max)(rgb[i], 0.0), 1.0))));
    }
    out = RGB(v[0], v[1], v[2]);
    return inGamut;
}

COLORREF Adapt(COLORREF color)
{
    if (!IsDarkPalette())
    {
        return color;
    }

    const auto cached = s_adapted.find(color);
    if (cached != s_adapted.end())
    {
        return cached->second;
    }

    // The colors are light pastels: keep the hue, put the lightness in a dark band (the same for every hue,
    // unlike a RGB factor) and tone the chroma down. Values to be tuned on screen.
    constexpr double lightnessMin = 0.32, lightnessSpan = 0.10, chromaFactor = 0.7, chromaMax = 0.09;
    const Oklab src = ToOklab(color);
    const double chroma = (std::min)(std::sqrt(src.a * src.a + src.b * src.b) * chromaFactor, chromaMax);
    const double hue = std::atan2(src.b, src.a);
    const double lightness = lightnessMin + lightnessSpan * (std::min)((std::max)(src.L, 0.0), 1.0);
    auto at = [&](double c) { return Oklab{lightness, c * std::cos(hue), c * std::sin(hue)}; };

    // reduce the chroma (never clip RGB) until the color is in gamut
    COLORREF result = 0;
    if (!FromOklab(at(chroma), result))
    {
        double lo = 0, hi = chroma;
        for (int i = 0; i < 12; ++i)
        {
            const double mid = (lo + hi) / 2;
            (FromOklab(at(mid), result) ? lo : hi) = mid;
        }
        FromOklab(at(lo), result);
    }
    return s_adapted[color] = result;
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
