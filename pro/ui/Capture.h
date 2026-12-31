// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/string.h>
class wxWindow;
namespace js8pro {
// Capture this application's rendered client view; never capture the desktop.
bool captureWindow(wxWindow& window, const wxString& filename);
}
