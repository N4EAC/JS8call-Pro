#include <wx/display.h>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Version.h"
#include "core/WaterfallControls.h"
#include "core/HelpReferences.h"
#include "ui/MainFrame.h"
#include "ui/SettingsDialog.h"
#include "ui/Waterfall.h"
#include "ui/AnalogVuMeter.h"
#include "ui/InputGainKnob.h"
#include "ui/ConsoleFonts.h"
#include "ui/ConsoleReadout.h"
#include "ui/SlotProgress.h"
#include "ui/MessagingDialogs.h"
#include "ui/Branding.h"
#include "ui/BlockCaret.h"
#include "ui/Capture.h"
#include "ui/ConsoleButton.h"
#include "core/Frequency.h"
#include "core/Profiles.h"
#include "core/UserProfiles.h"
#include "core/PanelLayout.h"
#include "core/ReceiveView.h"
#include "import/OriginalImport.h"
#include "audio/Permission.h"
#include "core/Keyboard.h"
#include "session/Session.h"
#include <wx/weakref.h>
#include <wx/tglbtn.h>
#include <wx/dcmemory.h>
#include <wx/wrapsizer.h>
#include <wx/scrolwin.h>
#include <wx/fileconf.h>
#include <wx/sstream.h>
#include <fstream>
#include <wx/sound.h>
#include <wx/listbox.h>
#include "ui/Theme.h"
#include "tci/TciClient.h"

#include <wx/wx.h>
#include <wx/config.h>
#include <wx/dataview.h>
#include <wx/spinctrl.h>
#include <wx/splitter.h>
#include <wx/aboutdlg.h>
#include <wx/datetime.h>
#include <wx/tooltip.h>
#include <wx/statline.h>
#include <wx/spinbutt.h>
#include <wx/itemattr.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <algorithm>
#include <thread>
#include <chrono>
#include <sstream>
#include <wx/textdlg.h>
#include <wx/numdlg.h>
#include <wx/notifmsg.h>
#include <wx/choicdlg.h>
#include <wx/dir.h>

namespace js8pro {
namespace {
enum Id {
    Frequency = wxID_HIGHEST + 100, Offset, DeselectStation, BandPane, CallsPane, WaterfallPane,
    FrequencyPane, WaterfallControls, TimingControls, Statusbar, Fullscreen, LockCallsWidth,
    ClearBand, ClearCalls, ClearRx, ClearAll, FocusReply, FocusRx, FocusBand,
    FocusCalls, ModeNormal, ModeFast, ModeTurbo, ModeSlow, ModeUltra, Halt, ResetFrames,
    Tooltips, Copyright, Inbox, BandColumns, CallColumns, MonitorRx, Transmitter,
    ReplayAudio, MultiDecode, EnhancedRx, LightTheme, DarkTheme, GrayTheme, ConsoleFonts, ConnectRig, DisconnectRig, TuneRig, MessageAuto, MessageHb, MessageAck, RepeatCq, PendingMessages, SavedEditor, LogDirectory, ViewLogbook, HeartbeatNow, CqNow, ReportingSpot, ShowHeartbeats, SortBand, SortCalls, EraseAllLog, EraseQsoLog, WaterfallDisplay, UpstreamReleases, Configurations, SaveAudio, BandHopping, HoppingEnabled, ImportOriginal, Shortcuts, AddStation, UserProfiles, ReportIssue, CheckUpdates, WeatherBulletin, GhostNetHelp, WeatherHelp
};
wxPanel* surface(wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    panel->SetBackgroundColour(wxColour(242, 243, 245));
    panel->SetForegroundColour(wxColour(28, 33, 40));
    return panel;
}
wxStaticText* label(wxWindow* parent, const wxString& text) {
    return new wxStaticText(parent, wxID_ANY, text);
}
ConsoleButton* button(wxWindow* parent, wxSizer* row, const wxString& text,
                 std::function<void()> action = {}, const wxString& tip = {}, ButtonTone tone = ButtonTone::Neutral) {
    auto* result = new ConsoleButton(parent, text, tone);
    if (!tip.empty()) result->SetToolTip(tip);
    if (action) result->Bind(wxEVT_BUTTON, [action](wxCommandEvent&) { action(); });
    else result->Enable(false);
    if(dynamic_cast<wxGridSizer*>(row)){result->SetMinSize(parent->FromDIP(wxSize(80,34)));row->Add(result,0,wxEXPAND);}
    else row->Add(result, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, parent->FromDIP(5));
    return result;
}
void fitTable(wxDataViewListCtrl* table,unsigned expanding){
    if(!table||!table->GetColumnCount())return;wxClientDC dc(table);dc.SetFont(table->GetFont());int total=table->FromDIP(4),rowHeight=table->FromDIP(24);std::vector<int> widths(table->GetColumnCount());
    for(unsigned column=0;column<table->GetColumnCount();++column){if(table->GetColumn(column)->IsHidden())continue;dc.SetFont(table->GetFont().Bold());int width=dc.GetTextExtent(table->GetColumn(column)->GetTitle()).x;dc.SetFont(table->GetFont());for(int row=0;row<table->GetItemCount();++row){int w=0,h=0;dc.GetMultiLineTextExtent(table->GetTextValue(row,column),&w,&h);width=std::max(width,w);rowHeight=std::max(rowHeight,h+table->FromDIP(10));}widths[column]=width+table->FromDIP(18);total+=widths[column];}
    if(expanding<widths.size()&&!table->GetColumn(expanding)->IsHidden())widths[expanding]+=std::max(0,table->GetClientSize().x-total);
    for(unsigned i=0;i<widths.size();++i)if(widths[i]>0&&table->GetColumn(i)->GetWidth()!=widths[i])table->GetColumn(i)->SetWidth(widths[i]);table->SetRowHeight(rowHeight);
}
class ActivityStore final:public wxDataViewListStore {
public:
    UiPreferences prefs;
    bool GetAttrByRow(unsigned row,unsigned,wxDataViewItemAttr& attr) const override{if(row>=m_data.size())return false;const auto kind=m_data[row]->GetData();if(!kind)return false;attr.SetColour(colour(highlightColor(prefs,kind-1)));attr.SetBold(true);return true;}
};
// Cocoa's native text cells can retain their system font despite SetFont on
// the view. Draw activity text using the selected console font on every port.
class ConsoleTextRenderer final:public wxDataViewCustomRenderer {
    wxDataViewListCtrl* table_;wxString value_;
public:
    explicit ConsoleTextRenderer(wxDataViewListCtrl* table):wxDataViewCustomRenderer("string",wxDATAVIEW_CELL_INERT,wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL),table_(table){}
    bool SetValue(const wxVariant& value)override{value_=value.GetString();return true;}
    bool GetValue(wxVariant& value)const override{value=value_;return true;}
    wxSize GetSize()const override{wxClientDC dc(table_);dc.SetFont(table_->GetFont());return dc.GetTextExtent(value_);}
    bool Render(wxRect rect,wxDC* dc,int state)override{
        auto font=table_->GetFont();if(GetAttr().GetBold())font.MakeBold();dc->SetFont(font);
        dc->SetTextForeground(GetAttr().HasColour()?GetAttr().GetColour():table_->GetForegroundColour());
        RenderText(value_,0,rect,dc,state);return true;
    }
};
wxDataViewListCtrl* table(wxWindow* parent, std::initializer_list<wxString> titles) {
    auto* result = new wxDataViewListCtrl(parent, wxID_ANY, wxDefaultPosition,
        wxDefaultSize, wxDV_ROW_LINES | wxDV_VERT_RULES | wxDV_SINGLE);
    auto* store=new ActivityStore;result->AssociateModel(store);store->DecRef();
    for (const auto& title : titles) {
        const int width = title == "Message(s)" ? 260 : (title == "Callsigns" ? 140 :
            (title == "Time Delta" ? 86 : (title == "Grid" ? 80 : 63)));
        result->AppendColumn(new wxDataViewColumn(title,new ConsoleTextRenderer(result),result->GetColumnCount(),parent->FromDIP(width),wxALIGN_LEFT,wxDATAVIEW_COL_RESIZABLE),"string");
    }
    result->SetMinSize(wxSize(1, 1));
    result->SetFont(wxFontInfo(11).Family(wxFONTFAMILY_TELETYPE));
    result->SetBackgroundColour(*wxWHITE); result->SetForegroundColour(wxColour(28, 33, 40));
    result->SetAlternateRowColour(wxColour(246, 248, 250));
    result->SetRowHeight(parent->FromDIP(24));
    result->SetHeaderAttr(wxItemAttr(wxColour(29, 35, 43), wxColour(232, 235, 239), parent->GetFont().Bold()));
    const unsigned expanding = titles.begin()->StartsWith("Call") ? 0 : static_cast<unsigned>(titles.size() - 1);
    result->Bind(wxEVT_SIZE, [result, expanding](wxSizeEvent& e) { result->CallAfter([result,expanding]{fitTable(result,expanding);}); e.Skip(); });
    return result;
}
}

MainFrame::MainFrame(bool smokeTest,const wxString& profileRoot,const wxString& configuration,std::function<void(wxString)> switchProfile,const wxString& baseRoot,std::function<void(wxString)> switchRig,const wxString& usersRoot,std::function<void(wxString,wxString)> switchUserRadio)
    : wxFrame(nullptr, wxID_ANY, JS8PRO_TITLE), smokeTest_(smokeTest),profileRoot_(profileRoot),configuration_(configuration),baseRoot_(baseRoot),usersRoot_(usersRoot),switchUserRadio_(std::move(switchUserRadio)),switchRig_(std::move(switchRig)),switchProfile_(std::move(switchProfile)) {
    if(!configuration.empty())SetTitle(wxString(JS8PRO_TITLE)+" — "+configuration);
    SetFont(wxFontInfo(11));
    SetBackgroundColour(wxColour(242, 243, 245));
    SetForegroundColour(wxColour(28, 33, 40));
    SetClientSize(FromDIP(wxSize(1340, 810)));
    SetMinSize(FromDIP(wxSize(1160, 720)));
    const wxFileName executable(wxStandardPaths::Get().GetExecutablePath());
    for (const auto& path : std::vector<wxString>{
        wxStandardPaths::Get().GetResourcesDir()+"/js8call-pro.png",
        executable.GetPath()+"/assets/js8call-pro.png",
        executable.GetPath()+"/../share/js8call-pro/js8call-pro.png"}) {
        if (!wxFileExists(path)) continue;
        wxIcon icon; icon.CopyFromBitmap(wxBitmap(path,wxBITMAP_TYPE_PNG)); SetIcon(icon); setApplicationIcon(path); break;
    }
    if (!smokeTest_) { loadSettings(); engine_.openMessageStore((profileRoot_.empty()?wxStandardPaths::Get().GetUserDataDir():profileRoot_).ToStdString(wxConvUTF8)); }
    try {frequencies_=frequenciesForRegion(withGhostNetPresets(frequencyPresets(preferences_.frequencies)),preferences_.region);}catch(...){preferences_.frequencies.clear();frequencies_=frequenciesForRegion(withGhostNetPresets(frequencyPresets()),preferences_.region);}
    refreshContacts();
    activityBand_=bandForFrequency(station_.state().requestedDialHz);
    if(!smokeTest_){for(const auto& a:importedActivity(profileRoot_.ToStdString())){const auto band=bandForFrequency(a.dialHz);if(band==activityBand_)callActivity_[a.from]=a;else bandCache_[band].second[a.from]=a;}importedTranscript_=importedReceiveText(profileRoot_.ToStdString());}
    if(!smokeTest_)sessionLoad();startupTxPending_=preferences_.txOnConnect;lastMonitoredDial_=station_.state().requestedDialHz;
    engine_.configureMessaging(initialMessaging_);
    if(!smokeTest_)api_.configure(apiSettings_);
    buildMenus();
    CreateStatusBar(7);
    const int widths[] = {-1, -1, -1, -1, -2, -1,FromDIP(210)}; GetStatusBar()->SetStatusWidths(7, widths);
    slotProgress_=new SlotProgress(GetStatusBar());const auto positionSlot=[this]{wxRect r;if(GetStatusBar()->GetFieldRect(6,r)){r.Deflate(1);slotProgress_->SetSize(r);}};GetStatusBar()->Bind(wxEVT_SIZE,[positionSlot](wxSizeEvent& event){positionSlot();event.Skip();});CallAfter(positionSlot);
    GetStatusBar()->SetBackgroundColour(wxColour(239, 241, 244));
    GetStatusBar()->SetMinHeight(FromDIP(26));
    GetStatusBar()->SetBackgroundStyle(wxBG_STYLE_PAINT);
    GetStatusBar()->Bind(wxEVT_PAINT,[this](wxPaintEvent&) {
        auto* status = GetStatusBar(); const auto& p = palette(preferences_.theme);
        wxBufferedPaintDC dc(status); dc.SetBackground(wxBrush(colour(p.surface))); dc.Clear();
        dc.SetFont(status->GetFont()); dc.SetTextForeground(colour(p.text)); dc.SetPen(wxPen(colour(p.border)));
        for (int i=0;i<status->GetFieldsCount();++i) {
            wxRect rect; if (!status->GetFieldRect(i,rect)) continue;
            dc.SetClippingRegion(rect);
            const auto text = wxControl::Ellipsize(status->GetStatusText(i),dc,wxELLIPSIZE_END,std::max(1,rect.width-FromDIP(12)));
            dc.DrawText(text,rect.x+FromDIP(6),rect.y+(rect.height-dc.GetTextExtent(text).y)/2);
            dc.DestroyClippingRegion();
            if (i) dc.DrawLine(rect.x-FromDIP(2),FromDIP(5),rect.x-FromDIP(2),status->GetClientSize().y-FromDIP(5));
        }
    });
    SetStatusText("Ready · RX stopped", 0); SetStatusText("CAT: disconnected", 1);
    SetStatusText("Audio: stopped", 2); SetStatusText("Mode: Normal", 3);
    SetStatusText("Input: — dB", 4); SetStatusText("JS8 MODEM READY", 5);
    root_ = surface(this);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    frequencyPane_ = buildFrequency(root_);
    layout->Add(frequencyPane_, 0, wxEXPAND | wxALL, FromDIP(8));
    layout->Add(new wxStaticLine(root_), 0, wxEXPAND);
    layout->Add(buildOperatingControls(root_), 0, wxEXPAND | wxALL, FromDIP(8));
    activitiesPane_ = buildActivities(root_);
    layout->Add(activitiesPane_,1,wxEXPAND|wxLEFT|wxRIGHT,FromDIP(8));
    root_->SetSizer(layout);
    root_->Bind(wxEVT_SIZE,[this](wxSizeEvent& e){schedulePanelFit();e.Skip();});
    auto* frameLayout = new wxBoxSizer(wxVERTICAL); frameLayout->Add(root_, 1, wxEXPAND); SetSizer(frameLayout);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { tick(); },timer_.GetId()); timer_.Start(100);
    Bind(wxEVT_TIMER,[this](wxTimerEvent&){if(receiveReveal_.advance())renderTranscript();},receivePrinterTimer_.GetId());receivePrinterTimer_.Start(receiveCharacterIntervalMs);
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
        engine_.noteUserActivity();
        auto* focus=wxWindow::FindFocus();const int key=e.GetKeyCode();KeyInput input;input.character=key==WXK_RETURN||key==WXK_NUMPAD_ENTER?13:key==WXK_ESCAPE?27:key==WXK_ADD?'+':key==WXK_SUBTRACT?'-':key;input.function=key>=WXK_F1&&key<=WXK_F12?key-WXK_F1+1:0;input.control=e.ControlDown()||e.CmdDown();input.alt=e.AltDown();input.shift=e.ShiftDown();input.composer=focus==composer_;input.editable=composer_->IsEditable();input.waterfall=focus&&(focus==waterfallPane_||waterfallPane_->IsDescendant(focus));
        const auto action=keyAction(input);int menu=0;switch(action){case KeyAction::Halt:apply({Operation::Halt});return;case KeyAction::Send:if(!engine_.status().framesRemaining&&!station_.state().draft.empty())apply({Operation::Send});return;case KeyAction::NudgeDown:case KeyAction::NudgeUp:apply({Operation::SetOffset,station_.state().offsetHz+(action==KeyAction::NudgeDown?-1:1)});return;case KeyAction::FontUp:case KeyAction::FontDown:changeFont(focus==receive_?0:focus==composer_?1:2,action==KeyAction::FontUp?1:-1);return;
        case KeyAction::Settings:menu=wxID_PREFERENCES;break;case KeyAction::Frequency:menu=FrequencyPane;break;case KeyAction::Waterfall:menu=WaterfallPane;break;case KeyAction::WaterfallControls:menu=WaterfallControls;break;case KeyAction::Log:menu=wxID_ADD;break;case KeyAction::Band:menu=BandPane;break;case KeyAction::Calls:menu=CallsPane;break;case KeyAction::Fullscreen:menu=Fullscreen;break;case KeyAction::FocusReply:menu=FocusReply;break;case KeyAction::FocusReceive:menu=FocusRx;break;case KeyAction::FocusBand:menu=FocusBand;break;case KeyAction::FocusCalls:menu=FocusCalls;break;case KeyAction::Help:menu=Shortcuts;break;case KeyAction::None:break;}
        if(menu){keyboardCommand(menu);return;}
        e.Skip();
    });
    const auto rememberGeometry=[this]{if(layoutReady_&&!IsMaximized()&&!IsIconized()){normalPosition_=GetPosition();normalClientSize_=GetClientSize();}};
    Bind(wxEVT_MOVE,[rememberGeometry](wxMoveEvent& e){rememberGeometry();e.Skip();});
    Bind(wxEVT_SIZE,[rememberGeometry](wxSizeEvent& e){rememberGeometry();e.Skip();});
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
        timer_.Stop();receivePrinterTimer_.Stop();if(replyConfirmation_)replyConfirmation_->withdraw(); engine_.stop();
        if (!smokeTest_){sessionSave();saveSettings();} e.Skip();
    });
    configureEngine(); renderActivities();renderTranscript();refreshState(); applyFonts(); setTheme(preferences_.theme); tick(); if(smokeTest_)Centre();
    for (auto [window, panel] : std::initializer_list<std::pair<wxWindow*,int>>{
        {receive_,0},{composer_,1},{bandTable_,2},{callTable_,2}}) {
        window->SetToolTip("Ctrl/Cmd + mouse wheel or +/- resizes console text. Sizes are also in Settings → UI.");
        window->Bind(wxEVT_MOUSEWHEEL,[this,panel](wxMouseEvent& e) {
            if (e.ControlDown() || e.CmdDown()) changeFont(panel,e.GetWheelRotation()>0 ? 1 : -1);
            else e.Skip();
        });
    }
    // A fixed sash position set before the window is laid out drifts on resize.
    CallAfter([this] {
        bandWidth_=callsWidth_=0;fitPanelSizes();
        fitTable(bandTable_, 5); fitTable(callTable_, 0);
        layoutRestore();layoutReady_=true;composer_->SetFocus();
    });
}

