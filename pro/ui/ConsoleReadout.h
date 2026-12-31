// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/control.h>
#include "core/Appearance.h"
namespace js8pro {
enum class ReadoutState { Neutral, Receive, Transmit, Queued };
class ConsoleReadout final : public wxControl {
public:
    ConsoleReadout(wxWindow*,const wxString&,const wxSize&,bool clock=false);
    void ChangeValue(const wxString&);
    void setState(ReadoutState);
    void setTheme(UiTheme theme) { theme_=theme;Refresh(); }
private:
    void paint(wxPaintEvent&);
    UiTheme theme_=UiTheme::Light;
    ReadoutState state_=ReadoutState::Neutral;
};
}
