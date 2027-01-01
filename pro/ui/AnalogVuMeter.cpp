// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/AnalogVuMeter.h"
#include "ui/Theme.h"
#include "core/PanelLayout.h"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <algorithm>
#include <cmath>
#include <memory>
namespace js8pro {
namespace {
constexpr double pi=3.14159265358979323846;
double deflection(double vu){return std::clamp((std::pow(10.0,vu/20)-.1)/(std::pow(10.0,3.0/20)-.1),0.0,1.0);}
double angle(double position){return (-158+136*position)*pi/180;}
}
AnalogVuMeter::AnalogVuMeter(wxWindow* parent):wxPanel(parent,wxID_ANY,wxDefaultPosition,parent->FromDIP(wxSize(174,96))){
    SetMinSize(FromDIP(wxSize(174,96)));SetMaxSize(FromDIP(wxSize(174,96)));SetBackgroundStyle(wxBG_STYLE_PAINT);
    setTheme(theme_);
    SetToolTip("Audio input · 0 VU = −18 dBFS RMS. Damped analog needle; clip LED holds for 1.2 seconds.");
    Bind(wxEVT_PAINT,&AnalogVuMeter::paint,this);
    Bind(wxEVT_TIMER,[this](wxTimerEvent&){
        if(std::chrono::steady_clock::now()-last_>std::chrono::milliseconds(600))target_=-120;
        const auto desired=deflection(target_+(transmitting_?6:18));
        velocity_+=float((desired-needle_)*180-24*velocity_)*.025f;
        needle_=std::clamp(needle_+velocity_*.025f,0.f,1.f);Refresh(false);
    });timer_.Start(25);
}
AnalogVuMeter::~AnalogVuMeter(){timer_.Stop();}
void AnalogVuMeter::setTransmitting(bool tx){
    if(transmitting_==tx)return;
    transmitting_=tx;target_=-120;needle_=velocity_=0;clipUntil_={};
    SetToolTip(tx?"TX audio after output attenuation · 0 VU = −6 dBFS RMS. This measures audio samples, not RF power.":"Audio input · 0 VU = −18 dBFS RMS. Damped analog needle; clip LED holds for 1.2 seconds.");Refresh(false);
}
void AnalogVuMeter::setLevel(float value,bool clipped){
    target_=std::isfinite(value)?std::clamp(value,-120.f,0.f):-120;last_=std::chrono::steady_clock::now();
    if(clipped)clipUntil_=last_+std::chrono::milliseconds(1200);
}
void AnalogVuMeter::setTheme(UiTheme theme){
    theme_=theme;const auto& p=palette(theme);
    SetBackgroundColour(colour(p.surface));SetForegroundColour(colour(p.text));Refresh(false);
}
void AnalogVuMeter::paint(wxPaintEvent&){
    const bool dark=theme_==UiTheme::Dark;
    const auto scale=dark?wxColour(222,219,200):wxColour(52,57,51);
    const auto red=dark?wxColour(248,121,100):wxColour(174,38,28);
    const auto muted=dark?wxColour(167,178,175):wxColour(77,85,82);
    wxAutoBufferedPaintDC dc(this);dc.SetBackground(wxBrush(GetBackgroundColour()));dc.Clear();
    auto graphics=std::unique_ptr<wxGraphicsContext>(wxGraphicsContext::Create(dc));if(!graphics)return;
    auto& g=*graphics;const auto size=GetClientSize();const auto face=fitAspect(size.x,size.y,174,96);
    if(face.scale<=0)return;
    g.Translate(face.x,face.y);g.Scale(face.scale,face.scale);
    const double w=174,h=96,cx=87,cy=89,r=62;
    g.SetPen(wxPen(dark?wxColour(96,102,108):wxColour(128,139,148),1));g.SetBrush(g.CreateLinearGradientBrush(0,0,0,h,dark?wxColour(86,92,98):wxColour(238,242,245),dark?wxColour(19,22,26):wxColour(152,163,173)));g.DrawRoundedRectangle(.5,.5,w-1,h-1,7);
    g.SetPen(wxPen(dark?wxColour(5,7,9):wxColour(98,107,113),1));g.SetBrush(wxBrush(dark?wxColour(7,10,12):wxColour(177,183,178)));g.DrawRoundedRectangle(3,3,w-6,h-6,5);
    g.SetPen(wxPen(dark?wxColour(57,63,65):wxColour(171,173,158),1));g.SetBrush(g.CreateLinearGradientBrush(0,6,0,h-9,theme_==UiTheme::Gray?wxColour(235,238,239):dark?wxColour(43,48,48):wxColour(250,248,234),theme_==UiTheme::Gray?wxColour(214,218,218):dark?wxColour(16,22,24):wxColour(231,231,213)));g.DrawRoundedRectangle(6,6,w-12,h-12,4);
    const auto point=[&](double pos,double radius){const auto a=angle(pos);return wxPoint2DDouble(cx+radius*std::cos(a),cy+radius*std::sin(a));};
    const auto arc=[&](double start,double end,double radius,const wxColour& color,double width){auto p=g.CreatePath();for(int n=0;n<=80;++n){const auto q=point(start+(end-start)*n/80,radius);if(!n)p.MoveToPoint(q);else p.AddLineToPoint(q);}g.SetPen(wxPen(color,width));g.StrokePath(p);};
    arc(0,1,r,scale,1);arc(deflection(0),1,r,dark?wxColour(210,65,51):wxColour(185,47,34),3);arc(0,1,r-10,dark?wxColour(98,111,110):wxColour(123,130,117),1);
    for(const int value:{-20,-15,-10,-7,-5,-3,-2,-1,0,1,2,3}){
        const auto pos=deflection(value);const auto outer=point(pos,r),inner=point(pos,r-(value==0?8:5));const bool redline=value>=0;
        g.SetPen(wxPen(redline?red:scale,value==0?2:1));g.StrokeLine(outer.m_x,outer.m_y,inner.m_x,inner.m_y);
        if(value==-15||value==-2||value==1||value==2)continue;
        g.SetFont(wxFontInfo(7).FaceName("Arial"),redline?red:scale);
        const auto label=wxString::Format(value>0?"+%d":"%d",value);double tw,th;g.GetTextExtent(label,&tw,&th);const auto q=point(pos,r+9);g.DrawText(label,q.m_x-tw/2,q.m_y-th/2);
    }
    g.SetFont(wxFontInfo(7).Bold(),scale);g.DrawText(transmitting_?"TX":"INPUT",11,8);
    const bool clipped=std::chrono::steady_clock::now()<clipUntil_;
    g.SetFont(wxFontInfo(6).Bold(),clipped?red:muted);g.DrawText("CLIP",141,24);
    if(clipped){g.SetPen(*wxTRANSPARENT_PEN);g.SetBrush(wxBrush(wxColour(234,49,31,65)));g.DrawEllipse(149,34,15,15);}
    g.SetPen(wxPen(wxColour(8,10,10),1));g.SetBrush(wxBrush(wxColour(91,95,91)));g.DrawEllipse(151,36,11,11);
    g.SetPen(wxPen(clipped?wxColour(255,162,131):wxColour(104,43,35),1));g.SetBrush(g.CreateRadialGradientBrush(154,39,156,41,4.5,clipped?wxColour(255,178,125):wxColour(104,43,35),clipped?wxColour(226,39,20):wxColour(48,20,18)));g.DrawEllipse(152,37,9,9);
    g.SetFont(wxFontInfo(9).Bold(),scale);g.DrawText("VU",cx-8,62);
    g.SetFont(wxFontInfo(6),muted);g.DrawText(transmitting_?"0 VU = −6 dBFS":"0 VU = −18 dBFS",10,78);
    const auto tip=point(needle_,r-3);const auto a=angle(needle_);
    g.SetPen(wxPen(wxColour(0,0,0,dark?140:65),2));g.StrokeLine(cx+1.2,cy+1.2,tip.m_x+1.2,tip.m_y+1.2);
    auto needle=g.CreatePath();needle.MoveToPoint(cx-1.6*std::sin(a),cy+1.6*std::cos(a));needle.AddLineToPoint(tip);needle.AddLineToPoint(cx+1.6*std::sin(a),cy-1.6*std::cos(a));needle.CloseSubpath();
    g.SetPen(*wxTRANSPARENT_PEN);g.SetBrush(wxBrush(dark?wxColour(245,57,40):wxColour(190,35,28)));g.FillPath(needle);
    g.SetPen(wxPen(dark?wxColour(146,153,151):wxColour(98,109,107),1));g.SetBrush(g.CreateRadialGradientBrush(cx-1,cy-2,cx,cy,5,dark?wxColour(153,162,157):wxColour(239,243,240),dark?wxColour(31,37,37):wxColour(112,125,121)));g.DrawEllipse(cx-4,cy-4,8,8);
    g.SetPen(*wxTRANSPARENT_PEN);g.SetBrush(wxBrush(wxColour(225,237,223,dark?10:60)));g.DrawRoundedRectangle(8,7,w-16,14,4);
    g.SetFont(wxFontInfo(6),muted);const auto reading=target_<=-100?wxString("−∞ dBFS"):wxString::Format("%.0f dBFS",target_);double tw,th;g.GetTextExtent(reading,&tw,&th);g.DrawText(reading,w-11-tw,81);
}
}