void MainFrame::buildMenus() {
    auto* bar = new wxMenuBar;
    auto* file = new wxMenu;
    file->Append(wxID_PREFERENCES, "&Settings...\tF2");
    file->Append(ImportOriginal,"Import Original JS8Call Settings and History...")->Enable(!smokeTest_);
    file->Append(WeatherBulletin,"Weather Bulletin...")->Enable(!smokeTest_);
    file->Append(UserProfiles,"User / Radio Profiles...")->Enable(!smokeTest_);
    file->Append(Configurations,"Configurations...")->Enable(!smokeTest_&&static_cast<bool>(switchProfile_));
    file->Append(SaveAudio,"Save Last Receive Audio...");
    file->Append(ReplayAudio, "Open Recorded Audio...\tCtrl+O");
    file->Append(LogDirectory,"Open Log Directory...")->Enable(!engine_.messageStore()->directory().empty());
    file->Append(ViewLogbook,"View Logbook...");
    file->Append(EraseAllLog,"Erase ALL.TXT...");file->Append(EraseQsoLog,"Erase QSO log...");
    file->AppendSeparator(); file->Append(wxID_EXIT, "E&xit");
    bar->Append(file, "&File");
    auto* view = new wxMenu;
    for (const auto& entry : std::initializer_list<std::pair<int, const char*>>{
        {FrequencyPane, "Show Frequency && Clock\tF3"}, {BandPane, "Show Band Activity\tF7"},
        {CallsPane, "Show Call Activity\tF8"}, {WaterfallPane, "Show Waterfall\tF4"},
        {WaterfallControls, "Show Waterfall Controls\tShift+F4"}, {TimingControls, "Show Time Drift Controls..."},
        {Statusbar, "Show Statusbar"}, {Tooltips, "Show Tooltips"}}) {
        view->AppendCheckItem(entry.first, entry.second)->Check(entry.first != TimingControls);
    }
    view->AppendCheckItem(Fullscreen, "Show Fullscreen\tF11");
    view->AppendCheckItem(LockCallsWidth,"Lock Call Activity Width")->Check(callsWidthLocked_);
    auto* themes = new wxMenu; themes->AppendRadioItem(LightTheme,"LIGHT"); themes->AppendRadioItem(DarkTheme,"DARK"); themes->AppendRadioItem(GrayTheme,"GRAY");
    view->AppendSubMenu(themes,"Theme"); view->Append(ConsoleFonts,"Console Fonts...");
    view->Append(ResetFrames, "Reset Frame Sizes");
    view->Append(WaterfallDisplay,"Waterfall Display Settings...");
    view->AppendCheckItem(ShowHeartbeats,"Show Band Heartbeats and ACKs")->Check(preferences_.showHeartbeats);
    view->Append(SortBand,"Sort Band Activity By...");view->Append(SortCalls,"Sort Call Activity By...");
    view->Append(BandColumns, "Show Band Activity Columns..."); view->Append(CallColumns, "Show Call Activity Columns...");
    bar->Append(view, "&View");
    auto* modeMenu = new wxMenu;auto* speeds=new wxMenu;for(std::size_t i=0;i<modes.size();++i)speeds->AppendRadioItem(ModeNormal+i,wxString::Format("%s · %d s · %d Hz",wxString::FromUTF8(modes[i].name),modes[i].periodSeconds,modes[i].bandwidthHz));modeMenu->AppendSubMenu(speeds,"JS8 Speed");
    modeMenu->AppendCheckItem(MultiDecode,"Enable Simultaneous Decoding of All Speeds (MULTI)");
    modeMenu->AppendCheckItem(EnhancedRx,"Enhanced RX Search (more CPU)")->Check(preferences_.enhancedDecoder);
    modeMenu->AppendCheckItem(MessageAuto,"Enable Autoreply (AUTO)");
    modeMenu->AppendCheckItem(MessageHb,"Enable Heartbeat Networking (HB)");
    modeMenu->AppendCheckItem(MessageAck,"Enable Heartbeat Acknowledgments (ACK)");
    modeMenu->AppendCheckItem(RepeatCq,"Repeat CQ");
    modeMenu->AppendCheckItem(HoppingEnabled,"Enable Scheduled Band Hopping")->Check(hoppingEnabled_);
    modeMenu->Append(BandHopping,"Band Hopping Schedule...");
    modeMenu->Append(PendingMessages,"Pending Messages / Approvals...");
    bar->Append(modeMenu, "&Options");
    auto* control = new wxMenu;
    control->Append(Frequency, "Set Frequency..."); control->Append(Offset, "Set Offset...");
    control->AppendSeparator();
    control->AppendCheckItem(MonitorRx,"Enable Receiver (RX)");
    control->AppendCheckItem(Transmitter,"Enable Transmitter (TX)");
    control->Append(ConnectRig,"Connect CAT / PTT"); control->Append(DisconnectRig,"Disconnect CAT / PTT");
    control->AppendCheckItem(TuneRig,"Tuning Tone (30-second limit)");
    control->AppendCheckItem(ReportingSpot,"Enable Reporting (SPOT)");
    control->Append(HeartbeatNow,"Send Heartbeat Now");control->Append(CqNow,"Compose CQ Message");
    control->Append(Halt, "Halt"); control->AppendSeparator();
    control->Append(wxID_ADD, "Add Log Entry...\tF5");
    control->Append(AddStation,"Add New Station or Group...");
    control->Append(DeselectStation,"Deselect Station");
    control->Append(Inbox, "Show Message Inbox...");
    control->Append(SavedEditor,"Edit Saved Messages...");
    auto* clear = new wxMenu;
    clear->Append(ClearAll, "Clear All Activity"); clear->Append(ClearBand, "Clear Band Activity");
    clear->Append(ClearRx, "Clear RX Activity"); clear->Append(ClearCalls, "Clear Call Activity");
    control->AppendSubMenu(clear, "Clear Activity..."); bar->Append(control, "&Control");
    auto* window = new wxMenu;
    window->Append(FocusReply, "Message Reply Area\tCtrl+Alt+M");
    window->Append(FocusRx, "Message Receive Area\tCtrl+Alt+R");
    window->Append(FocusBand, "Band Activity Table\tCtrl+Alt+B");
    window->Append(FocusCalls, "Call Activity Table\tCtrl+Alt+A");
    bar->Append(window, "&Window");
    auto* help = new wxMenu;
    help->Append(GhostNetHelp,"GhostNet Reference (PDF on GitHub)...");help->Append(WeatherHelp,"Weather Help...");
    help->Append(Shortcuts,"Keyboard Shortcuts...\tF1");
    help->Append(ReportIssue,"Report an Issue...")->Enable(!smokeTest_);help->Append(CheckUpdates,"Check for Updates...")->Enable(!smokeTest_);
    help->Append(wxID_ABOUT, "About JS8call Pro"); help->Append(Copyright, "Copyright Notice");
    help->Append(UpstreamReleases,"Upstream releases...");bar->Append(help, "&Help"); SetMenuBar(bar);

    Bind(wxEVT_MENU, [this](wxCommandEvent& e) {
        switch (e.GetId()) {
        case AddStation:addStation();break;
        case Shortcuts:keyboardHelp();break;
        case ImportOriginal:importOriginal();break;
        case BandHopping:bandHoppingSettings();break;
        case HoppingEnabled:hoppingEnabled_=e.IsChecked();bandHopper_.reset();if(!smokeTest_)saveSettings();break;
        case SaveAudio:{wxFileDialog file(this,"Save receive audio",{},"receive.wav","WAV audio (*.wav)|*.wav",wxFD_SAVE|wxFD_OVERWRITE_PROMPT);if(file.ShowModal()==wxID_OK){const auto result=engine_.saveLastAudio(file.GetPath().ToStdString());if(!result.ok)wxMessageBox(wxString::FromUTF8(result.message),"Receive audio",wxOK|wxICON_WARNING,this);else SetStatusText(wxString::FromUTF8(result.message));}break;}
        case ReportIssue:if(!smokeTest_)online_.reportIssue(this,preferences_.theme);break;
        case CheckUpdates:if(!smokeTest_&&online_.updates(this,preferences_.theme,[this]{return !engine_.status().framesRemaining&&!engine_.status().tuning&&!engine_.rigState().ptt;},profileRoot_,configuration_))Close();break;
        case WeatherBulletin:if(!smokeTest_)online_.weather(this,preferences_.theme,wxString::FromUTF8(station_.state().settings.grid),[this](wxString text){if(composer_->IsEditable()&&composer_->GetValue().empty())draft(text);else SetStatusText("Bulletin retained in File → Weather Bulletin; composer is busy.");},engine_.messagingStatus().settings.weatherReplies,[this](bool enabled){auto prefs=engine_.messagingStatus().settings;prefs.weatherReplies=enabled;engine_.configureMessaging(prefs);saveSettings();});break;
        case UserProfiles:userProfiles();break;
        case Configurations:configurations();break;
        case GhostNetHelp:if(!smokeTest_)wxLaunchDefaultBrowser(ghostNetReferenceUrl);break;
        case WeatherHelp:{wxDialog dialog(this,wxID_ANY,"Weather Help",wxDefaultPosition,FromDIP(wxSize(720,600)),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* layout=new wxBoxSizer(wxVERTICAL);layout->Add(new wxTextCtrl(&dialog,wxID_ANY,wxString::FromUTF8(weatherHelpText),wxDefaultPosition,wxDefaultSize,wxTE_MULTILINE|wxTE_READONLY),1,wxEXPAND|wxALL,FromDIP(12));layout->Add(dialog.CreateSeparatedButtonSizer(wxOK),0,wxEXPAND|wxALL,FromDIP(12));dialog.SetSizer(layout);applyWindowTheme(dialog,preferences_.theme);if(!smokeTest_)dialog.ShowModal();break;}
        case UpstreamReleases:wxLaunchDefaultBrowser("https://github.com/js8call/js8call/releases");break;
        case WaterfallDisplay:waterfallSettings();break;
        case ReportingSpot:apply({Operation::Spot,e.IsChecked()});break;
        case ShowHeartbeats:preferences_.showHeartbeats=e.IsChecked();renderActivities();if(!smokeTest_)saveSettings();break;
        case SortBand:case SortCalls:sortMenu(e.GetId()==SortCalls,this);break;
        case EraseAllLog:case EraseQsoLog: {
            const auto name=e.GetId()==EraseAllLog?"ALL.TXT":"QSO log";
            if(wxMessageBox("Erase "+wxString(name)+" from Pro’s profile?","Erase log",wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,this)!=wxYES)break;
            try {engine_.messageStore()->clearLog(e.GetId()==EraseQsoLog);refreshContacts();renderActivities();SetStatusText("Log erased.");}catch(const std::exception& error){wxMessageBox(wxString::FromUTF8(error.what()),"Log",wxOK|wxICON_ERROR,this);}break;
        }
        case wxID_EXIT: Close(); break;
        case wxID_PREFERENCES: openSettings(); break;
        case wxID_ABOUT: {
            wxAboutDialogInfo info; info.SetName("JS8call Pro"); info.SetVersion(JS8PRO_VERSION " — Controls, Audio and Messaging"); info.SetIcon(GetIcon());
            info.SetDescription("wxWidgets client with JS8 modem, real audio and Hamlib CAT/PTT.\nAUTO, heartbeat/ACK, relay, inbox and logging are available. Native JSON API, reporting and external logging are available.");
            info.SetCopyright("Derived from JS8Call / WSJT-X. See upstream notices and COPYING.");
            info.SetLicence("GNU GPL version 3 or later. See COPYING in the source distribution.");
            wxAboutBox(info, this); break;
        }
        case Copyright:
            wxMessageBox("JS8call Pro derives from JS8Call / WSJT-X.\nOriginal copyright notices and the GPL license are retained in the source tree.\nSee COPYING and docs/js8call-pro/REVIEW.md.", "Copyright Notice", wxOK | wxICON_INFORMATION, this); break;
        case Frequency: dial_->SetFocus(); dial_->SelectAll(); break;
        case Offset: offset_->SetFocus(); break;
        case Halt: apply({Operation::Halt}); break;
        case MonitorRx: apply({Operation::Monitor,e.IsChecked()}); break;
        case Transmitter: apply({Operation::EnableTransmitter,e.IsChecked()}); break;
        case ConnectRig: {
            configureEngine(); const auto result = engine_.connectRig(rig_); SetStatusText(wxString::FromUTF8(result.message)); break;
        }
        case DisconnectRig: { const auto result = engine_.disconnectRig(); SetStatusText(wxString::FromUTF8(result.message)); break; }
        case TuneRig: apply({Operation::Tune,e.IsChecked()}); break;
        case MessageAuto: apply({Operation::AutoReply,e.IsChecked()}); break;
        case MessageHb: apply({Operation::HeartbeatMode,e.IsChecked()}); break;
        case MessageAck: apply({Operation::HeartbeatAck,e.IsChecked()}); break;
        case RepeatCq: apply({Operation::RepeatCq,e.IsChecked()}); break;
        case Inbox: openInbox(); break;
        case wxID_ADD: openQso(); break;
        case SavedEditor: { if(auto text=savedMessagesDialog(this,engine_.messageStore(),preferences_.theme))insertMessage(wxString::FromUTF8(engine_.expandMessage(*text))); break; }
        case ViewLogbook: logbookDialog(this,engine_.messageStore(),preferences_.theme);refreshContacts();renderActivities();break;
        case LogDirectory: wxLaunchDefaultApplication(wxString::FromUTF8(engine_.messageStore()->directory())); break;
        case PendingMessages: pendingMessagesDialog(this,engine_,preferences_.theme); break;
        case HeartbeatNow: { engine_.noteUserActivity();const auto result=engine_.queueHeartbeat();SetStatusText(wxString::FromUTF8(result.message));break; }
        case CqNow: sendCqNow(); break;
        case EnhancedRx: preferences_.enhancedDecoder=e.IsChecked();configureEngine();refreshState();if(!smokeTest_)saveSettings();break;
        case MultiDecode: multiDecode_ = e.IsChecked(); configureEngine();refreshState();if(!smokeTest_)saveSettings();break;
        case LightTheme: setTheme(UiTheme::Light); break;
        case DarkTheme: setTheme(UiTheme::Dark); break;
        case GrayTheme: setTheme(UiTheme::Gray); break;
        case ConsoleFonts: fontSettings(); break;
        case ReplayAudio: {
            wxFileDialog file(this,"Open recorded JS8 audio",{},{},"Audio files (*.wav;*.flac)|*.wav;*.flac",wxFD_OPEN|wxFD_FILE_MUST_EXIST);
            if (file.ShowModal() == wxID_OK) { const auto result = replayAudio(file.GetPath().ToStdString(wxConvUTF8)); SetStatusText(wxString::FromUTF8(result.message)); }
            break;
        }
        case FrequencyPane: setPaneVisible(frequencyPane_, e.IsChecked()); break;
        case BandPane: setActivityVisible(true, e.IsChecked()); break;
        case CallsPane: setActivityVisible(false, e.IsChecked()); break;
        case WaterfallPane: setPaneVisible(waterfallPane_, e.IsChecked()); break;
        case WaterfallControls: setPaneVisible(waterfallControls_, e.IsChecked()); break;
        case TimingControls: setPaneVisible(timingControls_, e.IsChecked()); break;
        case Statusbar: GetStatusBar()->Show(e.IsChecked()); SendSizeEvent(); break;
        case Fullscreen: ShowFullScreen(e.IsChecked()); break;
        case Tooltips: wxToolTip::Enable(e.IsChecked()); break;
        case BandColumns:
        case CallColumns: {
            auto* target = e.GetId() == BandColumns ? bandTable_ : callTable_;
            wxMenu columns;
            for (unsigned i = 0; i < target->GetColumnCount(); ++i) {
                const int id = wxWindow::NewControlId();
                columns.AppendCheckItem(id, target->GetColumn(i)->GetTitle())->Check(!target->GetColumn(i)->IsHidden());
                columns.Bind(wxEVT_MENU, [target, i](wxCommandEvent& event) {
                    target->GetColumn(i)->SetHidden(!event.IsChecked());
                    fitTable(target, target->GetColumn(0)->GetTitle() == "Callsigns" ? 0 : 5);
                }, id);
            }
            PopupMenu(&columns); break;
        }
        case ClearAll: activityInbox_.recovered.clear();engine_.clearHeard({},true);importedTranscript_.clear();bandActivity_.clear();callActivity_.clear();bandCache_.clear();clearSelectedStation();callSelectedTimes_.clear();clearReceiveActivity();configureEngine();refreshState();renderActivities();renderTranscript();break;
        case ClearBand: bandActivity_.clear(); renderActivities(); break;
        case ClearCalls: activityInbox_.recovered.clear();engine_.clearHeard();callActivity_.clear();clearSelectedStation();callSelectedTimes_.clear();configureEngine();refreshState();renderActivities();break;
        case ClearRx: clearReceiveActivity();break;
        case DeselectStation: unselectStation();break;
        case LockCallsWidth: callsWidthLocked_=e.IsChecked();GetMenuBar()->Check(LockCallsWidth,callsWidthLocked_);activeDivider_=nullptr;fitPanelSizes();if(!smokeTest_)saveSettings();break;
        case FocusReply: composer_->SetFocus(); break;
        case FocusRx: receive_->SetFocus(); break;
        case FocusBand: if(!bandVisible_){setActivityVisible(true,true);GetMenuBar()->Check(BandPane,true);}bandTable_->SetFocus();break;
        case FocusCalls: if(!callsVisible_){setActivityVisible(false,true);GetMenuBar()->Check(CallsPane,true);}callTable_->SetFocus();break;
        case ResetFrames:
            SetClientSize(FromDIP(wxSize(1340, 810))); Layout(); root_->Layout();
            bandWidth_=callsWidth_=0;receiveShare_=550;fitPanelSizes();
            break;
        default:
            if (e.GetId() >= ModeNormal && e.GetId() <= ModeUltra)
                apply({Operation::SetSpeed, static_cast<int>(modes[e.GetId() - ModeNormal].speed)});
        }
    });
}

wxPanel* MainFrame::buildFrequency(wxWindow* parent) {
    auto* panel = surface(parent); auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(label(panel, "DIAL:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    dial_ = new wxTextCtrl(panel, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(205, 34)), wxTE_PROCESS_ENTER);
    dial_->SetFont(wxFontInfo(17).Family(wxFONTFAMILY_TELETYPE).Bold());
    dial_->SetBackgroundColour(*wxWHITE);
    dial_->SetToolTip("CAT dial readback when connected; local target when disconnected. Enter MHz (14.078 000 MHz) or integral Hz (14078000).");
    const auto commitDial = [this] {
        const auto hz = parseDial(dial_->GetValue().ToStdString(wxConvUTF8));
        if (hz && *hz != station_.state().requestedDialHz) apply({Operation::SetDial, *hz}, false);
        else if (hz) return;
        else { SetStatusText("Enter a valid frequency in MHz or integral Hz."); refreshState(); }
    };
    dial_->Bind(wxEVT_TEXT_ENTER, [commitDial](wxCommandEvent&) { commitDial(); });
    dial_->Bind(wxEVT_KILL_FOCUS, [commitDial](wxFocusEvent& e) { commitDial(); e.Skip(); });
    row->Add(dial_, 0, wxALIGN_CENTER_VERTICAL);
    auto* stepper = new wxSpinButton(panel, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(18, 32)), wxSP_VERTICAL);
    stepper->SetRange(-10000, 10000);
    stepper->Bind(wxEVT_SPIN_UP, [this](wxSpinEvent&) { apply({Operation::SetDial, station_.state().requestedDialHz + 100}, false); });
    stepper->Bind(wxEVT_SPIN_DOWN, [this](wxSpinEvent&) { apply({Operation::SetDial, station_.state().requestedDialHz - 100}, false); });
    stepper->SetToolTip("Adjust the requested dial in 100 Hz steps.");
    row->Add(stepper, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, FromDIP(16));
    row->Add(label(panel, "Band:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
    band_ = new wxChoice(panel, wxID_ANY);
    for (const auto& band : frequencies_) band_->Append(wxString::FromUTF8(band.name));
    band_->Append("Custom"); band_->SetMinSize(FromDIP(wxSize(118, 30)));
    row->Add(band_, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, FromDIP(14));
    band_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        if (band_->GetSelection()>=0&&band_->GetSelection() < static_cast<int>(frequencies_.size()))
            apply({Operation::SetDial, frequencies_[band_->GetSelection()].dialHz});
    });
    utc_ = new wxStaticText(panel,wxID_ANY,"00:00:00 UTC",wxDefaultPosition,wxDefaultSize,wxST_NO_AUTORESIZE|wxALIGN_CENTER_HORIZONTAL);
    utc_->SetFont(wxFontInfo(14).Family(wxFONTFAMILY_TELETYPE).Bold());utc_->SetMinSize(FromDIP(wxSize(166,-1)));utc_->SetName("UTC clock");
    row->Add(utc_, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, FromDIP(14));
    button(panel,row,"SETTINGS",[this]{keyboardCommand(wxID_PREFERENCES);},"Open station, radio, audio and application settings.");
    button(panel,row,"MAP",[this]{showMap();},"Open the independent station map. Collection can continue while the map is closed.");
    row->Add(label(panel, "Speed:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
    speed_ = new wxChoice(panel, wxID_ANY);
    for (const auto& m : modes) speed_->Append(wxString::Format("%s · %d s", wxString::FromUTF8(m.name).Upper(), m.periodSeconds));
    speed_->SetMinSize(FromDIP(wxSize(162, 30))); row->Add(speed_, 0, wxALIGN_CENTER_VERTICAL);
    speed_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { apply({Operation::SetSpeed, static_cast<int>(modes[speed_->GetSelection()].speed)}); });
    panel->SetSizer(row); return panel;
}

wxPanel* MainFrame::buildOperatingControls(wxWindow* parent) {
    auto* panel = surface(parent); auto* row = new wxWrapSizer(wxHORIZONTAL,wxREMOVE_LEADING_SPACES);
    rx_ = button(panel,row,"RX",[this] { apply({Operation::Monitor,!engine_.status().monitoring}); },"Start or stop the selected audio input");
    tx_ = button(panel,row,"TX Enable",[this] { apply({Operation::EnableTransmitter,!engine_.status().armed}); },"Enable transmit audio and the configured CAT / PTT interface.");
    tx_->SetToolTip("Enable TX. Right-click to set independent TX/tune levels and band memories.");tx_->Bind(wxEVT_CONTEXT_MENU,[this](wxContextMenuEvent&){wxMenu menu;for(int kind=0;kind<2;++kind){const int id=wxWindow::NewControlId();menu.Append(id,kind?"Set Tune Level...":"Set TX Level...")->Enable(!engine_.status().framesRemaining);menu.Bind(wxEVT_MENU,[this,kind](wxCommandEvent&){wxNumberEntryDialog input(this,"Audio level in dBFS","dBFS",kind?"Tune Level":"TX Level",kind?audio_.tuneAttenuationDb:audio_.attenuationDb,-60,0);if(input.ShowModal()!=wxID_OK)return;const int level=input.GetValue();if(kind)audio_.tuneAttenuationDb=level;else audio_.attenuationDb=level;configureEngine();if(!smokeTest_)saveSettings();},id);}tx_->PopupMenu(&menu);});
    tx_->setTxIndicator(false);
    cat_ = button(panel,row,"CAT",[this] {
        if (engine_.rigState().connected) { const auto result = engine_.disconnectRig(); SetStatusText(wxString::FromUTF8(result.message)); }
        else if (!rig_.model && rig_.ptt == PttMethod::Vox) openSettings();
        else { configureEngine(); const auto result = engine_.connectRig(rig_); SetStatusText(wxString::FromUTF8(result.message)); }
    },"Connect or disconnect the configured radio; select a rig in Settings → Radio.");
    tune_ = button(panel,row,"TUNE",[this] { apply({Operation::Tune,!engine_.status().tuning}); },"Transmit a tuning tone using configured PTT; stops after 30 seconds or Halt.");
    button(panel,row,"LOG",[this]{openQso();},"Log a contact to Pro’s logbook and ADIF files.");
    spot_=button(panel,row,"SPOT",[this]{apply({Operation::Spot,!reportingSettings_.enabled});},"Enable configured PSK Reporter / JS8Call / APRS-IS reporting. Replay is never reported.");
    button(panel, row, "Options ▾", [this, panel] {
        wxMenu menu;
        const int multi = wxWindow::NewControlId(); menu.AppendCheckItem(multi,"MULTI — simultaneous decoding")->Check(multiDecode_);
        menu.Bind(wxEVT_MENU,[this](wxCommandEvent& e) { multiDecode_ = e.IsChecked(); configureEngine();refreshState();if(!smokeTest_)saveSettings(); },multi);
        const int enhanced=wxWindow::NewControlId();menu.AppendCheckItem(enhanced,"Enhanced RX search — more CPU")->Check(preferences_.enhancedDecoder);
        menu.Bind(wxEVT_MENU,[this](wxCommandEvent& e){preferences_.enhancedDecoder=e.IsChecked();GetMenuBar()->Check(EnhancedRx,preferences_.enhancedDecoder);configureEngine();refreshState();if(!smokeTest_)saveSettings();},enhanced);
        const auto state=engine_.messagingStatus().settings;
        for(const auto& item:std::initializer_list<std::tuple<const char*,Operation,bool>>{{"AUTO — autoreply",Operation::AutoReply,state.autoReply},{"HB — heartbeat networking",Operation::HeartbeatMode,state.heartbeatNetworking},{"ACK — heartbeat acknowledgments",Operation::HeartbeatAck,state.heartbeatAcks},{"Repeat CQ",Operation::RepeatCq,state.cqEnabled}}) {
            const auto [caption,operation,checked]=item;const int id=wxWindow::NewControlId();menu.AppendCheckItem(id,caption)->Check(checked);menu.Bind(wxEVT_MENU,[this,operation](wxCommandEvent& e){apply({operation,e.IsChecked()});},id);
        }
        panel->PopupMenu(&menu);
    }, "Simultaneous decoding and networking options; speed is selected above.");
    autoReply_=button(panel,row,"AUTO",[this]{apply({Operation::AutoReply,!engine_.messagingStatus().settings.autoReply});},"Automatic directed replies. Requires RX and TX Enable.");
    heartbeatMode_=button(panel,row,"HB ▾",[this]{heartbeatMenu(heartbeatMode_);},"Heartbeat timer intervals, start/stop and send now.");
    heartbeatAck_=button(panel,row,"ACK",[this]{apply({Operation::HeartbeatAck,!engine_.messagingStatus().settings.heartbeatAcks});},"Heartbeat acknowledgments; requires AUTO and HB.");
    for(auto* child:panel->GetChildren())if(auto* b=dynamic_cast<ConsoleButton*>(child))b->SetMinSize(FromDIP(wxSize(88,34)));
    auto* metadata=surface(panel);auto* details=new wxBoxSizer(wxHORIZONTAL);
    details->Add(label(metadata,"Theme:"),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(6));
    themeChoice_ = new wxChoice(metadata,wxID_ANY); themeChoice_->Append("LIGHT"); themeChoice_->Append("DARK"); themeChoice_->Append("GRAY");
    themeChoice_->SetSelection(static_cast<int>(preferences_.theme));
    details->Add(themeChoice_,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(16));
    themeChoice_->Bind(wxEVT_CHOICE,[this](wxCommandEvent&) { setTheme(static_cast<UiTheme>(themeChoice_->GetSelection())); });
    details->Add(label(metadata, "Status:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(10));
    heartbeatMode_->Bind(wxEVT_CONTEXT_MENU,[this](wxContextMenuEvent&){heartbeatMenu(heartbeatMode_);});
    auto* status = new ConsoleReadout(metadata,"RX stopped",wxSize(155,34));
    engineState_ = status;
    status->SetToolTip("JS8 modem, audio and transmit state. CAT readback is shown in the status bar.");
    details->Add(status, 0, wxALIGN_CENTER_VERTICAL);
    metadata->SetSizerAndFit(details);row->Add(metadata,0,wxALIGN_CENTER_VERTICAL|wxLEFT,FromDIP(12));
    panel->SetSizer(row); return panel;
}

wxPanel* MainFrame::buildActivities(wxWindow* parent) {
    auto* panel = surface(parent); auto* layout = new wxBoxSizer(wxVERTICAL);
    chatCalls_=new wxSplitterWindow(panel,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxSP_LIVE_UPDATE|wxSP_3D);chatCalls_->SetMinimumPaneSize(FromDIP(200));chatCalls_->SetSashGravity(0);
    leftConsolePane_=surface(chatCalls_);auto* leftLayout=new wxBoxSizer(wxVERTICAL);
    activities_=new wxSplitterWindow(leftConsolePane_,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxSP_LIVE_UPDATE|wxSP_3D);activities_->SetMinimumPaneSize(FromDIP(210));activities_->SetSashGravity(0);
    bandPane_=surface(activities_);chatPane_=surface(activities_);callsPane_=surface(chatCalls_);callActivityPane_=surface(callsPane_);
    auto* bandLayout = new wxBoxSizer(wxVERTICAL); auto* callLayout = new wxBoxSizer(wxVERTICAL);
    bandHeading_ = label(bandPane_, "Band Activity (20 m)"); bandHeading_->SetFont(GetFont().Bold());
    callsHeading_ = label(callActivityPane_, "Call Activity (20 m)"); callsHeading_->SetFont(GetFont().Bold());
    bandLayout->Add(bandHeading_, 0, wxALL, FromDIP(6));
    callLayout->Add(callsHeading_,0,wxALL,FromDIP(6));
    auto* callActions=new wxGridSizer(1,2,FromDIP(5),FromDIP(5));
    unselect_=button(callActivityPane_,callActions,"UNSELECT",[this]{keyboardCommand(DeselectStation);},"Deselect the current station without removing activity, history or your draft.");
    clearCalls_=button(callActivityPane_,callActions,"CLEAR",[this]{keyboardCommand(ClearCalls);},"Clear heard callsigns while retaining subscribed groups.");
    callLayout->Add(callActions,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(6));
    bandTable_ = table(bandPane_, {"Offset", "Age", "SNR", "Time Delta", "Speed", "Message(s)"});
    bandTable_->GetColumn(3)->SetHidden(true);bandTable_->GetColumn(4)->SetHidden(true);
    callTable_ = table(callActivityPane_, {"Callsigns", "SNR", "Grid", "Age", wxString::FromUTF8("★"), "Offset", "Time Delta", "Speed", "Distance", wxString::FromUTF8("°"), wxString::FromUTF8("✓"), "Name", "Comment"});
    for (unsigned i = 4; i < callTable_->GetColumnCount(); ++i) callTable_->GetColumn(i)->SetHidden(true);
    callTable_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent& e) {
        if(renderingActivities_)return;
        const int row = callTable_->ItemToRow(e.GetItem());
        if(row>=0){selectedCall_=callTable_->GetTextValue(row,0).ToStdString(wxConvUTF8);renderingActivities_=true;bandTable_->UnselectAll();renderingActivities_=false;}
        configureEngine(); refreshState();
    });
    bandTable_->Bind(wxEVT_MOTION,[this](wxMouseEvent& e){wxDataViewItem item;wxDataViewColumn* column=nullptr;bandTable_->HitTest(e.GetPosition(),item,column);const int row=bandTable_->ItemToRow(item);const auto tip=bandActivityTip(row<0?unsigned(-1):unsigned(row),column?column->GetModelColumn():unsigned(-1));if(!bandTable_->GetToolTip()||bandTable_->GetToolTip()->GetTip()!=tip)bandTable_->SetToolTip(tip);e.Skip();});
    callTable_->Bind(wxEVT_MOTION,[this](wxMouseEvent& e){wxDataViewItem item;wxDataViewColumn* column=nullptr;callTable_->HitTest(e.GetPosition(),item,column);const int row=callTable_->ItemToRow(item);const auto tip=callActivityTip(row<0?unsigned(-1):unsigned(row),column?column->GetModelColumn():unsigned(-1));if(!callTable_->GetToolTip()||callTable_->GetToolTip()->GetTip()!=tip)callTable_->SetToolTip(tip);e.Skip();});
    callTable_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,[this](wxDataViewEvent&){activateSelectedStation();});
    callTable_->Bind(wxEVT_DATAVIEW_ITEM_CONTEXT_MENU,[this](wxDataViewEvent& e){const int row=callTable_->ItemToRow(e.GetItem());if(row>=0){callTable_->SelectRow(row);selectedCall_=callTable_->GetTextValue(row,0).ToStdString();}activityMenu(true);});
    bandTable_->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[this](wxDataViewEvent& e){if(!renderingActivities_)selectBandStation(bandTable_->ItemToRow(e.GetItem()));});
    bandTable_->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,[this](wxDataViewEvent& e){const int row=bandTable_->ItemToRow(e.GetItem());if(row>=0&&row<static_cast<int>(bandRows_.size())){const auto& a=bandRows_[row];apply({Operation::SetOffset,a.offsetHz});if(!a.from.empty()){selectedCall_=a.from;configureEngine();refreshState();}}});
    bandTable_->Bind(wxEVT_DATAVIEW_ITEM_CONTEXT_MENU,[this](wxDataViewEvent& e){const int row=bandTable_->ItemToRow(e.GetItem());if(row>=0)bandTable_->SelectRow(row);activityMenu(false);});
    bandLayout->Add(bandTable_, 1, wxEXPAND); callLayout->Add(callTable_, 1, wxEXPAND);
    bandPane_->SetSizer(bandLayout);callActivityPane_->SetSizer(callLayout);
    auto* chatLayout=new wxBoxSizer(wxVERTICAL);chatText_=new wxSplitterWindow(chatPane_,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxSP_LIVE_UPDATE|wxSP_3D);chatText_->SetMinimumPaneSize(FromDIP(95));chatText_->SetSashGravity(0);auto* rxPanel=surface(chatText_);auto* rxLayout=new wxBoxSizer(wxVERTICAL);auto* rxHeading=label(rxPanel,"RECEIVE");rxHeading->SetFont(GetFont().Bold());rxLayout->Add(rxHeading,0,wxALL,FromDIP(6));
    receive_=new wxTextCtrl(rxPanel,wxID_ANY,{},wxDefaultPosition,FromDIP(wxSize(-1,96)),wxTE_MULTILINE|wxTE_READONLY|wxTE_RICH2|wxTE_WORDWRAP);receive_->Bind(wxEVT_CONTEXT_MENU,[this](wxContextMenuEvent&){receiveMenu();});receive_->SetHint("Enable RX or open recorded audio to receive JS8 messages.");rxLayout->Add(receive_,1,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(5));rxPanel->SetSizer(rxLayout);auto* txPanel=buildComposition(chatText_);chatText_->SplitHorizontally(rxPanel,txPanel);chatLayout->Add(chatText_,1,wxEXPAND);chatPane_->SetSizer(chatLayout);activities_->SplitVertically(bandPane_,chatPane_);
    waterfallPane_=buildWaterfall(leftConsolePane_);waterfallPane_->SetMinSize(FromDIP(wxSize(-1,180)));
    leftLayout->Add(activities_,1,wxEXPAND);leftLayout->Add(waterfallPane_,0,wxEXPAND|wxTOP,FromDIP(6));leftConsolePane_->SetSizer(leftLayout);
    auto* rightLayout=new wxBoxSizer(wxVERTICAL);rightLayout->Add(callActivityPane_,1,wxEXPAND);rightLayout->Add(buildAudioControls(callsPane_),0,wxEXPAND|wxALL,FromDIP(6));callsPane_->SetSizer(rightLayout);
    chatCalls_->SplitVertically(leftConsolePane_,callsPane_);
    for(auto* splitter:{activities_,chatCalls_,chatText_}){
        splitter->Bind(wxEVT_SPLITTER_SASH_POS_CHANGING,[this,splitter](wxSplitterEvent& e){
            if(e.GetEventObject()!=splitter){e.Skip();return;}
            if(splitter==chatCalls_&&callsWidthLocked_&&layoutReady_&&!fittingPanels_){activeDivider_=nullptr;e.Veto();return;}
            if(layoutReady_&&!fittingPanels_)activeDivider_=splitter;
            const int gap=splitter->GetSashSize();const bool vertical=splitter==chatText_;
            const int before=vertical?receive_->GetParent()->GetSizer()->GetMinSize().y:splitter==activities_?FromDIP(210):composer_->GetParent()->GetSizer()->GetMinSize().x+(bandVisible_?FromDIP(210)+activities_->GetSashSize():0);
            const int after=vertical?composer_->GetParent()->GetSizer()->GetMinSize().y:splitter==activities_?composer_->GetParent()->GetSizer()->GetMinSize().x:FromDIP(200);
            e.SetSashPosition(fitSash(vertical?splitter->GetClientSize().y:splitter->GetClientSize().x,e.GetSashPosition(),before,after,gap));e.Skip();
        });
        splitter->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED,[this,splitter](wxSplitterEvent& e){
            if(e.GetEventObject()!=splitter){e.Skip();return;}
            if(splitter==chatCalls_&&callsWidthLocked_&&layoutReady_&&!fittingPanels_){activeDivider_=nullptr;schedulePanelFit();e.Skip();return;}
            if(layoutReady_&&!fittingPanels_&&activeDivider_==splitter){activeDivider_=nullptr;if(splitter==activities_)bandWidth_=e.GetSashPosition();else if(splitter==chatCalls_)callsWidth_=splitter->GetClientSize().x-e.GetSashPosition()-splitter->GetSashSize();else if(splitter->GetClientSize().y)receiveShare_=e.GetSashPosition()*1000/splitter->GetClientSize().y;schedulePanelFit();}e.Skip();
        });
        splitter->Bind(wxEVT_SPLITTER_DOUBLECLICKED,[](wxSplitterEvent& e){e.Veto();});
    }
    layout->Add(chatCalls_,1,wxEXPAND);panel->SetSizer(layout);return panel;
}

wxPanel* MainFrame::buildComposition(wxWindow* parent) {
    auto* panel = surface(parent); auto* layout = new wxBoxSizer(wxVERTICAL);auto* heading=label(panel,"TRANSMIT");heading->SetFont(GetFont().Bold());layout->Add(heading,0,wxLEFT|wxTOP|wxBOTTOM,FromDIP(6));
    composer_ = new wxTextCtrl(panel, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(-1, 34)), wxTE_MULTILINE);
    composer_->ForceUpper();
    installBlockCaret(*composer_);
    composer_->ChangeValue(wxString::FromUTF8(station_.state().draft));
    composer_->SetHint("Compose a message · enable TX audio before sending");
    composer_->SetFont(wxFontInfo(12).Family(wxFONTFAMILY_TELETYPE));
    composer_->SetBackgroundColour(*wxWHITE); composer_->SetForegroundColour(wxColour(28, 33, 40));
    composer_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        if(engine_.status().framesRemaining&&!engine_.status().messageEnded){const auto result=engine_.appendTypeahead(composer_->GetValue().ToStdString());if(!result.ok){composer_->ChangeValue(wxString::FromUTF8(station_.state().draft));composer_->SetInsertionPointEnd();SetStatusText(wxString::FromUTF8(result.message));return;}}
        station_.dispatch({Operation::SetDraft, 0, composer_->GetValue().ToStdString(wxConvUTF8)});
        configureEngine();
        composerChanged_=wxGetUTCTimeMillis().GetValue();if (send_) updateEngineStatus();
    });
    composer_->Bind(wxEVT_CONTEXT_MENU,[this](wxContextMenuEvent&){composerMenu();});
    layout->Add(composer_,1,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(4));
    composerStats_=new wxStaticText(panel,wxID_ANY,"");layout->Add(composerStats_,0,wxBOTTOM,FromDIP(4));
    auto* row = new wxGridSizer(2,6,FromDIP(5),FromDIP(5));
    cq_=button(panel, row, "CQ", [this] { cqButton(); });
    cq_->SetToolTip("CQ: compose on demand, or start/stop the selected repeat interval. Right-click for timers and Send CQ Now.");cq_->Bind(wxEVT_CONTEXT_MENU,[this](wxContextMenuEvent&){cqMenu(cq_);});
    hb_ = button(panel, row, "HB", [this] { heartbeatButton(); },"Click to start/stop the heartbeat timer. Right-click to set the interval or send now.");
    hb_->Bind(wxEVT_CONTEXT_MENU,[this](wxContextMenuEvent&){heartbeatMenu(hb_);});
    reply_ = button(panel,row,"REPLY",[this] { compose(wxString::FromUTF8(selectedCall_)+" "+wxString::FromUTF8(engine_.expandMessage(engine_.messagingStatus().settings.replyText))); });
    snr_ = button(panel,row,"SNR",[this] {
        if (const auto found = callActivity_.find(selectedCall_); found != callActivity_.end())
            compose(wxString::FromUTF8(selectedCall_+" SNR "+formatSignalReport(found->second.snr)));
    });
    info_=button(panel, row, "INFO", [this] { if(!station_.state().settings.info.empty())compose("INFO " + wxString::FromUTF8(engine_.expandMessage(station_.state().settings.info))); });
    status_=button(panel, row, "STATUS", [this] { if(!station_.state().settings.status.empty())compose("STATUS " + wxString::FromUTF8(engine_.expandMessage(station_.state().settings.status))); });
    directed_ = button(panel,row,"Directed ▾",[this,panel]{auto* menu=directedMenu();panel->PopupMenu(menu);delete menu;});
    button(panel,row,"Saved ▾",[this,panel]{savedMenu(panel);});
    inboxButton_=button(panel,row,"Inbox",[this]{openInbox();});queueButton_=button(panel,row,"Queue",[this]{pendingMessagesDialog(this,engine_,preferences_.theme);});

    send_ = button(panel, row, "Send", [this] { apply({Operation::Send}); }, "Send JS8 through the selected audio output. Requires TX Enable and a station callsign/grid.", ButtonTone::Primary);
    button(panel,row,"■  Halt",[this]{apply({Operation::Halt});},"Halt / Escape",ButtonTone::Danger);
    layout->Add(row,0,wxEXPAND|wxALL,FromDIP(5)); panel->SetSizer(layout); return panel;
}

wxPanel* MainFrame::buildAudioControls(wxWindow* parent){
    auto* panel=surface(parent);
    inputMeter_ = new AnalogVuMeter(panel);
    auto* inputControls=new wxBoxSizer(wxVERTICAL);inputControls->Add(inputMeter_,0,wxEXPAND);inputMeter_->SetMaxSize(wxSize(-1,FromDIP(96)));
    inputGain_=new InputGainKnob(panel,audio_.inputGainDb,[this](int db){
        audio_.inputGainDb=db;configureEngine();engine_.noteUserActivity();
        if(!smokeTest_)if(auto* config=wxConfigBase::Get(false)){config->Write("audio/inputGainDb",db);config->Flush();}
    });
    auto* knobs=new wxBoxSizer(wxHORIZONTAL);inputGain_->SetMaxSize(wxSize(-1,FromDIP(74)));knobs->Add(inputGain_,1,wxEXPAND|wxRIGHT,FromDIP(8));
    txGain_=new InputGainKnob(panel,audio_.txGainDb,[this](int db){
        if(engine_.status().tuning)audio_.tuneGainDb=db;else audio_.txGainDb=db;
        configureEngine();engine_.noteUserActivity();if(!smokeTest_)saveSettings();
    },true);
    txGain_->SetMaxSize(wxSize(-1,FromDIP(74)));knobs->Add(txGain_,1,wxEXPAND);inputControls->Add(knobs,0,wxTOP,FromDIP(4));
    panel->SetSizer(inputControls);return panel;
}

