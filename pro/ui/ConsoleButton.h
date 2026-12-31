// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/control.h>
#include "core/Appearance.h"

namespace js8pro {
enum class ButtonTone { Neutral, Primary, Danger };

// A compact, keyboard-operable wx control with the same appearance on each OS.
class ConsoleButton final : public wxControl {
public:
    ConsoleButton(wxWindow* parent, const wxString& text, ButtonTone tone = ButtonTone::Neutral);
    bool Enable(bool enable = true) override;
    void SetLabel(const wxString& text) override;
    void setTxIndicator(bool active) { indicator_=true;indicatorActive_=active;Refresh(); }
    void setTone(ButtonTone tone) { if(tone_!=tone){tone_=tone;Refresh();} }
    void setTheme(UiTheme theme) { theme_ = theme; Refresh(); }
protected:
    wxSize DoGetBestSize() const override;
private:
    friend class MainFrame; // Native smoke checks exercise the same painter with deterministic focus.
    void draw(wxDC&, bool focused);
    void paint(wxPaintEvent&);
    void click();
    void measureInk(const wxString&);
    wxString measuredLabel_, measuredFont_;
    wxRect ink_;
    double measuredScale_=0;
    ButtonTone tone_;
    bool pressed_ = false;
    bool hovered_ = false;
    bool indicator_=false,indicatorActive_=false;
    UiTheme theme_ = UiTheme::Light;
};
}
