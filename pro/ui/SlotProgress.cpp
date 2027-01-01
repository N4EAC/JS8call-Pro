// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/SlotProgress.h"
#include "ui/Theme.h"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <algorithm>
namespace js8pro {
SlotProgress::SlotProgress(wxWindow* parent):wxControl(parent,wxID_ANY,wxDefaultPosition,parent->FromDIP(wxSize(210,24)),wxBORDER_NONE){
    SetBackgroundStyle(wxBG_STYLE_PAINT);SetFont(wxFontInfo(10).Bold());SetName("JS8 time slot progress");SetLabel("IDLE 0 / 15 s");SetToolTip("Selected JS8 slot: drift-adjusted UTC elapsed / period. Runs during RX or actual TX; resets when stopped. MULTI retains the selected speed’s slot.");Bind(wxEVT_PAINT,&SlotProgress::paint,this);
}
void SlotProgress::update(SlotTiming timing,ReadoutState state,Speed speed){if(timing==timing_&&state==state_&&speed==speed_)return;timing_=timing;state_=state;speed_=speed;const char* name=state==ReadoutState::Transmit?"TX":state==ReadoutState::Receive?"RX":state==ReadoutState::Queued?"QUEUED":"IDLE";const auto label=wxString::Format("%s %d / %d s",name,timing.elapsedMs/1000,timing.periodMs/1000);if(label!=GetLabel())SetLabel(label);Refresh(false);}
void SlotProgress::paint(wxPaintEvent&){wxAutoBufferedPaintDC dc(this);const auto& p=palette(theme_);dc.SetBackground(wxBrush(colour(p.surface)));dc.Clear();const auto r=GetClientRect();if(r.width<20||r.height<12)return;const bool dark=theme_!=UiTheme::Light;wxColour accent=colour(p.secondary);if(state_==ReadoutState::Receive)accent=dark?wxColour(102,222,158):wxColour(20,115,64);else if(state_==ReadoutState::Transmit)accent=dark?wxColour(255,115,124):wxColour(173,27,40);else if(state_==ReadoutState::Queued)accent=dark?wxColour(112,181,255):wxColour(25,90,180);
    const int inset=FromDIP(7),trackHeight=FromDIP(4),trackY=r.height-trackHeight-FromDIP(2);const int width=std::max(1,r.width-2*inset);const double fill=width*timing_.elapsedMs/double(timing_.periodMs);
    if(auto* g=wxGraphicsContext::Create(dc)){g->SetPen(*wxTRANSPARENT_PEN);g->SetBrush(wxBrush(colour(p.border)));g->DrawRoundedRectangle(inset,trackY,width,trackHeight,trackHeight/2.0);if(fill>0){g->SetBrush(wxBrush(accent));g->DrawRoundedRectangle(inset,trackY,std::max(double(trackHeight),fill),trackHeight,trackHeight/2.0);}delete g;}
    dc.SetFont(GetFont());dc.SetTextForeground(accent);const char* name=state_==ReadoutState::Transmit?"TX":state_==ReadoutState::Receive?"RX":state_==ReadoutState::Queued?"QUEUED":"IDLE";const auto text=wxString::Format("%s %02d / %02d s",name,timing_.elapsedMs/1000,timing_.periodMs/1000);const auto extent=dc.GetTextExtent(text);dc.DrawText(text,inset,std::max(0,(trackY-extent.y)/2));dc.SetTextForeground(colour(p.secondary));dc.SetFont(wxFontInfo(8));const auto speed=wxString::FromUTF8(mode(speed_).name).Upper();const auto size=dc.GetTextExtent(speed);if(width>extent.x+size.x+FromDIP(12))dc.DrawText(speed,r.width-inset-size.x,std::max(0,(trackY-size.y)/2));
}
}