wxPanel* MainFrame::buildWaterfall(wxWindow* parent) {
    auto* panel = surface(parent); auto* layout = new wxBoxSizer(wxVERTICAL);
    waterfall_ = new Waterfall(panel, [this](int hz) { apply({Operation::SetOffset, hz}); });
    auto* plotRow = new wxBoxSizer(wxHORIZONTAL);
    plotRow->Add(waterfall_,1,wxEXPAND);
    waterfall_->Bind(wxEVT_RIGHT_DOWN,[this](wxMouseEvent& e){waterfall_->SetFocus();waterfallMenu(waterfall_->frequencyAt(e.GetX()));});
    layout->Add(plotRow,1,wxEXPAND);
    waterfallControls_ = surface(panel); auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(label(waterfallControls_, "Offset (Hz)"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    offset_ = new wxSpinCtrl(waterfallControls_, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(92, -1)), wxSP_ARROW_KEYS, 0, 5000, 1500);
    row->Add(offset_, 0, wxRIGHT, FromDIP(10));
    offset_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { apply({Operation::SetOffset, offset_->GetValue()}); });
    offset_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) { apply({Operation::SetOffset, offset_->GetValue()}, false); e.Skip(); });
    filter_ = new wxCheckBox(waterfallControls_, wxID_ANY, "");
    row->Add(filter_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    auto* filterLabel = label(waterfallControls_,"Filter");
    row->Add(filterLabel,0,wxALIGN_CENTER_VERTICAL|wxRIGHT,FromDIP(10));
    filterLabel->Bind(wxEVT_LEFT_UP,[this](wxMouseEvent&) { filter_->SetValue(!filter_->GetValue()); apply({Operation::SetFilter,filter_->GetValue()}); });
    filter_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) { apply({Operation::SetFilter, e.IsChecked()}); });
    row->Add(label(waterfallControls_, "Width (Hz)"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    filterWidth_ = new wxSpinCtrl(waterfallControls_, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(92, -1)), wxSP_ARROW_KEYS, minimumFilterWidth(station_.state().speed), 5000, station_.state().filterWidthHz);
    row->Add(filterWidth_, 0, wxRIGHT, FromDIP(10));
    filterWidth_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { apply({Operation::SetFilterWidth, filterWidth_->GetValue()}); });
    filterWidth_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) { apply({Operation::SetFilterWidth, filterWidth_->GetValue()}, false); e.Skip(); });
    row->Add(label(waterfallControls_, "Display gain"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    auto* gain = new wxSlider(waterfallControls_, wxID_ANY, preferences_.waterfallGain, -30, 30, wxDefaultPosition, FromDIP(wxSize(115, -1)));
    gain->Bind(wxEVT_SLIDER,[this,gain](wxCommandEvent&) { preferences_.waterfallGain=gain->GetValue();waterfall_->setGain(gain->GetValue());if(!smokeTest_)saveSettings(); });
    row->Add(gain, 1, wxRIGHT, FromDIP(10));
    row->Add(label(waterfallControls_, "Palette:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
    auto* palette = new wxChoice(waterfallControls_, wxID_ANY);
    palette->Append("Blue (Classic)"); palette->SetSelection(0);
    wxArrayString paletteFiles;const auto resource=wxStandardPaths::Get().GetResourcesDir()+"/Palettes";const wxFileName executable(wxStandardPaths::Get().GetExecutablePath());
    const auto directory=wxDirExists(resource)?resource:executable.GetPath()+"/assets/Palettes";if(wxDirExists(directory))wxDir::GetAllFiles(directory,&paletteFiles,"*.pal",wxDIR_FILES);paletteFiles.Sort();
    for(const auto& file:paletteFiles){palette->Append(wxFileName(file).GetName());if(wxFileName(file).GetFullName()==wxString::FromUTF8(preferences_.waterfallPalette)){waterfall_->loadPalette(file.ToStdString());palette->SetSelection(palette->GetCount()-1);}}
    if(!preferences_.waterfallPalette.empty()&&wxIsAbsolutePath(wxString::FromUTF8(preferences_.waterfallPalette))&&waterfall_->loadPalette(preferences_.waterfallPalette)){palette->Append("Custom");palette->SetSelection(palette->GetCount()-1);}
    if(preferences_.waterfallPalette=="@edited"&&waterfall_->setPaletteText(preferences_.paletteData)){palette->Append("Edited palette");palette->SetSelection(palette->GetCount()-1);}
    const int custom=palette->GetCount();palette->Append("Load custom palette...");const int display=palette->GetCount();palette->Append("Display settings...");const int adjust=palette->GetCount();palette->Append("Adjust palette...");palette->SetMinSize(FromDIP(wxSize(124,-1)));palette->SetMaxSize(FromDIP(wxSize(124,-1)));
    palette->Bind(wxEVT_CHOICE,[this,palette,paletteFiles,custom,display,adjust,last=palette->GetSelection()](wxCommandEvent&) mutable {
        const int selected=palette->GetSelection();if(selected==adjust){if(paletteSettings()){int edited=palette->FindString("Edited palette");if(edited==wxNOT_FOUND)edited=palette->Append("Edited palette");last=edited;}palette->SetSelection(last);return;}if(palette->GetStringSelection()=="Edited palette"){if(waterfall_->setPaletteText(preferences_.paletteData)){preferences_.waterfallPalette="@edited";last=selected;if(!smokeTest_)saveSettings();}return;}if(selected==display){waterfallSettings();palette->SetSelection(last);return;}
        std::string path;
        if(selected==custom){wxFileDialog file(this,"Load waterfall palette",{}, {},"Palette (*.pal)|*.pal",wxFD_OPEN|wxFD_FILE_MUST_EXIST);if(file.ShowModal()!=wxID_OK){palette->SetSelection(last);return;}path=file.GetPath().ToStdString();}
        else if(selected>0&&selected<=static_cast<int>(paletteFiles.size()))path=paletteFiles[selected-1].ToStdString();
        else if(selected>0)path=preferences_.waterfallPalette;
        if(waterfall_->loadPalette(path)){last=selected;preferences_.waterfallPalette=(selected==custom||selected>static_cast<int>(paletteFiles.size()))?path:path.empty()?std::string{}:wxFileName(wxString::FromUTF8(path)).GetFullName().ToStdString();if(!smokeTest_)saveSettings();}else wxMessageBox("Invalid palette file.","Waterfall",wxOK|wxICON_WARNING,this);
    });
    row->Add(palette, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(16));
    row->Add(label(waterfallControls_, "Drift (ms):"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
    drift_ = new wxSpinCtrl(waterfallControls_, wxID_ANY, {}, wxDefaultPosition, FromDIP(wxSize(98, -1)), wxSP_ARROW_KEYS, -30000, 30000, 0);
    row->Add(drift_, 0, wxALIGN_CENTER_VERTICAL);
    drift_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { apply({Operation::SetDrift, drift_->GetValue()}); });
    drift_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) { apply({Operation::SetDrift, drift_->GetValue()}, false); e.Skip(); });
    waterfallControls_->SetSizer(row); layout->Add(waterfallControls_, 0, wxEXPAND | wxTOP, FromDIP(9));
    timingControls_ = surface(panel); auto* timing = new wxBoxSizer(wxHORIZONTAL);
    timing->Add(label(timingControls_, "Time synchronization"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));
    button(timingControls_, timing, "Reset", [this] { apply({Operation::SetDrift, 0}); });
    button(timingControls_,timing,"Sync Minute",[this]{const int second=wxDateTime::UNow().ToUTC().GetSecond();apply({Operation::SetDrift,(second<30?-second:60-second)*1000});});
    button(timingControls_,timing,"Sync TX Start",[this]{const int period=mode(station_.state().speed).periodSeconds;const int pos=period-wxDateTime::UNow().ToUTC().GetSecond()%period;apply({Operation::SetDrift,pos*1000});});
    button(timingControls_,timing,"Sync TX End",[this]{const int period=mode(station_.state().speed).periodSeconds;const int pos=period-wxDateTime::UNow().ToUTC().GetSecond()%period;apply({Operation::SetDrift,(pos-2)*1000});});
    autoSyncButton_=button(timingControls_,timing,"Auto Drift",[this]{autoSync_=!autoSync_;syncDecodesLeft_=preferences_.autoSyncStopAfter;driftAverage_=station_.state().driftMs;driftObservations_=1;configureEngine();updateEngineStatus();},"Rolling receive synchronization for Normal / Slow. Stop count is set in Waterfall Display Settings.");
    qsyButton_=button(timingControls_,timing,"QSY",[this]{qsy();},"Move confirmed CAT dial and restore the configured QSY center offset, keeping the RF signal frequency unchanged.");
    timingControls_->SetSizer(timing); timingControls_->Hide(); layout->Add(timingControls_, 0, wxEXPAND | wxTOP, FromDIP(6));
    panel->SetSizer(layout);waterfallControls_->Hide();GetMenuBar()->Check(WaterfallControls,false);waterfall_->setDisplay(preferences_);return panel;
}

void MainFrame::apply(Command command, bool announce) {
    engine_.noteUserActivity();
    if(command.operation==Operation::Monitor&&command.number&&!audio_.tciInput&&!smokeTest_&&!canOpenInput(false,inputAuthorization())){
        if(inputPermissionPending_)return;inputPermissionPending_=true;wxWeakRef<MainFrame> frame(this);requestInputAuthorization([frame](InputAuthorization state){if(!frame)return;frame->inputPermissionPending_=false;if(canOpenInput(false,state))frame->apply({Operation::Monitor,1});else wxMessageBox("Microphone access is "+wxString::FromUTF8(authorizationName(state))+".\nEnable JS8call Pro in System Settings → Privacy & Security → Microphone, then try RX again.","Audio Input Permission",wxOK|wxICON_INFORMATION,frame.get());});refreshState();return;
    }
    if(command.operation==Operation::Monitor&&command.number){if(preferences_.restoreDialOnMonitor&&lastMonitoredDial_&&engine_.rigState().connected&&!engine_.status().framesRemaining){const auto result=station_.dispatch({Operation::SetDial,lastMonitoredDial_});if(!result.ok){SetStatusText(wxString::FromUTF8(result.message));return;}}}
    if(command.operation==Operation::Monitor&&!command.number)lastMonitoredDial_=station_.state().requestedDialHz;
    if(command.operation==Operation::Spot){reportingSettings_.enabled=command.number!=0;configureEngine();updateEngineStatus();if(!smokeTest_)saveSettings();return;}
    if((command.operation==Operation::RepeatCq&&command.number)||(command.operation==Operation::Heartbeat&&command.number&&engine_.messagingStatus().settings.pauseDuringQso)){clearSelectedStation();}
    if(engine_.status().framesRemaining&&preferences_.txQsyAllowed&&(command.operation==Operation::SetDial||command.operation==Operation::SetOffset)){auto next=pendingRetune_.value_or(std::pair{station_.state().requestedDialHz,station_.state().offsetHz});if(command.operation==Operation::SetDial)next.first=command.number;else next.second=command.number;const auto result=engine_.retargetTransmit(next.first,next.second);if(result.ok)pendingRetune_=next;SetStatusText(wxString::FromUTF8(result.message));refreshState();return;}
    if (engine_.status().framesRemaining && (command.operation == Operation::SetDial || command.operation == Operation::SetOffset
        || command.operation == Operation::SetSpeed || command.operation == Operation::SetDrift)) {
        SetStatusText("Halt transmission before changing frequency, offset, speed or timing."); refreshState(); return;
    }
    if(command.operation==Operation::Halt)pendingRetune_.reset();
    configureEngine();
    const auto result = station_.dispatch(command);
    if(result.ok&&command.operation==Operation::Monitor&&command.number)lastMonitoredDial_=station_.state().requestedDialHz;
    if(result.ok&&command.operation==Operation::Halt){composer_->ChangeValue("");station_.dispatch({Operation::SetDraft,0,""});updateComposerStats();}
    configureEngine();
    refreshState();
    if (announce || !result.ok) SetStatusText(wxString::FromUTF8(result.message), 0);
}
void MainFrame::configureEngine() {
    if(!selectedCall_.empty()&&!callSelectedTimes_.contains(selectedCall_))callSelectedTimes_[selectedCall_]=wxGetUTCTimeMillis().GetValue();
    const auto currentBand=bandForFrequency(station_.state().requestedDialHz);
    if(currentBand!=activityBand_){if(preferences_.txPowerMemory){txLevels_[activityBand_]=audio_.attenuationDb;if(txLevels_.contains(currentBand))audio_.attenuationDb=txLevels_[currentBand];}if(preferences_.tunePowerMemory){tuneLevels_[activityBand_]=audio_.tuneAttenuationDb;if(tuneLevels_.contains(currentBand))audio_.tuneAttenuationDb=tuneLevels_[currentBand];}bandCache_[activityBand_]={std::move(bandActivity_),std::move(callActivity_)};auto& cached=bandCache_[currentBand];bandActivity_=cached.first;callActivity_=cached.second;clearSelectedStation();activityBand_=currentBand;if(bandTable_)renderActivities();}
    if(autoSync_&&!multiDecode_&&station_.state().speed!=Speed::Normal&&station_.state().speed!=Speed::Slow)autoSync_=false;
    engine_.configure({station_.state(),audio_,multiDecode_,selectedCall_,rig_,autoSync_,preferences_.decodeAttempts,preferences_.mfi,!preferences_.avoidForcedIdentify,preferences_.filterFollow?-1:preferences_.filterCenter,preferences_.waterfallFps,preferences_.enhancedDecoder,preferences_.eot});
    reportingService_.dialChanged(station_.state().requestedDialHz,station_.state().speed);
    api_.rig(station_.state().requestedDialHz,automaticTxOffset_.value_or(station_.state().offsetHz),engine_.rigState().ptt,wxGetUTCTimeMillis().GetValue(),false);
    if(!smokeTest_&&(appliedReporting_!=reportingSettings_||reportingStation_!=station_.state().settings)){reportingService_.configure(reportingSettings_,station_.state().settings);appliedReporting_=reportingSettings_;reportingStation_=station_.state().settings;}
}
void MainFrame::updateEngineStatus() {
    if(txGain_){const auto state=engine_.status();txGain_->setTuning(state.tuning);txGain_->setValue(state.tuning?audio_.tuneGainDb:audio_.txGainDb);}
    const auto s = engine_.status();
    if(s.transmitError.empty())loggedTransmitError_.clear();
    else if(s.transmitError!=loggedTransmitError_&&!s.transmitting&&!engine_.rigState().transmitActive) {
        if(const auto store=engine_.messageStore()) {
            std::ofstream log(std::filesystem::path(store->directory())/"TX-DIAGNOSTICS.log",std::ios::app);
            log<<utcText(wxGetUTCTimeMillis().GetValue())<<" · "<<oneLine(s.transmitError)
               <<" · rig="<<rig_.model<<" · endpoint="<<rig_.device<<" · output="<<(audio_.tciOutput?"TCI":"PortAudio")
               <<" · attenuation="<<audio_.attenuationDb<<" dB\n";
            if(log)loggedTransmitError_=s.transmitError;
        }
    }
    const bool releasing=!s.framesRemaining&&(engine_.rigState().ptt||engine_.rigState().transmitActive);
    engineState_->ChangeValue(releasing?"Releasing PTT":!s.transmitError.empty()?"TX FAULT":s.transmitting ? "Transmitting" : (s.framesRemaining ? "TX queued" : (s.decoding ? "Decoding" : (s.monitoring ? "Receiving" : "RX stopped"))));
    engineState_->setState((s.transmitting||releasing||!s.transmitError.empty())?ReadoutState::Transmit:s.framesRemaining?ReadoutState::Queued:(s.monitoring||s.decoding)?ReadoutState::Receive:ReadoutState::Neutral);
    engineState_->SetToolTip(wxString::FromUTF8(s.transmitError.empty()?s.message:s.transmitError));
    inputMeter_->setTransmitting(s.transmitting);
    rx_->SetLabel(s.monitoring ? "Stop RX" : "RX");
    tx_->SetLabel(s.armed ? "TX Armed" : "TX Enable");
    tx_->setTxIndicator(s.transmitting||engine_.rigState().ptt);
    spot_->setTone(reportingSettings_.enabled?ButtonTone::Primary:ButtonTone::Neutral);spot_->SetToolTip(wxString::FromUTF8(reportingService_.status()));GetMenuBar()->Check(ReportingSpot,reportingSettings_.enabled);
    send_->Enable(s.armed && engine_.transmitReady().ok && !s.framesRemaining && !station_.state().draft.empty()
        && !station_.state().settings.callsign.empty() && !station_.state().settings.grid.empty());
    composer_->SetEditable(s.framesRemaining == 0||s.messageEnded||engine_.typeaheadAllowed());
    const auto radioLocked = engine_.rigState().transmitActive || engine_.rigState().ptt;
    const bool canQsy=preferences_.txQsyAllowed&&engine_.canRetargetTransmit();
    dial_->Enable(canQsy||(!s.framesRemaining&&!radioLocked)); band_->Enable(canQsy||(!s.framesRemaining&&!radioLocked)); speed_->Enable(!s.framesRemaining);
    offset_->Enable(!s.framesRemaining||canQsy); drift_->Enable(!s.framesRemaining);
    const auto rigState = engine_.rigState();
    cat_->SetLabel(rigState.connected ? "CAT ON" : "CAT"); cat_->Enable(!s.framesRemaining && !rigState.busy);
    tune_->Enable(s.tuning || (s.armed && !s.framesRemaining && engine_.transmitReady().ok));
    tune_->SetLabel(s.tuning ? "Stop TUNE" : "TUNE");
    qsyButton_->Enable(!s.framesRemaining&&rigState.connected&&rigState.frequencyKnown&&!rigState.busy);
    autoSyncButton_->Enable(!s.framesRemaining&&(multiDecode_||station_.state().speed==Speed::Normal||station_.state().speed==Speed::Slow));autoSyncButton_->SetLabel(autoSync_?"Stop Auto Drift":"Auto Drift");autoSyncButton_->setTone(autoSync_?ButtonTone::Primary:ButtonTone::Neutral);
    GetMenuBar()->Check(TuneRig,s.tuning); GetMenuBar()->Enable(ConnectRig,!s.framesRemaining && !rigState.busy);
    GetMenuBar()->Enable(DisconnectRig,!s.framesRemaining && rigState.connected);
    GetMenuBar()->Enable(TuneRig,tune_->IsEnabled());
    const bool composing=!s.framesRemaining;
    const auto heard=callActivity_.find(selectedCall_);const auto aging=engine_.messagingStatus().settings.callsignAgingMinutes;
    const bool recent=heard!=callActivity_.end()&&activityFresh(heard->second,aging,wxGetUTCTimeMillis().GetValue());
    reply_->Enable(composing&&!selectedCall_.empty());snr_->Enable(composing&&recent);directed_->Enable(composing&&!selectedCall_.empty());
    directed_->SetToolTip(selectedCall_.empty()?"Select a station in Band or Call Activity for directed messages.":"Directed messages to "+wxString::FromUTF8(selectedCall_)+": SNR?, INFO?, GRID?, STATUS?, messages and acknowledgments.");
    info_->Enable(composing&&!station_.state().settings.info.empty());status_->Enable(composing&&!station_.state().settings.status.empty());
    cq_->Enable(composing);
    const auto messages=engine_.messagingStatus();if(cq_){cq_->setTone(messages.settings.cqEnabled?ButtonTone::Primary:ButtonTone::Neutral);wxString text="CQ";if(messages.settings.cqEnabled&&messages.nextCqMs){const auto seconds=std::max(0LL,(messages.nextCqMs-wxGetUTCTimeMillis().GetValue()+999)/1000);text=wxString::Format("CQ %02lld:%02lld",seconds/60,seconds%60);}cq_->SetLabel(text);}
    autoReply_->setTone(messages.settings.autoReply ? ButtonTone::Primary : ButtonTone::Neutral);
    heartbeatMode_->setTone(messages.settings.heartbeatNetworking ? ButtonTone::Primary : ButtonTone::Neutral);
    heartbeatAck_->Enable(mode(station_.state().speed).heartbeat&&messages.settings.heartbeatNetworking&&messages.settings.autoReply);
    heartbeatAck_->setTone(messages.settings.heartbeatAcks ? ButtonTone::Primary : ButtonTone::Neutral);
    GetMenuBar()->Enable(MessageHb,mode(station_.state().speed).heartbeat);GetMenuBar()->Enable(MessageAck,heartbeatAck_->IsEnabled());
    GetMenuBar()->Check(MessageAuto,messages.settings.autoReply);GetMenuBar()->Check(MessageHb,messages.settings.heartbeatNetworking);GetMenuBar()->Check(MessageAck,messages.settings.heartbeatAcks);GetMenuBar()->Check(RepeatCq,messages.settings.cqEnabled);
    GetMenuBar()->Enable(HeartbeatNow,mode(station_.state().speed).heartbeat);
    inboxButton_->SetLabel(messages.unread ? wxString::Format("Inbox (%d)",messages.unread) : "Inbox");
    queueButton_->SetLabel(messages.pending.empty() ? "Queue" : wxString::Format("Queue (%zu)",messages.pending.size()));
    syncApprovals(messages);
    GetMenuBar()->Check(EnhancedRx,preferences_.enhancedDecoder);
    GetMenuBar()->Check(MonitorRx,s.monitoring); GetMenuBar()->Check(Transmitter,s.armed);
    if (rigState.fault) SetStatusText(wxString::FromUTF8(rigState.message),0);
    else if (!s.message.empty()) SetStatusText(wxString::FromUTF8(s.message),0);
    SetStatusText(s.replay ? "Audio: WAV replay" : (s.monitoring || s.transmitting ? ((audio_.tciInput || audio_.tciOutput) ? "Audio: TCI 48 kHz" : "Audio: 48 kHz") : "Audio: stopped"),2);
    SetStatusText(s.decoding ? "Decoding…" : "Mode: " + wxString::FromUTF8(mode(station_.state().speed).name),3);
    const auto remaining=std::max<wxLongLong_t>(0,(messages.nextHeartbeatMs-wxGetUTCTimeMillis().GetValue())/1000);
    hb_->SetLabel(messages.settings.heartbeats&&messages.settings.heartbeatMinutes>0 ? wxString::Format("HB %02lld:%02lld",remaining/60,remaining%60) : "HB");
    hb_->Enable(composing&&mode(station_.state().speed).heartbeat);
    if(messages.heartbeatPaused)hb_->SetLabel("HB PAUSED");
    hb_->setTone(messages.settings.heartbeats?ButtonTone::Primary:ButtonTone::Neutral);
    wxString automationText="JS8 MODEM READY";
    if(messages.settings.autoReply)automationText="AUTO READY";
    if(messages.settings.heartbeats&&messages.nextHeartbeatMs)automationText=wxString::Format("HB %lld:%02lld",remaining/60,remaining%60);
    if(messages.watchdog)automationText="IDLE WATCHDOG";
    if(s.framesRemaining)automationText=wxString::Format("TX: %d frames",s.framesRemaining);
    if(autoSync_)automationText="AUTOMATIC DRIFT";
    SetStatusText(automationText,5);
}
void MainFrame::syncApprovals(const MessagingStatus& status){
    const auto now=wxGetUTCTimeMillis().GetValue();
    if(replyConfirmation_){
        const auto found=std::find_if(status.pending.begin(),status.pending.end(),[this](const auto& p){return p.id==replyConfirmation_->messageId();});
        replyConfirmation_->update(found==status.pending.end()?nullptr:&*found,now);return;
    }
    for(const auto& p:status.pending)if(!p.approved&&p.approvalDeadlineMs>now){
        replyConfirmation_=new ReplyConfirmation(this,p,preferences_.theme,[this,id=p.id](bool yes){engine_.approveMessage(id,yes,false,true);});replyConfirmation_->Show();return;
    }
}
void MainFrame::setTheme(UiTheme theme) {
    preferences_.theme = theme;
#if wxCHECK_VERSION(3, 3, 0)
    wxTheApp->SetAppearance(theme != UiTheme::Light ? wxApp::Appearance::Dark : wxApp::Appearance::Light);
#endif
    applyWindowTheme(*this,theme);
    renderActivities();
    themeChoice_->SetSelection(static_cast<int>(theme));
    GetMenuBar()->Check(theme==UiTheme::Gray?GrayTheme:theme==UiTheme::Dark?DarkTheme:LightTheme,true);
    if (!smokeTest_) saveSettings();
}
void MainFrame::applyFonts() {
    receive_->SetFont(consoleFont(preferences_.consoleFace,preferences_.receivePoints));
    composer_->SetFont(consoleFont(preferences_.consoleFace,preferences_.sendPoints));
    receive_->SetMinSize(FromDIP(wxSize(-1,std::max(96,preferences_.receivePoints*4+16))));
    composer_->SetMinSize(FromDIP(wxSize(-1,std::max(34,preferences_.sendPoints*2+10))));
    for (auto* table : {bandTable_,callTable_}) {
        static_cast<ActivityStore*>(table->GetStore())->prefs=preferences_;
        table->SetFont(consoleFont(preferences_.consoleFace,preferences_.activityPoints));
        fitTable(table,table==bandTable_?5:0);
        table->Refresh();
    }
    root_->Layout();fitPanelSizes(); Refresh();
}
void MainFrame::changeFont(int panel, int delta) {
    int& value = panel == 0 ? preferences_.receivePoints : (panel == 1 ? preferences_.sendPoints : preferences_.activityPoints);
    value = std::clamp(value+delta,8,28); applyFonts();
    if (!smokeTest_) saveSettings();
}
void MainFrame::fontSettings() {
    wxDialog dialog(this,wxID_ANY,"Console Fonts"); auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* faceLayout=new wxBoxSizer(wxVERTICAL);auto* face=consoleFontChooser(&dialog,faceLayout,preferences_.consoleFace);layout->Add(faceLayout,0,wxEXPAND|wxALL,FromDIP(20));
    auto* fields = new wxFlexGridSizer(2,FromDIP(12),FromDIP(16));
    const auto size = [&](const char* name,int value) {
        fields->Add(new wxStaticText(&dialog,wxID_ANY,name),0,wxALIGN_CENTER_VERTICAL);
        auto* spin = new wxSpinCtrl(&dialog,wxID_ANY,{},wxDefaultPosition,FromDIP(wxSize(100,-1)),wxSP_ARROW_KEYS,8,28,value);
        fields->Add(spin); return spin;
    };
    auto* receive = size("Receive (pt)",preferences_.receivePoints);
    auto* send = size("Send (pt)",preferences_.sendPoints);
    auto* activity = size("Activity tables (pt)",preferences_.activityPoints);
    layout->Add(fields,0,wxALL,FromDIP(20)); layout->Add(dialog.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,FromDIP(12));
    dialog.SetSizerAndFit(layout); applyWindowTheme(dialog,preferences_.theme);
    if (dialog.ShowModal() == wxID_OK) {
        preferences_.consoleFace=face->GetStringSelection().ToStdString();
        preferences_.receivePoints = receive->GetValue(); preferences_.sendPoints = send->GetValue(); preferences_.activityPoints = activity->GetValue();
        applyFonts(); if (!smokeTest_) saveSettings();
    }
}
Result MainFrame::replayAudio(const std::string& path, bool realtime) {
    configureEngine(); waterfall_->clearData(); return engine_.replay(path,realtime);
}
void MainFrame::receiveActivity(const Activity& activity) {
    stationMap_.receive(activity,wxGetUTCTimeMillis().GetValue());
    api_.activity(activity,preferences_.eot);
    if(!activity.replay && !station_.state().settings.callsign.empty() && baseCall(activity.from)==baseCall(station_.state().settings.callsign)
        && lastOwnTransmitMs_ && std::llabs(activity.lastUtcMs-lastOwnTransmitMs_)<5*mode(activity.speed).periodSeconds*1000LL)return;
    // A decoded stream can drift by a few Hz between frames. Keep its complete text in one band row.
    const auto bandRow=std::find_if(bandActivity_.begin(),bandActivity_.end(),[&](const auto& entry){return entry.second.messageId==activity.messageId;});
    if(bandRow!=bandActivity_.end())bandRow->second=activity;
    else bandActivity_[{static_cast<int>(activity.speed),activity.offsetHz}] = activity;
    const auto previous=callActivity_.find(activity.from);const bool isNew=previous==callActivity_.end();
    const bool toMe=!activity.to.empty()&&(activity.to==station_.state().settings.callsign||activity.to==baseCall(station_.state().settings.callsign));
    if (!activity.from.empty() && activity.from != "<....>" && validCallsign(activity.from)) {
        auto value=activity;if(previous!=callActivity_.end()){if(value.grid.empty())value.grid=previous->second.grid;value.ackUtc=previous->second.ackUtc;value.cqUtc=previous->second.cqUtc;}
        if(toMe)value.ackUtc=value.lastUtcMs;if(value.command==" CQ")value.cqUtc=value.lastUtcMs;
        callActivity_[activity.from] = std::move(value);
    }
    if(activity.complete&&activity.checksumValid&&activity.sequenceValid&&!activity.replay) {
        reportingService_.receive(activity);

        if(!smokeTest_) {
            if(preferences_.notifyCq&&activity.command==" CQ")notify("CQ message",wxString::FromUTF8(activity.text));
            if(preferences_.notifyHeartbeat&&activity.command==" HEARTBEAT")notify("Heartbeat",wxString::FromUTF8(activity.text));
            if(preferences_.notifyWorked&&worked_.contains(activity.from))notify("Worked callsign",wxString::FromUTF8(activity.from));
            if(isNew&&preferences_.notifyNew)notify("New callsign",wxString::FromUTF8(activity.from));
            if(toMe&&preferences_.notifyDirected)notify("Directed message",wxString::FromUTF8(activity.text));
            if(toMe&&activity.command==" ACK"&&preferences_.notifyAck)notify("Acknowledgment",wxString::FromUTF8(activity.from));
            if(toMe&&activity.command==" MSG"&&preferences_.notifyInbox)notify("New inbox message",wxString::FromUTF8(activity.from));
        }
    }
    const auto found = std::find_if(transcript_.begin(),transcript_.end(),[&](const auto& a) { return a.messageId == activity.messageId; });
    if (found != transcript_.end()) *found = activity; else transcript_.push_back(activity);
    if (transcript_.size() > 1000) transcript_.erase(transcript_.begin());
    if (bandActivity_.size() > 500) bandActivity_.erase(bandActivity_.begin());
    if (callActivity_.size() > 500) callActivity_.erase(callActivity_.begin());
    renderActivities(); renderTranscript();
}
void MainFrame::clearReceiveActivity() {
    importedTranscript_.clear();transcript_.clear();renderTranscript();
    if(!engine_.status().framesRemaining){composer_->ChangeValue("");station_.dispatch({Operation::SetDraft,0,""});engine_.discardPrepared();configureEngine();updateComposerStats();}
    if(!smokeTest_)sessionSave();
}
void MainFrame::clearSelectedStation() {
    callSelectedTimes_.erase(selectedCall_);selectedCall_.clear();const bool wasRendering=renderingActivities_;renderingActivities_=true;
    if(callTable_)callTable_->UnselectAll();if(bandTable_)bandTable_->UnselectAll();renderingActivities_=wasRendering;
}
void MainFrame::unselectStation() {
    clearSelectedStation();
    configureEngine();
    // Remove the selection's aging exemption immediately, without erasing data.
    renderActivities();
    refreshState();
}
void MainFrame::updateSelectionControls() {
    const bool selected=!selectedCall_.empty()||callTable_->GetSelectedRow()!=wxNOT_FOUND||bandTable_->GetSelectedRow()!=wxNOT_FOUND;
    unselect_->Enable(selected);
    GetMenuBar()->Enable(DeselectStation,selected);
}
void MainFrame::activateSelectedStation() {
    if(!selectedCall_.empty())insertMessage(wxString::FromUTF8(selectedCall_));
}
void MainFrame::selectBandStation(int row) {
    if(row<0||row>=static_cast<int>(bandRows_.size()))return;
    const auto& signal=bandRows_[row];const auto threshold=mode(signal.speed).receiveThresholdHz;
    const Activity* latest=nullptr;
    for(const auto& [call,a]:callActivity_)if(std::abs(a.offsetHz-signal.offsetHz)<=threshold&&(!latest||a.lastUtcMs>latest->lastUtcMs||(a.lastUtcMs==latest->lastUtcMs&&a.from<latest->from)))latest=&a;
    selectedCall_=latest?latest->from:std::string{};
    renderingActivities_=true;callTable_->UnselectAll();renderingActivities_=false;
    configureEngine();refreshState();
}
void MainFrame::renderActivities() {
    if(engine_.messageStore()->metadataRevision()!=metadataRevision_)refreshContacts();
    renderingActivities_=true;
    std::optional<std::pair<Speed,int>> selectedBand;
    const bool hadCallSelection=callTable_->GetSelectedRow()!=wxNOT_FOUND;
    const int previousRow=bandTable_->GetSelectedRow();if(previousRow>=0&&previousRow<static_cast<int>(bandRows_.size()))selectedBand={{bandRows_[previousRow].speed,bandRows_[previousRow].offsetHz}};
    const auto now=wxGetUTCTimeMillis().GetValue();const auto prefs=engine_.messagingStatus().settings;
    const auto age=[now](const Activity& a){return wxString::FromUTF8(activityAge(activityTimestamp(a),now));};
    const auto store=engine_.messageStore();const auto call=station_.state().settings.callsign;const auto revision=store->inboxRevision();
    if(revision!=activityInboxRevision_||call!=activityInboxStation_||(activityInbox_.nextExpiryMs&&now>=activityInbox_.nextExpiryMs)){
        activityInbox_=activityInbox(store->inbox(),call,now,call==activityInboxStation_?&activityInbox_:nullptr);activityInboxRevision_=revision;activityInboxStation_=call;
    }
    bandRows_.clear();callRows_.clear();
    const auto selectedOffset=selectedBand?std::optional<int>(selectedBand->second):std::nullopt;
    for(const auto& [key,a]:bandActivity_)if(bandActivityVisible(a,prefs.activityAgingMinutes,selectedOffset,preferences_.showHeartbeats,now))bandRows_.push_back(a);
    auto visibleCalls=callActivity_;for(const auto& [call,a]:activityInbox_.recovered)if(!visibleCalls.contains(call))visibleCalls[call]=a;
    for(const auto& [call,a]:visibleCalls)if(!call.starts_with("@")&&callActivityVisible(a,prefs.callsignAgingMinutes,selectedCall_,activityInbox_,now)){auto display=a;display.grid=callMetadata(call,a.grid,worked_,contacts_).grid;callRows_.push_back(std::move(display));}
    sortActivityRows(bandRows_,preferences_.bandSort,preferences_.bandReverse,false,activityInbox_,station_.state().settings.grid);
    sortActivityRows(callRows_,preferences_.callSort,preferences_.callReverse,true,activityInbox_,station_.state().settings.grid);
    std::vector<Activity> groupRows;for(const auto& call:subscribedGroups(prefs)){Activity row;row.from=call;groupRows.push_back(row);}callRows_.insert(callRows_.begin(),groupRows.begin(),groupRows.end());
    static_cast<ActivityStore*>(bandTable_->GetStore())->prefs=preferences_;static_cast<ActivityStore*>(callTable_->GetStore())->prefs=preferences_;
    bandTable_->Freeze();bandTable_->DeleteAllItems();
    for(const auto& a:bandRows_){wxVector<wxVariant> row;for(const auto& text:wxArrayString{wxString::Format("%d",a.offsetHz),age(a),wxString::FromUTF8(activitySignalText(a.snr)),wxString::FromUTF8(activityDriftText(a.driftSeconds)),wxString::FromUTF8(mode(a.speed).name),wxString::FromUTF8(bandActivityText(a,preferences_.eot,preferences_.mfi))})row.push_back(wxVariant(text));bandTable_->AppendItem(row,activityHighlight(a,preferences_,station_.state().settings.callsign));}bandTable_->Thaw();
    if(selectedBand)for(unsigned i=0;i<bandRows_.size();++i)if(bandRows_[i].speed==selectedBand->first&&bandRows_[i].offsetHz==selectedBand->second){bandTable_->SelectRow(i);break;}
    callTable_->Freeze();callTable_->DeleteAllItems();unsigned index=0,selected=0;bool hasSelection=false;
    for(const auto& a:callRows_){const auto& call=a.from;
        if(validGroupAddress(call)){wxVector<wxVariant> row;for(unsigned column=0;column<callTable_->GetColumnCount();++column)row.push_back(wxVariant(column==0?wxString::FromUTF8(call):column==4&&activityInbox_.has(call)?wxString::FromUTF8("⚑"):wxString{}));callTable_->AppendItem(row);if(call==selectedCall_){selected=index;hasSelection=true;}++index;continue;}
        const auto detail=callMetadata(call,a.grid,worked_,contacts_);const auto v=gridVector(station_.state().settings.grid,detail.grid,preferences_.miles);
        wxVector<wxVariant> row;for(const auto& text:wxArrayString{wxString::FromUTF8(call),wxString::FromUTF8(activitySignalText(a.snr)),wxString::FromUTF8(detail.grid).Left(4),age(a),wxString::FromUTF8(callActivityFlag(a,activityInbox_.has(call),now)),wxString::Format("%d",a.offsetHz),wxString::FromUTF8(activityDriftText(a.driftSeconds)),wxString::FromUTF8(mode(a.speed).name),wxString::FromUTF8(v.distance),wxString::FromUTF8(v.bearing),detail.worked?"✓":"",wxString::FromUTF8(detail.name),wxString::FromUTF8(detail.comments)})row.push_back(wxVariant(text));callTable_->AppendItem(row,activityHighlight(a,preferences_,station_.state().settings.callsign));if(call==selectedCall_){selected=index;hasSelection=true;}++index;
    }
    if(hasSelection&&(!selectedBand||hadCallSelection))callTable_->SelectRow(selected);callTable_->Thaw();fitTable(bandTable_,5);fitTable(callTable_,0);renderingActivities_=false;
    updateSelectionControls();
}
void MainFrame::renderTranscript() {
    // Legacy text imports lack recipient and frequency metadata. Keep them in
    // saved history, but do not leak unclassifiable traffic into this view.
    wxString text=receiveFilter_?wxString{}:wxString::FromUTF8(importedTranscript_);if(!text.empty())text+="\n";
    wxString full=text;std::vector<RevealLine> lines;std::vector<const Activity*> visible;std::set<std::uint64_t> retained;
    const auto& selected=station_.state();const bool changed=receiveSelection_!=selected.offsetHz||receiveDial_!=selected.requestedDialHz||receiveCall_!=selected.settings.callsign;
    receiveSelection_=selected.offsetHz;receiveDial_=selected.requestedDialHz;receiveCall_=selected.settings.callsign;
    for (const auto& a : transcript_) {
        retained.insert(a.messageId);
        if(receiveFilter_){
            if(receiveInView(a,selected))receiveVisibleIds_.insert(a.messageId);
            if(!receiveVisibleIds_.contains(a.messageId))continue;
        }
        wxString body=wxString::FromUTF8(wireText(a.text));
        if(!a.checksumValid)body+=" [checksum failed]";else if(!a.sequenceValid)body+=" "+wxString::FromUTF8(preferences_.mfi);else if(a.complete)body+="  "+wxString::FromUTF8(preferences_.eot);
        if(a.lowConfidence)body+=" [low confidence]";
        lines.push_back({a.messageId,body.ToStdString(wxConvUTF8),!a.transmitted&&!firstReceiveRender_&&!changed});visible.push_back(&a);
    }
    std::erase_if(receiveVisibleIds_,[&](auto id){return !retained.contains(id);});
    receiveReveal_.sync(lines);firstReceiveRender_=false;
    for(std::size_t i=0;i<visible.size();++i){const auto& a=*visible[i];const auto prefix="["+wxDateTime(wxLongLong(a.utcMs)).ToUTC().Format("%H:%M:%S")+"] ";
        full+=prefix+wxString::FromUTF8(lines[i].text)+"\n";
        const auto shown=receiveReveal_.visible(a.messageId);if(!shown.empty())text+=prefix+wxString::FromUTF8(shown)+"\n";
    }
    decodedReceiveText_=full.ToStdString(wxConvUTF8);
    const auto insertion = receive_->GetInsertionPoint();
    const bool atEnd = !receive_->HasFocus() || insertion == receive_->GetLastPosition();
    const auto previous=receive_->GetValue();
    if(previous==text)return;
    // Patch the changed fragment in place. A newly decoded frame can extend an
    // earlier line while another station is active; retain first-seen order and
    // avoid clearing/repainting the whole transcript on every partial update.
    std::size_t begin=0,oldEnd=previous.length(),newEnd=text.length();
    while(begin<oldEnd&&begin<newEnd&&previous[begin]==text[begin])++begin;
    while(oldEnd>begin&&newEnd>begin&&previous[oldEnd-1]==text[newEnd-1]){--oldEnd;--newEnd;}
    long selectedFrom=0,selectedTo=0;receive_->GetSelection(&selectedFrom,&selectedTo);
    receive_->Replace(begin,oldEnd,text.Mid(begin,newEnd-begin));
    if (atEnd) {
        receive_->SetInsertionPointEnd();receive_->ShowPosition(receive_->GetLastPosition());
        // AppKit lays out replacement text after this event returns.
        receive_->CallAfter([this]{if(!receive_->HasFocus())receive_->ShowPosition(receive_->GetLastPosition());});
    }
    else {
        const auto position=[&](long p){if(p<=long(begin))return p;if(p>=long(oldEnd))return p+long(newEnd)-long(oldEnd);return long(begin)+std::min(p-long(begin),long(newEnd-begin));};
        receive_->SetSelection(std::min(position(selectedFrom),receive_->GetLastPosition()),std::min(position(selectedTo),receive_->GetLastPosition()));
    }
}
void MainFrame::refreshState() {
    updateSelectionControls();
    GetMenuBar()->Check(MultiDecode,multiDecode_);
    GetMenuBar()->Check(HoppingEnabled,hoppingEnabled_);
    const auto& s = station_.state();
    if(receive_&&(receiveSelection_!=s.offsetHz||receiveDial_!=s.requestedDialHz||receiveCall_!=s.settings.callsign))renderTranscript();
    for(std::size_t i=0;i<modes.size();++i)GetMenuBar()->Check(ModeNormal+i,modes[i].speed==s.speed);
    dial_->ChangeValue(wxString::FromUTF8(formatDial(s.requestedDialHz)));
    int index = static_cast<int>(frequencies_.size());
    for (std::size_t i = 0; i < frequencies_.size(); ++i) if (frequencies_[i].dialHz == s.requestedDialHz) index = static_cast<int>(i);
    band_->SetSelection(index);
    const auto bandName = index < static_cast<int>(frequencies_.size()) ? wxString::FromUTF8(frequencies_[index].name) : "Custom";
    bandHeading_->SetLabel("Band Activity (" + bandName + ")");
    callsHeading_->SetLabel("Call Activity (" + bandName + ")");
    for (std::size_t i = 0; i < modes.size(); ++i) if (modes[i].speed == s.speed) {
        speed_->SetSelection(static_cast<int>(i));
    }
    const auto call = s.settings.callsign.empty() ? "Station not configured" : s.settings.callsign + " / " + s.settings.grid;
    SetTitle(wxString(JS8PRO_TITLE)+" — "+wxString::FromUTF8(call)+(configuration_.empty()?wxString{}:" — "+configuration_));
    stationMap_.identity(s.settings.callsign,s.settings.grid);
    offset_->SetValue(automaticTxOffset_.value_or(s.offsetHz));filterWidth_->SetRange(minimumFilterWidth(s.speed),5000);filterWidth_->SetValue(s.filterWidthHz);filterWidth_->Enable(s.filterEnabled);drift_->SetValue(s.driftMs);
    filter_->SetValue(s.filterEnabled);
    waterfall_->setFilter(preferences_.filterFollow?automaticTxOffset_.value_or(s.offsetHz):preferences_.filterCenter,preferences_.filterOpacity);
    waterfall_->setSelection(automaticTxOffset_.value_or(s.offsetHz), s.filterEnabled, s.filterWidthHz);
    hb_->Enable(mode(s.speed).heartbeat&&!engine_.status().framesRemaining);
    heartbeatMode_->Enable(mode(s.speed).heartbeat);
    inputGain_->setValue(audio_.inputGainDb);
    txGain_->setTuning(engine_.status().tuning);
    txGain_->setValue(engine_.status().tuning?audio_.tuneGainDb:audio_.txGainDb);
    SetStatusText("Mode: " + wxString::FromUTF8(mode(s.speed).name), 3);
    updateEngineStatus();
    root_->Layout();
}
void MainFrame::tick() {
    stationMap_.tick(wxGetUTCTimeMillis().GetValue());if(mapWindow_&&mapRevision_!=stationMap_.revision){mapRevision_=stationMap_.revision;mapWindow_->synchronize();}
    if(engine_.messageStore()->metadataRevision()!=metadataRevision_){refreshContacts();renderActivities();refreshState();}
    online_.tick(smokeTest_,wxString::FromUTF8(station_.state().settings.grid),[this](wxString text){const wxString prefix="Weather bulletin draft ready: ";if(text.StartsWith(prefix)&&composer_->IsEditable()&&composer_->GetValue().empty()){draft(text.Mid(prefix.size()));SetStatusText("Weather bulletin draft prepared; review before sending.");}else SetStatusText(text);});
    if(const auto error=notificationPlayer_.error();!error.empty())SetStatusText("Notification audio: "+wxString::FromUTF8(error));
    tickBandHopping();
    const auto clock=wxGetUTCTimeMillis().GetValue();if(composerChanged_&&clock-composerChanged_>250){composerChanged_=0;updateComposerStats();}if(!smokeTest_&&clock-lastSessionSave_>30000){lastSessionSave_=clock;sessionSave();}
    for(const auto& spot:reportingService_.pollSpots())api_.spot(spot);
    utc_->SetLabel(wxDateTime::UNow().ToUTC().Format("%H:%M:%S UTC"));
    const auto radio = engine_.rigState();
    const auto audioStatus=engine_.status();const auto& state=station_.state();const bool transmitting=audioStatus.transmitting||radio.ptt;slotProgress_->update(slotTiming(clock,state.driftMs,state.speed,audioStatus.monitoring,transmitting),transmitting?ReadoutState::Transmit:audioStatus.monitoring?ReadoutState::Receive:audioStatus.framesRemaining?ReadoutState::Queued:ReadoutState::Neutral,state.speed);
    if (radio.revision != rigRevision_) {
        rigRevision_ = radio.revision;
        if (radio.fault && (engine_.status().armed || engine_.status().framesRemaining)) apply({Operation::EnableTransmitter,0});
        if (radio.connected && radio.frequencyKnown && !radio.transmitActive && !engine_.status().framesRemaining && !dial_->HasFocus()) {
            station_.confirmDial(radio.dialHz); configureEngine(); refreshState();
        }
        const auto catStatus = radio.fault ? "CAT: ERROR" : radio.busy ? "CAT: connecting" : radio.connected ?
            (radio.simulated ? "CAT: SIMULATOR" : !engine_.connectedRigConfiguration().model ? "PTT: ready" : radio.ptt ? "CAT: PTT ON" : "CAT: " + (radio.mode.empty() ? std::string("ready") : radio.mode)) : "CAT: disconnected";
        SetStatusText(wxString::FromUTF8(catStatus),1);
        cat_->SetToolTip(wxString::FromUTF8(radio.message));
        if (radio.fault) SetStatusText(wxString::FromUTF8(radio.message),0);
        reportingService_.dialChanged(station_.state().requestedDialHz,station_.state().speed);
    api_.rig(station_.state().requestedDialHz,automaticTxOffset_.value_or(station_.state().offsetHz),radio.ptt,wxGetUTCTimeMillis().GetValue(),false);
        if(radio.connected&&!radio.busy&&!radio.fault){if(startupRxPending_){startupRxPending_=false;apply({Operation::Monitor,1});}if(startupTxPending_){startupTxPending_=false;apply({Operation::EnableTransmitter,1});}}
        updateEngineStatus();
    }
    for (auto& event : engine_.poll()) {
        if (auto* spectrum = std::get_if<SpectrumFrame>(&event)) {
            if(audioChecking_){++audioCheckSpectra_;audioCheckRms_=std::max(audioCheckRms_,spectrum->rmsDbfs);}
            if(spectrum->transmitted!=engine_.status().transmitting)continue;
            inputMeter_->setTransmitting(spectrum->transmitted);
            SetStatusText(wxString::Format(spectrum->transmitted?"TX local: %.0f dBFS":"Input: %.0f dBFS",spectrum->rmsDbfs),4);
            inputMeter_->setLevel(spectrum->rmsDbfs,spectrum->clipped);
            waterfall_->append(std::move(*spectrum));
        } else if(const auto* retune=std::get_if<RetuneEvent>(&event)){if(pendingRetune_&&pendingRetune_->first==retune->dialHz&&pendingRetune_->second==retune->offsetHz)pendingRetune_.reset();station_.confirmDial(retune->dialHz);station_.dispatch({Operation::SetOffset,retune->offsetHz});configureEngine();refreshState();}
        else if (const auto* activity = std::get_if<Activity>(&event)) receiveActivity(*activity);
        else if(const auto* approval=std::get_if<ApprovalEvent>(&event))api_.confirmation(*approval);
        else if(const auto* ptt=std::get_if<PttEvent>(&event))api_.ptt(*ptt);
        else if(const auto* report=std::get_if<TransmitDiagnosticEvent>(&event)) {
            if(!smokeTest_)if(const auto store=engine_.messageStore()) {
                std::ofstream log(std::filesystem::path(store->directory())/"TX-DIAGNOSTICS.log",std::ios::app);
                log<<utcText(report->utcMs)<<" · id="<<report->id<<" · "<<oneLine(report->text)<<'\n';
            }
        }
        else if(const auto* boundary=std::get_if<TransmitLifecycleEvent>(&event))api_.lifecycle(*boundary);
        else if(const auto* tx=std::get_if<TransmitEvent>(&event))receiveTransmit(*tx);
        else if(const auto* prepared=std::get_if<PreparedMessageEvent>(&event)){if(station_.state().draft.empty())draft(wxString::FromUTF8(prepared->text));else engine_.discardPrepared();}
        else if(const auto* telemetry=std::get_if<DecodeTelemetry>(&event)){
            decodeTelemetry_=*telemetry;if(preferences_.decodeAttempts)waterfall_->decodeMarks(telemetry->marks);
            if(autoSync_&&!telemetry->replay&&!telemetry->driftCorrections.empty()&&!engine_.status().framesRemaining){
                for(const auto correction:telemetry->driftCorrections){driftAverage_=((driftObservations_-1)*driftAverage_+correction)/std::max(1,driftObservations_);driftObservations_=std::min(60,driftObservations_+1);--syncDecodesLeft_;}
                if(preferences_.autoSyncStopAfter>0&&syncDecodesLeft_<=0)autoSync_=false;
                station_.dispatch({Operation::SetDrift,std::clamp(driftAverage_,-30000,30000)});configureEngine();refreshState();
            }
            SetStatusText(wxString::Format("%s: %d decoded / %d ms",wxString::FromUTF8(mode(telemetry->speed).name),telemetry->decoded,telemetry->elapsedMs),3);
        }
        else updateEngineStatus();
    }
    const auto second = wxGetUTCTimeMillis().GetValue()/1000;
    processApi();
    if(audioChecking_&&wxGetUTCTimeMillis().GetValue()>=audioCheckDeadline_)finishAudioCheck();
    if (second != lastAgeSecond_) {
        lastAgeSecond_ = second;updateEngineStatus();if(second%15==0)api_.station(apiState());
        unsigned row = 0;
        const auto age = [second](const Activity& a) {
            return wxString::FromUTF8(activityAge(activityTimestamp(a),second*1000));
        };
        for (const auto& a : bandRows_) bandTable_->SetTextValue(age(a),row++,1);
        row = 0;
        for (const auto& a : callRows_) {if(!validGroupAddress(a.from))callTable_->SetTextValue(age(a),row,3);++row;}
        bool dirty=engine_.messageStore()->inboxRevision()!=activityInboxRevision_||(activityInbox_.nextExpiryMs&&clock>=activityInbox_.nextExpiryMs);
        const auto prefs=engine_.messagingStatus().settings;const auto selectedBand=bandTable_->GetSelectedRow();
        for(unsigned i=0;i<bandRows_.size();++i)if(int(i)!=selectedBand&&!bandActivityVisible(bandRows_[i],prefs.activityAgingMinutes,{},preferences_.showHeartbeats,clock))dirty=true;
        for(const auto& a:callRows_)if(!validGroupAddress(a.from)&&(!callActivityVisible(a,prefs.callsignAgingMinutes,selectedCall_,activityInbox_,clock)||callActivityFlag(a,activityInbox_.has(a.from),clock)!=callActivityFlag(a,activityInbox_.has(a.from),clock-1000)))dirty=true;
        if(dirty||second%15==0)renderActivities();
    }
}
void MainFrame::draft(const wxString& text) {
    composer_->SetValue(text.Upper()); composer_->SetFocus(); composer_->SetInsertionPointEnd();
    SetStatusText("Draft prepared.");
}
void MainFrame::showMap(){if(!mapWindow_)mapWindow_=new WorldMap(this,stationMap_,[this]{if(!smokeTest_)saveSettings();},smokeTest_,profileRoot_+"/map-cache");mapWindow_->synchronize();mapWindow_->Show();mapWindow_->Raise();}
void MainFrame::rebuildBands(){frequencies_=frequenciesForRegion(withGhostNetPresets(frequencyPresets(preferences_.frequencies)),preferences_.region);band_->Clear();for(const auto& f:frequencies_)band_->Append(wxString::FromUTF8(f.name));band_->Append("Custom");}
void MainFrame::userProfiles(){
    if(smokeTest_||!switchUserRadio_)return;
    wxDialog dialog(this,wxID_ANY,"User / Radio Profiles",wxDefaultPosition,FromDIP(wxSize(550,420)),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
    auto* layout=new wxBoxSizer(wxVERTICAL);auto entries=userRadioProfiles(usersRoot_.ToStdString());auto* list=new wxListBox(&dialog,wxID_ANY);
    const auto fill=[&]{list->Clear();for(const auto& e:entries)list->Append(wxString::FromUTF8((e.user.empty()?"Original user":e.user)+" / "+(e.radio.empty()?"Default radio":e.radio)));list->SetSelection(0);};fill();layout->Add(list,1,wxEXPAND|wxALL,12);
    auto* create=new wxButton(&dialog,wxID_ANY,"NEW USER / RADIO");layout->Add(create,0,wxLEFT|wxBOTTOM,12);
    create->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){const auto user=wxGetTextFromUser("User name (separate settings and history)","New profile",{},&dialog);if(user.empty())return;const auto radio=wxGetTextFromUser("Radio name","New profile",{},&dialog);if(radio.empty())return;try{UserRadio e{user.ToStdString(),radio.ToStdString()};auto path=userRadioPath(usersRoot_.ToStdString(),e);if(std::filesystem::exists(path))throw std::runtime_error("Profile already exists.");std::filesystem::create_directories(path);entries=userRadioProfiles(usersRoot_.ToStdString());fill();for(unsigned i=0;i<entries.size();++i)if(entries[i].user==e.user&&entries[i].radio==e.radio)list->SetSelection(i);}catch(const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"Profiles",wxOK|wxICON_WARNING,&dialog);}});
    auto* note=new wxStaticText(&dialog,wxID_ANY,"Each user/radio keeps its own station, CAT, audio, settings and history. New profiles start disconnected. Existing settings are preserved. Switching restarts Pro with RX, CAT and TX stopped.");note->Wrap(FromDIP(510));layout->Add(note,0,wxALL,12);layout->Add(dialog.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,12);dialog.SetSizer(layout);applyWindowTheme(dialog,preferences_.theme);if(dialog.ShowModal()==wxID_OK&&list->GetSelection()!=wxNOT_FOUND){const auto next=entries.at(list->GetSelection());saveSettings();switchUserRadio_(wxString::FromUTF8(next.user),wxString::FromUTF8(next.radio));Close();}
}
void MainFrame::configurations(){
    Profiles profiles(profileRoot_.ToStdString());
    wxDialog dialog(this,wxID_ANY,"Configurations",wxDefaultPosition,FromDIP(wxSize(620,460)),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
    auto* layout=new wxBoxSizer(wxVERTICAL);
    layout->Add(new wxStaticText(&dialog,wxID_ANY,"Configurations share this rig's inbox and logs.\nStartup follows each configuration’s explicit preferences.\nClone Into and Reset keep recoverable settings backups."),0,wxALL,FromDIP(12));
    auto* list=new wxListBox(&dialog,wxID_ANY);layout->Add(list,1,wxEXPAND|wxLEFT|wxRIGHT,FromDIP(12));
    std::vector<std::string> names;
    const auto refresh=[&]{names=profiles.names();list->Clear();for(const auto& name:names)list->Append(name.empty()?"Default":wxString::FromUTF8(name));const auto it=std::find(names.begin(),names.end(),configuration_.ToStdString());list->SetSelection(it==names.end()?0:int(it-names.begin()));};refresh();
    auto* actions=new wxGridSizer(3,FromDIP(6),FromDIP(6));
    const auto edit=[&](const wxString& title){wxTextEntryDialog input(&dialog,"Configuration name",title);return input.ShowModal()==wxID_OK?input.GetValue().ToStdString():std::string{};};
    for(int action=0;action<7;++action){const char* labels[]={"CLONE CURRENT","RENAME","DELETE","CLONE SELECTED","CLONE INTO","RESET","RESTORE BACKUP"};auto* b=new wxButton(&dialog,wxID_ANY,labels[action]);actions->Add(b,0,wxEXPAND);b->Bind(wxEVT_BUTTON,[&,action](wxCommandEvent&){try{const int selected=list->GetSelection();if(selected==wxNOT_FOUND)return;const auto name=names.at(selected);if(action==0){const auto next=edit("Clone current configuration");if(next.empty())return;saveSettings();profiles.clone(configuration_.ToStdString(),next);}else if(action==1){const auto next=edit("Rename configuration");if(next.empty())return;profiles.rename(name,next,configuration_.ToStdString());}else if(action==3){const auto next=edit("Clone selected configuration");if(next.empty())return;saveSettings();profiles.clone(name,next);}else if(action==4){wxArrayString choices;std::vector<std::string> targets;for(const auto& target:names)if(target!=configuration_.ToStdString()&&target!=name){targets.push_back(target);choices.Add(target.empty()?"Default":wxString::FromUTF8(target));}if(targets.empty())throw std::runtime_error("Create or switch to another configuration first.");wxSingleChoiceDialog choice(&dialog,"Destination to replace with the selected configuration","Clone Into",choices);if(choice.ShowModal()!=wxID_OK)return;const auto target=targets.at(choice.GetSelection());if(wxMessageBox("Replace destination settings? A backup will be retained.","Clone Into",wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,&dialog)==wxYES){saveSettings();profiles.replace(name,target,configuration_.ToStdString());}}else if(action==5){if(wxMessageBox("Reset selected settings to defaults? A backup will be retained.","Reset configuration",wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,&dialog)==wxYES)profiles.reset(name,configuration_.ToStdString());}else if(action==6){profiles.restore(name,configuration_.ToStdString());}else if(wxMessageBox("Delete the selected configuration settings?","Configurations",wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,&dialog)==wxYES)profiles.erase(name,configuration_.ToStdString());refresh();}catch(const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"Configurations",wxOK|wxICON_WARNING,&dialog);}});}
    layout->Add(actions,0,wxALL,FromDIP(12));auto* buttons=dialog.CreateButtonSizer(wxOK|wxCANCEL);layout->Add(buttons,0,wxEXPAND|wxALL,FromDIP(12));dialog.SetSizer(layout);if(auto* ok=dialog.FindWindow(wxID_OK))ok->SetLabel("SWITCH");applyWindowTheme(dialog,preferences_.theme);
    if(smokeTest_){wxString path;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&path)){dialog.Show();dialog.Layout();captureWindow(dialog,path+"/pro-configurations.png");dialog.Hide();}return;}
    if(dialog.ShowModal()==wxID_OK&&list->GetSelection()!=wxNOT_FOUND){const auto next=wxString::FromUTF8(names.at(list->GetSelection()));if(next!=configuration_&&switchProfile_){saveSettings();switchProfile_(next);Close();}}
}

