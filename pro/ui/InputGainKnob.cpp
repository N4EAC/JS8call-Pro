// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/InputGainKnob.h"
#include "ui/Theme.h"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <algorithm>
#include <cmath>
#include <memory>
namespace js8pro {
InputGainKnob::InputGainKnob(wxWindow* parent,int value,std::function<void(int)> changed,bool transmit)
    :wxControl(parent,wxID_ANY,wxDefaultPosition,parent->FromDIP(wxSize(83,74)),wxBORDER_NONE),changed_(std::move(changed)),transmit_(transmit) {
    if(transmit_){minimum_=-60;maximum_=0;reset_=-12;}
    SetMinSize(FromDIP(wxSize(83,74)));SetMaxSize(FromDIP(wxSize(83,74)));SetBackgroundStyle(wxBG_STYLE_PAINT);setTheme(theme_);setValue(value);tooltip();
    Bind(wxEVT_PAINT,&InputGainKnob::paint,this);
    Bind(wxEVT_LEFT_DOWN,[this](wxMouseEvent& e){SetFocus();dragging_=true;dragY_=e.GetY();dragValue_=value_;CaptureMouse();});
    Bind(wxEVT_MOTION,[this](wxMouseEvent& e){if(dragging_)setValue(dragValue_+(dragY_-e.GetY())/FromDIP(2),true);});
    Bind(wxEVT_LEFT_UP,[this](wxMouseEvent&){dragging_=false;if(HasCapture())ReleaseMouse();});
    Bind(wxEVT_MOUSE_CAPTURE_LOST,[this](wxMouseCaptureLostEvent&){dragging_=false;});
    Bind(wxEVT_LEFT_DCLICK,[this](wxMouseEvent&){setValue(reset_,true);});
    Bind(wxEVT_MOUSEWHEEL,[this](wxMouseEvent& e){setValue(value_+(e.GetWheelRotation()>0?1:-1),true);});
    Bind(wxEVT_KEY_DOWN,[this](wxKeyEvent& e){
        switch(e.GetKeyCode()) {
        case WXK_UP:case WXK_RIGHT:setValue(value_+1,true);break;
        case WXK_DOWN:case WXK_LEFT:setValue(value_-1,true);break;
        case WXK_HOME:setValue(reset_,true);break;
        default:e.Skip();
        }
    });
    Bind(wxEVT_SET_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
    Bind(wxEVT_KILL_FOCUS,[this](wxFocusEvent& e){Refresh();e.Skip();});
}
void InputGainKnob::setValue(int value,bool notify) {
    value=std::clamp(value,minimum_,maximum_);if(value==value_)return;value_=value;Refresh();if(notify&&changed_)changed_(value_);
}
void InputGainKnob::tooltip(){
    SetName(transmit_?(tuning_?"Tune output level":"Transmit output level"):"Input gain");
    SetToolTip(transmit_?"Output level: −60 to 0 dBFS. Controls TX normally, and the independent tune level during TUNE. Drag, scroll or use arrow keys. Home/double-click resets to −12 dBFS. Saved automatically.":"RX software gain: −24 to +24 dB. Drag, scroll or use arrow keys. Home/double-click resets to 0 dB. Saved automatically.");
}
void InputGainKnob::setTuning(bool value){if(tuning_==value)return;tuning_=value;tooltip();Refresh();}
void InputGainKnob::setTheme(UiTheme theme){
    theme_=theme;const auto& p=palette(theme);
    SetBackgroundColour(colour(p.surface));SetForegroundColour(colour(p.text));Refresh(false);
}
void InputGainKnob::paint(wxPaintEvent&) {
    const bool dark=theme_==UiTheme::Dark;
    const auto accent=transmit_?(dark?wxColour(244,100,94):wxColour(174,39,37)):(dark?wxColour(78,174,236):wxColour(22,102,163));
    wxAutoBufferedPaintDC dc(this);dc.SetBackground(wxBrush(GetBackgroundColour()));dc.Clear();
    auto graphics=std::unique_ptr<wxGraphicsContext>(wxGraphicsContext::Create(dc));if(!graphics)return;auto& g=*graphics;
    const double cx=GetClientSize().x/2.0,cy=FromDIP(30),r=FromDIP(21);
    const auto angle=[this](double db){return (135+(db-minimum_)/(maximum_-minimum_)*270)*3.14159265358979323846/180;};
    for(int db=minimum_;db<=maximum_;db+=transmit_?10:4) {
        const double a=angle(db);g.SetPen(wxPen(db<=value_?accent:(dark?wxColour(104,120,140):wxColour(109,123,140)),FromDIP(2)));
        g.StrokeLine(cx+(r+FromDIP(5))*std::cos(a),cy+(r+FromDIP(5))*std::sin(a),cx+(r+FromDIP(8))*std::cos(a),cy+(r+FromDIP(8))*std::sin(a));
    }
    g.SetPen(wxPen(dark?wxColour(9,12,18):wxColour(92,107,125),FromDIP(2)));g.SetBrush(g.CreateLinearGradientBrush(cx-r,cy-r,cx+r,cy+r,dark?wxColour(111,122,138):wxColour(242,246,250),dark?wxColour(29,36,47):wxColour(123,136,152)));g.DrawEllipse(cx-r,cy-r,2*r,2*r);
    g.SetPen(wxPen(dark?wxColour(139,151,168):wxColour(106,121,140),1));g.SetBrush(g.CreateLinearGradientBrush(cx,cy-r,cx,cy+r,dark?wxColour(60,71,87):wxColour(248,250,252),dark?wxColour(27,33,43):wxColour(190,200,212)));g.DrawEllipse(cx-r+FromDIP(3),cy-r+FromDIP(3),2*r-FromDIP(6),2*r-FromDIP(6));
    const double a=angle(value_);g.SetPen(wxPen(dark?wxColour(217,239,255):wxColour(31,55,77),FromDIP(3)));g.StrokeLine(cx+FromDIP(13)*std::cos(a),cy+FromDIP(13)*std::sin(a),cx+(r-FromDIP(5))*std::cos(a),cy+(r-FromDIP(5))*std::sin(a));
    if(HasFocus()){g.SetPen(wxPen(dark?wxColour(105,190,249):wxColour(22,102,163),1));g.SetBrush(*wxTRANSPARENT_BRUSH);g.DrawEllipse(cx-r-FromDIP(2),cy-r-FromDIP(2),2*r+FromDIP(4),2*r+FromDIP(4));}
    g.SetFont(wxFontInfo(8).Bold(),GetForegroundColour());double w,h;const auto text=wxString::Format("%s %+d dB",transmit_?(tuning_?"TUNE":"TX"):"RX",value_);g.GetTextExtent(text,&w,&h);g.DrawText(text,cx-w/2,FromDIP(61));
}
}
