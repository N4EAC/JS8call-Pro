// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/font.h>
#include <wx/arrstr.h>
#include <wx/choice.h>
class wxBoxSizer;
namespace js8pro {
wxArrayString consoleFontFaces(const wxString& current={});
wxFont consoleFont(const std::string& face,int points);
wxChoice* consoleFontChooser(wxWindow*,wxBoxSizer*,const std::string& face);
bool saveFontOptions(const wxString& path);
}