void MainFrame::waterfallSettings(){
    wxDialog dialog(this,wxID_ANY,"Waterfall Display and Timing",wxDefaultPosition,FromDIP(wxSize(670,700)),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* outer=new wxBoxSizer(wxVERTICAL);auto* panel=new wxScrolledWindow(&dialog);panel->SetScrollRate(0,FromDIP(12));auto* root=new wxBoxSizer(wxVERTICAL);auto* fields=new wxFlexGridSizer(2,FromDIP(10),FromDIP(14));fields->AddGrowableCol(1);
    const auto spin=[&](const char* caption,int value,int low,int high){fields->Add(new wxStaticText(panel,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);auto* control=new wxSpinCtrl(panel,wxID_ANY,{},wxDefaultPosition,FromDIP(wxSize(120,-1)),wxSP_ARROW_KEYS,low,high,value);fields->Add(control,1,wxEXPAND);return control;};
    auto* start=spin("Display start (Hz)",preferences_.waterfallStart,0,4900);auto* end=spin("Display end (Hz)",preferences_.waterfallEnd,100,5000);auto* average=spin("Spectrum / waterfall average",preferences_.waterfallAverage,1,50);auto* percent=spin("Spectrum height (%)",preferences_.spectrumPercent,10,80);auto* stop=spin("Auto drift: stop after decodes (0 = continuous)",preferences_.autoSyncStopAfter,0,1024);
    auto* fps=spin("Display frames per second",preferences_.waterfallFps,1,100);auto* bpp=spin("Bins / pixel (0 = fit frequency range)",preferences_.binsPerPixel,0,1000);auto* zero=spin("Waterfall zero",preferences_.waterfallZero,-50,50);auto* lineGain=spin("2D spectrum gain",preferences_.spectrumGain,-50,50);auto* lineZero=spin("2D spectrum zero",preferences_.spectrumZero,-50,50);auto* smooth=spin("Linear-average smoothing",preferences_.spectrumSmoothing,1,7);auto* center=spin("QSY audio center (Hz)",preferences_.qsyCenter,500,5000);auto* filterCenter=spin("Independent filter center (Hz)",preferences_.filterCenter,120,4880);auto* opacity=spin("Filter opacity (%)",preferences_.filterOpacity,0,100);
    fields->Add(new wxStaticText(panel,wxID_ANY,"2D spectrum"),0,wxALIGN_CENTER_VERTICAL);auto* mode=new wxChoice(panel,wxID_ANY);mode->Append("Current");mode->Append("Cumulative since clear");mode->Append("Linear average");mode->SetSelection(std::clamp(preferences_.spectrumMode,0,2));fields->Add(mode,1,wxEXPAND);root->Add(fields,0,wxEXPAND|wxALL,FromDIP(18));
    auto* follow=new wxCheckBox(panel,wxID_ANY,"Filter follows selected audio offset");follow->SetValue(preferences_.filterFollow);root->Add(follow,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(14));auto* sync=new wxButton(panel,wxID_ANY,"SYNC FILTER TO SELECTED OFFSET");root->Add(sync,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(14));sync->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){filterCenter->SetValue(std::clamp(station_.state().offsetHz,120,4880));follow->SetValue(false);});
    auto* flatten=new wxCheckBox(panel,wxID_ANY,"Flatten display baseline (display only)");flatten->SetValue(preferences_.flatten);root->Add(flatten,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(18));auto* attempts=new wxCheckBox(panel,wxID_ANY,"Show measured decoder candidates / decoded signals");attempts->SetValue(preferences_.decodeAttempts);root->Add(attempts,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(18));panel->SetSizer(root);outer->Add(panel,1,wxEXPAND);outer->Add(dialog.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,FromDIP(12));dialog.SetSizer(outer);applyWindowTheme(dialog,preferences_.theme);dialog.CentreOnParent();
    if(smokeTest_){wxString path;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&path)){dialog.Show();dialog.Layout();captureWindow(dialog,path+"/pro-waterfall-settings.png");dialog.Hide();}return;}
    while(dialog.ShowModal()==wxID_OK){if(end->GetValue()-start->GetValue()<100){wxMessageBox("Display end must be at least 100 Hz above the start.","Waterfall",wxOK|wxICON_WARNING,&dialog);continue;}preferences_.waterfallFps=fps->GetValue();preferences_.binsPerPixel=bpp->GetValue();preferences_.waterfallZero=zero->GetValue();preferences_.spectrumGain=lineGain->GetValue();preferences_.spectrumZero=lineZero->GetValue();preferences_.spectrumSmoothing=smooth->GetValue();preferences_.qsyCenter=center->GetValue();preferences_.filterCenter=filterCenter->GetValue();preferences_.filterOpacity=opacity->GetValue();preferences_.filterFollow=follow->GetValue();preferences_.spectrumMode=mode->GetSelection();preferences_.waterfallStart=start->GetValue();preferences_.waterfallEnd=end->GetValue();preferences_.waterfallAverage=average->GetValue();preferences_.spectrumPercent=percent->GetValue();preferences_.autoSyncStopAfter=stop->GetValue();preferences_.flatten=flatten->GetValue();preferences_.decodeAttempts=attempts->GetValue();waterfall_->setDisplay(preferences_);if(!preferences_.decodeAttempts)waterfall_->decodeMarks({});configureEngine();refreshState();saveSettings();break;}
}
bool MainFrame::paletteSettings(){wxDialog dialog(this,wxID_ANY,"Adjust Waterfall Palette",wxDefaultPosition,FromDIP(wxSize(460,480)),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* layout=new wxBoxSizer(wxVERTICAL);layout->Add(new wxStaticText(&dialog,wxID_ANY,"RGB gradient stops, darkest to brightest.\nOne red green blue triplet (0–255) per line; at least two stops."),0,wxALL,FromDIP(14));auto* text=new wxTextCtrl(&dialog,wxID_ANY,wxString::FromUTF8(waterfall_->paletteText()),wxDefaultPosition,wxDefaultSize,wxTE_MULTILINE);text->SetFont(wxFontInfo(11).Family(wxFONTFAMILY_TELETYPE));layout->Add(text,1,wxEXPAND|wxALL,FromDIP(14));layout->Add(dialog.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,FromDIP(12));dialog.SetSizer(layout);applyWindowTheme(dialog,preferences_.theme);if(smokeTest_)return false;while(dialog.ShowModal()==wxID_OK){if(!waterfall_->setPaletteText(text->GetValue().ToStdString())){wxMessageBox("Enter at least two valid RGB triplets.","Palette",wxOK|wxICON_WARNING,&dialog);continue;}preferences_.paletteData=text->GetValue().ToStdString();preferences_.waterfallPalette="@edited";saveSettings();return true;}return false;}
void MainFrame::qsy(){
    const auto radio=engine_.rigState();if(engine_.status().framesRemaining||!radio.connected||!radio.frequencyKnown){SetStatusText("QSY requires an idle, connected radio with confirmed dial frequency.");return;}
    const int delta=station_.state().offsetHz-preferences_.qsyCenter;const auto result=station_.dispatch({Operation::SetDial,radio.dialHz+delta});if(!result.ok){SetStatusText(wxString::FromUTF8(result.message));return;}
    station_.dispatch({Operation::SetOffset,preferences_.qsyCenter});std::map<std::pair<int,int>,Activity> moved;
    for(auto [key,a]:bandActivity_){a.offsetHz-=delta;a.dialHz+=delta;if(a.offsetHz>=0&&a.offsetHz<=5000)moved[{key.first,a.offsetHz}]=std::move(a);}bandActivity_=std::move(moved);for(auto& [call,a]:callActivity_){a.offsetHz-=delta;a.dialHz+=delta;}configureEngine();refreshState();renderActivities();SetStatusText("QSY queued; waiting for CAT readback.");
}
void MainFrame::refreshContacts(){
    const auto store=engine_.messageStore();const auto revision=store->metadataRevision();
    contacts_.clear();for(const auto& c:store->contacts())contacts_[c.call]=c;
    worked_=loggedCalls(store->qsos());metadataRevision_=revision;
}
wxString MainFrame::bandActivityTip(unsigned row,unsigned column) const {
    const wxString help="Ctrl/Cmd + mouse wheel or +/- resizes console text. Sizes are also in Settings → UI.";
    if(row>=bandRows_.size())return help;const auto& a=bandRows_[row];
    if(column==1)return wxString::FromUTF8(activityUtcTip(a));
    if(column==4)return wxString::FromUTF8(mode(a.speed).name);
    if(column==5)return wxString::FromUTF8(bandActivityText(a,preferences_.eot,preferences_.mfi));
    return help;
}
wxString MainFrame::callActivityTip(unsigned row,unsigned column) const {
    const wxString help="Ctrl/Cmd + mouse wheel or +/- resizes console text. Sizes are also in Settings → UI.";
    if(row>=callRows_.size()||!validCallsign(callRows_[row].from))return help;
    const auto& a=callRows_[row];const auto detail=callMetadata(a.from,a.grid,worked_,contacts_);
    if(column==4)return wxString::FromUTF8(callActivityFlagTip(a,activityInbox_.has(a.from),wxGetUTCTimeMillis().GetValue()));
    if(column==3&&activityTimestamp(a))return wxString::FromUTF8(activityUtcTip(a));
    if(column==7)return wxString::FromUTF8(mode(a.speed).name);
    if(column==2&&!detail.grid.empty())return wxString::FromUTF8(detail.grid);
    if(column==10&&!detail.date.empty()){const auto d=wxString::FromUTF8(detail.date);return "Last Logged: "+d.Left(4)+"-"+d.Mid(4,2)+"-"+d.Mid(6,2);}
    if(column==11)return wxString::FromUTF8(detail.name);
    if(column==12)return wxString::FromUTF8(detail.comments);
    if(!activityTimestamp(a))return "Manually added station: no received timestamp. Zero signal values are upstream placeholders.";
    return help;
}
void MainFrame::notify(const wxString& title,const wxString& text){if(!preferences_.notificationsEnabled)return;wxNotificationMessage notice(title,text,this);notice.Show();int sound=title=="New callsign"?0:title=="Directed message"?1:title=="Acknowledgment"?2:title=="New inbox message"?3:title=="CQ message"?4:title=="Heartbeat"?5:6;const auto path=wxString::FromUTF8(preferences_.notificationFiles[sound]);if(!path.empty()&&wxFileExists(path))notificationPlayer_.play(path.ToStdString(),preferences_.notificationDevice,preferences_.notificationChannel);else if(preferences_.notificationSound)wxBell();}
void MainFrame::activityAgingDialog(bool calls){
    const auto prefs=engine_.messagingStatus().settings;
    const auto value=wxGetNumberFromUser(calls?"Hide inactive callsigns; selected stations and senders with unread messages stay visible.":"Hide inactive band messages; the selected row stays visible. Logs and chat history are retained.","Minutes (0 = disabled)",calls?"Callsign aging":"Band Activity auto-clear",calls?prefs.callsignAgingMinutes:prefs.activityAgingMinutes,0,1440,this);
    if(value<0)return;auto updated=prefs;if(calls)updated.callsignAgingMinutes=value;else updated.activityAgingMinutes=value;engine_.configureMessaging(updated);renderActivities();if(!smokeTest_)saveSettings();
}
void MainFrame::sortMenu(bool calls,wxWindow* anchor){
    wxMenu menu;const int current=calls?preferences_.callSort:preferences_.bandSort;
    wxArrayString labels{calls?"Callsign":"Offset","Timestamp (oldest first)","SNR","Speed (slowest first)"};if(calls)for(const char* name:{"Offset","Distance","Azimuth","Last ACK"})labels.Add(name);
    for(unsigned i=0;i<labels.size();++i){const int id=wxWindow::NewControlId();menu.AppendRadioItem(id,labels[i])->Check(current==static_cast<int>(i));menu.Bind(wxEVT_MENU,[this,calls,i](wxCommandEvent&){(calls?preferences_.callSort:preferences_.bandSort)=i;renderActivities();if(!smokeTest_)saveSettings();},id);}
    menu.AppendSeparator();const int reverse=wxWindow::NewControlId();menu.AppendCheckItem(reverse,"Reverse order")->Check(calls?preferences_.callReverse:preferences_.bandReverse);menu.Bind(wxEVT_MENU,[this,calls](wxCommandEvent& e){(calls?preferences_.callReverse:preferences_.bandReverse)=e.IsChecked();renderActivities();if(!smokeTest_)saveSettings();},reverse);anchor->PopupMenu(&menu);
}
void MainFrame::activityMenu(bool calls){
    const auto* table=calls?callTable_:bandTable_;const int row=table->GetSelectedRow();const auto& rows=calls?callRows_:bandRows_;
    if(row<0||row>=static_cast<int>(rows.size())){wxMenu menu;const int add=wxWindow::NewControlId();menu.Append(add,"Add New Station or Group...");menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){addStation();},add);const int timer=wxWindow::NewControlId();menu.Append(timer,calls?"Set callsign aging timer...":"Set Band Activity auto-clear timer...");menu.Bind(wxEVT_MENU,[this,calls](wxCommandEvent&){activityAgingDialog(calls);},timer);const_cast<wxDataViewListCtrl*>(table)->PopupMenu(&menu);return;}const auto a=rows[row];wxMenu menu;
    const auto item=[&](const wxString& caption,std::function<void()> fn,bool enabled=true){const int id=wxWindow::NewControlId();menu.Append(id,caption)->Enable(enabled);menu.Bind(wxEVT_MENU,[fn](wxCommandEvent&){fn();},id);};
    if(validCallsign(a.from)||validGroupAddress(a.from)) {selectedCall_=a.from;configureEngine();refreshState();menu.AppendSubMenu(directedMenu(),"Directed to "+wxString::FromUTF8(selectedCall_));menu.AppendSeparator();}
    item("Reply",[this,a]{selectedCall_=a.from;draft(wxString::FromUTF8(a.from)+" ");configureEngine();refreshState();},validCallsign(a.from)||validGroupAddress(a.from));
    item("Add New Station or Group...",[this]{addStation();});
    item("Select audio offset",[this,a]{apply({Operation::SetOffset,a.offsetHz});},!validGroupAddress(a.from));
    if(station_.state().filterEnabled&&!validGroupAddress(a.from))item(wxString::Format("Center filter at %d Hz",a.offsetHz),[this,a]{centerReceiveFilter(a.offsetHz,false);});
    item("Use this station’s speed",[this,a]{apply({Operation::SetSpeed,static_cast<int>(a.speed)});},!validGroupAddress(a.from));
    item("Jump time drift to this signal",[this,a]{apply({Operation::SetDrift,-static_cast<int>(a.driftSeconds*1000)});},!validGroupAddress(a.from));
    item("Show messages for this station...",[this,a]{if(auto text=inboxDialog(this,engine_.messageStore(),station_.state().settings,preferences_.theme,a.from))draft(wxString::FromUTF8(*text));},!a.from.empty());
    item("Store a message for this station...",[this,a]{wxTextEntryDialog input(this,"Message to store for "+wxString::FromUTF8(a.from),"Store message",{},wxOK|wxCANCEL|wxTE_MULTILINE);if(input.ShowModal()!=wxID_OK||input.GetValue().Strip(wxString::both).empty())return;try{InboxItem message;message.type="STORE";message.from=station_.state().settings.callsign;message.to=a.from.starts_with('@')?a.from:baseCall(a.from);message.text=input.GetValue().ToStdString();message.utcMs=wxGetUTCTimeMillis().GetValue();engine_.messageStore()->put(message);updateEngineStatus();}catch(const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"Messages",wxOK|wxICON_ERROR,this);}},!a.from.empty());
    item(calls?(validGroupAddress(a.from)?"Remove Group":"Remove Station"):"Remove Activity",[this,a,calls]{if(calls){removeStationAddress(a.from);}else std::erase_if(bandActivity_,[&](const auto& entry){return entry.second.messageId==a.messageId;});configureEngine();renderActivities();refreshState();});
    item("Log contact...",[this,a]{selectedCall_=a.from;openQso();},validCallsign(a.from));
    item("Name / comment...",[this,a]{
        const auto detail=callMetadata(a.from,a.grid,worked_,contacts_);const Contact c{a.from,detail.name,detail.comments};
        wxTextEntryDialog name(this,"Operator name",wxString::FromUTF8(a.from),wxString::FromUTF8(c.name));if(name.ShowModal()!=wxID_OK)return;
        wxTextEntryDialog comment(this,"Comment",wxString::FromUTF8(a.from),wxString::FromUTF8(c.comments));if(comment.ShowModal()!=wxID_OK)return;
        try{engine_.messageStore()->contact({a.from,name.GetValue().ToStdString(),comment.GetValue().ToStdString()});refreshContacts();renderActivities();}catch(const std::exception& error){wxMessageBox(wxString::FromUTF8(error.what()),"Contact",wxOK|wxICON_ERROR,this);}
    },validCallsign(a.from));
    menu.AppendSeparator();item(calls?"Set callsign aging timer...":"Set Band Activity auto-clear timer...",[this,calls]{activityAgingDialog(calls);});item("Deselect station",[this]{unselectStation();});item("Sort...",[this,calls]{sortMenu(calls,calls?static_cast<wxWindow*>(callTable_):static_cast<wxWindow*>(bandTable_));});
    const_cast<wxDataViewListCtrl*>(table)->PopupMenu(&menu);
}
ApiState MainFrame::apiState() const {
    ApiState state;state.tuning=engine_.status().tuning;state.armed=engine_.status().armed;state.spot=reportingSettings_.enabled;state.station=station_.state();state.station.offsetHz=automaticTxOffset_.value_or(state.station.offsetHz);state.selected=selectedCall_;state.rxText=decodedReceiveText_;state.store=engine_.messageStore();
    const auto status=engine_.status();state.messaging=engine_.messagingStatus();state.monitoring=status.monitoring;state.multiDecoder=multiDecode_;state.enhancedRx=preferences_.enhancedDecoder;
    state.ptt=engine_.rigState().ptt||status.transmitting;state.transmittingText=station_.state().draft;
    state.queueDepth=static_cast<int>(state.messaging.pending.size());if(!state.queueDepth&&status.framesRemaining&&!status.tuning)state.queueDepth=1;
    state.filterCenterHz=preferences_.filterFollow?state.station.offsetHz:preferences_.filterCenter;
    const auto aging=state.messaging.settings.callsignAgingMinutes;const auto now=wxGetUTCTimeMillis().GetValue();state.nowMs=now;
    auto records=callActivity_;for(const auto& [call,a]:activityInbox_.recovered)if(!records.contains(call))records[call]=a;
    for(const auto& [call,a]:records)if(activityFresh(a,aging,now)){auto display=a;display.grid=callMetadata(call,a.grid,worked_,contacts_).grid;state.calls.push_back(std::move(display));}
    for(const auto& [key,a]:bandActivity_)state.band.push_back(a);return state;
}
void MainFrame::processApi() {for(const auto& request:api_.poll())handleApiRequest(request);}
void MainFrame::handleApiRequest(const ApiRequest& request) {
        try {
            const auto number=[&](const std::string& key){const auto text=request.field(key);std::size_t count=0;const auto n=std::stoll(text,&count);if(count!=text.size())throw std::invalid_argument("Invalid numeric "+key);return n;};
            const auto dispatch=[&](Command command){const auto result=station_.dispatch(command);if(!result.ok)throw std::runtime_error(result.message);configureEngine();refreshState();};
            const auto replyError=[&](const std::string& text){auto state=apiState();state.commandError=text;api_.respond(request,state);};
            const auto commitMessaging=[&](const MessagingSettings& settings){engine_.configureMessaging(settings);configureEngine();refreshState();if(!smokeTest_)saveSettings();api_.respond(request,apiState());};
            if(request.type=="STATION.SET_MULTI_DECODER"){multiDecode_=apiBoolean(request.value);GetMenuBar()->Check(MultiDecode,multiDecode_);configureEngine();refreshState();api_.respond(request,apiState());return;}
            if(request.type=="STATION.AUTOREPLY_CONFIRM_RESPONSE"){
                const auto id=number("CONFIRM_ID");if(id<=0||!engine_.approveMessage(static_cast<std::uint64_t>(id),apiBoolean(request.value),true,true))throw std::runtime_error("Confirmation is unknown, expired or already resolved.");
                updateEngineStatus();api_.respond(request,apiState());return;
            }
            if(request.type=="STATION.SET_AUTO_REPLY"||request.type=="STATION.SET_JS8HB"||request.type=="STATION.SET_HBACK"||request.type=="STATION.SET_HB_TIMER"){
                const bool enabled=apiBoolean(request.value);auto prefs=engine_.messagingStatus().settings;
                if(request.type=="STATION.SET_HB_TIMER"&&enabled&&(!mode(station_.state().speed).heartbeat||prefs.heartbeatMinutes<=0)){replyError("Choose an HB-capable speed and a positive heartbeat interval first.");return;}
                const auto operation=request.type=="STATION.SET_AUTO_REPLY"?Operation::AutoReply:request.type=="STATION.SET_JS8HB"?Operation::HeartbeatMode:request.type=="STATION.SET_HBACK"?Operation::HeartbeatAck:Operation::Heartbeat;
                if(operation==Operation::Heartbeat&&enabled&&prefs.pauseDuringQso)clearSelectedStation();
                const auto result=engine_.execute({operation,enabled});if(!result.ok){replyError(result.message);return;}
                configureEngine();refreshState();if(!smokeTest_)saveSettings();api_.respond(request,apiState());return;
            }
            if(request.type=="STATION.SET_HB_INTERVAL"){
                const auto interval=number("INTERVAL");if(interval<0||interval>1440){replyError("Heartbeat interval must be 0–1440 minutes.");return;}
                auto prefs=engine_.messagingStatus().settings;prefs.heartbeatMinutes=static_cast<int>(interval);if(!interval)prefs.heartbeats=false;commitMessaging(prefs);return;
            }
            if(request.type=="STATION.SET_AUTOREPLY_CONFIRMATION"||request.type=="STATION.SET_AVOID_ALLCALL"){
                auto prefs=engine_.messagingStatus().settings;if(request.type=="STATION.SET_AUTOREPLY_CONFIRMATION")prefs.confirmation=apiBoolean(request.value);else prefs.avoidAllcall=apiBoolean(request.value);
                commitMessaging(prefs);return;
            }
            if(request.type=="STATION.SET_GROUPS"){
                const auto groups=request.lists.find("GROUPS");if(groups==request.lists.end()){replyError("GROUPS must be an array of strings.");return;}
                auto prefs=engine_.messagingStatus().settings;prefs.groups.clear();
                try{for(const auto& group:groups->second){auto g=wxString::FromUTF8(group).Strip(wxString::both).Upper().ToStdString();if(!validGroupAddress(g)||g=="@ALLCALL"||g=="@APRSIS"||g=="@JS8NET")throw std::invalid_argument("Invalid or reserved group: "+g);setGroupSubscription(prefs,g,true);}}
                catch(const std::exception& e){replyError(e.what());return;}commitMessaging(prefs);return;
            }
            if(request.type=="STATION.SEND_HB"){
                const auto result=engine_.queueHeartbeat();if(!result.ok){replyError(result.message);return;}updateEngineStatus();api_.respond(request,apiState());return;
            }
            if(request.type=="RX.SET_FILTER"){
                const auto center=request.params.contains("CENTER")?number("CENTER"):preferences_.filterCenter;
                const auto width=request.params.contains("WIDTH")?number("WIDTH"):station_.state().filterWidthHz;
                if((request.params.contains("CENTER")&&(center<120||center>4880))||width<minimumFilterWidth(station_.state().speed)||width>5000){replyError("Filter center must be 120–4880 Hz and width must fit the selected speed (minimum "+std::to_string(minimumFilterWidth(station_.state().speed))+" Hz; maximum 5000 Hz).");return;}
                // Validate the whole update before applying either field. A filter center
                // update never changes the transmit offset or a queued waveform.
                if(request.params.contains("CENTER")){preferences_.filterCenter=static_cast<int>(center);preferences_.filterFollow=false;}
                station_.dispatch({Operation::SetFilterWidth,width});configureEngine();refreshState();if(!smokeTest_)saveSettings();api_.respond(request,apiState());return;
            }
            if(request.type=="RX.SET_FILTER_ENABLED"){dispatch({Operation::SetFilter,apiBoolean(request.value)});if(!smokeTest_)saveSettings();api_.respond(request,apiState());return;}
            if(request.type=="MODE.SET_SPEED"){
                if(!request.params.contains("SPEED")){api_.respond(request,apiState());return;}
                const auto speed=number("SPEED");if(speed!=int(station_.state().speed)&&engine_.status().framesRemaining){replyError("Cannot change speed while transmitting");return;}
                const auto result=station_.dispatch({Operation::SetSpeed,speed});if(!result.ok){replyError(result.message);return;}configureEngine();refreshState();api_.respond(request,apiState());return;
            }
            if(request.type=="STATION.DESELECT") {
                api_.respond(request,apiState()); // Echo before selection-change telemetry.
                unselectStation();api_.station(apiState());return;
            }
            if(request.type=="STATION.CLEAR_TEXT") {
                if(engine_.status().framesRemaining)throw std::runtime_error("Halt transmission before clearing the protected composer.");
                clearReceiveActivity();api_.respond(request,apiState());return;
            }
            if(request.type=="RIG.SET_TUNE") {
                const bool desired=apiBoolean(request.value);Result result{true,{}};
                if(desired&&!engine_.status().armed)result={false,"Cannot tune while TX is off"};
                else if(desired!=engine_.status().tuning)result=engine_.execute({Operation::Tune,desired});
                updateEngineStatus();auto state=apiState();if(!result.ok)state.commandError=result.message;api_.respond(request,state);return;
            }
            if(request.type=="RIG.TX_HALT"){apply({Operation::Halt});api_.respond(request,apiState());return;}
            if(request.type=="STATION.SET_SPOT"){apply({Operation::Spot,apiBoolean(request.value)});api_.respond(request,apiState());return;}
            if(request.type=="RIG.SET_FREQ"&&engine_.status().framesRemaining&&preferences_.txQsyAllowed){const auto result=engine_.retargetTransmit(request.params.contains("DIAL")?number("DIAL"):station_.state().requestedDialHz,request.params.contains("OFFSET")?number("OFFSET"):station_.state().offsetHz);if(!result.ok)throw std::runtime_error(result.message);}
            else if(request.type=="RIG.SET_FREQ") {
                if(request.params.contains("DIAL"))dispatch({Operation::SetDial,number("DIAL")});
                if(request.params.contains("OFFSET")){if(engine_.status().framesRemaining)throw std::runtime_error("Halt transmission before changing offset.");dispatch({Operation::SetOffset,number("OFFSET")});}
            } else if(request.type=="STATION.SET_GRID"||request.type=="STATION.SET_INFO"||request.type=="STATION.SET_STATUS") {
                auto updates=dynamicStation_;const auto value=wxString::FromUTF8(request.value).Strip(wxString::both).ToStdString(wxConvUTF8);
                if(request.type=="STATION.SET_GRID")updates.grid=value;
                if(request.type=="STATION.SET_INFO")updates.info=value;
                if(request.type=="STATION.SET_STATUS")updates.status=value;
                const auto baseline=persistentStation_.value_or(station_.state().settings);
                const auto result=station_.configure(updates.effective(baseline,preferences_.dynamicInfo));if(!result.ok)throw std::runtime_error(result.message);
                persistentStation_=baseline;dynamicStation_=std::move(updates);configureEngine();refreshState();
            } else if(request.type=="TX.SET_TEXT") {if(engine_.status().framesRemaining&&!engine_.status().messageEnded)throw std::runtime_error("Composer is locked during transmission.");draft(wxString::FromUTF8(request.value));}
            else if(request.type=="TX.SEND_MESSAGE"&&!request.value.empty()){const auto result=engine_.queueMessage(request.value);if(!result.ok)throw std::runtime_error(result.message);}
            else if(request.type=="WINDOW.RAISE"){if(IsIconized())Iconize(false);Show();Raise();}
            api_.respond(request,apiState());
        }catch(const std::exception& e){api_.error(request,e.what());}
}
void MainFrame::sendCqNow() {
    clearSelectedStation();configureEngine();
    compose(wxString::FromUTF8(engine_.expandMessage(cqMessageTemplate(engine_.messagingStatus().settings.cqText))));
}
void MainFrame::cqButton() {
    engine_.noteUserActivity();const auto prefs=engine_.messagingStatus().settings;
    if(prefs.cqMinutes>0)apply({Operation::RepeatCq,!prefs.cqEnabled});else sendCqNow();
}
void MainFrame::heartbeatButton() {
    engine_.noteUserActivity();
    const auto prefs=engine_.messagingStatus().settings;
    if(prefs.pauseDuringQso){clearSelectedStation();configureEngine();}
    if(prefs.heartbeatMinutes>0)apply({Operation::Heartbeat,!prefs.heartbeats});
    else {const auto result=engine_.queueHeartbeat();SetStatusText(wxString::FromUTF8(result.message));}
    updateEngineStatus();
}
void MainFrame::heartbeatMenu(wxWindow* anchor) {
    wxMenu menu;const auto prefs=engine_.messagingStatus().settings;
    const int network=wxWindow::NewControlId();menu.AppendCheckItem(network,"Heartbeat networking")->Check(prefs.heartbeatNetworking);menu.Bind(wxEVT_MENU,[this](wxCommandEvent& e){apply({Operation::HeartbeatMode,e.IsChecked()});},network);menu.AppendSeparator();
    const int toggle=wxWindow::NewControlId();
    menu.Append(toggle,prefs.heartbeats?"Stop heartbeat timer":"Start heartbeat timer")->Enable(prefs.heartbeatMinutes>0);
    menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){apply({Operation::Heartbeat,!engine_.messagingStatus().settings.heartbeats});},toggle);
    menu.AppendSeparator();
    for(const int minutes:{0,1,5,10,15,30,60,-1}) {
        const int id=wxWindow::NewControlId();
        const auto caption=minutes<0?wxString("Custom interval..."):minutes==0?wxString("On demand / do not repeat"):wxString::Format("Repeat every %d minute%s",minutes,minutes==1?"":"s");
        menu.AppendRadioItem(id,caption)->Check(minutes<0 ? (prefs.heartbeatMinutes!=0&&prefs.heartbeatMinutes!=1&&prefs.heartbeatMinutes!=5&&prefs.heartbeatMinutes!=10&&prefs.heartbeatMinutes!=15&&prefs.heartbeatMinutes!=30&&prefs.heartbeatMinutes!=60) : prefs.heartbeatMinutes==minutes);
        menu.Bind(wxEVT_MENU,[this,minutes](wxCommandEvent&){
            long value=minutes;
            if(value<0)value=wxGetNumberFromUser("Heartbeat repeat interval","Minutes (1–1440)","Heartbeat timer",std::max(1,engine_.messagingStatus().settings.heartbeatMinutes),1,1440,this);
            if(value<0)return;
            auto settings=engine_.messagingStatus().settings;settings.heartbeatMinutes=value;settings.heartbeats=value>0;if(value>0)settings.heartbeatNetworking=true;engine_.configureMessaging(settings);engine_.noteUserActivity();
            if(value>0&&settings.pauseDuringQso){clearSelectedStation();configureEngine();}
            if(!smokeTest_)saveSettings();updateEngineStatus();
        },id);
    }
    menu.AppendSeparator();const int now=wxWindow::NewControlId();menu.Append(now,"Send heartbeat now");
    menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){const auto result=engine_.queueHeartbeat();SetStatusText(wxString::FromUTF8(result.message));updateEngineStatus();},now);
    anchor->PopupMenu(&menu);
}
void MainFrame::openInbox() {
    engine_.noteUserActivity();
    if(auto text=inboxDialog(this,engine_.messageStore(),station_.state().settings,preferences_.theme))draft(wxString::FromUTF8(*text));
    updateEngineStatus();
}
QsoEntry MainFrame::selectedQso() const {
    QsoEntry entry;entry.operatorCall=preferences_.operatorCall;entry.call=selectedCall_.starts_with('@')?std::string{}:selectedCall_;entry.stationCall=station_.state().settings.callsign;entry.stationGrid=station_.state().settings.grid;
    entry.frequencyHz=station_.state().requestedDialHz+automaticTxOffset_.value_or(station_.state().offsetHz);entry.offMs=wxGetUTCTimeMillis().GetValue();entry.onMs=entry.offMs;
    if(const auto selected=callSelectedTimes_.find(selectedCall_);selected!=callSelectedTimes_.end())entry.onMs=selected->second;
    entry.offMs=std::max(entry.offMs,entry.onMs);
    std::string liveGrid;if(const auto found=callActivity_.find(selectedCall_);found!=callActivity_.end())liveGrid=found->second.grid;else if(const auto recovered=activityInbox_.recovered.find(selectedCall_);recovered!=activityInbox_.recovered.end())liveGrid=recovered->second.grid;
    entry.grid=callMetadata(selectedCall_,liveGrid,worked_,contacts_).grid;
    return entry;
}
void MainFrame::openQso() {
    engine_.noteUserActivity();const auto entry=selectedQso();
    const auto last=engine_.messageStore()->lastQsoId();
    qsoDialog(this,engine_.messageStore(),entry,preferences_.theme);
    for(const auto& q:engine_.messageStore()->qsos(last)){api_.logged(q,MessageStore::adif(q));reportingService_.logged(q);}refreshContacts();renderActivities();
}
void MainFrame::savedMenu(wxWindow* parent) {
    wxMenu menu;
    for(const auto& message:engine_.messageStore()->saved()) { const int id=wxWindow::NewControlId();menu.Append(id,wxString::FromUTF8(message.title.empty()?oneLine(message.text):message.title));menu.Bind(wxEVT_MENU,[this,text=message.text](wxCommandEvent&){insertMessage(wxString::FromUTF8(engine_.expandMessage(text)));},id); }
    menu.AppendSeparator();const int save=wxWindow::NewControlId(),edit=wxWindow::NewControlId();menu.Append(save,"Save current message")->Enable(!station_.state().draft.empty());menu.Append(edit,"Edit saved messages...");
    menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){wxTextEntryDialog name(this,"Name for this saved message","Save message",wxString::FromUTF8(oneLine(station_.state().draft).substr(0,40)));if(name.ShowModal()==wxID_OK)try{engine_.messageStore()->save({0,name.GetValue().ToStdString(wxConvUTF8),station_.state().draft});}catch(const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"Saved Messages",wxOK|wxICON_ERROR,this);}},save);
    menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){if(auto text=savedMessagesDialog(this,engine_.messageStore(),preferences_.theme))insertMessage(wxString::FromUTF8(engine_.expandMessage(*text)));},edit);parent->PopupMenu(&menu);
}
void MainFrame::showTransmitOffset() {
    const auto& s=station_.state();const int shown=automaticTxOffset_.value_or(s.offsetHz);
    offset_->SetValue(shown);waterfall_->setSelection(shown,s.filterEnabled,s.filterWidthHz);
    api_.rig(s.requestedDialHz,shown,engine_.rigState().ptt,wxGetUTCTimeMillis().GetValue(),false);
    waterfall_->setFilter(preferences_.filterFollow?shown:preferences_.filterCenter,preferences_.filterOpacity);
}
void MainFrame::receiveTransmit(const TransmitEvent& tx) {
    if(tx.automatic&&(tx.state=="Queued"||tx.state=="Transmitting")){automaticTxId_=tx.id;automaticTxOffset_=tx.offsetHz;showTransmitOffset();}
    else if(tx.id==automaticTxId_&&(tx.state=="Sent"||tx.state=="Halted"||tx.state=="Failed"||tx.state=="Cancelled")){automaticTxId_=0;automaticTxOffset_.reset();showTransmitOffset();}
    if(!tx.displayText.empty())preferences_.previousMessage=wireText(tx.displayText);
    api_.transmit(tx);
    if(tx.state=="Transmitting"&&!tx.displayText.empty()){const auto payload=wireText(tx.sourceText.empty()?tx.text:tx.sourceText);const auto calls=parseCallsigns(payload);for(const auto& call:calls)if(baseCall(call)!=baseCall(station_.state().settings.callsign)){stationMap_.contacted(call,tx.utcMs);break;}}
    // Upstream processTxQueue exposes the outgoing payload in its composer.
    // ChangeValue avoids treating the already queued automatic message as a typeahead edit.
    if(tx.state=="Queued"&&tx.automatic&&station_.state().draft.empty()) {
        const auto text=tx.sourceText.empty()?tx.text:tx.sourceText;
        composer_->ChangeValue(wxString::FromUTF8(text));station_.dispatch({Operation::SetDraft,0,text});configureEngine();updateComposerStats();
    }
    if(tx.automatic&&(tx.state=="Halted"||tx.state=="Cancelled")&&wireText(station_.state().draft)==wireText(tx.sourceText.empty()?tx.text:tx.sourceText)) {
        composer_->ChangeValue("");station_.dispatch({Operation::SetDraft,0,""});configureEngine();updateComposerStats();
    }
    // Queue state belongs in the status field. Print only frames that have actually begun TX.
    if(tx.displayText.empty()){updateEngineStatus();return;}
    const auto id=(std::uint64_t{1}<<63)|tx.id;Activity activity;activity.messageId=id;activity.utcMs=tx.utcMs;activity.transmitted=true;activity.transmitState=tx.state;activity.complete=tx.state=="Sent";
    activity.text=wireText(tx.displayText);
    const auto found=std::find_if(transcript_.begin(),transcript_.end(),[&](const auto& a){return a.messageId==id;});if(found!=transcript_.end())*found=activity;else transcript_.push_back(activity);
    if(tx.state=="Transmitting"||tx.state=="Sent")lastOwnTransmitMs_=tx.utcMs;
    if(tx.state=="Sent"&&wxString::FromUTF8(wireText(station_.state().draft)).Upper()==wxString::FromUTF8(wireText(tx.sourceText.empty()?tx.text:tx.sourceText)).Upper())composer_->Clear();
    if(transcript_.size()>1000)transcript_.erase(transcript_.begin());renderTranscript();updateEngineStatus();
}
void MainFrame::setPaneVisible(wxWindow* pane, bool visible) {
    pane->Show(visible);if(pane==waterfallPane_&&!visible)waterfall_->releaseHiddenCanvas();waterfallPane_->Layout();leftConsolePane_->Layout();root_->Layout();fitPanelSizes();
}
void MainFrame::setActivityVisible(bool band,bool visible){
    const bool wasFitting=fittingPanels_;fittingPanels_=true;
    (band?bandVisible_:callsVisible_)=visible;
    if(band){if(visible&&!activities_->IsSplit()){bandPane_->Show();activities_->SplitVertically(bandPane_,chatPane_,bandWidth_);}else if(!visible&&activities_->IsSplit()){activities_->Unsplit(bandPane_);bandPane_->Hide();}}
    else {callActivityPane_->Show(visible);callsPane_->Layout();}
    activitiesPane_->Show();chatPane_->Show();root_->Layout();fittingPanels_=wasFitting;fitPanelSizes();fitTable(bandTable_,5);fitTable(callTable_,0);
}
Result MainFrame::configureStationSettings(const StationSettings& settings,bool dynamic){
    auto candidate=station_;auto result=candidate.configure(settings);if(!result.ok)return result;
    const auto baseline=candidate.state().settings;auto updates=dynamicStation_;
    updates.enabling(preferences_.dynamicInfo,dynamic);
    result=candidate.configure(updates.effective(baseline,dynamic));if(!result.ok)return result;
    result=station_.configure(candidate.state().settings);
    if(result.ok){persistentStation_=baseline;dynamicStation_=std::move(updates);}return result;
}
void MainFrame::openSettings() {
    if (engine_.status().framesRemaining) { SetStatusText("Halt transmission before editing radio settings."); return; }
    apply({Operation::EnableTransmitter,0},false);
    const bool wasConnected = engine_.rigState().connected;
    std::vector<AudioDevice> devices;
    try { if (!smokeTest_) devices = engine_.devices(); }
    catch (const std::exception& e) { SetStatusText(wxString::FromUTF8(e.what())); }
    SettingsDialog dialog(this, persistentStation_.value_or(station_.state().settings),audio_,devices,preferences_,rig_,smokeTest_ ? nullptr : &engine_,engine_.messagingStatus().settings,apiSettings_,reportingSettings_);
    while (dialog.ShowModal() == wxID_OK) {
        bool readable=true;for(auto theme:{UiTheme::Light,UiTheme::Dark,UiTheme::Gray}){auto sample=dialog.preferences();sample.theme=theme;for(unsigned kind=0;kind<4;++kind)if(contrast(highlightColor(sample,kind),palette(theme).field)<4.5||contrast(highlightColor(sample,kind),palette(theme).alternate)<4.5)readable=false;}if(!readable){wxMessageBox("Choose highlight colors with at least 4.5:1 contrast against their light/dark activity backgrounds.","Highlight contrast",wxOK|wxICON_WARNING,&dialog);continue;}
        try {frequencyPresets(dialog.preferences().frequencies);}catch(const std::exception& error){wxMessageBox(wxString::FromUTF8(error.what()),"Frequency list",wxOK|wxICON_WARNING,&dialog);continue;}
        const auto candidate = dialog.settings();
        if (!candidate.callsign.empty() && !validCallsign(wxString::FromUTF8(candidate.callsign).Upper().ToStdString(wxConvUTF8))) {
            wxMessageBox("Enter a valid amateur radio callsign.","Station Settings",wxOK|wxICON_WARNING,&dialog); continue;
        }
        if (dialog.audio().tciInput && dialog.rig().model != tciRigModel) { wxMessageBox("TCI RX audio requires the TCI rig selection.","Radio Settings",wxOK|wxICON_WARNING,&dialog); continue; }
        const auto validRig = validateRigConfiguration(dialog.rig());
        if (!validRig.ok) { wxMessageBox(wxString::FromUTF8(validRig.message),"Radio Settings",wxOK|wxICON_WARNING,&dialog); continue; }
        const auto result = configureStationSettings(dialog.settings(),dialog.preferences().dynamicInfo);
        if (result.ok) {
            const bool restart = engine_.status().monitoring && !engine_.status().replay;
            const bool rigChanged = rig_ != dialog.rig();
            rig_ = dialog.rig(); audio_ = dialog.audio(); preferences_ = dialog.preferences();
            reportingSettings_=dialog.reporting();rebuildBands();
            engine_.configureMessaging(dialog.messaging());
            if(apiSettings_!=dialog.api()){apiSettings_=dialog.api();if(!smokeTest_)api_.configure(apiSettings_);}
            engine_.testPtt(false);
            if (rigChanged || dialog.testedRig()) {
                if (wasConnected || dialog.testedRig()) engine_.connectRig(rig_);
                else engine_.disconnectRig();
            }
            configureEngine(); applyFonts(); setTheme(preferences_.theme);
            if (restart) apply({Operation::Monitor,1});
            if (!smokeTest_) saveSettings(); refreshState(); SetStatusText("Settings saved."); return;
        }
        wxMessageBox(wxString::FromUTF8(result.message), "Station Settings", wxOK | wxICON_WARNING, &dialog);
    }
    engine_.testPtt(false);
    if (dialog.testedRig()) {
        if (wasConnected) engine_.connectRig(rig_); else engine_.disconnectRig();
    }
}
void MainFrame::loadSettings() {
    auto* config = wxConfigBase::Get(false); if (!config) return;
    multiDecode_=config->ReadBool("decode/multi",true);
    hoppingEnabled_=config->ReadBool("hopping/enabled",false);try{hopWindows_=parseHopSchedule(config->Read("hopping/schedule","").ToStdString());}catch(...){hoppingEnabled_=false;}
    StationSettings settings;
    settings.callsign = config->Read("station/callsign", "").ToStdString(wxConvUTF8);
    settings.grid = config->Read("station/grid", "").ToStdString(wxConvUTF8);
    settings.info = config->Read("station/info", "").ToStdString(wxConvUTF8);
    settings.status = config->Read("station/status", wxString::FromUTF8(defaultStationStatus)).ToStdString(wxConvUTF8);
    station_.configure(std::move(settings));
    const std::pair<const char*, Operation> fields[] = {{"console/dialHz", Operation::SetDial}, {"console/offsetHz", Operation::SetOffset},
        {"console/speed", Operation::SetSpeed}, {"console/filterWidthHz", Operation::SetFilterWidth}};
    for (const auto& [key, op] : fields) {
        wxLongLong_t value;if(config->Read(key,&value)){if(op==Operation::SetFilterWidth)value=std::clamp<wxLongLong_t>(value,minimumFilterWidth(station_.state().speed),5000);station_.dispatch({op,value});}
    }
    station_.dispatch({Operation::SetFilter,config->ReadBool("console/filterEnabled",true)});
    audio_.inputDevice = config->Read("audio/input","").ToStdString(wxConvUTF8);
    audio_.outputDevice = config->Read("audio/output","").ToStdString(wxConvUTF8);
    audio_.inputChannel = std::clamp(static_cast<int>(config->ReadLong("audio/inputChannel",0)),0,1);
    audio_.outputChannel = std::clamp(static_cast<int>(config->ReadLong("audio/outputChannel",0)),0,2);
    audio_.tciInput = config->ReadBool("audio/tciInput",false); audio_.tciOutput = config->ReadBool("audio/tciOutput",false);
    audio_.attenuationDb = std::clamp(static_cast<int>(config->ReadLong("audio/attenuationDb",-12)),-60,0);
    preferences_.notificationDevice=config->Read("ui/notificationDevice","").ToStdString();preferences_.notificationChannel=std::clamp(int(config->ReadLong("ui/notificationChannel",0)),0,2);
    audio_.saveAudio=std::clamp(static_cast<int>(config->ReadLong("audio/saveAudio",0)),0,2);audio_.recordingDirectory=config->Read("audio/recordingDirectory",profileRoot_+"/save").ToStdString();
    audio_.tuneAttenuationDb=std::clamp(static_cast<int>(config->ReadLong("audio/tuneAttenuationDb",audio_.attenuationDb)),-60,0);
    audio_.txGainDb=std::clamp(int(config->ReadLong("audio/txGainDb",0)),-24,24);audio_.tuneGainDb=std::clamp(int(config->ReadLong("audio/tuneGainDb",0)),-24,24);
    audio_.inputGainDb = std::clamp(static_cast<int>(config->ReadLong("audio/inputGainDb",0)),-24,24);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,int UiPreferences::*>>{{"waterfallZero",&UiPreferences::waterfallZero},{"spectrumGain",&UiPreferences::spectrumGain},{"spectrumZero",&UiPreferences::spectrumZero},{"spectrumMode",&UiPreferences::spectrumMode},{"spectrumSmoothing",&UiPreferences::spectrumSmoothing},{"waterfallFps",&UiPreferences::waterfallFps},{"binsPerPixel",&UiPreferences::binsPerPixel},{"qsyCenter",&UiPreferences::qsyCenter},{"filterCenter",&UiPreferences::filterCenter},{"filterOpacity",&UiPreferences::filterOpacity},{"waterfallStart",&UiPreferences::waterfallStart},{"waterfallEnd",&UiPreferences::waterfallEnd},{"waterfallAverage",&UiPreferences::waterfallAverage},{"spectrumPercent",&UiPreferences::spectrumPercent},{"waterfallGain",&UiPreferences::waterfallGain},{"autoSyncStopAfter",&UiPreferences::autoSyncStopAfter}})preferences_.*member=config->ReadLong("ui/"+wxString(key),preferences_.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool UiPreferences::*>>{{"connectRigOnStartup",&UiPreferences::connectRigOnStartup},{"txOnConnect",&UiPreferences::txOnConnect},{"restoreDialOnMonitor",&UiPreferences::restoreDialOnMonitor},{"txQsyAllowed",&UiPreferences::txQsyAllowed},{"transmitDirected",&UiPreferences::transmitDirected},{"avoidForcedIdentify",&UiPreferences::avoidForcedIdentify},{"dynamicInfo",&UiPreferences::dynamicInfo},{"resetActivity",&UiPreferences::resetActivity},{"rxOnStartup",&UiPreferences::rxOnStartup},{"spellcheck",&UiPreferences::spellcheck},{"txPowerMemory",&UiPreferences::txPowerMemory},{"tunePowerMemory",&UiPreferences::tunePowerMemory}})preferences_.*member=config->ReadBool("ui/"+wxString(key),preferences_.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::string UiPreferences::*>>{{"operatorCall",&UiPreferences::operatorCall},{"previousMessage",&UiPreferences::previousMessage},{"primaryWords",&UiPreferences::primaryWords},{"secondaryWords",&UiPreferences::secondaryWords}})preferences_.*member=config->Read("ui/"+wxString(key),"").ToStdString();
    for(int theme=0;theme<2;++theme)for(int k=0;k<4;++k)(theme?preferences_.darkHighlights:preferences_.lightHighlights)[k]=config->Read(wxString::Format("ui/highlight%d%d",theme,k),"").ToStdString();
    for(const auto& [path,levels]:std::initializer_list<std::pair<const char*,std::map<std::string,int>*>>{{"/power/tx",&txLevels_},{"/power/tune",&tuneLevels_}}){const auto old=config->GetPath();config->SetPath(path);wxString name;long index;bool more=config->GetFirstEntry(name,index);while(more){(*levels)[name.ToStdString()]=std::clamp(static_cast<int>(config->ReadLong(name,-12)),-60,0);more=config->GetNextEntry(name,index);}config->SetPath(old);}
    const auto currentBand=bandForFrequency(station_.state().requestedDialHz);if(preferences_.txPowerMemory&&txLevels_.contains(currentBand))audio_.attenuationDb=txLevels_[currentBand];if(preferences_.tunePowerMemory&&tuneLevels_.contains(currentBand))audio_.tuneAttenuationDb=tuneLevels_[currentBand];
    for(int k=0;k<7;++k)preferences_.notificationFiles[k]=config->Read(wxString::Format("ui/notificationFile%d",k),"").ToStdString();
    stationMap_.streets=config->ReadBool("map/streets",true);stationMap_.gridLayer=config->ReadBool("map/grid",false);stationMap_.timezones=config->ReadBool("map/timezones",false);stationMap_.tileUrl=config->Read("map/tileUrl","https://tile.openstreetmap.org/{z}/{x}/{y}.png").ToStdString();
    stationMap_.enabled=config->ReadBool("map/enabled",true);stationMap_.autoZoom=config->ReadBool("map/autoZoom",true);stationMap_.theme=std::clamp(int(config->ReadLong("map/theme",1)),0,3);
    preferences_.region=std::clamp(static_cast<int>(config->ReadLong("ui/region",0)),0,3);
    preferences_.filterFollow=config->ReadBool("ui/filterFollow",false);preferences_.paletteData=config->Read("ui/paletteData","").ToStdString();
    preferences_.flatten=config->ReadBool("ui/flatten",false);preferences_.decodeAttempts=config->ReadBool("ui/decodeAttempts",false);preferences_.enhancedDecoder=config->ReadBool("ui/enhancedDecoder",false);preferences_.waterfallPalette=config->Read("ui/waterfallPalette","").ToStdString();
    preferences_.eot=config->Read("ui/eot","♢").ToStdString();preferences_.mfi=config->Read("ui/mfi","……").ToStdString();
    preferences_.frequencies=config->Read("ui/frequencies","").ToStdString();
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool UiPreferences::*>>{{"notificationsEnabled",&UiPreferences::notificationsEnabled},{"notifyCq",&UiPreferences::notifyCq},{"notifyHeartbeat",&UiPreferences::notifyHeartbeat},{"notifyWorked",&UiPreferences::notifyWorked},{"showHeartbeats",&UiPreferences::showHeartbeats},{"miles",&UiPreferences::miles},{"notifyNew",&UiPreferences::notifyNew},{"notifyDirected",&UiPreferences::notifyDirected},{"notifyAck",&UiPreferences::notifyAck},{"notifyInbox",&UiPreferences::notifyInbox},{"notificationSound",&UiPreferences::notificationSound},{"bandReverse",&UiPreferences::bandReverse},{"callReverse",&UiPreferences::callReverse}})preferences_.*member=config->ReadBool("ui/"+wxString(key),preferences_.*member);
    preferences_.bandSort=std::clamp(static_cast<int>(config->ReadLong("ui/bandSort",0)),0,3);preferences_.callSort=std::clamp(static_cast<int>(config->ReadLong("ui/callSort",0)),0,7);
    migrateActivitySort(preferences_,config->ReadLong("ui/activitySortVersion",1));
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool ReportingSettings::*>>{{"enabled",&ReportingSettings::enabled},{"psk",&ReportingSettings::psk},{"js8",&ReportingSettings::js8},{"aprs",&ReportingSettings::aprs},{"pskTcp",&ReportingSettings::pskTcp},{"n1mm",&ReportingSettings::n1mm},{"n3fjp",&ReportingSettings::n3fjp}})reportingSettings_.*member=config->ReadBool("reporting/"+wxString(key),reportingSettings_.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::string ReportingSettings::*>>{{"pskHost",&ReportingSettings::pskHost},{"js8Host",&ReportingSettings::js8Host},{"aprsHost",&ReportingSettings::aprsHost},{"n1mmHost",&ReportingSettings::n1mmHost},{"n3fjpHost",&ReportingSettings::n3fjpHost}})reportingSettings_.*member=config->Read("reporting/"+wxString(key),wxString::FromUTF8(reportingSettings_.*member)).ToStdString();
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,int ReportingSettings::*>>{{"pskPort",&ReportingSettings::pskPort},{"js8Port",&ReportingSettings::js8Port},{"aprsPort",&ReportingSettings::aprsPort},{"n1mmPort",&ReportingSettings::n1mmPort},{"n3fjpPort",&ReportingSettings::n3fjpPort}})reportingSettings_.*member=std::clamp(static_cast<int>(config->ReadLong("reporting/"+wxString(key),reportingSettings_.*member)),1,65535);
    {std::istringstream words(config->Read("reporting/block","").ToStdString());std::string call;while(words>>call)reportingSettings_.block.push_back(call);}
    apiSettings_.tcp=config->ReadBool("api/tcp",false);apiSettings_.udp=config->ReadBool("api/udp",false);apiSettings_.acceptTcp=config->ReadBool("api/acceptTcp",false);apiSettings_.acceptUdp=config->ReadBool("api/acceptUdp",false);
    apiSettings_.tcpHost=config->Read("api/tcpHost","127.0.0.1").ToStdString();apiSettings_.udpHost=config->Read("api/udpHost","127.0.0.1").ToStdString();
    apiSettings_.tcpPort=std::clamp(static_cast<int>(config->ReadLong("api/tcpPort",2442)),1,65535);apiSettings_.udpPort=std::clamp(static_cast<int>(config->ReadLong("api/udpPort",2242)),1,65535);apiSettings_.maxClients=std::clamp(static_cast<int>(config->ReadLong("api/maxClients",10)),0,64);
    rig_.model = config->ReadLong("rig/model",0);
    rig_.device = config->Read("rig/device","").ToStdString(wxConvUTF8);
    rig_.pttDevice = config->Read("rig/pttDevice","").ToStdString(wxConvUTF8);
    for (const auto& [key,member] : std::initializer_list<std::pair<const char*,int RigConfiguration::*>>{
        {"baud",&RigConfiguration::baud},{"dataBits",&RigConfiguration::dataBits},{"stopBits",&RigConfiguration::stopBits},
        {"handshake",&RigConfiguration::handshake},{"dtr",&RigConfiguration::dtr},{"rts",&RigConfiguration::rts},
        {"pollMs",&RigConfiguration::pollMs},{"leadMs",&RigConfiguration::leadMs},{"tailMs",&RigConfiguration::tailMs}})
        rig_.*member = config->ReadLong("rig/"+wxString(key),rig_.*member);
    rig_.holdPtt=config->ReadBool("rig/holdPtt",false);rig_.pttCommand=config->Read("rig/pttCommand","").ToStdString();config->Read("rig/calibrationHz",&rig_.calibrationHz,0);config->Read("rig/calibrationPpm",&rig_.calibrationPpm,0);
    rig_.ptt = static_cast<PttMethod>(config->ReadLong("rig/ptt",0));
    rig_.mode = static_cast<RigMode>(config->ReadLong("rig/mode",0));
    rig_.split = static_cast<RigSplit>(config->ReadLong("rig/split",0));
    rig_.dataPtt = config->ReadBool("rig/dataPtt",false);
    rig_.tciReceiver = config->ReadLong("rig/tciReceiver",0); rig_.tciAudio = audio_.tciOutput;
    if (!validateRigConfiguration(rig_).ok) { rig_ = {}; audio_.tciInput = audio_.tciOutput = false; }
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,int MessagingSettings::*>>{{"heartbeatMinutes",&MessagingSettings::heartbeatMinutes},{"cqMinutes",&MessagingSettings::cqMinutes},{"watchdogMinutes",&MessagingSettings::watchdogMinutes},{"agingMinutes",&MessagingSettings::callsignAgingMinutes},{"activityAgingMinutes",&MessagingSettings::activityAgingMinutes}})
        initialMessaging_.*member=std::clamp(static_cast<int>(config->ReadLong("messaging/"+wxString(key),initialMessaging_.*member)),0,1440);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool MessagingSettings::*>>{{"weatherReplies",&MessagingSettings::weatherReplies},{"relay",&MessagingSettings::relay},{"storeForward",&MessagingSettings::storeForward},{"confirmation",&MessagingSettings::confirmation},{"pauseQso",&MessagingSettings::pauseDuringQso},{"hbAnywhere",&MessagingSettings::heartbeatAnywhere},{"avoidAllcall",&MessagingSettings::avoidAllcall},{"writeLogs",&MessagingSettings::writeLogs},{"heartbeatNetworking",&MessagingSettings::heartbeatNetworking},{"heartbeatAcks",&MessagingSettings::heartbeatAcks},{"autoReplyOnStartup",&MessagingSettings::autoReplyOnStartup}})
        initialMessaging_.*member=config->ReadBool("messaging/"+wxString(key),initialMessaging_.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::string MessagingSettings::*>>{{"heartbeatText",&MessagingSettings::heartbeatText},{"cqText",&MessagingSettings::cqText},{"replyText",&MessagingSettings::replyText}})
        initialMessaging_.*member=config->Read("messaging/"+wxString(key),wxString::FromUTF8(initialMessaging_.*member)).ToStdString(wxConvUTF8);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::vector<std::string> MessagingSettings::*>>{{"groups",&MessagingSettings::groups},{"allow",&MessagingSettings::allow},{"block",&MessagingSettings::block},{"hbBlock",&MessagingSettings::heartbeatBlock}}) {
        std::istringstream words(config->Read("messaging/"+wxString(key),"").ToStdString(wxConvUTF8));std::string value;while(words>>value)(initialMessaging_.*member).push_back(value);
    }
    initialMessaging_.autoReply=initialMessaging_.autoReplyOnStartup;
    preferences_.theme = parseTheme(config->Read("ui/theme","LIGHT").ToStdString());
    preferences_.consoleFace=config->Read("ui/consoleFace","Monaco").ToStdString();
    preferences_.receivePoints = std::clamp(static_cast<int>(config->ReadLong("ui/receivePoints",12)),8,28);
    preferences_.sendPoints = std::clamp(static_cast<int>(config->ReadLong("ui/sendPoints",12)),8,28);
    preferences_.activityPoints = std::clamp(static_cast<int>(config->ReadLong("ui/activityPoints",11)),8,28);preferences_=normalizedPreferences(preferences_);
}
void MainFrame::saveSettings() {
    auto* config = wxConfigBase::Get(false); if (!config) return;
    config->Write("map/streets",stationMap_.streets);config->Write("map/grid",stationMap_.gridLayer);config->Write("map/timezones",stationMap_.timezones);config->Write("map/tileUrl",wxString::FromUTF8(stationMap_.tileUrl));
    config->Write("map/enabled",stationMap_.enabled);config->Write("map/autoZoom",stationMap_.autoZoom);config->Write("map/theme",stationMap_.theme);
    config->Write("decode/multi",multiDecode_);
    if(root_&&layoutReady_){savePanelSizes(*config);for(const auto& [key,pane]:std::initializer_list<std::pair<const char*,wxWindow*>>{{"frequency",frequencyPane_},{"waterfall",waterfallPane_},{"waterfallControls",waterfallControls_},{"timingControls",timingControls_}})config->Write("layout/"+wxString(key),pane->IsShown());config->Write("layout/band",bandVisible_);config->Write("layout/calls",callsVisible_);config->Write("layout/status",GetStatusBar()->IsShown());config->Write("layout/tooltips",GetMenuBar()->IsChecked(Tooltips));if(normalClientSize_.IsFullySpecified()){const auto size=ToDIP(normalClientSize_);config->Write("layout/width",size.x);config->Write("layout/height",size.y);config->Write("layout/x",normalPosition_.x);config->Write("layout/y",normalPosition_.y);}config->Write("layout/maximized",IsMaximized());if(activities_->IsSplit()&&activities_->GetClientSize().x)config->Write("layout/leftSash",activities_->GetSashPosition()*1000/activities_->GetClientSize().x);if(chatCalls_->IsSplit()&&chatCalls_->GetClientSize().x)config->Write("layout/rightSash",chatCalls_->GetSashPosition()*1000/chatCalls_->GetClientSize().x);if(chatText_->GetClientSize().y)config->Write("layout/chatSash",chatText_->GetSashPosition()*1000/chatText_->GetClientSize().y);for(const auto& [table,key]:std::initializer_list<std::pair<wxDataViewListCtrl*,const char*>>{{bandTable_,"layout/bandHidden"},{callTable_,"layout/callHidden"}}){long mask=0;for(unsigned i=0;i<table->GetColumnCount();++i)if(table->GetColumn(i)->IsHidden())mask|=1L<<i;config->Write(key,mask);}}
    config->Write("hopping/enabled",hoppingEnabled_);config->Write("hopping/schedule",wxString::FromUTF8(hopSchedule(hopWindows_)));
    const auto& s = station_.state();
    const auto& station=persistentStation_?*persistentStation_:s.settings;
    config->Write("station/callsign", wxString::FromUTF8(station.callsign));
    config->Write("station/grid", wxString::FromUTF8(station.grid));
    config->Write("station/info", wxString::FromUTF8(station.info));
    config->Write("station/status", wxString::FromUTF8(station.status));
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,int UiPreferences::*>>{{"waterfallZero",&UiPreferences::waterfallZero},{"spectrumGain",&UiPreferences::spectrumGain},{"spectrumZero",&UiPreferences::spectrumZero},{"spectrumMode",&UiPreferences::spectrumMode},{"spectrumSmoothing",&UiPreferences::spectrumSmoothing},{"waterfallFps",&UiPreferences::waterfallFps},{"binsPerPixel",&UiPreferences::binsPerPixel},{"qsyCenter",&UiPreferences::qsyCenter},{"filterCenter",&UiPreferences::filterCenter},{"filterOpacity",&UiPreferences::filterOpacity},{"waterfallStart",&UiPreferences::waterfallStart},{"waterfallEnd",&UiPreferences::waterfallEnd},{"waterfallAverage",&UiPreferences::waterfallAverage},{"spectrumPercent",&UiPreferences::spectrumPercent},{"waterfallGain",&UiPreferences::waterfallGain},{"autoSyncStopAfter",&UiPreferences::autoSyncStopAfter}})config->Write("ui/"+wxString(key),preferences_.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool UiPreferences::*>>{{"connectRigOnStartup",&UiPreferences::connectRigOnStartup},{"txOnConnect",&UiPreferences::txOnConnect},{"restoreDialOnMonitor",&UiPreferences::restoreDialOnMonitor},{"txQsyAllowed",&UiPreferences::txQsyAllowed},{"transmitDirected",&UiPreferences::transmitDirected},{"avoidForcedIdentify",&UiPreferences::avoidForcedIdentify},{"dynamicInfo",&UiPreferences::dynamicInfo},{"resetActivity",&UiPreferences::resetActivity},{"rxOnStartup",&UiPreferences::rxOnStartup},{"spellcheck",&UiPreferences::spellcheck},{"txPowerMemory",&UiPreferences::txPowerMemory},{"tunePowerMemory",&UiPreferences::tunePowerMemory}})config->Write("ui/"+wxString(key),preferences_.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::string UiPreferences::*>>{{"operatorCall",&UiPreferences::operatorCall},{"previousMessage",&UiPreferences::previousMessage},{"primaryWords",&UiPreferences::primaryWords},{"secondaryWords",&UiPreferences::secondaryWords}})config->Write("ui/"+wxString(key),wxString::FromUTF8(preferences_.*member));
    for(int theme=0;theme<2;++theme)for(int k=0;k<4;++k)config->Write(wxString::Format("ui/highlight%d%d",theme,k),wxString::FromUTF8((theme?preferences_.darkHighlights:preferences_.lightHighlights)[k]));
    for(int k=0;k<7;++k)config->Write(wxString::Format("ui/notificationFile%d",k),wxString::FromUTF8(preferences_.notificationFiles[k]));
    config->Write("ui/region",preferences_.region);
    config->Write("ui/filterFollow",preferences_.filterFollow);config->Write("ui/paletteData",wxString::FromUTF8(preferences_.paletteData));
    config->Write("ui/flatten",preferences_.flatten);config->Write("ui/decodeAttempts",preferences_.decodeAttempts);config->Write("ui/enhancedDecoder",preferences_.enhancedDecoder);config->Write("ui/waterfallPalette",wxString::FromUTF8(preferences_.waterfallPalette));
    config->Write("ui/eot",wxString::FromUTF8(preferences_.eot));config->Write("ui/mfi",wxString::FromUTF8(preferences_.mfi));
    config->Write("ui/frequencies",wxString::FromUTF8(preferences_.frequencies));
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool UiPreferences::*>>{{"notificationsEnabled",&UiPreferences::notificationsEnabled},{"notifyCq",&UiPreferences::notifyCq},{"notifyHeartbeat",&UiPreferences::notifyHeartbeat},{"notifyWorked",&UiPreferences::notifyWorked},{"showHeartbeats",&UiPreferences::showHeartbeats},{"miles",&UiPreferences::miles},{"notifyNew",&UiPreferences::notifyNew},{"notifyDirected",&UiPreferences::notifyDirected},{"notifyAck",&UiPreferences::notifyAck},{"notifyInbox",&UiPreferences::notifyInbox},{"notificationSound",&UiPreferences::notificationSound},{"bandReverse",&UiPreferences::bandReverse},{"callReverse",&UiPreferences::callReverse}})config->Write("ui/"+wxString(key),preferences_.*member);
    config->Write("ui/bandSort",preferences_.bandSort);config->Write("ui/callSort",preferences_.callSort);config->Write("ui/activitySortVersion",2);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool ReportingSettings::*>>{{"enabled",&ReportingSettings::enabled},{"psk",&ReportingSettings::psk},{"js8",&ReportingSettings::js8},{"aprs",&ReportingSettings::aprs},{"pskTcp",&ReportingSettings::pskTcp},{"n1mm",&ReportingSettings::n1mm},{"n3fjp",&ReportingSettings::n3fjp}})config->Write("reporting/"+wxString(key),reportingSettings_.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::string ReportingSettings::*>>{{"pskHost",&ReportingSettings::pskHost},{"js8Host",&ReportingSettings::js8Host},{"aprsHost",&ReportingSettings::aprsHost},{"n1mmHost",&ReportingSettings::n1mmHost},{"n3fjpHost",&ReportingSettings::n3fjpHost}})config->Write("reporting/"+wxString(key),wxString::FromUTF8(reportingSettings_.*member));
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,int ReportingSettings::*>>{{"pskPort",&ReportingSettings::pskPort},{"js8Port",&ReportingSettings::js8Port},{"aprsPort",&ReportingSettings::aprsPort},{"n1mmPort",&ReportingSettings::n1mmPort},{"n3fjpPort",&ReportingSettings::n3fjpPort}})config->Write("reporting/"+wxString(key),reportingSettings_.*member);
    {std::string blocked;for(const auto& call:reportingSettings_.block){if(!blocked.empty())blocked+=' ';blocked+=call;}config->Write("reporting/block",wxString::FromUTF8(blocked));}
    config->Write("api/tcp",apiSettings_.tcp);config->Write("api/udp",apiSettings_.udp);config->Write("api/acceptTcp",apiSettings_.acceptTcp);config->Write("api/acceptUdp",apiSettings_.acceptUdp);
    config->Write("api/tcpHost",wxString::FromUTF8(apiSettings_.tcpHost));config->Write("api/udpHost",wxString::FromUTF8(apiSettings_.udpHost));config->Write("api/tcpPort",apiSettings_.tcpPort);config->Write("api/udpPort",apiSettings_.udpPort);config->Write("api/maxClients",apiSettings_.maxClients);
    config->Write("console/dialHz", static_cast<wxLongLong_t>(s.requestedDialHz));
    config->Write("console/offsetHz", static_cast<long>(s.offsetHz));
    config->Write("console/speed", static_cast<long>(s.speed));
    config->Write("console/filterEnabled",s.filterEnabled);
    config->Write("console/filterWidthHz", static_cast<long>(s.filterWidthHz));
    config->Write("audio/input",wxString::FromUTF8(audio_.inputDevice));
    config->Write("audio/output",wxString::FromUTF8(audio_.outputDevice));
    config->Write("audio/inputChannel",audio_.inputChannel); config->Write("audio/outputChannel",audio_.outputChannel);
    config->Write("audio/txGainDb",audio_.txGainDb);config->Write("audio/tuneGainDb",audio_.tuneGainDb);
    config->Write("audio/attenuationDb",audio_.attenuationDb);
    config->Write("ui/notificationDevice",wxString::FromUTF8(preferences_.notificationDevice));config->Write("ui/notificationChannel",preferences_.notificationChannel);
    config->Write("audio/saveAudio",audio_.saveAudio);config->Write("audio/recordingDirectory",wxString::FromUTF8(audio_.recordingDirectory));
    config->Write("audio/tuneAttenuationDb",audio_.tuneAttenuationDb);if(preferences_.txPowerMemory)txLevels_[activityBand_]=audio_.attenuationDb;if(preferences_.tunePowerMemory)tuneLevels_[activityBand_]=audio_.tuneAttenuationDb;for(const auto& [band,level]:txLevels_)config->Write("power/tx/"+wxString::FromUTF8(band),level);for(const auto& [band,level]:tuneLevels_)config->Write("power/tune/"+wxString::FromUTF8(band),level);
    config->Write("audio/inputGainDb",audio_.inputGainDb);
    config->Write("audio/tciInput",audio_.tciInput); config->Write("audio/tciOutput",audio_.tciOutput);
    config->Write("rig/tciReceiver",rig_.tciReceiver);
    config->Write("rig/model",rig_.model); config->Write("rig/device",wxString::FromUTF8(rig_.device));
    config->Write("rig/pttDevice",wxString::FromUTF8(rig_.pttDevice));
    for (const auto& [key,member] : std::initializer_list<std::pair<const char*,int RigConfiguration::*>>{
        {"baud",&RigConfiguration::baud},{"dataBits",&RigConfiguration::dataBits},{"stopBits",&RigConfiguration::stopBits},
        {"handshake",&RigConfiguration::handshake},{"dtr",&RigConfiguration::dtr},{"rts",&RigConfiguration::rts},
        {"pollMs",&RigConfiguration::pollMs},{"leadMs",&RigConfiguration::leadMs},{"tailMs",&RigConfiguration::tailMs}})
        config->Write("rig/"+wxString(key),rig_.*member);
    config->Write("rig/holdPtt",rig_.holdPtt);config->Write("rig/pttCommand",wxString::FromUTF8(rig_.pttCommand));config->Write("rig/calibrationHz",rig_.calibrationHz);config->Write("rig/calibrationPpm",rig_.calibrationPpm);
    config->Write("rig/ptt",static_cast<int>(rig_.ptt)); config->Write("rig/mode",static_cast<int>(rig_.mode));
    config->Write("rig/split",static_cast<int>(rig_.split)); config->Write("rig/dataPtt",rig_.dataPtt);
    const auto messaging=engine_.messagingStatus().settings;
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,int MessagingSettings::*>>{{"heartbeatMinutes",&MessagingSettings::heartbeatMinutes},{"cqMinutes",&MessagingSettings::cqMinutes},{"watchdogMinutes",&MessagingSettings::watchdogMinutes},{"agingMinutes",&MessagingSettings::callsignAgingMinutes},{"activityAgingMinutes",&MessagingSettings::activityAgingMinutes}})config->Write("messaging/"+wxString(key),messaging.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,bool MessagingSettings::*>>{{"weatherReplies",&MessagingSettings::weatherReplies},{"relay",&MessagingSettings::relay},{"storeForward",&MessagingSettings::storeForward},{"confirmation",&MessagingSettings::confirmation},{"pauseQso",&MessagingSettings::pauseDuringQso},{"hbAnywhere",&MessagingSettings::heartbeatAnywhere},{"avoidAllcall",&MessagingSettings::avoidAllcall},{"writeLogs",&MessagingSettings::writeLogs},{"heartbeatNetworking",&MessagingSettings::heartbeatNetworking},{"heartbeatAcks",&MessagingSettings::heartbeatAcks},{"autoReplyOnStartup",&MessagingSettings::autoReplyOnStartup}})config->Write("messaging/"+wxString(key),messaging.*member);
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::string MessagingSettings::*>>{{"heartbeatText",&MessagingSettings::heartbeatText},{"cqText",&MessagingSettings::cqText},{"replyText",&MessagingSettings::replyText}})config->Write("messaging/"+wxString(key),wxString::FromUTF8(messaging.*member));
    for(const auto& [key,member]:std::initializer_list<std::pair<const char*,std::vector<std::string> MessagingSettings::*>>{{"groups",&MessagingSettings::groups},{"allow",&MessagingSettings::allow},{"block",&MessagingSettings::block},{"hbBlock",&MessagingSettings::heartbeatBlock}}) {std::string text;for(const auto& value:messaging.*member){if(!text.empty())text+=' ';text+=value;}config->Write("messaging/"+wxString(key),wxString::FromUTF8(text));}
    config->Write("ui/theme",themeName(preferences_.theme));
    config->Write("ui/consoleFace",wxString::FromUTF8(preferences_.consoleFace));
    config->Write("ui/receivePoints",preferences_.receivePoints); config->Write("ui/sendPoints",preferences_.sendPoints);
    config->Write("ui/activityPoints",preferences_.activityPoints);
    config->Flush();
}
bool MainFrame::smokeCheck() {
    // Legacy smoke fixtures verify immediate transcript assembly. Exercise the
    // production filter and reveal timing separately below and in offline tests.
    struct RestoreReceive {MainFrame* frame;~RestoreReceive(){frame->receiveFilter_=true;frame->receiveReveal_.immediate(false);}} restoreReceive{this};
    receiveFilter_=false;receiveReveal_.immediate(true);
    const auto fail = [](int line) { std::fprintf(stderr,"UI smoke assertion failed at MainFrame.cpp:%d\n",line); return false; };
    if(!slotProgress_||slotProgress_->timing().active||slotProgress_->timing().elapsedMs!=0||slotProgress_->GetSize().x<FromDIP(150))return fail(__LINE__);
    if(!GetMenuBar()->FindItem(GhostNetHelp)||!GetMenuBar()->FindItem(WeatherHelp)||std::string(ghostNetReferenceUrl)!="https://github.com/N4EAC/JS8call-Pro/blob/main/docs/ghostnet_version_1.5.pdf")return fail(__LINE__);
    keyboardCommand(WeatherHelp);
    if (!GetIcon().IsOk() || speed_->GetCount() != modes.size() || !GetMenuBar()->FindItem(ModeNormal)) return fail(__LINE__);
    if (bandTable_->GetColumnCount() != 6 || callTable_->GetColumnCount() != 13 || send_->IsEnabled()) return fail(__LINE__);
    if (dial_->GetValue() != wxString::FromUTF8(formatDial(station_.state().requestedDialHz))) return fail(__LINE__);
    const auto width = activities_->GetClientSize().x;
    if (width <= 0 || std::abs(activities_->GetSashPosition() - bandWidth_) > FromDIP(5)) return fail(__LINE__);
    for (unsigned i = 0; i < callTable_->GetColumnCount(); ++i)
        if (callTable_->GetColumn(i)->IsHidden() != (i >= 4)) return fail(__LINE__);
    if(!(bandPane_->GetScreenPosition().x<chatPane_->GetScreenPosition().x&&chatPane_->GetScreenPosition().x<callsPane_->GetScreenPosition().x&&receive_->GetScreenPosition().y<composer_->GetScreenPosition().y))return fail(__LINE__);
    const auto checkCommands=[&]{
        const auto size=cq_->GetSize();int count=0;
        for(auto* child:composer_->GetParent()->GetChildren())if(auto* b=dynamic_cast<ConsoleButton*>(child)){
            if(b->GetSize()!=size||b->GetFont()!=cq_->GetFont()||b->GetRect().GetBottom()>=b->GetParent()->GetClientSize().y)return false;++count;
        }
        return count==12;
    };
    for(auto* child:rx_->GetParent()->GetChildren())if(auto* b=dynamic_cast<ConsoleButton*>(child))if(b->GetSize()!=rx_->GetSize()||b->GetFont()!=rx_->GetFont())return fail(__LINE__);
    if(!checkCommands())return fail(__LINE__);

    if(utc_->GetBackgroundColour()!=utc_->GetParent()->GetBackgroundColour())return fail(__LINE__);
    const auto groupSettings=engine_.messagingStatus().settings;const int beforeBand=bandWidth_,beforeCalls=callsWidth_,beforeShare=receiveShare_;
    if(!addStationAddress("@TEST"))return fail(__LINE__);
    if(engine_.messagingStatus().settings.groups!=std::vector<std::string>{"@TEST"}||callTable_->GetTextValue(0,0)!="@ALLCALL"||callTable_->GetTextValue(1,0)!="@TEST"||!callTable_->GetTextValue(1,1).empty()||!callTable_->GetTextValue(1,3).empty())return fail(__LINE__);
    removeStationAddress("@TEST");removeStationAddress("@ALLCALL");renderActivities();
    if(!engine_.messagingStatus().settings.groups.empty()||!engine_.messagingStatus().settings.avoidAllcall||callTable_->GetItemCount()!=0)return fail(__LINE__);
    if(!addStationAddress("@ALLCALL"))return fail(__LINE__);
    engine_.messageStore()->contact({"K1ABC","Retained name","Retained comment"});refreshContacts();addStationAddress("K1ABC");removeStationAddress("K1ABC");
    if(!contacts_.contains("K1ABC")||callActivity_.contains("K1ABC"))return fail(__LINE__);
    engine_.messageStore()->eraseContact("K1ABC");refreshContacts();engine_.configureMessaging(groupSettings);selectedCall_.clear();renderActivities();
    if(bandWidth_!=beforeBand||callsWidth_!=beforeCalls||receiveShare_!=beforeShare)return fail(__LINE__);
    const auto originalSize = GetClientSize();
    SetClientSize(FromDIP(wxSize(1160, 700))); Layout(); root_->Layout();fitPanelSizes();
    for (auto* window : std::initializer_list<wxWindow*>{dial_, speed_, composer_, send_, drift_, offset_}) {
        if(!window->IsShownOnScreen())continue;
        const auto bounds = window->GetRect();
        if (bounds.GetLeft() < 0 || bounds.GetRight() >= window->GetParent()->GetClientSize().x + FromDIP(2)){std::fprintf(stderr,"Overflow: %s x=%d width=%d parent=%d shown=%d\n",window->GetName().utf8_str().data(),bounds.x,bounds.width,window->GetParent()->GetClientSize().x,window->IsShownOnScreen());return fail(__LINE__);}
    }
    if(!checkCommands())return fail(__LINE__);
    // Exercise real focused rendering: a focus rectangle must not fill over
    // the caption after the TX LED changes the drawing brush.
    const auto buttonTheme=preferences_.theme;
    for(const auto theme:{UiTheme::Dark,UiTheme::Light}) {
        tx_->setTheme(theme);
        for(const bool armed:{false,true}) {
            tx_->SetLabel(armed?"TX ARMED":"TX ENABLE");tx_->setTxIndicator(armed);
            wxBitmap bitmap;bitmap.CreateWithDIPSize(tx_->GetClientSize(),tx_->GetContentScaleFactor(),32);
            {wxMemoryDC dc(bitmap);tx_->draw(dc,true);}
            const auto image=bitmap.ConvertToImage();
            wxString captures;if(wxGetEnv("JS8PRO_CAPTURE_BUTTONS",&captures))image.SaveFile(captures+wxString::Format("/tx-%s-%s.png",theme==UiTheme::Dark?"dark":"light",armed?"armed":"enable"),wxBITMAP_TYPE_PNG);
            const auto text=colour(palette(theme).text);int ink=0;
            for(int y=image.GetHeight()/4;y<image.GetHeight()*3/4;++y)
                for(int x=image.GetWidth()/5;x<image.GetWidth()*4/5;++x)
                    if(std::abs(int(image.GetRed(x,y))-text.Red())<35&&std::abs(int(image.GetGreen(x,y))-text.Green())<35&&std::abs(int(image.GetBlue(x,y))-text.Blue())<35)++ink;
            if(ink<20)return fail(__LINE__);
        }
    }
    tx_->setTheme(buttonTheme);tx_->SetLabel("TX ENABLE");tx_->setTxIndicator(false);composer_->SetFocus();

    if (waterfall_->GetSize().y < FromDIP(150)) return fail(__LINE__);
    if(inputMeter_->GetParent()!=inputGain_->GetParent()||inputGain_->GetParent()!=txGain_->GetParent()||inputMeter_->GetSize().x>callsPane_->GetClientSize().x||inputGain_->GetPosition().y<inputMeter_->GetRect().GetBottom()||inputGain_->GetRect().GetRight()>=txGain_->GetPosition().x||txGain_->GetRect().GetRight()>callsPane_->GetClientSize().x)return fail(__LINE__);
    SetClientSize(originalSize); Layout(); root_->Layout();
    apply({Operation::SetSpeed, static_cast<int>(Speed::Slow)}, false);
    apply({Operation::SetOffset, 1725}, false);
    const auto previousDraft=station_.state().draft;const auto savedDirected=preferences_.transmitDirected;preferences_.transmitDirected=false;
    Activity selectedActivity;selectedActivity.text="K1ABC: TEST";selectedActivity.from="K1ABC";selectedActivity.offsetHz=1725;selectedActivity.snr=-12;selectedActivity.speed=Speed::Slow;selectedActivity.utcMs=selectedActivity.lastUtcMs=wxGetUTCTimeMillis().GetValue();
    callActivity_["K1ABC"]=selectedActivity;bandActivity_[{int(Speed::Slow),1725}]=selectedActivity;renderActivities();
    int selectedRow=-1;for(unsigned i=0;i<bandRows_.size();++i)if(bandRows_[i].from=="K1ABC")selectedRow=i;
    if(selectedRow<0)return fail(__LINE__);
    wxDataViewEvent selection(wxEVT_DATAVIEW_SELECTION_CHANGED,bandTable_,bandTable_->RowToItem(selectedRow));bandTable_->GetEventHandler()->ProcessEvent(selection);
    if(selectedCall_!="K1ABC"||!directed_->IsEnabled()||!snr_->IsEnabled())return fail(__LINE__);
    const auto selectedAt=callSelectedTimes_.at("K1ABC");callActivity_["K1ABC"].utcMs=selectedAt-600000;
    if(selectedQso().onMs!=selectedAt||!selectedQso().received.empty())return fail(__LINE__);
    callSelectedTimes_["K1ABC"]=selectedAt+60000;if(selectedQso().offMs<selectedQso().onMs)return fail(__LINE__);callSelectedTimes_["K1ABC"]=selectedAt;
    bandTable_->SelectRow(selectedRow);selectBandStation(selectedRow);renderActivities();if(callTable_->GetSelectedRow()!=wxNOT_FOUND)return fail(__LINE__);int callRow=-1;for(unsigned i=0;i<callRows_.size();++i)if(callRows_[i].from=="K1ABC")callRow=i;
    if(callRow<0)return fail(__LINE__);
    wxDataViewEvent callSelection(wxEVT_DATAVIEW_SELECTION_CHANGED,callTable_,callTable_->RowToItem(callRow));callTable_->GetEventHandler()->ProcessEvent(callSelection);
    if(bandTable_->GetSelectedRow()!=wxNOT_FOUND||selectedCall_!="K1ABC")return fail(__LINE__);
    draft("UNSENT DRAFT");wxDataViewEvent activated(wxEVT_DATAVIEW_ITEM_ACTIVATED,callTable_,callTable_->RowToItem(callRow));callTable_->GetEventHandler()->ProcessEvent(activated);
    if(composer_->GetValue()!="UNSENT DRAFT K1ABC"||selectedQso().onMs!=selectedAt)return fail(__LINE__);
    const auto beforeUnselectDraft=composer_->GetValue();const auto beforeUnselectDial=station_.state().requestedDialHz;const auto beforeUnselectOffset=station_.state().offsetHz;
    const auto beforeUnselectCalls=callActivity_.size(),beforeUnselectBand=bandActivity_.size(),beforeUnselectTranscript=transcript_.size();
    if(!unselect_->IsEnabled()||!GetMenuBar()->IsEnabled(DeselectStation))return fail(__LINE__);
    wxCommandEvent unselectEvent(wxEVT_BUTTON,unselect_->GetId());unselect_->GetEventHandler()->ProcessEvent(unselectEvent);
    if(!selectedCall_.empty()||callTable_->GetSelectedRow()!=wxNOT_FOUND||bandTable_->GetSelectedRow()!=wxNOT_FOUND||callSelectedTimes_.contains("K1ABC")||unselect_->IsEnabled()||GetMenuBar()->IsEnabled(DeselectStation))return fail(__LINE__);
    if(composer_->GetValue()!=beforeUnselectDraft||station_.state().requestedDialHz!=beforeUnselectDial||station_.state().offsetHz!=beforeUnselectOffset||callActivity_.size()!=beforeUnselectCalls||bandActivity_.size()!=beforeUnselectBand||transcript_.size()!=beforeUnselectTranscript||!callActivity_.contains("K1ABC"))return fail(__LINE__);
    if(unselect_->GetSize()!=clearCalls_->GetSize()||unselect_->GetRect().Intersects(clearCalls_->GetRect())||clearCalls_->GetRect().GetRight()>callActivityPane_->GetClientSize().x)return fail(__LINE__);
    selectedCall_="K1ABC";configureEngine();refreshState();
    auto* queryMenu=directedMenu();bool query=false;
    for(auto* item:queryMenu->GetMenuItems())if(item->GetItemLabelText().StartsWith("SNR? -")){if(!item->IsEnabled())return fail(__LINE__);wxCommandEvent action(wxEVT_MENU,item->GetId());queryMenu->ProcessEvent(action);query=true;}
    delete queryMenu;if(!query||composer_->GetValue()!="K1ABC SNR?"||engine_.status().framesRemaining)return fail(__LINE__);
    draft("UNSENT TEXT");compose("INFO TEST");if(composer_->GetValue()!="UNSENT TEXT INFO TEST")return fail(__LINE__);
    selectedCall_="@ALLCALL";if(!selectedQso().call.empty())return fail(__LINE__);queryMenu=directedMenu();for(auto* item:queryMenu->GetMenuItems())if(item->GetItemLabelText().StartsWith("SNR? -")&&item->IsEnabled())return fail(__LINE__);delete queryMenu;
    draft({});receiveTransmit({900,"N0CALL: HEARTBEAT EM73","Queued",wxGetUTCTimeMillis().GetValue(),750,0,1,Speed::Slow,true,{},{},{}});
    if(apiState().station.offsetHz!=750||waterfall_->selectedOffset()!=750||offset_->GetValue()!=750||station_.state().offsetHz!=1725||composer_->GetValue()!="N0CALL: HEARTBEAT EM73"||receive_->GetValue().Contains("HEARTBEAT EM73"))return fail(__LINE__);
    draft("OPERATOR DRAFT");receiveTransmit({901,"K1ABC SNR -12","Queued",wxGetUTCTimeMillis().GetValue(),1500,0,1,Speed::Slow,true,{},{},{}});if(composer_->GetValue()!="OPERATOR DRAFT")return fail(__LINE__);
    TransmitEvent cancelled;cancelled.id=901;cancelled.state="Cancelled";receiveTransmit(cancelled);
    if(automaticTxOffset_||offset_->GetValue()!=station_.state().offsetHz)return fail(__LINE__);
    for(const auto* endState:{"Sent","Halted","Failed","Cancelled"}) {
        TransmitEvent automatic;automatic.id=902;automatic.automatic=true;automatic.state="Queued";automatic.offsetHz=850;automatic.text="N0CALL: HEARTBEAT EM73";receiveTransmit(automatic);
        refreshState();if(offset_->GetValue()!=850||waterfall_->selectedOffset()!=850||station_.state().offsetHz!=1725)return fail(__LINE__);
        automatic.id=903;automatic.state="Sent";receiveTransmit(automatic);if(!automaticTxOffset_)return fail(__LINE__);
        automatic.id=902;automatic.state=endState;receiveTransmit(automatic);
        if(apiState().station.offsetHz!=1725||automaticTxOffset_||offset_->GetValue()!=1725||waterfall_->selectedOffset()!=1725)return fail(__LINE__);
    }
    const auto transitionPrefs=engine_.messagingStatus().settings;auto transitions=transitionPrefs;transitions.pauseDuringQso=true;transitions.heartbeats=transitions.cqEnabled=true;transitions.heartbeatMinutes=5;transitions.cqMinutes=10;
    selectedCall_.clear();configureEngine();engine_.configureMessaging(transitions);selectedCall_="K1ABC";configureEngine();updateEngineStatus();
    if(!engine_.messagingStatus().heartbeatPaused||hb_->GetLabel()!="HB PAUSED"||engine_.messagingStatus().settings.cqEnabled)return fail(__LINE__);
    unselectStation();if(!engine_.messagingStatus().settings.heartbeats||engine_.messagingStatus().heartbeatPaused||engine_.messagingStatus().settings.cqEnabled)return fail(__LINE__);
    engine_.configureMessaging(transitionPrefs);

    preferences_.transmitDirected=savedDirected;callActivity_.erase("K1ABC");bandActivity_.erase({int(Speed::Slow),1725});renderActivities();draft(wxString::FromUTF8(previousDraft));
    selectedCall_="K1ABC";auto* commandMenu=directedMenu();
    for(auto* item:commandMenu->GetMenuItems())if(item->GetItemLabelText()=="QUERY MSG [ID]"){wxCommandEvent event(wxEVT_MENU,item->GetId());commandMenu->ProcessEvent(event);}
    if(composer_->GetValue()!="K1ABC QUERY MSG [ID]"||composer_->GetStringSelection()!="[ID]"||engine_.status().framesRemaining)return fail(__LINE__);
    delete commandMenu;selectedCall_.clear();
    draft("LOCAL DRAFT");composer_->SetSelection(6,11);insertMessage("MACRO");
    if(station_.state().draft!="LOCAL MACRO"||engine_.status().framesRemaining)return fail(__LINE__);
    composer_->SetInsertionPoint(5);insertMessage("INSERT");
    if(station_.state().draft!="LOCAL INSERT MACRO")return fail(__LINE__);
    draft("LOCAL DRAFT");
    if (station_.state().draft != "LOCAL DRAFT" || offset_->GetValue() != 1725 || speed_->GetSelection() != 3) return fail(__LINE__);
    const auto savedBandWidth=bandWidth_,savedCallsWidth=callsWidth_,savedReceiveShare=receiveShare_;const bool savedCallsLock=callsWidthLocked_;
    const auto setCallLock=[&](bool locked){wxCommandEvent event(wxEVT_MENU,LockCallsWidth);event.SetInt(locked);GetEventHandler()->ProcessEvent(event);};
    const auto drag=[&](wxSplitterWindow* splitter,int position){wxSplitterEvent changing(wxEVT_SPLITTER_SASH_POS_CHANGING,splitter);changing.SetEventObject(splitter);changing.SetSashPosition(position);splitter->GetEventHandler()->ProcessEvent(changing);if(!changing.IsAllowed())return;splitter->SetSashPosition(changing.GetSashPosition());wxSplitterEvent changed(wxEVT_SPLITTER_SASH_POS_CHANGED,splitter);changed.SetEventObject(splitter);changed.SetSashPosition(changing.GetSashPosition());splitter->GetEventHandler()->ProcessEvent(changed);};
    setCallLock(true);const int lockedCallSash=chatCalls_->GetSashPosition(),lockedCallWidth=callsPane_->GetSize().x;
    drag(chatCalls_,lockedCallSash-FromDIP(80));
    if(chatCalls_->GetSashPosition()!=lockedCallSash||callsWidth_!=savedCallsWidth||!GetMenuBar()->IsChecked(LockCallsWidth))return fail(__LINE__);
    const auto lockedWindowSize=GetClientSize();SetClientSize(wxSize(lockedWindowSize.x+FromDIP(200),lockedWindowSize.y));Layout();root_->Layout();fitPanelSizes();
    if(callsPane_->GetSize().x!=lockedCallWidth||callsWidth_!=savedCallsWidth)return fail(__LINE__);
    SetClientSize(lockedWindowSize);Layout();root_->Layout();fitPanelSizes();
    if(callsPane_->GetSize().x!=lockedCallWidth||callsWidth_!=savedCallsWidth)return fail(__LINE__);
    if(callTable_->GetItemCount()){
        const auto text=callTable_->GetTextValue(0,0);callTable_->SetTextValue(wxString('W',200),0,0);fitTable(callTable_,0);fitPanelSizes();
        if(callsPane_->GetSize().x!=lockedCallWidth||callsWidth_!=savedCallsWidth)return fail(__LINE__);
        callTable_->SetTextValue(text,0,0);fitTable(callTable_,0);
    }
    setCallLock(false);
    drag(activities_,FromDIP(300));drag(chatCalls_,chatCalls_->GetClientSize().x-FromDIP(220)-chatCalls_->GetSashSize());receiveShare_=450;fitPanelSizes();
    const auto adjustedBand=activities_->GetSashPosition(),adjustedCall=chatCalls_->GetClientSize().x-chatCalls_->GetSashPosition()-chatCalls_->GetSashSize();
    setActivityVisible(true,false);setActivityVisible(false,false);setActivityVisible(false,true);setActivityVisible(true,true);fitPanelSizes();
    if(std::abs(activities_->GetSashPosition()-adjustedBand)>FromDIP(3)||std::abs(chatCalls_->GetClientSize().x-chatCalls_->GetSashPosition()-chatCalls_->GetSashSize()-adjustedCall)>FromDIP(3))return fail(__LINE__);
    SetClientSize(FromDIP(wxSize(1160,700)));Layout();root_->Layout();fitPanelSizes();
    if(composer_->GetParent()->GetClientSize().x<composer_->GetParent()->GetSizer()->GetMinSize().x||!checkCommands()){std::fprintf(stderr,"Compact chat=%d minimum=%d outer=%d sash=%d preferred=%d calls=%d inner=%d sash=%d\n",composer_->GetParent()->GetClientSize().x,composer_->GetParent()->GetSizer()->GetMinSize().x,activities_->GetClientSize().x,activities_->GetSashPosition(),bandWidth_,callsWidth_,chatCalls_->GetClientSize().x,chatCalls_->GetSashPosition());return fail(__LINE__);}
    const auto metadataBounds=themeChoice_->GetParent()->GetRect();
    if(metadataBounds.GetBottom()>=rx_->GetParent()->GetClientSize().y)return fail(__LINE__);
    wxString panelCapture;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&panelCapture))captureWindow(*this,panelCapture+"/pro-compact-0.12.png");
    const int receivePoints=preferences_.receivePoints,sendPoints=preferences_.sendPoints;
    preferences_.receivePoints=28;preferences_.sendPoints=28;applyFonts();
    if(!checkCommands()||receive_->GetParent()->GetClientSize().y<receive_->GetParent()->GetSizer()->GetMinSize().y||bandWidth_!=FromDIP(300)||callsWidth_!=FromDIP(220))return fail(__LINE__);
    preferences_.receivePoints=receivePoints;preferences_.sendPoints=sendPoints;applyFonts();
    SetClientSize(originalSize);Layout();root_->Layout();fitPanelSizes();
    if(std::abs(activities_->GetSashPosition()-adjustedBand)>FromDIP(3)||bandWidth_!=FromDIP(300)||callsWidth_!=FromDIP(220)){std::fprintf(stderr,"Panel restore: actual band=%d before=%d preferred band=%d calls=%d\n",activities_->GetSashPosition(),adjustedBand,bandWidth_,callsWidth_);return fail(__LINE__);}
    wxStringInputStream emptyConfig("");wxFileConfig layoutConfig(emptyConfig);layoutConfig.DisableAutoSave();
    savePanelSizes(layoutConfig);bandWidth_=callsWidth_=0;receiveShare_=550;loadPanelSizes(layoutConfig);
    if(bandWidth_!=FromDIP(300)||callsWidth_!=FromDIP(220)||receiveShare_!=450||callsWidthLocked_||GetMenuBar()->IsChecked(LockCallsWidth))return fail(__LINE__);
    wxStringInputStream legacyText("[layout]\nleftSash=300\nrightSash=750\nchatSash=480\n");wxFileConfig legacyLayout(legacyText);legacyLayout.DisableAutoSave();loadPanelSizes(legacyLayout);
    if(std::abs(bandWidth_-chatCalls_->GetClientSize().x*30/100)>FromDIP(1)||receiveShare_!=480||!callsWidthLocked_||!GetMenuBar()->IsChecked(LockCallsWidth))return fail(__LINE__);
    bandWidth_=savedBandWidth;callsWidth_=savedCallsWidth;receiveShare_=savedReceiveShare;setCallLock(savedCallsLock);fitPanelSizes();
    SpectrumFrame visual;visual.binHz=12000.f/4096;visual.db.assign(2048,-75.f);
    wxYieldIfNeeded();
    for(int i=0;i<128;++i){waterfall_->append(visual);waterfall_->Update();}
    wxYieldIfNeeded();waterfall_->Update();
    const auto rasterBefore=waterfall_->rasterizedRows();waterfall_->Refresh(false);waterfall_->Update();waterfall_->setSelection(1600,false,120);waterfall_->Update();
    if(waterfall_->retainedRows()!=128||waterfall_->rasterizedRows()!=rasterBefore||!waterfall_->hasCanvas()){std::fprintf(stderr,"Cache rows=%zu raster=%llu previous=%llu canvas=%d shown=%d\n",waterfall_->retainedRows(),(unsigned long long)waterfall_->rasterizedRows(),(unsigned long long)rasterBefore,waterfall_->hasCanvas(),waterfall_->IsShownOnScreen());return fail(__LINE__);}
    const int leftHeight=activities_->GetClientSize().y;
    setPaneVisible(waterfallPane_,false);fitPanelSizes();
    if(waterfall_->hasCanvas()||!inputMeter_->IsShownOnScreen()||!inputGain_->IsShownOnScreen()||!txGain_->IsShownOnScreen()||activities_->GetClientSize().y<=leftHeight)return fail(__LINE__);
    setPaneVisible(waterfallPane_,true);fitPanelSizes();waterfall_->clearData();waterfall_->setSelection(station_.state().offsetHz,false,120);
    setActivityVisible(true, false); setActivityVisible(false, false);
    setActivityVisible(false, true); setActivityVisible(true, true);
    setPaneVisible(waterfallControls_, true); setPaneVisible(waterfallControls_, false);
    setPaneVisible(timingControls_, true); setPaneVisible(timingControls_, false);
    wxKeyEvent enter(wxEVT_KEY_DOWN); enter.m_keyCode = WXK_RETURN;
    auto repeatPrefs=engine_.messagingStatus().settings;repeatPrefs.heartbeatMinutes=15;engine_.configureMessaging(repeatPrefs);
    repeatPrefs.cqMinutes=5;repeatPrefs.cqEnabled=false;engine_.configureMessaging(repeatPrefs);
    cq_->GetEventHandler()->ProcessEvent(enter);
    if(!engine_.messagingStatus().settings.cqEnabled||station_.state().draft!="LOCAL DRAFT")return fail(__LINE__);
    cq_->GetEventHandler()->ProcessEvent(enter);if(engine_.messagingStatus().settings.cqEnabled)return fail(__LINE__);
    apply({Operation::Halt},false);if(!station_.state().draft.empty()||!composer_->IsEmpty()||engine_.messagingStatus().settings.heartbeatMinutes!=15)return fail(__LINE__);
    draft("LOCAL DRAFT");
    const auto beforeHb=engine_.messagingStatus().settings.heartbeats;
    hb_->GetEventHandler()->ProcessEvent(enter);
    if (engine_.messagingStatus().settings.heartbeats==beforeHb || station_.state().draft!="LOCAL DRAFT" || !hb_->GetLabel().StartsWith("HB ")) return fail(__LINE__);
    apply({Operation::SetSpeed, static_cast<int>(Speed::Turbo)}, false);
    draft("KEEP THIS DRAFT");
    hb_->GetEventHandler()->ProcessEvent(enter);
    if (hb_->IsEnabled() || heartbeatMode_->IsEnabled() || GetMenuBar()->FindItem(MessageHb)->IsEnabled() || GetMenuBar()->FindItem(MessageAck)->IsEnabled() || station_.state().draft != "KEEP THIS DRAFT") return fail(__LINE__);
    apply({Operation::Heartbeat,0},false);
    SettingsDialog settings(this, station_.state().settings);
    if (settings.settings().callsign != station_.state().settings.callsign) return fail(__LINE__);
    RigConfiguration rigSettings; rigSettings.model = 1; rigSettings.ptt = PttMethod::Cat;
    rigSettings.mode = RigMode::Usb; rigSettings.split = RigSplit::Emulated; rigSettings.baud = 38400;
    rigSettings.dataBits = 8; rigSettings.stopBits = 1; rigSettings.pollMs = 500; rigSettings.leadMs = 300;
    SettingsDialog radioSettings(this,station_.state().settings,{}, {},preferences_,rigSettings);
    if (radioSettings.rig() != rigSettings) {
        const auto r=radioSettings.rig();
        std::fprintf(stderr,"Rig settings round trip: model=%d baud=%d bits=%d stop=%d ptt=%d mode=%d split=%d poll=%d lead=%d tail=%d receiver=%d audio=%d\n",r.model,r.baud,r.dataBits,r.stopBits,static_cast<int>(r.ptt),static_cast<int>(r.mode),static_cast<int>(r.split),r.pollMs,r.leadMs,r.tailMs,r.tciReceiver,r.tciAudio);
        return fail(__LINE__);
    }
    const auto originalRig = rig_; const auto originalDial = station_.state().requestedDialHz;
    rig_ = rigSettings; configureEngine();
    if (!engine_.connectRig(rig_).ok) return fail(__LINE__);
    const auto waitFor = [](const auto& condition) {
        const auto end = std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while (!condition() && std::chrono::steady_clock::now()<end) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return condition();
    };
    if (!waitFor([&] { return engine_.rigState().connected; })) return fail(__LINE__);
    if (!engine_.execute({Operation::SetDial,7078000}).ok) return fail(__LINE__);
    if (!waitFor([&] { return engine_.rigState().dialHz == 7078000; })) return fail(__LINE__);
    composer_->SetFocus(); tick();
    if (dial_->GetValue() != wxString::FromUTF8(formatDial(7078000)) || station_.state().requestedDialHz != 7078000) return fail(__LINE__);
    if (!engine_.disconnectRig().ok || !waitFor([&] { return !engine_.rigState().connected; })) return fail(__LINE__);
    rig_ = originalRig; station_.confirmDial(originalDial); configureEngine(); refreshState();
    const auto old = preferences_;
    {
        const auto rxGain=inputGain_->value(),txGain=txGain_->value();
        const auto meterSize=inputMeter_->GetSize(),rxSize=inputGain_->GetSize(),txSize=txGain_->GetSize();
        const auto bandWidth=bandWidth_,callsWidth=callsWidth_,receiveShare=receiveShare_;
        for(const auto theme:{UiTheme::Light,UiTheme::Dark,UiTheme::Gray,UiTheme::Light,UiTheme::Dark}){
            setTheme(theme);const auto background=colour(palette(theme).surface),foreground=colour(palette(theme).text);
            for(auto* control:std::initializer_list<wxWindow*>{inputMeter_,inputGain_,txGain_})
                if(control->GetBackgroundColour()!=background||control->GetForegroundColour()!=foreground||control->GetParent()->GetBackgroundColour()!=background)return fail(__LINE__);
            if(inputGain_->value()!=rxGain||txGain_->value()!=txGain||audio_.inputGainDb!=rxGain||audio_.txGainDb!=txGain)return fail(__LINE__);
            if(inputMeter_->GetSize()!=meterSize||inputGain_->GetSize()!=rxSize||txGain_->GetSize()!=txSize||bandWidth_!=bandWidth||callsWidth_!=callsWidth||receiveShare_!=receiveShare)return fail(__LINE__);
        }
    }
    setTheme(UiTheme::Dark);if(!checkCommands())return fail(__LINE__); changeFont(0,2); changeFont(1,3); changeFont(2,2);
    if (receive_->GetFont().GetPointSize() != old.receivePoints+2 || composer_->GetFont().GetPointSize() != old.sendPoints+3) return fail(__LINE__);
    if (receive_->GetForegroundColour() == receive_->GetBackgroundColour()) return fail(__LINE__);
    inputGain_->setValue(7,true);if(audio_.inputGainDb!=7)return fail(__LINE__);
    SettingsDialog gainSettings(this,station_.state().settings,audio_,{},preferences_);if(gainSettings.audio().inputGainDb!=audio_.inputGainDb)return fail(__LINE__);
    inputGain_->setValue(0,true);
    {
        const auto level=audio_.txGainDb;
        txGain_->setValue(-18,true);if(audio_.txGainDb!=-18)return fail(__LINE__);
        txGain_->setValue(level,true);
        if(txGain_->GetPosition().y!=inputGain_->GetPosition().y||txGain_->GetPosition().x<=inputGain_->GetRect().GetRight()||txGain_->GetRect().GetRight()>inputMeter_->GetRect().GetRight())return fail(__LINE__);
        if(!receive_->GetFont().IsFixedWidth()||receive_->GetFont().GetFaceName()!=composer_->GetFont().GetFaceName()||receive_->GetFont().GetFaceName()!=bandTable_->GetFont().GetFaceName())return fail(__LINE__);
        const auto streamTranscript=transcript_;const auto streamBand=bandActivity_;const auto streamCalls=callActivity_;const auto streamImported=importedTranscript_;
        const auto streamOwn=lastOwnTransmitMs_;const auto streamPrevious=preferences_.previousMessage;
        transcript_.clear();importedTranscript_.clear();renderTranscript();
        Activity first;first.messageId=7771;first.utcMs=first.lastUtcMs=wxGetUTCTimeMillis().GetValue();first.from="W1AW";first.text="W1AW: N0CALL HEL";first.complete=false;
        receiveActivity(first);if(receive_->GetValue().Find("W1AW: N0CALL HEL")==wxNOT_FOUND||receive_->GetValue().Find(wxString::FromUTF8(preferences_.eot))!=wxNOT_FOUND)return fail(__LINE__);
        auto second=first;second.messageId=7772;second.from="K2ABC";second.text="K2ABC: CQ";receiveActivity(second);
        first.text="W1AW: N0CALL HELLO WORLD";receiveActivity(first);
        if(receive_->GetValue().Find(first.text)>receive_->GetValue().Find(second.text)||receive_->GetValue().Freq('[')!=2)return fail(__LINE__);
        TransmitEvent frame;frame.id=7773;frame.utcMs=first.utcMs;frame.state="Queued";receiveTransmit(frame);if(receive_->GetValue().Find("N0CALL:")!=wxNOT_FOUND)return fail(__LINE__);
        frame.state="Transmitting";frame.displayText="N0CALL: K1ABC HEL";receiveTransmit(frame);
        if(receive_->GetValue().Find("N0CALL: K1ABC HEL")==wxNOT_FOUND||receive_->GetValue().Find("[Transmitting]")!=wxNOT_FOUND)return fail(__LINE__);
        frame.displayText="N0CALL: K1ABC HELLO";receiveTransmit(frame);
        if(receive_->GetValue().Freq('[')!=3||receive_->GetValue().Find("N0CALL: K1ABC HELLO")==wxNOT_FOUND)return fail(__LINE__);
        transcript_=streamTranscript;bandActivity_=streamBand;callActivity_=streamCalls;importedTranscript_=streamImported;lastOwnTransmitMs_=streamOwn;preferences_.previousMessage=streamPrevious;renderActivities();renderTranscript();
    }
    const auto originalTranscript=transcript_;transcript_.clear();renderTranscript();
    const auto instant=wxGetUTCTimeMillis().GetValue();
    PendingMessage approval;approval.id=123;approval.text="K1ABC SNR -12";approval.approved=false;approval.approvalDeadlineMs=instant+90000;
    int answers=0;bool accepted=false;const auto answer=[&](bool yes){++answers;accepted=yes;};
    auto* prompt=new ReplyConfirmation(this,approval,preferences_.theme,answer);prompt->Show();
    if(prompt->IsModal()||!IsEnabled()||prompt->GetDefaultItem()!=prompt->FindWindow(wxID_NO))return fail(__LINE__);
    wxString capturePath;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&capturePath))captureWindow(*prompt,capturePath+"/pro-autoreply-confirmation.png");
    wxCommandEvent decline(wxEVT_BUTTON,wxID_NO);prompt->FindWindow(wxID_NO)->GetEventHandler()->ProcessEvent(decline);
    if(answers!=1||accepted)return fail(__LINE__);
    prompt=new ReplyConfirmation(this,approval,preferences_.theme,answer);prompt->Show();wxCommandEvent approve(wxEVT_BUTTON,wxID_YES);prompt->FindWindow(wxID_YES)->GetEventHandler()->ProcessEvent(approve);
    if(answers!=2||!accepted)return fail(__LINE__);
    prompt=new ReplyConfirmation(this,approval,preferences_.theme,answer);prompt->Show();prompt->update(&approval,instant+90000);
    if(answers!=3||accepted)return fail(__LINE__);
    prompt=new ReplyConfirmation(this,approval,preferences_.theme,answer);prompt->Show();approval.approved=true;prompt->update(&approval,instant);
    if(answers!=3)return fail(__LINE__);
    approval.approved=false;prompt=new ReplyConfirmation(this,approval,preferences_.theme,answer);prompt->Show();wxKeyEvent escape(wxEVT_CHAR_HOOK);escape.m_keyCode=WXK_ESCAPE;prompt->GetEventHandler()->ProcessEvent(escape);
    if(answers!=4||accepted)return fail(__LINE__);

    TransmitEvent tx;tx.id=9876;tx.text="CQ FM18FW";tx.state="Queued";tx.utcMs=instant;tx.framesTotal=2;receiveTransmit(tx);
    if(!receive_->IsEmpty())return fail(__LINE__);
    tx.state="Transmitting";tx.displayText="N4EAC: @ALLCALL CQ ";receiveTransmit(tx);
    if(!receive_->GetValue().Contains("N4EAC: @ALLCALL CQ")||receive_->GetValue().Contains("FM18FW")||receive_->GetValue().Contains("[Transmitting]"))return fail(__LINE__);
    if(preferences_.previousMessage!="N4EAC: @ALLCALL CQ")return fail(__LINE__);
    tx.state="Halted";receiveTransmit(tx);if(preferences_.previousMessage!="N4EAC: @ALLCALL CQ")return fail(__LINE__);
    tx.state="Transmitting";tx.framesSent=1;tx.displayText+="FM18FW";receiveTransmit(tx);tx.state="Sent";receiveTransmit(tx);
    if(transcript_.size()!=1||!receive_->GetValue().Contains("N4EAC: @ALLCALL CQ FM18FW")||receive_->GetValue().Contains("[Sent]"))return fail(__LINE__);
    transcript_=originalTranscript;renderTranscript();
    selectedCall_="K1ABC";configureEngine();refreshState();
    handleApiRequest({1001,0,"STATION.DESELECT",{}, {}});if(!selectedCall_.empty()||callTable_->GetSelectedRow()!=wxNOT_FOUND||bandTable_->GetSelectedRow()!=wxNOT_FOUND)return fail(__LINE__);
    draft("API CLEAR DRAFT");importedTranscript_="API CLEAR RX";renderTranscript();handleApiRequest({1002,0,"STATION.CLEAR_TEXT",{}, {}});
    if(!composer_->IsEmpty()||!receive_->IsEmpty()||!station_.state().draft.empty())return fail(__LINE__);
    handleApiRequest({1003,0,"RIG.SET_TUNE","true",{}});if(engine_.status().tuning||engine_.status().armed||engine_.status().framesRemaining||engine_.rigState().ptt)return fail(__LINE__);
    handleApiRequest({1004,0,"RIG.SET_TUNE","false",{}});if(engine_.status().framesRemaining)return fail(__LINE__);
    handleApiRequest({1005,0,"STATION.SET_SPOT","false",{}});if(reportingSettings_.enabled)return fail(__LINE__);
    handleApiRequest({1006,0,"RIG.TX_HALT",{}, {}});if(engine_.status().framesRemaining||engine_.rigState().ptt)return fail(__LINE__);
    draft("CLEAR ALL DRAFT");keyboardCommand(ClearAll);if(!composer_->IsEmpty()||!receive_->IsEmpty())return fail(__LINE__);
    const auto savedMessaging18=engine_.messagingStatus().settings;const auto savedUi18=preferences_;const auto savedStation18=station_.state();
    const auto apiCommand18=[&](const std::string& type,const std::string& value="",const std::map<std::string,std::string>& params=std::map<std::string,std::string>{}){handleApiRequest({1800,0,type,value,params,{}});};
    apiCommand18("MODE.SET_SPEED","",{{"SPEED","0"}});if(station_.state().speed!=Speed::Normal)return fail(__LINE__);
    apiCommand18("STATION.SET_AUTO_REPLY","true");apiCommand18("STATION.SET_JS8HB","true");apiCommand18("STATION.SET_HBACK","true");
    auto prefs18=engine_.messagingStatus().settings;if(!prefs18.autoReply||!prefs18.heartbeatNetworking||!prefs18.heartbeatAcks)return fail(__LINE__);
    apiCommand18("STATION.SET_HB_INTERVAL","",{{"INTERVAL","7"}});apiCommand18("STATION.SET_HB_TIMER","true");
    auto snapshot18=apiState();if(!snapshot18.messaging.settings.heartbeats||snapshot18.messaging.settings.heartbeatMinutes!=7||!snapshot18.messaging.nextHeartbeatMs||snapshot18.armed||snapshot18.ptt)return fail(__LINE__);
    apiCommand18("STATION.SET_HB_INTERVAL","",{{"INTERVAL","1441"}});if(engine_.messagingStatus().settings.heartbeatMinutes!=7)return fail(__LINE__);
    apiCommand18("STATION.SET_HB_TIMER","false");if(engine_.messagingStatus().nextHeartbeatMs||engine_.messagingStatus().heartbeatPaused)return fail(__LINE__);
    apiCommand18("STATION.SET_HB_INTERVAL","",{{"INTERVAL","0"}});apiCommand18("STATION.SET_HB_TIMER","true");if(engine_.messagingStatus().settings.heartbeats)return fail(__LINE__);
    apiCommand18("STATION.SET_AUTOREPLY_CONFIRMATION","true");apiCommand18("STATION.SET_AVOID_ALLCALL","true");if(!engine_.messagingStatus().settings.confirmation||!engine_.messagingStatus().settings.avoidAllcall)return fail(__LINE__);
    handleApiRequest({1801,0,"STATION.SET_GROUPS","",{},{{"GROUPS",{" @test ","@REGION","@TEST"}}}});prefs18=engine_.messagingStatus().settings;if(prefs18.groups!=std::vector<std::string>{"@REGION","@TEST"}||!prefs18.avoidAllcall)return fail(__LINE__);
    handleApiRequest({1802,0,"STATION.SET_GROUPS","",{},{{"GROUPS",{"@OTHER","@JS8NET"}}}});if(engine_.messagingStatus().settings.groups!=prefs18.groups)return fail(__LINE__);
    apiCommand18("STATION.SET_GROUPS");if(engine_.messagingStatus().settings.groups!=prefs18.groups)return fail(__LINE__);
    apiCommand18("RX.SET_FILTER","",{{"CENTER","1750"},{"WIDTH","360"}});apiCommand18("RX.SET_FILTER_ENABLED","true");snapshot18=apiState();
    if(snapshot18.filterCenterHz!=1750||snapshot18.station.filterWidthHz!=360||!snapshot18.station.filterEnabled||preferences_.filterFollow||station_.state().offsetHz!=savedStation18.offsetHz)return fail(__LINE__);
    apiCommand18("RX.SET_FILTER","",{{"CENTER","2000"},{"WIDTH",std::to_string(minimumFilterWidth(station_.state().speed)-1)}});if(preferences_.filterCenter!=1750||station_.state().filterWidthHz!=360)return fail(__LINE__);
    apiCommand18("RX.SET_FILTER","",{{"CENTER","bad"},{"WIDTH","480"}});if(preferences_.filterCenter!=1750||station_.state().filterWidthHz!=360)return fail(__LINE__);
    apiCommand18("RX.SET_FILTER_ENABLED","false");if(station_.state().filterEnabled)return fail(__LINE__);
    apiCommand18("MODE.SET_SPEED","",{{"SPEED","3"}});if(station_.state().speed!=Speed::Normal)return fail(__LINE__);
    apiCommand18("STATION.SET_AUTO_REPLY","false");if(engine_.messagingStatus().settings.autoReply)return fail(__LINE__);
    station_.configure({"N0CALL","EM73AA","",""});configureEngine();apiCommand18("STATION.CLEAR_TEXT");apiCommand18("STATION.SEND_HB");
    if(!waitFor([&]{tick();return composer_->GetValue().Contains("HEARTBEAT");})||engine_.status().armed||engine_.status().framesRemaining||engine_.rigState().ptt)return fail(__LINE__);
    apiCommand18("STATION.CLEAR_TEXT");station_.configure(savedStation18.settings);
    engine_.configureMessaging(savedMessaging18);preferences_=savedUi18;station_.dispatch({Operation::SetSpeed,int(savedStation18.speed)});station_.dispatch({Operation::SetFilter,savedStation18.filterEnabled});station_.dispatch({Operation::SetFilterWidth,savedStation18.filterWidthHz});configureEngine();refreshState();
    auto inboxFixture=std::make_shared<MessageStore>();for(const auto* from:{"K1ABC","K1ABC/P","K2DEF"}){InboxItem item;item.from=from;item.to="N0CALL";item.text=std::string("MESSAGE FROM ")+from;inboxFixture->put(item);}
    bool inboxOk=true;
    inboxDialog(this,inboxFixture,station_.state().settings,preferences_.theme,"k1abc",[&](wxDialog& dialog){
        auto* rows=dynamic_cast<wxDataViewListCtrl*>(wxWindow::FindWindowByName("Inbox messages",&dialog));
        auto* scope=dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("Callsign filter",&dialog));
        auto* all=dynamic_cast<wxButton*>(wxWindow::FindWindowByName("Show all callsigns",&dialog));
        auto* applyScope=dynamic_cast<wxButton*>(wxWindow::FindWindowByName("Apply callsign filter",&dialog));
        auto* preview=dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("Inbox message preview",&dialog));
        if(!rows||!scope||!all||!applyScope||!preview||rows->GetItemCount()!=2||scope->GetValue()!="K1ABC"){inboxOk=false;return;}
        wxCommandEvent clear(wxEVT_BUTTON,all->GetId());clear.SetEventObject(all);all->GetEventHandler()->ProcessEvent(clear);
        if(rows->GetItemCount()!=3||!scope->IsEmpty()||!dialog.GetTitle().Contains("ALL CALLSIGNS")){inboxOk=false;return;}
        rows->SelectRow(0);scope->ChangeValue(" k2def ");wxCommandEvent apply(wxEVT_BUTTON,applyScope->GetId());apply.SetEventObject(applyScope);applyScope->GetEventHandler()->ProcessEvent(apply);
        if(rows->GetItemCount()!=1||scope->GetValue()!="K2DEF"||rows->GetTextValue(0,3)!="K2DEF"){inboxOk=false;return;}
        scope->ChangeValue("k1abc/p");wxCommandEvent enterScope(wxEVT_TEXT_ENTER,scope->GetId());enterScope.SetEventObject(scope);scope->GetEventHandler()->ProcessEvent(enterScope);
        if(rows->GetItemCount()!=2||scope->GetValue()!="K1ABC/P"){inboxOk=false;return;}
        rows->SelectRow(0);scope->ChangeValue("UNAPPLIED");InboxItem live;live.from="K1ABC/P";live.to="N0CALL";live.text="LIVE INBOX ARRIVAL";const auto liveId=inboxFixture->put(live);
        wxTimer refreshTimer(&dialog);wxTimerEvent changed(refreshTimer);dialog.GetEventHandler()->ProcessEvent(changed);
        if(rows->GetItemCount()!=3||rows->GetSelectedRow()!=1||scope->GetValue()!="UNAPPLIED"||!dialog.GetTitle().Contains("K1ABC/P")){inboxOk=false;return;}
        inboxFixture->setType(liveId,"DELIVERED");dialog.GetEventHandler()->ProcessEvent(changed);if(rows->GetTextValue(0,2)!="DELIVERED"){inboxOk=false;return;}
        inboxFixture->erase(liveId);dialog.GetEventHandler()->ProcessEvent(changed);if(rows->GetItemCount()!=2||rows->GetSelectedRow()!=0){inboxOk=false;return;}
        scope->ChangeValue("K1ABC/P");wxString captures;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&captures))captureWindow(dialog,captures+"/pro-inbox-live-0.18.png");
    });
    if(!inboxOk)return fail(__LINE__);
    const bool oldMulti20=multiDecode_,oldEnhanced20=preferences_.enhancedDecoder;
    handleApiRequest({2001,0,"STATION.SET_MULTI_DECODER","true",{}, {}});if(!multiDecode_||!apiState().multiDecoder)return fail(__LINE__);
    handleApiRequest({2002,0,"STATION.SET_MULTI_DECODER","false",{}, {}});if(multiDecode_||apiState().multiDecoder)return fail(__LINE__);
    wxCommandEvent enhanced20(wxEVT_MENU,EnhancedRx);enhanced20.SetInt(1);GetEventHandler()->ProcessEvent(enhanced20);
    if(!preferences_.enhancedDecoder||!apiState().enhancedRx||!GetMenuBar()->IsChecked(EnhancedRx))return fail(__LINE__);
    enhanced20.SetInt(0);GetEventHandler()->ProcessEvent(enhanced20);if(preferences_.enhancedDecoder||apiState().enhancedRx)return fail(__LINE__);
    multiDecode_=oldMulti20;preferences_.enhancedDecoder=oldEnhanced20;configureEngine();refreshState();
    const auto ghostDial=station_.state().requestedDialHz;
    for(const auto& preset:std::vector<FrequencyPreset>{{"GN US 80m",3575000,2},{"GN US 40m",7107000,2},{"GN US 20m",14107000,2}}){
        const int selected=band_->FindString(wxString::FromUTF8(preset.name));if(selected==wxNOT_FOUND)return fail(__LINE__);
        band_->SetSelection(selected);wxCommandEvent choose(wxEVT_CHOICE,band_->GetId());choose.SetEventObject(band_);choose.SetInt(selected);band_->GetEventHandler()->ProcessEvent(choose);
        if(station_.state().requestedDialHz!=preset.dialHz||dial_->GetValue()!=wxString::FromUTF8(formatDial(preset.dialHz))||engine_.rigState().ptt||engine_.status().armed)return fail(__LINE__);
        if(band_->GetClientSize().x<band_->GetTextExtent(wxString::FromUTF8(preset.name)).x+FromDIP(24))return fail(__LINE__);
        if(preset.name=="GN US 40m"){wxString captures;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&captures))captureWindow(*this,captures+"/pro-ghostnet-0.19.png");}
    }
    station_.confirmDial(ghostDial);configureEngine();refreshState();
    const bool originalFrequencyShown=frequencyPane_->IsShown();keyboardCommand(FrequencyPane);if(frequencyPane_->IsShown()==originalFrequencyShown)return fail(__LINE__);keyboardCommand(FrequencyPane);
    bandHoppingSettings();importOriginal();keyboardHelp();waterfallSettings();configurations();qsoDialog(this,engine_.messageStore(),{},preferences_.theme,true);
    preferences_ = old; setTheme(old.theme); applyFonts();
    {
        const auto savedTranscript=transcript_;const auto savedOffset=station_.state().offsetHz;
        const auto savedStation=station_.state().settings;const auto savedImported=importedTranscript_;
        station_.configure({"N4EAC/P","FM18","",""});station_.dispatch({Operation::SetOffset,1500});
        receiveFilter_=true;receiveReveal_.immediate(false);transcript_.clear();importedTranscript_="UNCLASSIFIED IMPORT";renderTranscript();
        Activity selected;selected.messageId=99001;selected.utcMs=wxGetUTCTimeMillis().GetValue();selected.offsetHz=1500;selected.text="SELECTED";
        auto addressed=selected;addressed.messageId=99002;addressed.offsetHz=2300;addressed.to="N4EAC";addressed.text="ADDRESSED";
        auto unrelated=addressed;unrelated.messageId=99003;unrelated.to="K1ABC";unrelated.text="UNRELATED";
        transcript_={selected,addressed,unrelated};renderTranscript();
        const auto decoded=wxString::FromUTF8(decodedReceiveText_);
        if(!receive_->IsEmpty()||!decoded.Contains("SELECTED")||!decoded.Contains("ADDRESSED")||decoded.Contains("UNRELATED")||decoded.Contains("UNCLASSIFIED"))return fail(__LINE__);
        receiveReveal_.advance();renderTranscript();if(!receive_->GetValue().EndsWith("S\n"))return fail(__LINE__);
        station_.dispatch({Operation::SetOffset,2300});refreshState();
        if(!receive_->GetValue().Contains("SELECTED")||!receive_->GetValue().Contains("ADDRESSED")||!receive_->GetValue().Contains("UNRELATED")||transcript_.size()!=3)return fail(__LINE__);
        auto later=selected;later.messageId=99004;later.text="LATER OFFCHANNEL";transcript_.push_back(later);renderTranscript();
        if(decodedReceiveText_.find(later.text)!=std::string::npos)return fail(__LINE__);
        station_.configure(savedStation);station_.dispatch({Operation::SetOffset,savedOffset});
        transcript_=savedTranscript;importedTranscript_=savedImported;refreshState();
    }
    {
        const auto savedStation=station_.state().settings;const auto savedPersistent=persistentStation_;const auto savedOverrides=dynamicStation_;const bool savedDynamic=preferences_.dynamicInfo;
        const StationSettings baseline{"N0CALL","EM73AA","SAVED INFO","SAVED STATUS"};
        station_.configure(baseline);persistentStation_.reset();dynamicStation_={};preferences_.dynamicInfo=false;
        const auto api=[this](const char* type,const char* value){handleApiRequest({3101,0,type,value,{},{}});};
        api("STATION.SET_INFO","  API INFO  ");api("STATION.SET_STATUS","  API STATUS  ");api("STATION.SET_GRID","FN31PR");
        if(station_.state().settings!=baseline)return fail(__LINE__);
        if(!configureStationSettings(baseline,true).ok)return fail(__LINE__);preferences_.dynamicInfo=true;
        if(station_.state().settings.grid!="EM73AA"||station_.state().settings.info!="API INFO"||station_.state().settings.status!="API STATUS")return fail(__LINE__);
        api("STATION.SET_GRID"," fn31pr ");if(station_.state().settings.grid!="FN31PR"||persistentStation_->grid!="EM73AA")return fail(__LINE__);
        api("STATION.SET_GRID","FN");if(station_.state().settings.grid!="EM73AA"||station_.state().settings.info!="API INFO")return fail(__LINE__);
        api("STATION.SET_GRID","ZZ99");if(station_.state().settings.grid!="EM73AA"||dynamicStation_.grid!="FN")return fail(__LINE__);
        api("STATION.SET_GRID","");api("STATION.SET_INFO"," \t ");
        if(station_.state().settings.info!="SAVED INFO"||station_.state().settings.status!="API STATUS"||*persistentStation_!=baseline)return fail(__LINE__);
        SettingsDialog stationDialog(this,*persistentStation_,audio_,{},preferences_);
        if(stationDialog.settings()!=baseline)return fail(__LINE__);
        auto edited=baseline;edited.info="EDITED INFO";edited.status="EDITED STATUS";edited.grid="EM74";
        if(!configureStationSettings(edited,true).ok||*persistentStation_!=edited||station_.state().settings.info!="EDITED INFO"||station_.state().settings.status!="API STATUS")return fail(__LINE__);
        if(!configureStationSettings(edited,false).ok||station_.state().settings!=edited)return fail(__LINE__);preferences_.dynamicInfo=false;
        if(!configureStationSettings(edited,true).ok||station_.state().settings.status!="API STATUS")return fail(__LINE__);preferences_.dynamicInfo=true;
        api("STATION.SET_STATUS","");if(station_.state().settings!=edited)return fail(__LINE__);
        station_.configure(savedStation);persistentStation_=savedPersistent;dynamicStation_=savedOverrides;preferences_.dynamicInfo=savedDynamic;configureEngine();refreshState();
    }
    {
        const auto savedBand=bandActivity_;const auto savedCalls=callActivity_;const auto savedStation=station_.state().settings;const auto savedPrefs=engine_.messagingStatus().settings;const auto savedSelected=selectedCall_;
        const int savedBandWidth=bandWidth_,savedCallsWidth=callsWidth_,savedShare=receiveShare_;
        station_.configure({"W7XYZ/P","EM73",{}, {}});bandActivity_.clear();callActivity_.clear();clearSelectedStation();
        auto p=savedPrefs;p.activityAgingMinutes=p.callsignAgingMinutes=0;p.groups.clear();p.avoidAllcall=false;engine_.configureMessaging(p);
        const auto now=wxGetUTCTimeMillis().GetValue();Activity a;a.from="K1XYZ";a.offsetHz=1000;a.messageId=99301;a.utcMs=a.lastUtcMs=now-180000;a.text="K1XYZ: TEST";
        auto b=a;b.from="K2XYZ";b.offsetHz=2000;b.messageId=99302;b.text="K2XYZ: TEST";
        bandActivity_[{0,1000}]=a;bandActivity_[{0,2000}]=b;callActivity_[a.from]=a;callActivity_[b.from]=b;renderActivities();
        bandTable_->SelectRow(0);p.activityAgingMinutes=p.callsignAgingMinutes=1;engine_.configureMessaging(p);renderActivities();
        if(bandRows_.size()!=1||bandRows_[0].offsetHz!=1000)return fail(__LINE__);
        // A selected offset can have no identified callsign. It must still be
        // deselectable, and normal aging must resume without deleting history.
        selectedCall_.clear();refreshState();if(!unselect_->IsEnabled())return fail(__LINE__);
        wxCommandEvent deselectMenu(wxEVT_MENU,DeselectStation);GetEventHandler()->ProcessEvent(deselectMenu);
        if(!bandRows_.empty()||unselect_->IsEnabled()||bandActivity_.size()!=2||callActivity_.size()!=2)return fail(__LINE__);
        InboxItem inbox;inbox.from="K3ZZZ";inbox.to="W7XYZ";inbox.text="UNREAD";inbox.utcMs=now-3600000;inbox.offsetHz=2500;inbox.type="UNREAD";
        const auto id=engine_.messageStore()->put(inbox);renderActivities();
        if(callTable_->GetItemCount()<2||callTable_->GetTextValue(1,0)!="K3ZZZ"||callTable_->GetTextValue(1,4)!=wxString::FromUTF8("⚑"))return fail(__LINE__);
        engine_.messageStore()->setType(id,"READ");renderActivities();for(const auto& row:callRows_)if(row.from=="K3ZZZ")return fail(__LINE__);
        engine_.messageStore()->setType(id,"UNREAD");renderActivities();keyboardCommand(ClearCalls);for(const auto& row:callRows_)if(row.from=="K3ZZZ")return fail(__LINE__);
        engine_.messageStore()->erase(id);bandActivity_=savedBand;callActivity_=savedCalls;station_.configure(savedStation);selectedCall_=savedSelected;engine_.configureMessaging(savedPrefs);configureEngine();renderActivities();refreshState();
        if(savedBandWidth!=bandWidth_||savedCallsWidth!=callsWidth_||savedShare!=receiveShare_)return fail(__LINE__);
    }
    {
        const auto savedCalls=callActivity_;const auto savedBand=bandActivity_;const auto savedTranscript=transcript_;const auto savedSelected=selectedCall_;const auto savedTimes=callSelectedTimes_;
        const auto savedStation=station_.state().settings;const auto savedSpeed=station_.state().speed;const auto savedOffset=station_.state().offsetHz;const auto savedPrefs=engine_.messagingStatus().settings;
        const int savedBandWidth=bandWidth_,savedCallWidth=callsWidth_,savedShare=receiveShare_;const bool savedLock=callsWidthLocked_;
        station_.configure({"N0CALL","EM73",{}, {}});station_.dispatch({Operation::SetOffset,1940});station_.dispatch({Operation::SetSpeed,int(Speed::Slow)});
        auto prefs=savedPrefs;prefs.callsignAgingMinutes=1;engine_.configureMessaging(prefs);callActivity_.clear();bandActivity_.clear();clearSelectedStation();configureEngine();
        const auto store=engine_.messageStore();QsoEntry first;first.call="K9MET";first.onMs=first.offMs=1800000000000LL;first.frequencyHz=14078000;first.grid="FN31PR";first.name="Old name";first.comments="Old comment";first.id=store->logQso(first);
        auto second=first;second.id=0;second.onMs=second.offMs=1700000000000LL;second.grid.clear();second.name="Newer name";second.comments.clear();second.id=store->logQso(second);
        auto third=second;third.id=0;third.onMs=third.offMs=1600000000000LL;third.name.clear();third.comments="Newest comment";third.id=store->logQso(third);
        auto portable=first;portable.id=0;portable.call="K9MET/P";portable.grid="QF56AA";portable.name="Portable name";store->logQso(portable);
        if(!addStationAddress("K9MET"))return fail(__LINE__);
        const auto findCall=[&](const std::string& call){for(unsigned i=0;i<callRows_.size();++i)if(callRows_[i].from==call)return int(i);return -1;};
        int row=findCall("K9MET");if(row<0)return fail(__LINE__);
        const auto& manual=callActivity_.at("K9MET");
        if(activityTimestamp(manual)||manual.dialHz||manual.offsetHz||manual.snr||manual.speed!=Speed::Normal||!manual.grid.empty()||manual.complete)return fail(__LINE__);
        if(callTable_->GetTextValue(row,1)!="+00 dB"||callTable_->GetTextValue(row,2)!="FN31"||callTable_->GetTextValue(row,3)!="now"||callTable_->GetTextValue(row,5)!="0"||callTable_->GetTextValue(row,7)!=wxString::FromUTF8(mode(Speed::Normal).name)||callTable_->GetTextValue(row,10)!=wxString::FromUTF8("✓")||callTable_->GetTextValue(row,11)!="Newer name"||callTable_->GetTextValue(row,12)!="Newest comment")return fail(__LINE__);
        if(callActivityTip(row,2)!="FN31PR"||callActivityTip(row,10)!="Last Logged: 2020-09-13"||!callActivityTip(row,1).Contains("no received timestamp")||selectedQso().grid!="FN31PR")return fail(__LINE__);
        if(callTable_->GetTextValue(row,8).empty())return fail(__LINE__);
        second.name="Edited middle name";store->logQso(second);tick();row=findCall("K9MET");if(row<0||callTable_->GetTextValue(row,11)!="Edited middle name")return fail(__LINE__);
        third.comments.clear();store->logQso(third);first.grid="IO91WM";store->logQso(first);tick();row=findCall("K9MET");if(row<0||callTable_->GetTextValue(row,2)!="IO91"||callTable_->GetTextValue(row,12)!="Old comment"||selectedQso().grid!="IO91WM"||!callActivity_.at("K9MET").grid.empty())return fail(__LINE__);
        bool apiManual=false;for(const auto& a:apiState().calls)if(a.from=="K9MET"){apiManual=true;if(activityTimestamp(a)||a.offsetHz||a.dialHz||a.grid!="IO91WM")return fail(__LINE__);}if(!apiManual)return fail(__LINE__);
        store->contact({"K9MET","",""});tick();row=findCall("K9MET");if(row<0||!callTable_->GetTextValue(row,11).empty()||!callTable_->GetTextValue(row,12).empty())return fail(__LINE__);store->eraseContact("K9MET");tick();row=findCall("K9MET");if(row<0||callTable_->GetTextValue(row,11)!="Edited middle name")return fail(__LINE__);
        if(!addStationAddress("K9MET/P"))return fail(__LINE__);row=findCall("K9MET/P");if(row<0||callTable_->GetTextValue(row,2)!="QF56"||callTable_->GetTextValue(row,11)!="Portable name")return fail(__LINE__);
        if(!addStationAddress("K9MET/M"))return fail(__LINE__);row=findCall("K9MET/M");if(row<0||!callTable_->GetTextValue(row,2).empty()||!callTable_->GetTextValue(row,10).empty()||!callTable_->GetTextValue(row,11).empty())return fail(__LINE__);
        unselectStation();if(findCall("K9MET/M")<0)return fail(__LINE__);
        Activity received;received.from="K9MET";received.grid="EM74XX";received.messageId=99351;received.text="K9MET: LIVE TEST";received.utcMs=received.lastUtcMs=wxGetUTCTimeMillis().GetValue();received.snr=-17;received.offsetHz=1450;received.speed=Speed::Fast;received.dialHz=station_.state().requestedDialHz;receiveActivity(received);
        row=findCall("K9MET");if(row<0||callTable_->GetTextValue(row,1)!="-17 dB"||callTable_->GetTextValue(row,2)!="EM74"||callActivity_.at("K9MET").grid!="EM74XX")return fail(__LINE__);
        auto telemetry=received;telemetry.from="K8TEL";telemetry.messageId+=100;telemetry.snr=7;telemetry.driftSeconds=-.0129f;telemetry.offsetHz=1760;telemetry.command=" CQ";telemetry.to="@ALLCALL";telemetry.text="K8TEL: CQ EM73";receiveActivity(telemetry);
        row=findCall("K8TEL");int bandRow=-1;for(unsigned i=0;i<bandRows_.size();++i)if(bandRows_[i].from=="K8TEL")bandRow=i;
        if(row<0||bandRow<0||callTable_->GetTextValue(row,1)!="+07 dB"||bandTable_->GetTextValue(bandRow,2)!="+07 dB"||callTable_->GetTextValue(row,6)!="-12 ms"||bandTable_->GetTextValue(bandRow,3)!="-12 ms"||!callActivityTip(row,4).StartsWith("Calling CQ (")||!callActivityTip(row,3).EndsWith(" UTC")||!bandActivityTip(bandRow,1).EndsWith(" UTC")||!bandActivityTip(bandRow,5).Contains("K8TEL: CQ EM73"))return fail(__LINE__);
        telemetry.messageId++;telemetry.snr=-64;telemetry.command=" SNR";telemetry.to="N0CALL";receiveActivity(telemetry);row=findCall("K8TEL");
        if(row<0||!callTable_->GetTextValue(row,1).empty()||!callActivityTip(row,4).StartsWith("Hearing Your Station ("))return fail(__LINE__);

        selectedCall_="K9MET";if(selectedQso().grid!="EM74XX")return fail(__LINE__);addStationAddress("K9MET");if(activityTimestamp(callActivity_.at("K9MET"))||selectedQso().grid!="IO91WM")return fail(__LINE__);
        callActivity_=savedCalls;bandActivity_=savedBand;transcript_=savedTranscript;selectedCall_=savedSelected;callSelectedTimes_=savedTimes;station_.configure(savedStation);station_.dispatch({Operation::SetSpeed,int(savedSpeed)});station_.dispatch({Operation::SetOffset,savedOffset});engine_.configureMessaging(savedPrefs);configureEngine();renderActivities();renderTranscript();refreshState();
        if(bandWidth_!=savedBandWidth||callsWidth_!=savedCallWidth||receiveShare_!=savedShare||callsWidthLocked_!=savedLock)return fail(__LINE__);
    }
    {
        const auto saved=station_.state();const auto savedUi=preferences_;const auto savedMessaging=engine_.messagingStatus().settings;
        const int savedBandWidth=bandWidth_,savedCallWidth=callsWidth_,savedShare=receiveShare_;const bool savedLock=callsWidthLocked_;
        apply({Operation::SetOffset,1735},false);
        const auto scroll=[&](int rotation,bool fine=false,bool horizontal=false){wxMouseEvent event(wxEVT_MOUSEWHEEL);event.m_wheelRotation=rotation;event.m_wheelAxis=horizontal?wxMOUSE_WHEEL_HORIZONTAL:wxMOUSE_WHEEL_VERTICAL;event.SetControlDown(fine);waterfall_->GetEventHandler()->ProcessEvent(event);};
        scroll(-120);if(station_.state().offsetHz!=1720)return fail(__LINE__);scroll(480);if(station_.state().offsetHz!=1730)return fail(__LINE__);scroll(120,true);if(station_.state().offsetHz!=1731)return fail(__LINE__);scroll(0);scroll(120,false,true);if(station_.state().offsetHz!=1731)return fail(__LINE__);
#ifdef __WXMAC__
        wxMouseEvent commandWheel(wxEVT_MOUSEWHEEL);commandWheel.m_wheelRotation=-120;commandWheel.SetRawControlDown(true);waterfall_->GetEventHandler()->ProcessEvent(commandWheel);if(station_.state().offsetHz!=1730)return fail(__LINE__);
#endif
        const int x=waterfall_->GetClientSize().x*2/3;const wxPoint press(FromDIP(85),FromDIP(35)),release(x,FromDIP(35));const int before=station_.state().offsetHz,expected=waterfall_->frequencyAt(x);
        wxMouseEvent down(wxEVT_LEFT_DOWN);down.SetPosition(press);waterfall_->GetEventHandler()->ProcessEvent(down);if(station_.state().offsetHz!=before)return fail(__LINE__);
        wxMouseEvent move(wxEVT_MOTION);move.SetPosition(release);move.SetLeftDown(true);waterfall_->GetEventHandler()->ProcessEvent(move);if(station_.state().offsetHz!=before||!waterfall_->GetToolTip()->GetTip().Contains(wxString::Format("%d",expected)))return fail(__LINE__);
        wxMouseEvent up(wxEVT_LEFT_UP);up.SetPosition(release);waterfall_->GetEventHandler()->ProcessEvent(up);if(station_.state().offsetHz!=expected||waterfall_->HasCapture()||station_.state().requestedDialHz!=saved.requestedDialHz)return fail(__LINE__);
        apply({Operation::SetSpeed,int(Speed::Slow)},false);apply({Operation::SetFilter,0},false);if(filterWidth_->IsEnabled()||filterWidth_->GetMin()!=45)return fail(__LINE__);
        std::unique_ptr<wxMenu> popup(waterfallPopupMenu(1900));wxMenu* widths=nullptr;for(auto* item:popup->GetMenuItems())if(item->GetItemLabelText()=="Set Filter Width to...")widths=item->GetSubMenu();if(!widths||widths->GetMenuItemCount()!=9)return fail(__LINE__);
        bool narrowed=false;for(auto* item:widths->GetMenuItems())if(item->GetItemLabelText()=="50 Hz"){wxCommandEvent command(wxEVT_MENU,item->GetId());widths->ProcessEvent(command);narrowed=true;break;}
        if(!narrowed||station_.state().filterWidthHz!=50||!station_.state().filterEnabled||!filterWidth_->IsEnabled()||station_.state().offsetHz!=expected)return fail(__LINE__);
        centerReceiveFilter(1800,false);if(station_.state().offsetHz!=expected||preferences_.filterCenter!=1800||preferences_.filterFollow||!station_.state().filterEnabled)return fail(__LINE__);
        apply({Operation::SetSpeed,int(Speed::Turbo)},false);if(station_.state().filterWidthHz!=224||filterWidth_->GetMin()!=224)return fail(__LINE__);
        popup.reset(waterfallPopupMenu(1900));bool centered=false,disabled=false;for(auto* item:popup->GetMenuItems()){
            if(item->GetSubMenu()&&item->GetItemLabelText()=="Set Filter Width to..."){if(item->GetSubMenu()->GetMenuItemCount()!=6)return fail(__LINE__);for(auto* width:item->GetSubMenu()->GetMenuItems())if(width->GetItemLabelText()=="50 Hz")return fail(__LINE__);}
            if(item->GetItemLabelText()=="Set Filter Center to 1900 Hz"){wxCommandEvent command(wxEVT_MENU,item->GetId());popup->ProcessEvent(command);centered=true;}
        }
        if(!centered||preferences_.filterCenter!=1900||preferences_.filterFollow||station_.state().offsetHz!=expected||!station_.state().filterEnabled||apiState().filterCenterHz!=1900)return fail(__LINE__);
        for(auto* item:popup->GetMenuItems())if(item->GetItemLabelText()=="Disable Filter"){wxCommandEvent command(wxEVT_MENU,item->GetId());popup->ProcessEvent(command);disabled=true;break;}
        if(!disabled||station_.state().filterEnabled||filterWidth_->IsEnabled()||station_.state().offsetHz!=expected)return fail(__LINE__);
        preferences_=savedUi;station_.dispatch({Operation::SetSpeed,int(saved.speed)});station_.dispatch({Operation::SetFilterWidth,saved.filterWidthHz});station_.dispatch({Operation::SetFilter,saved.filterEnabled});station_.dispatch({Operation::SetOffset,saved.offsetHz});engine_.configureMessaging(savedMessaging);configureEngine();refreshState();
        if(bandWidth_!=savedBandWidth||callsWidth_!=savedCallWidth||receiveShare_!=savedShare||callsWidthLocked_!=savedLock)return fail(__LINE__);
    }
    {
        const auto saved=stationMap_;const int bandWidth=bandWidth_,callWidth=callsWidth_,share=receiveShare_;const bool locked=callsWidthLocked_;
        if(!hasBlockCaret(*composer_)||!FindWindowByLabel("SETTINGS",this)||!FindWindowByLabel("MAP",this)||!GetTitle().StartsWith(JS8PRO_TITLE)||GetTitle().Find(wxString::FromUTF8(station_.state().settings.callsign))==wxNOT_FOUND)return fail(__LINE__);
        const auto originalSpeed=station_.state().speed;const auto originalFilter=station_.state().filterWidthHz;keyboardCommand(ModeUltra);if(station_.state().speed!=Speed::Ultra||filterWidth_->GetMin()!=350||speed_->GetCount()!=5)return fail(__LINE__);apply({Operation::SetSpeed,int(originalSpeed)},false);station_.dispatch({Operation::SetFilterWidth,originalFilter});refreshState();
        stationMap_.clear();stationMap_.identity("N0CALL","EM73");stationMap_.enabled=true;stationMap_.autoZoom=false;
        Activity a;a.complete=true;a.utcMs=a.lastUtcMs=wxGetUTCTimeMillis().GetValue();a.messageId=300001;a.from="K1ABC";a.grid="FN31PR";a.command=" HEARTBEAT";a.to="@HB";stationMap_.receive(a,a.utcMs);
        a.from="G4ABC";a.grid="IO91WM";a.command=" CQ";a.messageId++;stationMap_.receive(a,a.utcMs);a.from="VK2ABC";a.grid="QF56";a.command=" SNR";a.to="N0CALL";a.messageId++;stationMap_.receive(a,a.utcMs);
        showMap();mapWindow_->Layout();wxYieldIfNeeded();if(!mapWindow_->interactionCheck()||!mapWindow_->layerCheck())return fail(__LINE__);wxString screenshots;if(wxGetEnv("JS8PRO_MAP_CAPTURE",&screenshots)){if(!mapWindow_->layerCheck(screenshots+"/map-street-fixture.png"))return fail(__LINE__);stationMap_.gridLayer=true;stationMap_.timezones=true;mapWindow_->synchronize();mapWindow_->Update();if(!mapWindow_->screenshot(screenshots+"/map-layers.png"))return fail(__LINE__);stationMap_.gridLayer=false;stationMap_.timezones=false;for(int theme=0;theme<4;++theme){stationMap_.theme=theme;mapWindow_->synchronize();mapWindow_->Update();if(!mapWindow_->screenshot(screenshots+wxString::Format("/map-%d.png",theme)))return fail(__LINE__);}}
        mapWindow_->Close();if(mapWindow_->IsShown())return fail(__LINE__);a.from="JA1ABC";a.grid="PM95";a.messageId++;stationMap_.receive(a,a.utcMs);if(!stationMap_.stations.contains("JA1ABC"))return fail(__LINE__);
        auto* enabled=dynamic_cast<wxCheckBox*>(wxWindow::FindWindowByLabel("ENABLED",mapWindow_));auto* automatic=dynamic_cast<wxToggleButton*>(wxWindow::FindWindowByLabel("AUTO ZOOM",mapWindow_));if(!enabled||!automatic)return fail(__LINE__);
        wxCommandEvent off(wxEVT_CHECKBOX,enabled->GetId());off.SetInt(0);enabled->GetEventHandler()->ProcessEvent(off);if(stationMap_.enabled)return fail(__LINE__);wxCommandEvent on(wxEVT_CHECKBOX,enabled->GetId());on.SetInt(1);enabled->GetEventHandler()->ProcessEvent(on);if(!stationMap_.enabled)return fail(__LINE__);
        stationMap_.manual=true;wxCommandEvent autoEvent(wxEVT_TOGGLEBUTTON,automatic->GetId());autoEvent.SetInt(1);automatic->GetEventHandler()->ProcessEvent(autoEvent);if(!stationMap_.autoZoom||stationMap_.manual)return fail(__LINE__);
        stationMap_=saved;mapWindow_->synchronize();if(bandWidth_!=bandWidth||callsWidth_!=callWidth||receiveShare_!=share||callsWidthLocked_!=locked)return fail(__LINE__);
    }
    return activities_->IsSplit()&&chatCalls_->IsSplit()&&chatText_->IsSplit() && !engine_.status().monitoring && !engine_.status().armed && !station_.dispatch({Operation::Send}).ok;
}
void MainFrame::keyboardCommand(int id){auto* item=GetMenuBar()->FindItem(id);if(!item||!item->IsEnabled())return;wxCommandEvent event(wxEVT_MENU,id);if(item->IsCheckable()){const bool value=!item->IsChecked();item->Check(value);event.SetInt(value);}GetEventHandler()->ProcessEvent(event);}
void MainFrame::keyboardHelp(){wxDialog dialog(this,wxID_ANY,"Keyboard Shortcuts");auto* layout=new wxBoxSizer(wxVERTICAL);auto* rows=new wxFlexGridSizer(2,FromDIP(8),FromDIP(18));for(const auto& [key,action]:keyboardShortcuts()){auto* name=new wxStaticText(&dialog,wxID_ANY,wxString::FromUTF8(key));auto font=name->GetFont();font.SetWeight(wxFONTWEIGHT_BOLD);name->SetFont(font);rows->Add(name);rows->Add(new wxStaticText(&dialog,wxID_ANY,wxString::FromUTF8(action)));}layout->Add(rows,0,wxALL,FromDIP(18));layout->Add(dialog.CreateButtonSizer(wxOK),0,wxEXPAND|wxALL,FromDIP(12));dialog.SetSizerAndFit(layout);applyWindowTheme(dialog,preferences_.theme);if(smokeTest_){wxString path;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&path)){dialog.Show();dialog.Layout();captureWindow(dialog,path+"/pro-keyboard-shortcuts.png");dialog.Hide();}}else dialog.ShowModal();}
void MainFrame::compose(const wxString& text,bool complete,bool replace){if(engine_.status().framesRemaining)return;if(replace)draft(text);else insertMessage(text);if(complete&&preferences_.transmitDirected&&engine_.status().armed&&!engine_.status().framesRemaining&&!text.Strip(wxString::both).empty())apply({Operation::Send});}
wxMenu* MainFrame::directedMenu() {
    auto* menu=new wxMenu;
    const auto add=[&](const std::string& title,const std::string& payload,bool complete,bool allowed=true){const int id=wxWindow::NewControlId();menu->Append(id,wxString::FromUTF8(title))->Enable(allowed&&!selectedCall_.empty()&&!engine_.status().framesRemaining);
        menu->Bind(wxEVT_MENU,[this,payload,complete](wxCommandEvent&){compose(wxString::FromUTF8(selectedCall_+payload),complete,true);if(!complete){const auto value=composer_->GetValue();const int a=value.Find('[');if(a!=wxNOT_FOUND){const int b=value.Mid(a).Find(']');if(b!=wxNOT_FOUND)composer_->SetSelection(a,a+b+1);}}},id);};
    add("Send a directed message to selected callsign"," ",false);
    add("Reply - use my configured reply"," "+engine_.expandMessage(engine_.messagingStatus().settings.replyText),false);
    const bool all=selectedCall_=="@ALLCALL";
    for(const auto& spec:commandCatalog()){
        if(spec.code<0||spec.token=="?"||spec.token=="  "||spec.token==" "||spec.token==" QUERY MSGS?"||spec.token==" HEARTBEAT"||spec.token==" HEARTBEAT SNR"||spec.token==" CQ")continue;
        // Wire buffering describes framing, not whether the UI needs payload text.
        // Even fixed queries such as SNR? are marked buffered upstream.
        std::string payload=spec.token;bool complete=spec.token!=" ";
        if(payload==">" ){payload=">[MESSAGE]";complete=false;}
        else if(payload==" MSG TO:"){payload+="[CALLSIGN] [MESSAGE]";complete=false;}
        else if(payload==" QUERY CALL"){payload+=" [CALLSIGN]?";complete=false;}
        else if(payload==" QUERY"){payload+=" [QUERY]";complete=false;}
        else if(payload==" GRID"){payload+=" "+station_.state().settings.grid;complete=!station_.state().settings.grid.empty();}
        else if(payload==" INFO"){payload+=" "+engine_.expandMessage(station_.state().settings.info);complete=true;}
        else if(payload==" STATUS"){payload+=" "+engine_.expandMessage(station_.state().settings.status);complete=true;}
        else if(payload==" SNR"||payload==" HEARTBEAT SNR"){if(const auto found=callActivity_.find(selectedCall_);found!=callActivity_.end())payload+=" "+formatSignalReport(found->second.snr);else {payload+=" [SNR]";complete=false;}}
        else if(payload==" MSG"||payload==" CMD"||payload==" HEARING"){payload+=payload==" HEARING"?" [CALLSIGN]":" [MESSAGE]";complete=false;}
        if(payload==" QUERY MSGS")complete=false;
        const bool restricted=spec.token==" SNR?"||spec.token==" INFO?"||spec.token==" GRID?"||spec.token==" STATUS?"||spec.token==" HEARING?"||spec.token==">"||spec.token==" MSG"||spec.token==" MSG TO:";
        bool allowed=!(all&&restricted);
        if(spec.token==" INFO")allowed=allowed&&!station_.state().settings.info.empty();
        if(spec.token==" STATUS")allowed=allowed&&!station_.state().settings.status.empty();
        if(spec.token==" GRID")allowed=allowed&&!station_.state().settings.grid.empty();
        if(spec.token==" SNR")allowed=allowed&&callActivity_.contains(selectedCall_);
        const std::string title=spec.token==" SNR?"?"SNR? - What is my signal report?":spec.token==" INFO?"?"INFO? - What is your station information?":spec.token==" GRID?"?"GRID? - What is your grid locator?":spec.token==" STATUS?"?"STATUS? - What is your station status?":spec.token==" HEARING?"?"HEARING? - Which stations are you hearing?":spec.token==" "?"Free text":oneLine(payload);
        add(title,payload,complete,allowed);
    }
    add("QUERY MSG [ID]"," QUERY MSG [ID]",false);return menu;
}
void MainFrame::insertMessage(const wxString& text) {
    if(!composer_->IsEditable()||engine_.status().framesRemaining)return;
    long from=0,to=0;composer_->GetSelection(&from,&to);
    const auto current=composer_->GetValue();
    const auto prefix=from>0&&!wxIsspace(current[from-1])?wxString(" "):wxString();
    composer_->Replace(from,to,prefix+text);composer_->SetInsertionPoint(from+prefix.length()+text.length());composer_->SetFocus();
}
void MainFrame::composerMenu(){wxMenu menu;const auto item=[&](const char* text,std::function<void()> fn,bool enabled=true){const int id=wxWindow::NewControlId();menu.Append(id,text)->Enable(enabled);menu.Bind(wxEVT_MENU,[fn](wxCommandEvent&){fn();},id);};const bool editable=composer_->IsEditable();item("Undo",[this]{composer_->Undo();},editable&&composer_->CanUndo());item("Redo",[this]{composer_->Redo();},editable&&composer_->CanRedo());menu.AppendSeparator();item("Cut",[this]{composer_->Cut();},editable&&composer_->CanCut());item("Copy",[this]{composer_->Copy();},composer_->CanCopy());item("Paste",[this]{composer_->Paste();},editable&&composer_->CanPaste());item("Select All",[this]{composer_->SelectAll();});item("Clear",[this]{draft({});},editable);item("Restore Previous Message",[this]{draft(wxString::FromUTF8(preferences_.previousMessage));},editable&&!preferences_.previousMessage.empty());
    menu.AppendSeparator();menu.AppendSubMenu(directedMenu(),"Directed to Selected Station")->Enable(editable&&!selectedCall_.empty()&&!engine_.status().framesRemaining);
    item("Saved Messages...",[this]{savedMenu(composer_);},editable&&!engine_.status().framesRemaining);
    auto* relay=new wxMenu;const auto now=wxGetUTCTimeMillis().GetValue();const int aging=engine_.messagingStatus().settings.callsignAgingMinutes;
    for(const auto& [call,a]:callActivity_){if(aging&&now-a.utcMs>=aging*60000LL)continue;const int id=wxWindow::NewControlId();relay->Append(id,wxString::FromUTF8(call));relay->Bind(wxEVT_MENU,[this,call](wxCommandEvent&){if(!engine_.status().framesRemaining&&composer_->IsEditable()){composer_->SetSelection(0,0);composer_->Replace(0,0,wxString::FromUTF8(call)+">");composer_->SetFocus();}},id);}
    menu.AppendSubMenu(relay,"Relay via...")->Enable(editable&&!composer_->IsEmpty()&&relay->GetMenuItemCount()>0&&!engine_.status().framesRemaining);
    if(preferences_.spellcheck&&editable){const auto text=composer_->GetValue();long start=composer_->GetInsertionPoint(),end=start;while(start>0&&wxIsalpha(text[start-1]))--start;while(end<long(text.size())&&wxIsalpha(text[end]))++end;if(end>start){const auto advice=wordAdvice(text.Mid(start,end-start).ToStdString());if(!advice.efficient){menu.AppendSeparator();for(const auto& candidate:advice.alternatives){const int id=wxWindow::NewControlId();menu.Append(id,wxString::FromUTF8(candidate));menu.Bind(wxEVT_MENU,[this,start,end,candidate](wxCommandEvent&){composer_->Replace(start,end,wxString::FromUTF8(candidate));},id);}if(advice.alternatives.empty())item("No efficient-word suggestions",[]{},false);}}}
    composer_->PopupMenu(&menu);
}
void MainFrame::updateComposerStats(){if(!composerStats_)return;const auto text=engine_.expandMessage(station_.state().draft);if(wireText(text).empty()){composerStats_->SetLabel("");root_->Layout();return;}try{const auto& state=station_.state();const auto frames=encodeMessage(state.settings,text,state.speed,selectedCall_,!preferences_.avoidForcedIdentify);const auto duration=frames.size()*mode(state.speed).periodSeconds;std::istringstream words(text);std::string word;int count=0;while(words>>word)++count;composerStats_->SetLabel(wxString::Format("%zu frames · %zu s · %.1f WPM · %zu characters",frames.size(),duration,duration?count*60.0/duration:0,text.size()));}catch(...){composerStats_->SetLabel("Configure a callsign to estimate message frames and duration.");}root_->Layout();}
void MainFrame::sessionSave(){if(smokeTest_)return;try{const auto key="session/"+configuration_.ToStdString();if(preferences_.resetActivity){engine_.messageStore()->state(key,"");return;}SessionData saved;for(const auto& [key,a]:bandActivity_)saved.band.push_back(a);for(const auto& [key,a]:callActivity_)saved.calls.push_back(a);for(const auto& [call,a]:activityInbox_.recovered)if(!callActivity_.contains(call))saved.calls.push_back(a);for(const auto& [band,cache]:bandCache_)if(band!=activityBand_){for(const auto& [key,a]:cache.first)saved.band.push_back(a);for(const auto& [key,a]:cache.second)saved.calls.push_back(a);}saved.transcript=transcript_;saved.prefix=importedTranscript_;saved.draft=station_.state().draft;engine_.messageStore()->state(key,encodeSession(saved));}catch(const std::exception& e){SetStatusText("History save: "+wxString::FromUTF8(e.what()));}}
void MainFrame::sessionLoad(){if(preferences_.resetActivity){bandActivity_.clear();callActivity_.clear();bandCache_.clear();transcript_.clear();importedTranscript_.clear();return;}try{const auto bytes=engine_.messageStore()->state("session/"+configuration_.ToStdString());if(bytes.empty())return;auto saved=decodeSession(bytes);bandActivity_.clear();callActivity_.clear();bandCache_.clear();std::uint64_t id=1ULL<<62;for(auto a:saved.band){a.messageId=++id;const auto band=bandForFrequency(a.dialHz);if(band==activityBand_)bandActivity_[{int(a.speed),a.offsetHz}]=a;else bandCache_[band].first[{int(a.speed),a.offsetHz}]=a;}for(auto a:saved.calls){a.messageId=++id;const auto band=bandForFrequency(a.dialHz);if(band==activityBand_)callActivity_[a.from]=a;else bandCache_[band].second[a.from]=a;}transcript_=std::move(saved.transcript);for(auto& a:transcript_)a.messageId=++id;importedTranscript_=saved.prefix;station_.dispatch({Operation::SetDraft,0,saved.draft});}catch(const std::exception& e){wxLogWarning("History restore: %s",wxString::FromUTF8(e.what()));}}
void MainFrame::schedulePanelFit(){
    if(panelFitPending_||fittingPanels_||!chatText_||!composer_)return;panelFitPending_=true;
    CallAfter([this]{panelFitPending_=false;if(!IsBeingDeleted())fitPanelSizes();});
}
void MainFrame::fitPanelSizes(){
    if(fittingPanels_||!chatText_||!composer_)return;fittingPanels_=true;
    auto* toolbar=rx_->GetParent();auto* wrap=static_cast<wxWrapSizer*>(toolbar->GetSizer());
    const int toolbarHeight=std::max(FromDIP(34),wrap->CalcMinSizeFromKnownDirection(wxHORIZONTAL,toolbar->GetClientSize().x,-1).y);
    if(toolbar->GetMinSize().y!=toolbarHeight){toolbar->SetMinSize(wxSize(-1,toolbarHeight));root_->Layout();}
    const int outerWidth=chatCalls_->GetClientSize().x;if(!bandWidth_)bandWidth_=outerWidth*32/100;
    if(!callsWidth_)callsWidth_=FromDIP(240);
    const auto txMinimum=composer_->GetParent()->GetSizer()->GetMinSize();
    const int chatMinimum=std::max(FromDIP(515),txMinimum.x)+FromDIP(12);
    chatCalls_->SetSashPosition(fitSash(outerWidth,outerWidth-callsWidth_-chatCalls_->GetSashSize(),chatMinimum+(bandVisible_?FromDIP(210)+activities_->GetSashSize():0),FromDIP(200),chatCalls_->GetSashSize()));
    leftConsolePane_->Layout();
    if(activities_->IsSplit())activities_->SetSashPosition(fitSash(activities_->GetClientSize().x,bandWidth_,FromDIP(210),chatMinimum,activities_->GetSashSize()));
    int height=chatText_->GetClientSize().y;const int receiveMinimum=receive_->GetParent()->GetSizer()->GetMinSize().y;
    const int neededHeight=receiveMinimum+txMinimum.y+chatText_->GetSashSize()+FromDIP(6);
    if(layoutReady_&&!IsMaximized()&&height<neededHeight){SetClientSize(wxSize(GetClientSize().x,GetClientSize().y+neededHeight-height));Layout();root_->Layout();height=chatText_->GetClientSize().y;}
    chatText_->SetSashPosition(fitSash(height,height*receiveShare_/1000,receiveMinimum,txMinimum.y,chatText_->GetSashSize()));
    fittingPanels_=false;
}
void MainFrame::savePanelSizes(wxConfigBase& config){
    config.Write("layout/callsWidthLocked",callsWidthLocked_);
    config.Write("layout/bandWidth",ToDIP(bandWidth_));config.Write("layout/callsWidth",ToDIP(callsWidth_));config.Write("layout/receiveShare",receiveShare_);
}
void MainFrame::loadPanelSizes(wxConfigBase& config){
    callsWidthLocked_=config.ReadBool("layout/callsWidthLocked",true);GetMenuBar()->Check(LockCallsWidth,callsWidthLocked_);
    const int oldBand=chatCalls_->GetClientSize().x*std::clamp(config.ReadLong("layout/leftSash",320),1L,999L)/1000;
    const int oldCalls=(chatCalls_->GetClientSize().x-oldBand-activities_->GetSashSize())*(1000-std::clamp(config.ReadLong("layout/rightSash",700),1L,999L))/1000;
    bandWidth_=FromDIP(std::clamp(config.ReadLong("layout/bandWidth",ToDIP(oldBand)),100L,2000L));
    callsWidth_=FromDIP(std::clamp(config.ReadLong("layout/callsWidth",ToDIP(oldCalls)),100L,2000L));
    receiveShare_=std::clamp(config.ReadLong("layout/receiveShare",config.ReadLong("layout/chatSash",550)),1L,999L);fitPanelSizes();
}
void MainFrame::layoutRestore(){if(smokeTest_)return;auto* config=wxConfigBase::Get(false);if(!config)return;const auto pane=[&](int id,wxWindow* target,const char* key,bool fallback){const bool shown=config->ReadBool(key,fallback);GetMenuBar()->Check(id,shown);setPaneVisible(target,shown);};pane(FrequencyPane,frequencyPane_,"layout/frequency",true);pane(WaterfallPane,waterfallPane_,"layout/waterfall",true);pane(WaterfallControls,waterfallControls_,"layout/waterfallControls",false);pane(TimingControls,timingControls_,"layout/timingControls",false);const bool band=config->ReadBool("layout/band",true),calls=config->ReadBool("layout/calls",true);GetMenuBar()->Check(BandPane,band);GetMenuBar()->Check(CallsPane,calls);setActivityVisible(true,band);setActivityVisible(false,calls);const bool status=config->ReadBool("layout/status",true);GetStatusBar()->Show(status);GetMenuBar()->Check(Statusbar,status);const bool tips=config->ReadBool("layout/tooltips",true);GetMenuBar()->Check(Tooltips,tips);wxToolTip::Enable(tips);
    const auto width=std::clamp(config->ReadLong("layout/width",1340),1160L,4000L),height=std::clamp(config->ReadLong("layout/height",810),720L,3000L);SetClientSize(FromDIP(wxSize(width,height)));
    if(config->HasEntry("layout/x")&&config->HasEntry("layout/y")){
        wxPoint saved(config->ReadLong("layout/x",0),config->ReadLong("layout/y",0));wxRect area;
        for(unsigned i=0;i<wxDisplay::GetCount();++i){const auto monitor=wxDisplay(i).GetClientArea();if(monitor.Contains(saved)){area=monitor;break;}}
        if(area.IsEmpty())area=wxDisplay(0u).GetClientArea();
        saved.x=std::clamp(saved.x,area.x,std::max(area.x,area.GetRight()-GetSize().x+1));saved.y=std::clamp(saved.y,area.y,std::max(area.y,area.GetBottom()-GetSize().y+1));Move(saved);
    }else Centre();normalPosition_=GetPosition();normalClientSize_=GetClientSize();root_->Layout();
    loadPanelSizes(*config);
    for(const auto& [table,key]:std::initializer_list<std::pair<wxDataViewListCtrl*,const char*>>{{bandTable_,"layout/bandHidden"},{callTable_,"layout/callHidden"}}){long fallback=0;for(unsigned i=0;i<table->GetColumnCount();++i)if(table->GetColumn(i)->IsHidden())fallback|=1L<<i;auto mask=config->ReadLong(key,fallback);if(table==bandTable_&&!config->HasEntry("layout/leftSash")&&mask==0)mask=(1L<<3)|(1L<<4);for(unsigned i=0;i<table->GetColumnCount();++i)table->GetColumn(i)->SetHidden((mask&(1L<<i))!=0);fitTable(table,table==bandTable_?5:0);}if(config->ReadBool("layout/maximized",false))Maximize();
    if(!startupSuppressed_&&preferences_.connectRigOnStartup)CallAfter([this]{configureEngine();const auto result=engine_.connectRig(rig_);SetStatusText(wxString::FromUTF8(result.message));});if(!startupSuppressed_&&preferences_.rxOnStartup){if(audio_.tciInput)startupRxPending_=true;else CallAfter([this]{apply({Operation::Monitor,1});});}
}

