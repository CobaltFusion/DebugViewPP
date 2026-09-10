// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once
#include "windows.h"
#include "DebugViewppLib/ThemePalette.h"  // ThemeKind + ThemePalette

// commdlg.h (pulled in transitively by ATL/WTL headers such as atldlgs.h in GUI
// translation units) #defines FindText to FindTextA/FindTextW. Undefine it here so
// Colors::FindText() below is never silently rewritten to Colors::FindTextW() by
// the preprocessor, which would otherwise fail to link against DebugViewppLib.
#ifdef FindText
#undef FindText
#endif

namespace fusion {
namespace debugviewpp {

namespace Colors {

extern const COLORREF Auto;  // sentinelle — const, JAMAIS modifié

// Accès sémantique direct (alias vers la palette courante — commodité pour les call sites)
COLORREF WindowBackground();
COLORREF Text();
COLORREF SelectionBackground();
COLORREF SelectionText();
COLORREF FindBackground();
COLORREF FindText();
COLORREF DragSelectionBackground();
COLORREF DragSelectionText();
COLORREF QuickFilterBackground();
COLORREF QuickFilterText();
COLORREF RegexErrorBackground();
COLORREF RegexErrorText();
COLORREF Separator();

// Appel par ThemeManager — relit les couleurs système et construit la palette
void Refresh(ThemeKind kind);

// Accès à la palette complète courante
const ThemePalette& Current();

// Lit les couleurs système Windows courantes — seul point d'appel GetSysColor()
// pour le domaine du thème (ThemePalette.h/.cpp reste pur, sans appel Win32)
SystemColors ReadSystemColors();

} // namespace Colors

COLORREF GetRandomBackColor();
COLORREF GetRandomTextColor();
COLORREF GetRandomProcessColor();

} // namespace debugviewpp
} // namespace fusion
