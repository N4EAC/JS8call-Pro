// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ConsoleReadout.h"
#include "ui/Theme.h"
#include <wx/dcbuffer.h>
namespace js8pro {
ConsoleReadout::ConsoleReadout(wxWindow* parent,const wxString& text,const wxSize& size,bool clock)
    :wxControl(parent,wxID_ANY,wxDefaultPosition,parent->FromDIP(size),wxBORDER_NONE) {
    SetMinSize(parent->FromDIP(size));SetLabel(text);SetBackgroundStyle(wxBG_STYLE_PAINT);
    auto font=wxFontInfo(clock?14:12).Bold();if(clock)font.Family(wxFONTFAMILY_TELETYPE);SetFont(font);
    Bind(wxEVT_PAINT,&ConsoleReadout::paint,this);
}
void ConsoleReadout::ChangeValue(const wxString& value) { if(GetLabel()!=value){SetLabel(value);Refresh();} }
void ConsoleReadout::setState(ReadoutState state) { if(state_!=state){state_=state;Refresh();} }
void ConsoleReadout::paint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);const auto& p=palette(theme_);
    dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));dc.Clear();
    auto rect=GetClientRect();rect.Deflate(1);
    dc.SetBrush(wxBrush(colour(p.field)));dc.SetPen(wxPen(colour(p.border)));dc.DrawRoundedRectangle(rect,FromDIP(4));
    wxColour ink=colour(p.text);
    const bool dark=theme_!=UiTheme::Light;
    if(state_==ReadoutState::Transmit)ink=dark?wxColour(255,115,124):wxColour(173,27,40);
    if(state_==ReadoutState::Receive)ink=dark?wxColour(102,222,158):wxColour(20,115,64);
    if(state_==ReadoutState::Queued)ink=dark?wxColour(112,181,255):wxColour(25,90,180);
    dc.SetFont(GetFont());dc.SetTextForeground(ink);
    const auto text=wxControl::Ellipsize(GetLabel(),dc,wxELLIPSIZE_END,rect.width-FromDIP(12));
    const auto extent=dc.GetTextExtent(text);
    dc.DrawText(text,rect.x+(rect.width-extent.x)/2,rect.y+(rect.height-extent.y)/2);
}
}