void MainFrame::checkAudio(const std::string& report,std::function<void(bool)> done,const std::string& inputDevice,int inputChannel){audioCheckReport_=report;audioCheckDone_=std::move(done);audio_.inputDevice=inputDevice;audio_.inputChannel=inputChannel;{std::ofstream out(report);out<<"JS8call Pro input-only audio check\nMicrophone authorization: "<<authorizationName(inputAuthorization())<<"\n"<<inputAuthorizationContext()<<"OS request needed: "<<(inputAuthorization()==InputAuthorization::NotDetermined?"YES":"NO — macOS already has an authorization decision")<<"\nWaiting for macOS microphone authorization if needed.\nNo radio/PTT/output or saved audio is used.\n";}wxWeakRef<MainFrame> frame(this);requestInputAuthorization([frame](InputAuthorization state){if(!frame)return;if(!canOpenInput(false,state)){frame->finishAudioCheck("Microphone permission is "+authorizationName(state));return;}frame->audio_.tciInput=false;frame->audio_.saveAudio=0;frame->configureEngine();const auto result=frame->engine_.execute({Operation::Monitor,1});if(!result.ok){frame->finishAudioCheck(result.message);return;}frame->audioChecking_=true;frame->audioCheckSpectra_=0;frame->audioCheckRms_=-120;frame->audioCheckDeadline_=wxGetUTCTimeMillis().GetValue()+3000;});}
void MainFrame::finishAudioCheck(const std::string& error){audioChecking_=false;const auto status=engine_.status();engine_.stop();std::ofstream out(audioCheckReport_);out<<"JS8call Pro " JS8PRO_VERSION " audio diagnostics\n";try{out<<engine_.audioDiagnostics();}catch(const std::exception& e){out<<"Enumeration error: "<<e.what()<<"\n";}out<<"Selected input: "<<(audio_.inputDevice.empty()?"System default":audio_.inputDevice)<<"; channel="<<audio_.inputChannel<<"; input gain="<<audio_.inputGainDb<<" dB\n";const bool success=error.empty()&&audioCheckSpectra_>0;out<<"Input-only sample test: "<<(success?"PASS":"FAILED / NOT AUTHORIZED")<<"\nSpectrum blocks received: "<<audioCheckSpectra_<<"\nMaximum measured input RMS: "<<audioCheckRms_<<" dBFS\n";if(!error.empty())out<<"Reason: "<<error<<"\n";if(!success)out<<"Engine: "<<status.message<<"\n";if(success&&audioCheckRms_<=-115)out<<"Samples arrived but no measurable signal was present. Check input device/channel and source level.\n";out<<"No TX/PTT/output was used and no raw audio was saved.\n";const bool saved=bool(out);out.close();const auto done=audioCheckDone_;audioCheckDone_={};if(done)done(success&&saved);}

