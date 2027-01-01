// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/panel.h>
#include <wx/timer.h>
#include <chrono>
namespace js8pro {
class AnalogVuMeter final : public wxPanel {
public:
    explicit AnalogVuMeter(wxWindow*);
    ~AnalogVuMeter() override;
    void setTransmitting(bool);
    void setLevel(float dbfs,bool clipped=false);
private:
    void paint(wxPaintEvent&);
    wxTimer timer_{this};
    bool transmitting_=false;
    float target_=-120,needle_=0,velocity_=0;
    std::chrono::steady_clock::time_point last_{};
    std::chrono::steady_clock::time_point clipUntil_{};
};
}
