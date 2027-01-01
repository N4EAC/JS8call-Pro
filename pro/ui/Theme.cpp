// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Theme.h"
#include "ui/ConsoleButton.h"
#include "ui/Waterfall.h"
#include "ui/AnalogVuMeter.h"
#include "ui/InputGainKnob.h"
#include "ui/ConsoleReadout.h"
#include "ui/SlotProgress.h"
#include <wx/wx.h>
#include <wx/dataview.h>
#include <wx/itemattr.h>

namespace js8pro {
void applyWindowTheme(wxWindow& window, UiTheme theme) {
    if (dynamic_cast<Waterfall*>(&window)) return; // Spectrum colours follow the selected signal palette.
    if (auto* meter=dynamic_cast<AnalogVuMeter*>(&window)){meter->setTheme(theme);return;}
    if (auto* knob=dynamic_cast<InputGainKnob*>(&window)){knob->setTheme(theme);return;}
    // One interface font; user-sized monospaced consoles and numeric readouts retain their roles.
    if(!dynamic_cast<ConsoleReadout*>(&window)&&!dynamic_cast<SlotProgress*>(&window)&&!dynamic_cast<wxDataViewListCtrl*>(&window)){
        const auto old=window.GetFont();
        if(old.GetFamily()!=wxFONTFAMILY_TELETYPE){
            auto font=wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);font.SetPointSize(11);font.SetWeight(dynamic_cast<ConsoleButton*>(&window)||dynamic_cast<wxAnyButton*>(&window)?wxFONTWEIGHT_BOLD:old.GetWeight());
            // Cocoa recreates choice popup items when changing fonts; preserve the selected rig/device.
            auto* choice=dynamic_cast<wxChoice*>(&window);const int selection=choice?choice->GetSelection():wxNOT_FOUND;
            if(old!=font)window.SetFont(font);
            if(choice&&selection!=wxNOT_FOUND)choice->SetSelection(selection);
        }
    }
    const auto& p = palette(theme);
    if (auto* button = dynamic_cast<ConsoleButton*>(&window)) button->setTheme(theme);
    else if(auto* progress=dynamic_cast<SlotProgress*>(&window))progress->setTheme(theme);
    else if(auto* readout=dynamic_cast<ConsoleReadout*>(&window))readout->setTheme(theme);
    else if (auto* table = dynamic_cast<wxDataViewListCtrl*>(&window)) {
        table->SetBackgroundColour(colour(p.field)); table->SetForegroundColour(colour(p.text));
        table->SetAlternateRowColour(colour(p.alternate));
        table->SetHeaderAttr(wxItemAttr(colour(p.text), colour(p.surface), table->GetFont().Bold()));
    } else {
        if(auto* button=dynamic_cast<wxAnyButton*>(&window)){button->SetLabel(button->GetLabel().Upper());button->SetFont(wxFontInfo(11).Bold());}
        const bool text = dynamic_cast<wxTextCtrl*>(&window);
        window.SetBackgroundColour(colour(text ? p.field : p.surface));
        window.SetForegroundColour(colour(p.text));
    }
    for (auto* child : window.GetChildren()) applyWindowTheme(*child, theme);
    window.Refresh();
}
}