bool MainFrame::addStationAddress(const std::string& call){
    const bool isGroup=validGroupAddress(call);if(!isGroup&&!validCallsign(call))return false;
    if(isGroup){auto settings=engine_.messagingStatus().settings;setGroupSubscription(settings,call,true);engine_.configureMessaging(settings);}
    else callActivity_[call]=manualStationActivity(call);
    clearSelectedStation();selectedCall_=call;configureEngine();renderActivities();refreshState();if(!smokeTest_){sessionSave();saveSettings();}return true;
}
void MainFrame::removeStationAddress(const std::string& call){
    if(validGroupAddress(call)){auto settings=engine_.messagingStatus().settings;setGroupSubscription(settings,call,false);engine_.configureMessaging(settings);}
    callActivity_.erase(call);activityInbox_.recovered.erase(call);engine_.clearHeard(call);callSelectedTimes_.erase(call);if(selectedCall_==call)clearSelectedStation();
    if(!smokeTest_)saveSettings();
}
void MainFrame::addStation(){wxTextEntryDialog input(this,"Callsign or @GROUP","Add New Station or Group");if(input.ShowModal()!=wxID_OK)return;if(!addStationAddress(input.GetValue().Upper().Strip(wxString::both).ToStdString()))wxMessageBox("Enter a valid callsign or @GROUP.","Station",wxOK|wxICON_WARNING,this);}

