// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/control.h>
#include "core/SlotTiming.h"
#include "ui/ConsoleReadout.h"
namespace js8pro {
class SlotProgress final:public wxControl {
public:
    explicit SlotProgress(wxWindow* parent);
    void update(SlotTiming,ReadoutState,Speed);
    void setTheme(UiTheme theme){theme_=theme;Refresh();}
    SlotTiming timing() const{return timing_;}
private:
    void paint(wxPaintEvent&);
    UiTheme theme_=UiTheme::Light;SlotTiming timing_;ReadoutState state_=ReadoutState::Neutral;Speed speed_=Speed::Normal;
};
}
