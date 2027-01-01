// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Appearance.h"
#include <wx/control.h>
#include <functional>
namespace js8pro {
class InputGainKnob final : public wxControl {
public:
    InputGainKnob(wxWindow*,int,std::function<void(int)>,bool transmit=false);
    void setValue(int,bool notify=false);
    void setTuning(bool);
    void setTheme(UiTheme);
    int value() const { return value_; }
private:
    void paint(wxPaintEvent&);
    std::function<void(int)> changed_;
    int value_=0,dragValue_=0,dragY_=0;
    bool dragging_=false;
    bool transmit_=false,tuning_=false;
    UiTheme theme_=UiTheme::Dark;
    int minimum_=-24,maximum_=24,reset_=0;
    void tooltip();
};
}
