// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/AnalogVuMeter.h"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <algorithm>
#include <cmath>
#include <memory>
namespace js8pro {
AnalogVuMeter::AnalogVuMeter(wxWindow* parent):wxPanel(parent,wxID_ANY,wxDefaultPosition,parent->FromDIP(wxSize(174,96))) {
    SetMinSize(FromDIP(wxSize(174,96))); SetMaxSize(FromDIP(wxSize(174,96)));
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetToolTip("Audio input · 0 VU = −18 dBFS. Red needle follows the measured RMS level.");
    Bind(wxEVT_PAINT,&AnalogVuMeter::paint,this);
    Bind(wxEVT_TIMER,[this](wxTimerEvent&) {
        if(std::chrono::steady_clock::now()-last_>std::chrono::milliseconds(600)) target_=-120;
        displayed_+=(target_-displayed_)*(target_>displayed_ ? .5f : .09f); Refresh(false);
    }); timer_.Start(25);
}
AnalogVuMeter::~AnalogVuMeter() { timer_.Stop(); }
void AnalogVuMeter::setTransmitting(bool tx) {
    if(transmitting_==tx)return;
    transmitting_=tx;target_=displayed_=-120;clipUntil_={};
    SetToolTip(tx?"Local TX audio after output attenuation; 0 VU = −6 dBFS RMS. Not RF feedback. RX and TX level knobs are below.":"Audio input · 0 VU = −18 dBFS. Red needle follows the measured RMS level.");
    Refresh(false);
}
void AnalogVuMeter::setLevel(float value,bool clipped) {
    target_=std::isfinite(value) ? std::clamp(value,-120.0f,0.0f) : -120; last_=std::chrono::steady_clock::now();
    if(clipped)clipUntil_=last_+std::chrono::milliseconds(1200);
}
void AnalogVuMeter::paint(wxPaintEvent&) {
    wxBufferedPaintDC dc(this); dc.SetBackground(wxBrush(wxColour(15,18,23))); dc.Clear();
    auto graphics=std::unique_ptr<wxGraphicsContext>(wxGraphicsContext::Create(dc)); if(!graphics)return;
    auto& g=*graphics; const auto size=GetClientSize();
    const double w=size.x,h=size.y,cx=w/2,cy=h*.85,r=std::min(w*.44,h*.63);
    g.SetPen(wxPen(wxColour(67,75,88),1)); g.SetBrush(wxBrush(wxColour(19,23,30))); g.DrawRoundedRectangle(1,1,w-2,h-2,FromDIP(5));
    g.SetFont(wxFontInfo(8).Bold(),wxColour(220,225,235)); g.DrawText(transmitting_?"TX LOCAL":"INPUT",FromDIP(7),FromDIP(5));
    const bool clipped=std::chrono::steady_clock::now()<clipUntil_;
    g.SetFont(wxFontInfo(7).Bold(),clipped?wxColour(255,111,116):wxColour(167,180,196));g.DrawText("CLIP",w-FromDIP(42),FromDIP(6));
    g.SetPen(wxPen(clipped?wxColour(255,146,151):wxColour(111,48,55),1));g.SetBrush(wxBrush(clipped?wxColour(255,39,52):wxColour(63,24,31)));g.DrawEllipse(w-FromDIP(14),FromDIP(6),FromDIP(7),FromDIP(7));
    const auto angle=[](double vu) { return (-145+(std::clamp(vu,-30.0,3.0)+30)/33*110)*3.14159265358979323846/180; };
    auto arc=g.CreatePath();
    for(int i=0;i<=110;++i) { const double a=(-145+i)*3.14159265358979323846/180; if(!i)arc.MoveToPoint(cx+r*std::cos(a),cy+r*std::sin(a));else arc.AddLineToPoint(cx+r*std::cos(a),cy+r*std::sin(a)); }
    g.SetPen(wxPen(wxColour(157,168,185),1));g.StrokePath(arc);
    for(const int value:{-30,-20,-10,-5,0,3}) {
        const auto a=angle(value); const bool red=value>=0;
        g.SetPen(wxPen(red ? wxColour(235,67,72) : wxColour(195,204,216),1)); g.StrokeLine(cx+r*std::cos(a),cy+r*std::sin(a),cx+(r-FromDIP(6))*std::cos(a),cy+(r-FromDIP(6))*std::sin(a));
        g.SetFont(wxFontInfo(7),red ? wxColour(255,104,108) : wxColour(218,225,235));
        const auto text=wxString::Format("%d",value); double tw,th;g.GetTextExtent(text,&tw,&th);
        g.DrawText(text,cx+(r+FromDIP(9))*std::cos(a)-tw/2,cy+(r+FromDIP(9))*std::sin(a)-th/2);
    }
    const auto a=angle(displayed_+(transmitting_?6:18));g.SetPen(wxPen(wxColour(246,51,64),FromDIP(2)));g.StrokeLine(cx,cy,cx+(r-FromDIP(3))*std::cos(a),cy+(r-FromDIP(3))*std::sin(a));
    g.SetBrush(wxBrush(wxColour(139,30,39)));g.SetPen(*wxTRANSPARENT_PEN);g.DrawEllipse(cx-FromDIP(3),cy-FromDIP(3),FromDIP(6),FromDIP(6));
    g.SetFont(wxFontInfo(8).Bold(),wxColour(224,230,240));g.DrawText("VU",cx-FromDIP(7),cy-FromDIP(21));
    g.SetFont(wxFontInfo(7),wxColour(180,191,207));g.DrawText(wxString::Format("%.0f dBFS",target_),FromDIP(7),h-FromDIP(13));
}
}
