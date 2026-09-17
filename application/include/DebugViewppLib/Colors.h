// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once
#include "windows.h"
#include "DebugViewppLib/ThemePalette.h"  // ThemeKind + ThemePalette

namespace fusion {
namespace debugviewpp {

namespace Colors {

extern const COLORREF Auto;  // sentinelle — const, JAMAIS modifié

// Accès sémantique direct (alias vers la palette courante — commodité pour les call sites)
COLORREF WindowBackground();
COLORREF ChromeBackground();  // barres d'outils/ReBar/status bar — cf. ThemePalette::chromeBackground
COLORREF Text();
COLORREF SelectionBackground();
COLORREF SelectionText();
COLORREF FindHighlightBackground();
COLORREF FindHighlightText();
COLORREF DragSelectionBackground();
COLORREF DragSelectionText();
COLORREF QuickFilterBackground();
COLORREF QuickFilterText();
COLORREF RegexErrorBackground();
COLORREF RegexErrorText();
COLORREF Separator();

// Calcule une couleur de texte (noir ou blanc) garantissant un contraste lisible sur
// n'importe quel fond donné — utile quand le fond est genere dynamiquement (couleurs
// aleatoires par processus, correspondance automatique de filtre) et ne peut donc pas
// etre apparie a l'avance avec une couleur de texte fixe du theme courant.
COLORREF ContrastingText(COLORREF background);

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