void MainFrame::receiveMenu(){wxMenu menu;const int copy=wxWindow::NewControlId(),all=wxWindow::NewControlId(),save=wxWindow::NewControlId(),clear=wxWindow::NewControlId();menu.Append(copy,"Copy")->Enable(receive_->CanCopy());menu.Append(all,"Select All");menu.Append(save,"Save As...");menu.Append(clear,"Clear Receive Activity");menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){receive_->Copy();},copy);menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){receive_->SelectAll();},all);menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){wxFileDialog file(this,"Save receive transcript",{},"js8call-pro-receive.txt","Text (*.txt)|*.txt",wxFD_SAVE|wxFD_OVERWRITE_PROMPT);if(file.ShowModal()==wxID_OK){std::ofstream out(file.GetPath().ToStdString());out<<receive_->GetValue().ToStdString();if(!out)wxMessageBox("Could not save receive text.","Receive transcript",wxOK|wxICON_ERROR,this);}},save);menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){clearReceiveActivity();},clear);receive_->PopupMenu(&menu);}

void MainFrame::cqMenu(wxWindow* anchor){wxMenu menu;const auto settings=engine_.messagingStatus().settings;for(const int minutes:{0,1,5,10,15,30,60}){const int id=wxWindow::NewControlId();menu.AppendRadioItem(id,minutes?wxString::Format("Every %d minute%s",minutes,minutes==1?"":"s"):"On demand")->Check(settings.cqMinutes==minutes);menu.Bind(wxEVT_MENU,[this,minutes](wxCommandEvent&){auto prefs=engine_.messagingStatus().settings;prefs.cqMinutes=minutes;if(!minutes)prefs.cqEnabled=false;engine_.configureMessaging(prefs);updateEngineStatus();if(!smokeTest_)saveSettings();},id);}const int custom=wxWindow::NewControlId(),toggle=wxWindow::NewControlId(),send=wxWindow::NewControlId();menu.Append(custom,"Custom interval...");menu.AppendCheckItem(toggle,"Repeat CQ")->Check(settings.cqEnabled);menu.Enable(toggle,settings.cqMinutes>0);menu.Append(send,"Send CQ now");menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){const auto minutes=wxGetNumberFromUser("CQ repeat interval","Minutes","Repeat CQ",engine_.messagingStatus().settings.cqMinutes,1,1440,this);if(minutes<1)return;auto prefs=engine_.messagingStatus().settings;prefs.cqMinutes=minutes;engine_.configureMessaging(prefs);updateEngineStatus();if(!smokeTest_)saveSettings();},custom);menu.Bind(wxEVT_MENU,[this](wxCommandEvent& e){apply({Operation::RepeatCq,e.IsChecked()});},toggle);menu.Bind(wxEVT_MENU,[this](wxCommandEvent&){sendCqNow();},send);anchor->PopupMenu(&menu);}

