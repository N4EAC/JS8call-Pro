// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ConsoleButton.h"
#include "ui/Theme.h"
#include <wx/dcbuffer.h>
#include <wx/settings.h>
#include <wx/dcmemory.h>
#include <cmath>
#include <algorithm>

namespace js8pro {
ConsoleButton::ConsoleButton(wxWindow* parent, const wxString& text, ButtonTone tone)
    : wxControl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE), tone_(tone) {
    SetLabel(text); SetName(text); SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetFont(wxFontInfo(11).Bold()); SetMinSize(GetBestSize());
    Bind(wxEVT_PAINT, &ConsoleButton::paint, this);
    Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent&) { hovered_ = true; Refresh(); });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { hovered_ = false; Refresh(); });
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) {
        if (!IsEnabled()) return;
        SetFocus(); pressed_ = true; CaptureMouse(); Refresh();
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) {
        const bool activate = pressed_ && GetClientRect().Contains(e.GetPosition());
        pressed_ = false; if (HasCapture()) ReleaseMouse(); Refresh();
        if (activate) click();
    });
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) { pressed_ = false; Refresh(); });
    Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent& e) { Refresh(); e.Skip(); });
    Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) { pressed_ = false; Refresh(); e.Skip(); });
    Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
        if (e.GetKeyCode() == WXK_SPACE) { pressed_ = true; Refresh(); }
        else if (e.GetKeyCode() == WXK_RETURN || e.GetKeyCode() == WXK_NUMPAD_ENTER) click();
        else e.Skip();
    });
    Bind(wxEVT_KEY_UP, [this](wxKeyEvent& e) {
        if (e.GetKeyCode() == WXK_SPACE && pressed_) { pressed_ = false; Refresh(); click(); }
        else e.Skip();
    });
}
bool ConsoleButton::Enable(bool enable) {
    const bool changed = wxControl::Enable(enable); Refresh(); return changed;
}
void ConsoleButton::SetLabel(const wxString& text) { wxControl::SetLabel(text.Upper());Refresh(); }
wxSize ConsoleButton::DoGetBestSize() const {
    int width = 0, height = 0; GetTextExtent(GetLabel(), &width, &height);
    return {std::max(FromDIP(80), width + FromDIP(22)), std::max(FromDIP(34), height + FromDIP(12))};
}
void ConsoleButton::measureInk(const wxString& label) {
    const auto font=GetFont().GetNativeFontInfoDesc();const double scale=GetContentScaleFactor();
    if(label==measuredLabel_&&font==measuredFont_&&scale==measuredScale_)return;
    measuredLabel_=label;measuredFont_=font;measuredScale_=scale;
    int w=0,h=0;GetTextExtent(label,&w,&h);ink_={0,0,w,h};
    wxBitmap bitmap;bitmap.CreateWithDIPSize(wxSize(w+16,h+16),scale,32);
    {wxMemoryDC measure(bitmap);measure.SetBackground(*wxBLACK_BRUSH);measure.Clear();measure.SetTextForeground(*wxWHITE);measure.SetFont(GetFont());measure.DrawText(label,8,8);}
    const auto image=bitmap.ConvertToImage();int left=image.GetWidth(),top=image.GetHeight(),right=-1,bottom=-1;
    for(int y=0;y<image.GetHeight();++y)for(int x=0;x<image.GetWidth();++x)if(image.GetRed(x,y)>96){left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);}
    if(right>=left)ink_={int(std::lround(left/scale))-8,int(std::lround(top/scale))-8,int(std::lround((right-left+1)/scale)),int(std::lround((bottom-top+1)/scale))};
}
void ConsoleButton::click() {
    if (!IsEnabled()) return;
    wxCommandEvent event(wxEVT_BUTTON, GetId()); event.SetEventObject(this); ProcessWindowEvent(event);
}
void ConsoleButton::paint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    draw(dc,HasFocus());
}
void ConsoleButton::draw(wxDC& dc,bool focused) {
    dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour())); dc.Clear();
    const auto& p = palette(theme_);
    wxColour top = colour(p.buttonTop), bottom = colour(p.buttonBottom), border = colour(p.border), text = colour(p.text);
    if (tone_ == ButtonTone::Primary) {
        top = colour(p.primaryTop); bottom = colour(p.primaryBottom); text = *wxWHITE;
    } else if (tone_ == ButtonTone::Danger) {
        top = colour(p.dangerTop); bottom = colour(p.dangerBottom); text = *wxWHITE;
    }
    if (!IsEnabled()) {
        top = colour(p.surface); bottom = colour(p.surface);
        text = colour(p.disabled);
    } else if (pressed_) { std::swap(top, bottom); }
    else if (hovered_) { top = top.ChangeLightness(103); bottom = bottom.ChangeLightness(103); }
    auto rect = GetClientRect(); rect.Deflate(1);
    dc.GradientFillLinear(rect, top, bottom, wxSOUTH);
    dc.SetPen(wxPen(border)); dc.SetBrush(*wxTRANSPARENT_BRUSH); dc.DrawRoundedRectangle(rect, FromDIP(3));
    dc.SetFont(GetFont()); dc.SetTextForeground(text);
    auto label=GetLabel();const bool dropdown=label.EndsWith(" ▾");if(dropdown)label.RemoveLast(2);
    const bool halt=label.StartsWith("■  ");if(halt)label=label.Mid(3);
    measureInk(label);
    // Center the rendered capital glyphs, independently of font leading/descent and adornments.
    dc.DrawText(label,rect.x+(rect.width-ink_.width)/2-ink_.x,rect.y+(rect.height-ink_.height)/2-ink_.y);
    if(dropdown){const int x=rect.GetRight()-FromDIP(9),y=rect.y+rect.height/2;wxPoint points[]={{x-3,y-1},{x+3,y-1},{x,y+2}};dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(text));dc.DrawPolygon(3,points);}
    if(halt){dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(text));dc.DrawRectangle(rect.x+FromDIP(8),rect.y+(rect.height-FromDIP(4))/2,FromDIP(4),FromDIP(4));}
    if(indicator_) {
        dc.SetPen(wxPen(indicatorActive_?wxColour(255,168,173):colour(p.border)));
        dc.SetBrush(wxBrush(indicatorActive_?wxColour(255,35,50):wxColour(70,73,82)));
        dc.DrawCircle(rect.x+FromDIP(6),rect.y+rect.height/2,FromDIP(2));
    }
    if (focused && IsEnabled()) {
        // Indicator and adornment brushes are solid; focus must only outline.
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        rect.Deflate(FromDIP(3)); dc.SetPen(wxPen(text, 1, wxPENSTYLE_DOT)); dc.DrawRectangle(rect);
    }
}
}
