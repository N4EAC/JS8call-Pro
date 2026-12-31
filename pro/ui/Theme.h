// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Appearance.h"
#include <wx/colour.h>
class wxWindow;
namespace js8pro {
inline wxColour colour(Rgb c) { return {c.r,c.g,c.b}; }
void applyWindowTheme(wxWindow&, UiTheme);
}