void MainFrame::centerReceiveFilter(int hz,bool enable){
    engine_.noteUserActivity();preferences_.filterCenter=std::clamp(hz,120,4880);preferences_.filterFollow=false;
    if(enable)station_.dispatch({Operation::SetFilter,1});
    configureEngine();refreshState();if(!smokeTest_)saveSettings();
}
wxMenu* MainFrame::waterfallPopupMenu(int hz){
    auto* menu=new wxMenu;
    const auto item=[&](const wxString& title,std::function<void()> action){const int id=wxWindow::NewControlId();menu->Append(id,title);menu->Bind(wxEVT_MENU,[action](wxCommandEvent&){action();},id);};
    item(wxString::Format("Set Audio Offset to %d Hz",hz),[this,hz]{apply({Operation::SetOffset,hz});});
    menu->AppendSeparator();
    if(station_.state().filterEnabled)item("Disable Filter",[this]{apply({Operation::SetFilter,0});});
    item(wxString::Format("Set Filter Center to %d Hz",hz),[this,hz]{centerReceiveFilter(hz);});
    auto* widths=new wxMenu;
    for(const int width:filterWidthPresets(station_.state().speed)){const int id=wxWindow::NewControlId();widths->Append(id,wxString::Format("%d Hz",width));widths->Bind(wxEVT_MENU,[this,width](wxCommandEvent&){station_.dispatch({Operation::SetFilterWidth,width});apply({Operation::SetFilter,1});if(!smokeTest_)saveSettings();},id);}
    menu->AppendSubMenu(widths,"Set Filter Width to...");
    item("Sync Filter to Selected Offset",[this]{centerReceiveFilter(station_.state().offsetHz);});
    item("Center Display Here",[this,hz]{const int width=preferences_.waterfallEnd-preferences_.waterfallStart;preferences_.waterfallStart=std::clamp(hz-width/2,0,5000-width);preferences_.waterfallEnd=preferences_.waterfallStart+width;preferences_.binsPerPixel=0;waterfall_->setDisplay(preferences_);if(!smokeTest_)saveSettings();});
    menu->AppendSeparator();item("Clear Spectrum / Waterfall History",[this]{waterfall_->clearData();});item("Display Settings...",[this]{waterfallSettings();});item("Adjust Palette...",[this]{paletteSettings();});return menu;
}
void MainFrame::waterfallMenu(int hz){std::unique_ptr<wxMenu> menu(waterfallPopupMenu(hz));waterfall_->PopupMenu(menu.get());}

}
