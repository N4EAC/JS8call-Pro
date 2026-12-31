// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ConsoleFonts.h"
#include <wx/fontenum.h>
#include <wx/dcmemory.h>
#include <wx/image.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <algorithm>
namespace js8pro {
wxArrayString consoleFontFaces(const wxString& current){
    wxArrayString result;
    for(const auto* name:{"Monaco","Andale Mono","Courier New","SF Mono","DejaVu Sans Mono","Liberation Mono","Cascadia Mono","Consolas","Menlo"}){
        if(wxFontEnumerator::IsValidFacename(name)&&wxFont(wxFontInfo(12).Family(wxFONTFAMILY_TELETYPE).FaceName(name)).IsFixedWidth())result.Add(name);
    }
    if(!current.empty()&&result.Index(current)==wxNOT_FOUND&&wxFontEnumerator::IsValidFacename(current)&&wxFont(wxFontInfo(12).FaceName(current)).IsFixedWidth())result.Add(current);
    if(result.empty())result.Add(wxFont(wxFontInfo(12).Family(wxFONTFAMILY_TELETYPE)).GetFaceName());
    return result;
}
wxFont consoleFont(const std::string& face,int points){
    const auto faces=consoleFontFaces(wxString::FromUTF8(face));
    const auto requested=wxString::FromUTF8(face);
    return wxFont(wxFontInfo(points).Family(wxFONTFAMILY_TELETYPE).FaceName(faces.Index(requested)!=wxNOT_FOUND?requested:faces[0]));
}
wxChoice* consoleFontChooser(wxWindow* parent,wxBoxSizer* layout,const std::string& face){
    auto* title=new wxStaticText(parent,wxID_ANY,"Monospaced console typeface");layout->Add(title,0,wxBOTTOM,parent->FromDIP(5));
    const auto faces=consoleFontFaces(wxString::FromUTF8(face));
    auto* choice=new wxChoice(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,faces);
    choice->SetSelection(std::max(0,faces.Index(consoleFont(face,12).GetFaceName())));layout->Add(choice,0,wxEXPAND|wxBOTTOM,parent->FromDIP(8));
    auto* preview=new wxTextCtrl(parent,wxID_ANY,"[12:34:56] N0CALL: K1ABC HELLO\n0123456789  CQ  HB  SNR?  +12 dB  ♢",wxDefaultPosition,parent->FromDIP(wxSize(340,60)),wxTE_READONLY|wxTE_MULTILINE);
    preview->SetFont(consoleFont(choice->GetStringSelection().ToStdString(),12));layout->Add(preview,0,wxEXPAND|wxBOTTOM,parent->FromDIP(12));
    choice->Bind(wxEVT_CHOICE,[choice,preview](wxCommandEvent&){preview->SetFont(consoleFont(choice->GetStringSelection().ToStdString(),12));preview->Refresh();});
    return choice;
}
bool saveFontOptions(const wxString& path){
    const auto faces=consoleFontFaces();const unsigned count=std::min<unsigned>(faces.size(),5);
    wxBitmap bitmap(1100,80+count*118,32);wxMemoryDC dc(bitmap);
    dc.SetBackground(wxBrush(wxColour(19,24,32)));dc.Clear();dc.SetTextForeground(wxColour(235,241,248));
    dc.SetFont(wxFontInfo(18).Bold());dc.DrawText("JS8CALL PRO · MONOSPACED FONT OPTIONS",30,20);
    for(unsigned i=0;i<count;++i){
        const int y=75+i*118;dc.SetTextForeground(wxColour(111,191,248));dc.SetFont(wxFontInfo(11).Bold());
        dc.DrawText(wxString::Format("%u · ",i+1)+faces[i],30,y);dc.SetTextForeground(wxColour(235,241,248));
        dc.SetFont(consoleFont(faces[i].ToStdString(),16));
        dc.DrawText("[12:34:56] N0CALL: K1ABC HELLO FROM JS8CALL PRO",30,y+27);
        dc.DrawText("0123456789   CQ   HB   SNR?   +12 dB   ♢",30,y+57);
        dc.SetPen(wxPen(wxColour(55,68,84)));dc.DrawLine(30,y+103,1070,y+103);
    }
    dc.SelectObject(wxNullBitmap);return bitmap.ConvertToImage().SaveFile(path,wxBITMAP_TYPE_PNG);
}
}
