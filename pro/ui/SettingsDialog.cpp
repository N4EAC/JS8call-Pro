// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/SettingsDialog.h"
#include "ui/ConsoleFonts.h"
#include "audio/Permission.h"
#include <wx/weakref.h>
#include <wx/wx.h>
#include <wx/choicebk.h>
#include <wx/spinctrl.h>
#include <wx/scrolwin.h>
#include <wx/tglbtn.h>
#include <wx/combobox.h>
#include "ui/Theme.h"
#include "tci/TciClient.h"
#include "ui/MessagingDialogs.h"
#include "core/Frequency.h"
#include <wx/filedlg.h>
#include <wx/clrpicker.h>
#include <wx/filepicker.h>
#include "ui/Capture.h"
#include <wx/ffile.h>
#include <sstream>

namespace js8pro {
SettingsDialog::SettingsDialog(wxWindow* parent, const StationSettings& settings,
    const AudioConfiguration& audio, const std::vector<AudioDevice>& devices, UiPreferences ui,
    const RigConfiguration& rigConfig, RadioEngine* engine,MessagingSettings messaging,ApiSettings api,ReportingSettings reporting)
    : wxDialog(parent, wxID_ANY, "JS8call Pro — Settings", wxDefaultPosition,
               wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER), initialAudio_(audio),messaging_(std::move(messaging)),ui_(ui),reporting_(reporting),engine_(engine) {
    auto* root = new wxBoxSizer(wxVERTICAL);
    auto* book = new wxChoicebook(this, wxID_ANY);
    auto* general = new wxScrolledWindow(book);general->SetScrollRate(0,FromDIP(12));
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* fields = new wxFlexGridSizer(2, FromDIP(12), FromDIP(14));
    fields->AddGrowableCol(1);
    const auto field = [&](const wxString& name, const std::string& value) {
        fields->Add(new wxStaticText(general, wxID_ANY, name), 0, wxALIGN_CENTER_VERTICAL);
        auto* text = new wxTextCtrl(general, wxID_ANY, wxString::FromUTF8(value));
        fields->Add(text, 1, wxEXPAND);
        return text;
    };
    call_ = field("Callsign", settings.callsign);
    grid_ = field("Grid locator", settings.grid);
    info_ = field("Station information", settings.info);
    status_ = field("Station status", settings.status);
    operatorCall_=field("Operator callsign (logging)",ui.operatorCall);
    fields->Add(new wxStaticText(general,wxID_ANY,"IARU region"),0,wxALIGN_CENTER_VERTICAL);region_=new wxChoice(general,wxID_ANY);for(const char* name:{"All regions","Region 1","Region 2","Region 3"})region_->Append(name);region_->SetSelection(ui.region);fields->Add(region_,1,wxEXPAND);
    layout->Add(fields, 0, wxEXPAND | wxALL, FromDIP(20));
    const auto generalCheck=[&](const char* caption,bool value){auto* c=new wxCheckBox(general,wxID_ANY,caption);c->SetValue(value);layout->Add(c,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(12));return c;};
    immediate_=generalCheck("Immediately transmit completed macro/menu messages when TX is enabled",ui.transmitDirected);
    txQsy_=generalCheck("Allow TX frequency changes between message frames",ui.txQsyAllowed);
    noIdentify_=generalCheck("Allow standard messages without forced callsign identification",ui.avoidForcedIdentify);
    dynamicInfo_=generalCheck("Allow API changes to station Grid / Info / Status",ui.dynamicInfo);
    resetActivity_=generalCheck("Reset band, call and receive activity at startup",ui.resetActivity);
    startupConnect_=generalCheck("Connect configured CAT / PTT on startup",ui.connectRigOnStartup);startupTx_=generalCheck("Enable TX after the first successful CAT / PTT connection",ui.txOnConnect);restoreDial_=generalCheck("Return to the last monitored dial when RX is enabled",ui.restoreDialOnMonitor);
    rxStartup_=generalCheck("Start RX on launch (microphone permission required)",ui.rxOnStartup);
    spellcheck_=generalCheck("Offer more efficient words from the JS8 compression dictionary",ui.spellcheck);
    txMemory_=generalCheck("Remember TX level per band",ui.txPowerMemory);tuneMemory_=generalCheck("Remember tune level per band",ui.tunePowerMemory);

    auto* note = new wxStaticText(general, wxID_ANY,
        "Settings are stored in JS8call Pro’s own profile.");
    note->Wrap(FromDIP(530));
    layout->Add(note, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(20));
    general->SetSizer(layout); book->AddPage(general, "General");
    auto* audioPage = new wxScrolledWindow(book);audioPage->SetScrollRate(0,FromDIP(12)); auto* audioLayout = new wxBoxSizer(wxVERTICAL);
    auto* audioFields = new wxFlexGridSizer(2, FromDIP(12), FromDIP(14)); audioFields->AddGrowableCol(1);
    const auto deviceChoice = [&](const char* caption, bool input, const std::string& selected) {
        audioFields->Add(new wxStaticText(audioPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);
        auto* choice = new wxChoice(audioPage,wxID_ANY); choice->Append("System default");
        for (const auto& device : devices) if (input ? device.inputs > 0 : device.outputs > 0) choice->Append(wxString::FromUTF8(device.name));
        if (!selected.empty() && choice->FindString(wxString::FromUTF8(selected)) == wxNOT_FOUND) choice->Append(wxString::FromUTF8(selected));
        choice->SetSelection(selected.empty() ? 0 : choice->FindString(wxString::FromUTF8(selected)));
        audioFields->Add(choice,1,wxEXPAND); return choice;
    };
    const auto transport = [&](const char* caption,bool tci) {
        audioFields->Add(new wxStaticText(audioPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);
        auto* choice = new wxChoice(audioPage,wxID_ANY); choice->Append("Sound card (PortAudio)"); choice->Append("TCI network audio"); choice->SetSelection(tci ? 1 : 0);
        audioFields->Add(choice,1,wxEXPAND); return choice;
    };
    inputTransport_ = transport("RX audio transport",audio.tciInput);
    outputTransport_ = transport("TX audio transport",audio.tciOutput);
    input_ = deviceChoice("Audio input",true,audio.inputDevice);
    output_ = deviceChoice("Audio output",false,audio.outputDevice);
    const auto channel = [&](const char* caption,int value) {
        audioFields->Add(new wxStaticText(audioPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);
        auto* choice = new wxChoice(audioPage,wxID_ANY); choice->Append("Mono / left"); choice->Append("Right");if(std::string(caption)=="Output channel")choice->Append("Both (stereo)"); choice->SetSelection(value);
        audioFields->Add(choice,1,wxEXPAND); return choice;
    };
    inputChannel_ = channel("Input channel",audio.inputChannel); outputChannel_ = channel("Output channel",audio.outputChannel);
    const auto audioTransport = [this] {
        input_->Enable(inputTransport_->GetSelection()==0); inputChannel_->Enable(inputTransport_->GetSelection()==0);
        output_->Enable(outputTransport_->GetSelection()==0); outputChannel_->Enable(outputTransport_->GetSelection()==0);
    };
    audioTransport();
    inputTransport_->Bind(wxEVT_CHOICE,[audioTransport](wxCommandEvent&) { audioTransport(); });
    outputTransport_->Bind(wxEVT_CHOICE,[audioTransport](wxCommandEvent&) { audioTransport(); });
    audioFields->Add(new wxStaticText(audioPage,wxID_ANY,"TX level (dBFS)"),0,wxALIGN_CENTER_VERTICAL);
    attenuation_ = new wxSpinCtrl(audioPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,-60,0,audio.attenuationDb);
    audioFields->Add(attenuation_,1,wxEXPAND);
    audioFields->Add(new wxStaticText(audioPage,wxID_ANY,"Tune level (dBFS)"),0,wxALIGN_CENTER_VERTICAL);tuneAttenuation_=new wxSpinCtrl(audioPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,-60,0,audio.tuneAttenuationDb);audioFields->Add(tuneAttenuation_,1,wxEXPAND);
    audioFields->Add(new wxStaticText(audioPage,wxID_ANY,"Input software gain (dB)"),0,wxALIGN_CENTER_VERTICAL);
    inputGain_=new wxSpinCtrl(audioPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,-24,24,audio.inputGainDb);
    audioFields->Add(inputGain_,1,wxEXPAND);
    audioFields->Add(new wxStaticText(audioPage,wxID_ANY,"Save receive audio"),0,wxALIGN_CENTER_VERTICAL);saveAudio_=new wxChoice(audioPage,wxID_ANY);saveAudio_->Append("Off");saveAudio_->Append("Decoded windows");saveAudio_->Append("All windows");saveAudio_->SetSelection(std::clamp(audio.saveAudio,0,2));audioFields->Add(saveAudio_,1,wxEXPAND);
    audioFields->Add(new wxStaticText(audioPage,wxID_ANY,"Recording directory"),0,wxALIGN_CENTER_VERTICAL);recordingDirectory_=new wxTextCtrl(audioPage,wxID_ANY,wxString::FromUTF8(audio.recordingDirectory));audioFields->Add(recordingDirectory_,1,wxEXPAND);
    auto* authorization=new wxStaticText(audioPage,wxID_ANY,"Microphone access: "+wxString::FromUTF8(authorizationName(inputAuthorization())));audioLayout->Add(authorization,0,wxLEFT|wxRIGHT|wxTOP,FromDIP(16));
    auto* permissionRow=new wxBoxSizer(wxHORIZONTAL);auto* permission=new wxButton(audioPage,wxID_ANY,"MICROPHONE ACCESS");auto* privacy=new wxButton(audioPage,wxID_ANY,"OPEN PRIVACY SETTINGS");permissionRow->Add(permission,0,wxRIGHT,FromDIP(8));permissionRow->Add(privacy);audioLayout->Add(permissionRow,0,wxALL,FromDIP(12));
    auto* permissionNote=new wxStaticText(audioPage,wxID_ANY,"macOS shows its consent dialog only while access is Not requested.\nAllowed means the OS already grants access; it will not ask again.\nIf denied, use Open Privacy Settings to change access.");permissionNote->Wrap(FromDIP(640));audioLayout->Add(permissionNote,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(16));
    permission->Bind(wxEVT_BUTTON,[authorization](wxCommandEvent&){if(inputAuthorization()==InputAuthorization::Authorized)wxMessageBox("macOS already allows microphone access for this launch. No new OS prompt will appear.\n\n"+wxString::FromUTF8(inputAuthorizationContext())+"\nUse Open Privacy Settings to inspect access for JS8call Pro.","Microphone access already allowed",wxOK|wxICON_INFORMATION,authorization);wxWeakRef<wxStaticText> label(authorization);requestInputAuthorization([label](InputAuthorization state){if(label)label->SetLabel("Microphone access: "+wxString::FromUTF8(authorizationName(state)));});});
#ifdef __APPLE__
    privacy->Bind(wxEVT_BUTTON,[](wxCommandEvent&){wxLaunchDefaultBrowser("x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone");});
#else
    privacy->Enable(false);
#endif
    audioLayout->Add(audioFields,0,wxEXPAND|wxALL,FromDIP(20));
    auto* audioNote = new wxStaticText(audioPage,wxID_ANY,
        "Live audio uses 48 kHz input/output. RX starts only when you enable it.\n"
        "Configure CAT / PTT in Radio. VOX requires the radio’s own VOX or manual PTT; CAT, DTR and RTS are controlled automatically.");
    audioNote->Wrap(FromDIP(580)); audioLayout->Add(audioNote,0,wxLEFT|wxRIGHT,FromDIP(20));
    audioPage->SetSizer(audioLayout); book->AddPage(audioPage,"Audio");

    auto* radioPage = new wxScrolledWindow(book); radioPage->SetScrollRate(0,FromDIP(12));
    auto* radioLayout = new wxBoxSizer(wxVERTICAL);
    auto* radioFields = new wxFlexGridSizer(2,FromDIP(9),FromDIP(12)); radioFields->AddGrowableCol(1);
    const auto caption = [&](const char* text) { radioFields->Add(new wxStaticText(radioPage,wxID_ANY,text),0,wxALIGN_CENTER_VERTICAL); };
    const auto choice = [&](const char* text,const wxArrayString& items,int selected) {
        caption(text); auto* control = new wxChoice(radioPage,wxID_ANY,wxDefaultPosition,wxDefaultSize,items);
        control->SetSelection(selected); radioFields->Add(control,1,wxEXPAND); return control;
    };
    models_ = rigModels(); wxArrayString names; int selected = 0;
    for (std::size_t i=0;i<models_.size();++i) { names.Add(wxString::FromUTF8(models_[i].name)); if(models_[i].id == rigConfig.model) selected = i; }
    if (rigConfig.model && !selected) { models_.push_back({rigConfig.model,"Unavailable model #"+std::to_string(rigConfig.model),0,false,false}); names.Add(wxString::FromUTF8(models_.back().name)); selected = models_.size()-1; }
    rigModel_ = choice("Rig (Hamlib)",names,selected);
    wxArrayString ports; for (const auto& port : serialPorts()) ports.Add(wxString::FromUTF8(port));
    const auto device = [&](const char* text,const std::string& value,bool ptt) {
        caption(text); auto choices = ports; if (ptt) choices.Insert("CAT",0);
        auto* control = new wxComboBox(radioPage,wxID_ANY,wxString::FromUTF8(value),wxDefaultPosition,wxDefaultSize,choices,wxCB_DROPDOWN);
        if(value.empty()) { control->SetSelection(wxNOT_FOUND); control->SetValue(""); }
        radioFields->Add(control,1,wxEXPAND); return control;
    };
    rigDevice_ = device("CAT device / host:port / USB",rigConfig.device,false);
    rigDevice_->SetHint("Serial path, localhost:4532, or model-specific USB identifier");
    const auto spin = [&](const char* text,int value,int low,int high) {
        caption(text); auto* control = new wxSpinCtrl(radioPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,low,high,value);
        radioFields->Add(control,1,wxEXPAND); return control;
    };
    tciReceiver_ = spin("TCI receiver (0 / 1)",rigConfig.tciReceiver,0,1);
    baud_ = spin("Baud rate",rigConfig.baud,1,4000000);
    dataBits_ = choice("Data bits",{"Default","7","8"},rigConfig.dataBits == 7 ? 1 : rigConfig.dataBits == 8 ? 2 : 0);
    stopBits_ = choice("Stop bits",{"Default","1","2"},rigConfig.stopBits);
    handshake_ = choice("Handshake",{"Default","None","XON/XOFF","Hardware (RTS/CTS)"},rigConfig.handshake);
    dtr_ = choice("Force DTR",{"Default","Low","High"},rigConfig.dtr);
    rts_ = choice("Force RTS",{"Default","Low","High"},rigConfig.rts);
    ptt_ = choice("PTT method",{"VOX / manual","CAT","DTR","RTS"},static_cast<int>(rigConfig.ptt));
    pttDevice_ = device("PTT port (CAT = shared CAT port)",rigConfig.pttDevice,true);
    txSource_ = choice("CAT PTT audio source",{"Front / microphone","Rear / data"},rigConfig.dataPtt ? 1 : 0);
    rigMode_ = choice("Radio mode",{"Leave unchanged","USB","Data / Packet USB"},static_cast<int>(rigConfig.mode));
    split_ = choice("Split operation",{"None","Rig split","Fake It (temporary dial shift)"},static_cast<int>(rigConfig.split));
    poll_ = spin("CAT polling interval (ms)",rigConfig.pollMs,100,60000);
    lead_ = spin("Minimum PTT lead (ms)",rigConfig.leadMs,0,3000);
    tail_ = spin("PTT tail after audio (ms)",rigConfig.tailMs,0,3000);
    caption("Calibration intercept (Hz)");calibrationHz_=new wxSpinCtrlDouble(radioPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,-99999.99,99999.99,rigConfig.calibrationHz,.01);calibrationHz_->SetDigits(2);radioFields->Add(calibrationHz_,1,wxEXPAND);
    caption("Calibration slope (ppm)");calibrationPpm_=new wxSpinCtrlDouble(radioPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,-999.9999,999.9999,rigConfig.calibrationPpm,.0001);calibrationPpm_->SetDigits(4);radioFields->Add(calibrationPpm_,1,wxEXPAND);
    caption("External PTT command (%1 = on / off)");pttCommand_=new wxTextCtrl(radioPage,wxID_ANY,wxString::FromUTF8(rigConfig.pttCommand));radioFields->Add(pttCommand_,1,wxEXPAND);
    holdPtt_=new wxCheckBox(radioPage,wxID_ANY,"Hold PTT between message frames");holdPtt_->SetValue(rigConfig.holdPtt);radioFields->Add(holdPtt_);radioFields->AddSpacer(1);
    radioLayout->Add(radioFields,0,wxEXPAND|wxALL,FromDIP(16));
    auto* tests = new wxBoxSizer(wxHORIZONTAL);
    auto* testCat = new wxButton(radioPage,wxID_ANY,"CONNECT / TEST CAT"); tests->Add(testCat,0,wxRIGHT,FromDIP(8));
    testPtt_ = new wxToggleButton(radioPage,wxID_ANY,"TEST PTT (3 S)"); tests->Add(testPtt_,0,wxRIGHT,FromDIP(8));
    auto* disconnect = new wxButton(radioPage,wxID_ANY,"Disconnect"); tests->Add(disconnect);
    testCat->Enable(engine_); testPtt_->Enable(engine_); disconnect->Enable(engine_);
    radioLayout->Add(tests,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(16));
    rigStatus_ = new wxStaticText(radioPage,wxID_ANY,"CAT disconnected"); rigStatus_->Wrap(FromDIP(580));
    radioLayout->Add(rigStatus_,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(16));
    auto* radioNote = new wxStaticText(radioPage,wxID_ANY,"Test CAT opens the selected connection and reads the radio. Test PTT keys the radio for up to 3 seconds.\nRig settings are saved with OK; connections and TX enable are never restored automatically at startup.");
    radioNote->Wrap(FromDIP(580)); radioLayout->Add(radioNote,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(16));
    radioPage->SetSizer(radioLayout); book->AddPage(radioPage,"Radio");
    const auto capabilities = [this] {
        const auto& model = models_.at(rigModel_->GetSelection());
        const bool serial = model.portType == 1; // Hamlib RIG_PORT_SERIAL
        for (auto* control : std::initializer_list<wxWindow*>{baud_,dataBits_,stopBits_,handshake_,dtr_,rts_}) control->Enable(serial);
        tciReceiver_->Enable(model.id == tciRigModel);
        rigMode_->Enable(model.id != 0); split_->Enable(model.id != 0);
        if (!model.id) { rigMode_->SetSelection(0); split_->SetSelection(0); }
        txSource_->Enable(model.dataPtt && ptt_->GetSelection() == static_cast<int>(PttMethod::Cat));
        if (!model.dataPtt) txSource_->SetSelection(0);
        if (!model.catPtt && ptt_->GetSelection() == static_cast<int>(PttMethod::Cat)) ptt_->SetSelection(0);
        pttDevice_->Enable(ptt_->GetSelection() >= static_cast<int>(PttMethod::Dtr));
    };
    capabilities();
    rigModel_->Bind(wxEVT_CHOICE,[this,capabilities](wxCommandEvent&) {
        if(models_.at(rigModel_->GetSelection()).id == tciRigModel) {
            ptt_->SetSelection(static_cast<int>(PttMethod::Cat));
            if(rigDevice_->GetValue().empty()) rigDevice_->SetValue("ws://127.0.0.1:40001");
        }
        capabilities();
    });
    ptt_->Bind(wxEVT_CHOICE,[capabilities](wxCommandEvent&) { capabilities(); });
    testCat->Bind(wxEVT_BUTTON,[this](wxCommandEvent&) {
        const auto cfg = rig(); const auto valid = validateRigConfiguration(cfg);
        if (!valid.ok) { rigStatus_->SetLabel(wxString::FromUTF8(valid.message)); return; }
        const auto result = engine_->connectRig(cfg); testedRig_ = testedRig_ || result.ok;
        rigStatus_->SetLabel(wxString::FromUTF8(result.message));
    });
    disconnect->Bind(wxEVT_BUTTON,[this](wxCommandEvent&) { testedRig_ = true; engine_->disconnectRig(); });
    testPtt_->Bind(wxEVT_TOGGLEBUTTON,[this](wxCommandEvent&) {
        const auto result = engine_->testPtt(testPtt_->GetValue());
        rigStatus_->SetLabel(wxString::FromUTF8(result.message));
        if (!result.ok) testPtt_->SetValue(false);
    });
    Bind(wxEVT_TIMER,[this](wxTimerEvent&) {
        if (!engine_) return;
        const auto state = engine_->rigState();
        wxString message = wxString::FromUTF8(state.message);
        if (state.frequencyKnown) message += wxString::Format(" · %lld Hz",static_cast<wxLongLong_t>(state.dialHz));
        rigStatus_->SetLabel(message); rigStatus_->Wrap(FromDIP(580));
        testPtt_->SetValue(state.ptt); testPtt_->Enable(state.connected && !state.busy && rig() == engine_->connectedRigConfiguration() && ptt_->GetSelection() != 0);
    });
    if (engine_) rigTimer_.Start(150);

    auto* messagesPage = new wxScrolledWindow(book);messagesPage->SetScrollRate(0,FromDIP(12));
    auto* messagesLayout = new wxBoxSizer(wxVERTICAL);auto* messageFields = new wxFlexGridSizer(2,FromDIP(9),FromDIP(12));messageFields->AddGrowableCol(1);
    const auto messageSpin=[&](const char* caption,int value) { messageFields->Add(new wxStaticText(messagesPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);auto* control=new wxSpinCtrl(messagesPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,0,1440,value);messageFields->Add(control,1,wxEXPAND);return control; };
    hbMinutes_=messageSpin("Heartbeat repeat (minutes, 0 = on demand)",messaging_.heartbeatMinutes);
    cqMinutes_=messageSpin("CQ repeat (minutes, 0 = on demand)",messaging_.cqMinutes);
    watchdogMinutes_=messageSpin("Idle TX watchdog (minutes, 0 = off)",messaging_.watchdogMinutes);
    activityAging_=messageSpin("Band Activity auto-clear (minutes, 0 = off)",messaging_.activityAgingMinutes);
    activityAging_->SetToolTip("Hide messages after this many minutes without new activity. The selected band row stays visible. Logs and chat history are retained.");
    callAging_=messageSpin("Callsign aging (minutes, 0 = unlimited)",messaging_.callsignAgingMinutes);
    const auto join=[](const std::vector<std::string>& values) { wxString out;for(const auto& value:values){if(!out.empty())out+=" ";out+=wxString::FromUTF8(value);}return out; };
    const auto messageText=[&](const char* caption,const wxString& value) { messageFields->Add(new wxStaticText(messagesPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);auto* control=new wxTextCtrl(messagesPage,wxID_ANY,value);messageFields->Add(control,1,wxEXPAND);return control; };
    allow_=messageText("AUTO whitelist (blank = all)",join(messaging_.allow));block_=messageText("AUTO blacklist",join(messaging_.block));hbBlock_=messageText("Heartbeat blacklist",join(messaging_.heartbeatBlock));
    hbText_=messageText("Heartbeat text (blank = default)",wxString::FromUTF8(messaging_.heartbeatText));cqText_=messageText("CQ text",wxString::FromUTF8(messaging_.cqText));replyText_=messageText("Reply text / <MYREPLY>",wxString::FromUTF8(messaging_.replyText));
    messagesLayout->Add(messageFields,0,wxEXPAND|wxALL,FromDIP(16));
    const auto check=[&](const char* caption,bool value) { auto* control=new wxCheckBox(messagesPage,wxID_ANY,caption);control->SetValue(value);messagesLayout->Add(control,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(12));return control; };
    relay_=check("Enable relay handling",messaging_.relay);storeForward_=check("Enable store-and-forward",messaging_.storeForward);confirmation_=check("Require approval for automatic replies (Pending Messages)",messaging_.confirmation);
    autoOnStartup_=check("Enable AUTO on startup",messaging_.autoReplyOnStartup);
    pauseQso_=check("Pause HB and stop repeat CQ when a station is selected",messaging_.pauseDuringQso);hbAnywhere_=check("Allow heartbeat at the selected offset",messaging_.heartbeatAnywhere);avoidAllcall_=check("Avoid @ALLCALL replies (heartbeats remain available)",messaging_.avoidAllcall);writeLogs_=check("Write ALL.TXT / DIRECTED.TXT activity logs",messaging_.writeLogs);
    auto* messagesNote=new wxStaticText(messagesPage,wxID_ANY,"AUTO / HB / ACK and repeat CQ are enabled from Options. Automatic TX requires RX, TX Enable and an idle composer. Halt cancels the queue and disables automation.");messagesNote->Wrap(FromDIP(590));messagesLayout->Add(messagesNote,0,wxALL,FromDIP(16));
    messagesPage->SetSizer(messagesLayout);book->AddPage(messagesPage,"Messaging");
    auto* groupsPage=new wxPanel(book);auto* groupsLayout=new wxBoxSizer(wxVERTICAL);
    groupsLayout->Add(new wxStaticText(groupsPage,wxID_ANY,"SUBSCRIBED GROUPS"),0,wxALL,FromDIP(16));
    groups_=new wxTextCtrl(groupsPage,wxID_ANY,join(messaging_.groups));groupsLayout->Add(groups_,0,wxEXPAND|wxLEFT|wxRIGHT,FromDIP(16));
    auto* groupHelp=new wxStaticText(groupsPage,wxID_ANY,"Enter space-separated @GROUP names. Membership controls directed group reception and AUTO replies. @ALLCALL participation is controlled in Messaging. Clearing Call Activity preserves these subscriptions.");groupHelp->Wrap(FromDIP(580));groupsLayout->Add(groupHelp,0,wxALL,FromDIP(16));groupsPage->SetSizer(groupsLayout);book->AddPage(groupsPage,"Groups");
    auto* uiPage = new wxScrolledWindow(book);uiPage->SetScrollRate(0,FromDIP(12)); auto* uiLayout = new wxFlexGridSizer(2,FromDIP(14),FromDIP(14)); uiLayout->AddGrowableCol(1);
    uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,"Theme"),0,wxALIGN_CENTER_VERTICAL);
    theme_ = new wxChoice(uiPage,wxID_ANY); theme_->Append("LIGHT"); theme_->Append("DARK");theme_->Append("GRAY"); theme_->SetSelection(static_cast<int>(ui.theme));
    uiLayout->Add(theme_,1,wxEXPAND);
    uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,"RX / TX / activity typeface"),0,wxALIGN_TOP);
    auto* faces=new wxBoxSizer(wxVERTICAL);consoleFace_=consoleFontChooser(uiPage,faces,ui.consoleFace);uiLayout->Add(faces,1,wxEXPAND);
    const auto font = [&](const char* caption,int value) {
        uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);
        auto* spin = new wxSpinCtrl(uiPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,8,28,value); uiLayout->Add(spin,1,wxEXPAND); return spin;
    };
    receiveFont_ = font("Receive font (pt)",ui.receivePoints);
    sendFont_ = font("Send font (pt)",ui.sendPoints);
    activityFont_ = font("Activity font (pt)",ui.activityPoints);
    miles_=new wxCheckBox(uiPage,wxID_ANY,"Use miles for distance");miles_->SetValue(ui.miles);uiLayout->Add(miles_,0,wxALIGN_CENTER_VERTICAL);uiLayout->AddSpacer(1);
    uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,"End-of-transmission marker"),0,wxALIGN_CENTER_VERTICAL);eot_=new wxTextCtrl(uiPage,wxID_ANY,wxString::FromUTF8(ui.eot));eot_->SetMaxLength(8);uiLayout->Add(eot_,1,wxEXPAND);
    uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,"Missing-frame marker"),0,wxALIGN_CENTER_VERTICAL);mfi_=new wxTextCtrl(uiPage,wxID_ANY,wxString::FromUTF8(ui.mfi));mfi_->SetMaxLength(8);uiLayout->Add(mfi_,1,wxEXPAND);
    uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,"Primary highlight words (space-separated)"),0,wxALIGN_CENTER_VERTICAL);primaryWords_=new wxTextCtrl(uiPage,wxID_ANY,wxString::FromUTF8(ui.primaryWords));uiLayout->Add(primaryWords_,1,wxEXPAND);
    uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,"Secondary highlight words"),0,wxALIGN_CENTER_VERTICAL);secondaryWords_=new wxTextCtrl(uiPage,wxID_ANY,wxString::FromUTF8(ui.secondaryWords));uiLayout->Add(secondaryWords_,1,wxEXPAND);
    const char* colorNames[]={"CQ","This callsign","Primary word","Secondary word"};for(int theme=0;theme<2;++theme)for(int k=0;k<4;++k){UiPreferences sample=ui;sample.theme=theme?UiTheme::Dark:UiTheme::Light;uiLayout->Add(new wxStaticText(uiPage,wxID_ANY,wxString(theme?"DARK · ":"LIGHT · ")+colorNames[k]),0,wxALIGN_CENTER_VERTICAL);highlightColors_[theme][k]=new wxColourPickerCtrl(uiPage,wxID_ANY,colour(highlightColor(sample,k)));uiLayout->Add(highlightColors_[theme][k],1,wxEXPAND);}
    auto* uiContainer = new wxBoxSizer(wxVERTICAL); uiContainer->Add(uiLayout,0,wxEXPAND|wxALL,FromDIP(20));
    uiContainer->Add(new wxStaticText(uiPage,wxID_ANY,"Use Ctrl/Cmd + mouse wheel over a console panel to resize its text."),0,wxALL,FromDIP(20));
    uiPage->SetSizer(uiContainer); book->AddPage(uiPage,"UI");
    auto* network=new wxPanel(book);auto* networkLayout=new wxBoxSizer(wxVERTICAL);
    const auto networkCheck=[&](const char* caption,bool checked){auto* c=new wxCheckBox(network,wxID_ANY,caption);c->SetValue(checked);networkLayout->Add(c,0,wxALL,FromDIP(7));return c;};
    apiTcp_=networkCheck("Enable TCP JSON API",api.tcp);acceptTcp_=networkCheck("Accept TCP requests",api.acceptTcp);
    apiUdp_=networkCheck("Enable UDP JSON API",api.udp);acceptUdp_=networkCheck("Accept UDP requests from configured peer",api.acceptUdp);
    auto* networkFields=new wxFlexGridSizer(2,FromDIP(10),FromDIP(12));networkFields->AddGrowableCol(1);
    const auto host=[&](const char* caption,const std::string& value){networkFields->Add(new wxStaticText(network,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);auto* c=new wxTextCtrl(network,wxID_ANY,wxString::FromUTF8(value));networkFields->Add(c,1,wxEXPAND);return c;};
    const auto port=[&](const char* caption,int value,int minimum,int maximum){networkFields->Add(new wxStaticText(network,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);auto* c=new wxSpinCtrl(network,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,minimum,maximum,value);networkFields->Add(c,1,wxEXPAND);return c;};
    tcpHost_=host("TCP listen address",api.tcpHost);tcpPort_=port("TCP port",api.tcpPort,1,65535);maxClients_=port("Maximum TCP clients (0 = unlimited)",api.maxClients,0,64);
    udpHost_=host("UDP peer host",api.udpHost);udpPort_=port("UDP peer port",api.udpPort,1,65535);networkLayout->Add(networkFields,0,wxEXPAND|wxALL,FromDIP(12));
    auto* networkNote=new wxStaticText(network,wxID_ANY,"JS8Call newline-delimited TCP and UDP JSON messages. Requests never arm TX.\nTX.SEND_MESSAGE queues for an already enabled transmitter; live events use _ID = −1.");networkNote->Wrap(FromDIP(620));networkLayout->Add(networkNote,0,wxALL,FromDIP(12));network->SetSizer(networkLayout);book->AddPage(network,"Network API");
    auto* reportingPage=new wxScrolledWindow(book);reportingPage->SetScrollRate(0,FromDIP(12));auto* reportLayout=new wxBoxSizer(wxVERTICAL);
    const auto reportCheck=[&](const char* caption,bool value){auto* c=new wxCheckBox(reportingPage,wxID_ANY,caption);c->SetValue(value);reportLayout->Add(c,0,wxALL,FromDIP(7));return c;};
    psk_=reportCheck("PSK Reporter",reporting.psk);pskTcp_=reportCheck("PSK Reporter over TCP (otherwise UDP)",reporting.pskTcp);js8_=reportCheck("JS8Call spotting network",reporting.js8);aprs_=reportCheck("Forward @APRSIS GRID / CMD traffic to APRS-IS",reporting.aprs);
    n1mm_=reportCheck("Broadcast logged QSOs to N1MM",reporting.n1mm);n3fjp_=reportCheck("Send logged QSOs to N3FJP",reporting.n3fjp);
    auto* reportFields=new wxFlexGridSizer(2,FromDIP(10),FromDIP(12));reportFields->AddGrowableCol(1);
    const auto reportHost=[&](const char* caption,const std::string& value){reportFields->Add(new wxStaticText(reportingPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);auto* c=new wxTextCtrl(reportingPage,wxID_ANY,wxString::FromUTF8(value));reportFields->Add(c,1,wxEXPAND);return c;};
    const auto reportPort=[&](const char* caption,int value){reportFields->Add(new wxStaticText(reportingPage,wxID_ANY,caption),0,wxALIGN_CENTER_VERTICAL);auto* c=new wxSpinCtrl(reportingPage,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,1,65535,value);reportFields->Add(c,1,wxEXPAND);return c;};
    pskHost_=reportHost("PSK Reporter host",reporting.pskHost);pskPort_=reportPort("PSK Reporter port",reporting.pskPort);js8Host_=reportHost("JS8 spot host",reporting.js8Host);js8Port_=reportPort("JS8 spot port",reporting.js8Port);aprsHost_=reportHost("APRS-IS host",reporting.aprsHost);aprsPort_=reportPort("APRS-IS port",reporting.aprsPort);
    n1mmHost_=reportHost("N1MM IP address",reporting.n1mmHost);n1mmPort_=reportPort("N1MM port",reporting.n1mmPort);n3fjpHost_=reportHost("N3FJP host",reporting.n3fjpHost);n3fjpPort_=reportPort("N3FJP port",reporting.n3fjpPort);
    std::string blocked;for(const auto& call:reporting.block){if(!blocked.empty())blocked+=' ';blocked+=call;}spotBlock_=reportHost("Spot blacklist",blocked);
    reportLayout->Add(reportFields,0,wxEXPAND|wxALL,FromDIP(12));auto* reportNote=new wxStaticText(reportingPage,wxID_ANY,"Enable / disable reporting with SPOT on the console. Replay is never reported.\nThe upstream reporting encoders, queues and batching timers are preserved.");reportNote->Wrap(FromDIP(600));reportLayout->Add(reportNote,0,wxALL,FromDIP(12));reportingPage->SetSizer(reportLayout);book->AddPage(reportingPage,"Reporting");
    auto* frequencies=new wxPanel(book);auto* freqLayout=new wxBoxSizer(wxVERTICAL);freqLayout->Add(new wxStaticText(frequencies,wxID_ANY,"One label,frequency[,region] per line. Region is 0 (all), 1, 2 or 3. Frequency accepts MHz or Hz."),0,wxALL,FromDIP(12));
    frequencyList_=new wxTextCtrl(frequencies,wxID_ANY,wxString::FromUTF8(ui.frequencies.empty()?defaultFrequencyCsv():ui.frequencies),wxDefaultPosition,wxDefaultSize,wxTE_MULTILINE);frequencyList_->SetFont(wxFontInfo(11).Family(wxFONTFAMILY_TELETYPE));freqLayout->Add(frequencyList_,1,wxEXPAND|wxALL,FromDIP(12));
    auto* freqActions=new wxBoxSizer(wxHORIZONTAL);
    const auto freqButton=[&](const char* caption,std::function<void()> callback){auto* b=new wxButton(frequencies,wxID_ANY,wxString(caption).Upper());b->Bind(wxEVT_BUTTON,[callback](wxCommandEvent&){callback();});freqActions->Add(b,0,wxRIGHT,FromDIP(7));};
    freqButton("Load...",[this]{wxFileDialog file(this,"Load frequency list",{}, {},"CSV / text (*.csv;*.txt)|*.csv;*.txt",wxFD_OPEN|wxFD_FILE_MUST_EXIST);if(file.ShowModal()==wxID_OK){wxFFile input(file.GetPath());wxString text;if(input.ReadAll(&text))frequencyList_->SetValue(text);}});
    freqButton("MERGE...",[this]{wxFileDialog file(this,"Merge frequency list",{}, {},"CSV / text (*.csv;*.txt)|*.csv;*.txt",wxFD_OPEN|wxFD_FILE_MUST_EXIST);if(file.ShowModal()!=wxID_OK)return;try{wxFFile input(file.GetPath());wxString text;if(!input.ReadAll(&text))throw std::runtime_error("Cannot read frequency list.");auto current=frequencyPresets(frequencyList_->GetValue().ToStdString());const auto additions=frequencyPresets(text.ToStdString());for(const auto& entry:additions)if(std::none_of(current.begin(),current.end(),[&](const auto& old){return old.name==entry.name&&old.dialHz==entry.dialHz&&old.region==entry.region;}))current.push_back(entry);std::string merged;for(const auto& entry:current)merged+=entry.name+","+std::to_string(entry.dialHz)+" Hz,"+std::to_string(entry.region)+"\n";frequencyList_->SetValue(wxString::FromUTF8(merged));}catch(const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"Frequencies",wxOK|wxICON_WARNING,this);}});
    freqButton("Save as...",[this]{wxFileDialog file(this,"Save frequency list",{},"js8call-pro-frequencies.csv","CSV (*.csv)|*.csv",wxFD_SAVE|wxFD_OVERWRITE_PROMPT);if(file.ShowModal()==wxID_OK){wxFFile output(file.GetPath(),"w");output.Write(frequencyList_->GetValue());}});
    freqButton("Reset defaults",[this]{frequencyList_->SetValue(wxString::FromUTF8(defaultFrequencyCsv()));});freqLayout->Add(freqActions,0,wxALL,FromDIP(12));frequencies->SetSizer(freqLayout);book->AddPage(frequencies,"Frequencies");
    auto* notifications=new wxScrolledWindow(book);notifications->SetScrollRate(0,FromDIP(12));auto* notificationsLayout=new wxBoxSizer(wxVERTICAL);
    const auto notifyCheck=[&](const char* caption,bool value){auto* c=new wxCheckBox(notifications,wxID_ANY,caption);c->SetValue(value);notificationsLayout->Add(c,0,wxALL,FromDIP(10));return c;};
    notificationsEnabled_=notifyCheck("Enable notifications",ui.notificationsEnabled);notifyCq_=notifyCheck("CQ message received",ui.notifyCq);notifyHeartbeat_=notifyCheck("Heartbeat received",ui.notifyHeartbeat);notifyWorked_=notifyCheck("Worked callsign heard",ui.notifyWorked);
    notifyNew_=notifyCheck("New callsign",ui.notifyNew);notifyDirected_=notifyCheck("Directed message to this station",ui.notifyDirected);notifyAck_=notifyCheck("Acknowledgment received",ui.notifyAck);notifyInbox_=notifyCheck("New inbox message",ui.notifyInbox);notificationSound_=notifyCheck("Audible system alert",ui.notificationSound);auto* soundFields=new wxFlexGridSizer(2,FromDIP(9),FromDIP(12));soundFields->AddGrowableCol(1);soundFields->Add(new wxStaticText(notifications,wxID_ANY,"Notification output"),0,wxALIGN_CENTER_VERTICAL);notificationDevice_=new wxChoice(notifications,wxID_ANY);notificationDevice_->Append("System default");for(const auto& d:devices)if(d.outputs)notificationDevice_->Append(wxString::FromUTF8(d.name));if(!ui.notificationDevice.empty()&&notificationDevice_->FindString(wxString::FromUTF8(ui.notificationDevice))==wxNOT_FOUND)notificationDevice_->Append(wxString::FromUTF8(ui.notificationDevice));notificationDevice_->SetSelection(ui.notificationDevice.empty()?0:notificationDevice_->FindString(wxString::FromUTF8(ui.notificationDevice)));soundFields->Add(notificationDevice_,1,wxEXPAND);soundFields->Add(new wxStaticText(notifications,wxID_ANY,"Notification channel"),0,wxALIGN_CENTER_VERTICAL);notificationChannel_=new wxChoice(notifications,wxID_ANY);for(const char* label:{"Mono / left","Right","Both (stereo)"})notificationChannel_->Append(label);notificationChannel_->SetSelection(ui.notificationChannel);soundFields->Add(notificationChannel_,1,wxEXPAND);const char* soundNames[]={"New callsign sound","Directed sound","ACK sound","Inbox sound","CQ sound","HB sound","Worked call sound"};for(int k=0;k<7;++k){soundFields->Add(new wxStaticText(notifications,wxID_ANY,soundNames[k]),0,wxALIGN_CENTER_VERTICAL);notificationFiles_[k]=new wxFilePickerCtrl(notifications,wxID_ANY,wxString::FromUTF8(ui.notificationFiles[k]),"Choose notification audio","WAV audio (*.wav)|*.wav",wxDefaultPosition,wxDefaultSize,wxFLP_OPEN|wxFLP_FILE_MUST_EXIST|wxFLP_USE_TEXTCTRL);auto* row=new wxBoxSizer(wxHORIZONTAL);row->Add(notificationFiles_[k],1,wxEXPAND);auto* preview=new wxButton(notifications,wxID_ANY,"TEST",wxDefaultPosition,FromDIP(wxSize(70,-1)));preview->Enable(engine_!=nullptr);row->Add(preview,0,wxLEFT,FromDIP(6));preview->Bind(wxEVT_BUTTON,[this,k](wxCommandEvent&){try{const auto path=notificationFiles_[k]->GetPath().ToStdString();if(path.empty())throw std::runtime_error("Choose a WAV file first.");notificationPcm(path,2,notificationChannel_->GetSelection());notificationPreview_.play(path,notificationDevice_->GetSelection()?notificationDevice_->GetStringSelection().ToStdString():"",notificationChannel_->GetSelection());}catch(const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"Notification test",wxOK|wxICON_WARNING,this);}});soundFields->Add(row,1,wxEXPAND);}notificationsLayout->Add(soundFields,0,wxEXPAND|wxALL,FromDIP(12));notificationsLayout->Add(new wxStaticText(notifications,wxID_ANY,"Notifications apply only to live receive activity, not replay."),0,wxALL,FromDIP(12));notifications->SetSizer(notificationsLayout);book->AddPage(notifications,"Notifications");
    root->Add(book, 1, wxEXPAND | wxALL, FromDIP(12));
    root->Add(CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(12));
    SetSizer(root); SetSize(FromDIP(wxSize(760, 600)));
    SetMinSize(FromDIP(wxSize(640, 430))); CentreOnParent();
    applyWindowTheme(*this,ui.theme);
    wxString captures;if(!engine_&&wxGetEnv("JS8PRO_CAPTURE_SETTINGS",&captures)){for(std::size_t page=0;page<book->GetPageCount();++page){book->SetSelection(page);Show();Layout();auto name=book->GetPageText(page).Lower();name.Replace(" ","-");captureWindow(*this,captures+"/pro-settings-"+name+".png");}Hide();}
}
SettingsDialog::~SettingsDialog() {
    rigTimer_.Stop();
}
RigConfiguration SettingsDialog::rig() const {
    RigConfiguration result;
    result.model = models_.at(rigModel_->GetSelection()).id;
    result.tciReceiver = tciReceiver_->GetValue(); result.tciAudio = outputTransport_->GetSelection() == 1;
    result.device = rigDevice_->GetValue().ToStdString(wxConvUTF8);
    result.pttDevice = pttDevice_->GetValue().ToStdString(wxConvUTF8);
    result.baud = baud_->GetValue(); result.dataBits = dataBits_->GetSelection() ? dataBits_->GetSelection()+6 : 0;
    result.stopBits = stopBits_->GetSelection(); result.handshake = handshake_->GetSelection();
    result.dtr = dtr_->GetSelection(); result.rts = rts_->GetSelection();
    result.ptt = static_cast<PttMethod>(ptt_->GetSelection()); result.dataPtt = txSource_->GetSelection() == 1;
    result.mode = static_cast<RigMode>(rigMode_->GetSelection()); result.split = static_cast<RigSplit>(split_->GetSelection());
    result.holdPtt=holdPtt_->GetValue();result.calibrationHz=calibrationHz_->GetValue();result.calibrationPpm=calibrationPpm_->GetValue();result.pttCommand=pttCommand_->GetValue().ToStdString();
    result.pollMs = poll_->GetValue(); result.leadMs = lead_->GetValue(); result.tailMs = tail_->GetValue();
    return result;
}
StationSettings SettingsDialog::settings() const {
    return {call_->GetValue().ToStdString(wxConvUTF8), grid_->GetValue().ToStdString(wxConvUTF8),
            info_->GetValue().ToStdString(wxConvUTF8), status_->GetValue().ToStdString(wxConvUTF8)};
}
AudioConfiguration SettingsDialog::audio() const {
    AudioConfiguration result{input_->GetSelection() == 0 ? "" : input_->GetStringSelection().ToStdString(wxConvUTF8),
            output_->GetSelection() == 0 ? "" : output_->GetStringSelection().ToStdString(wxConvUTF8),
            inputChannel_->GetSelection(),outputChannel_->GetSelection(),attenuation_->GetValue(),inputTransport_->GetSelection() == 1,outputTransport_->GetSelection() == 1,inputGain_->GetValue(),saveAudio_->GetSelection(),recordingDirectory_->GetValue().ToStdString(),tuneAttenuation_->GetValue()};
    result.txGainDb=initialAudio_.txGainDb;result.tuneGainDb=initialAudio_.tuneGainDb;return result;
}
ApiSettings SettingsDialog::api() const {return {apiTcp_->GetValue(),apiUdp_->GetValue(),acceptTcp_->GetValue(),acceptUdp_->GetValue(),tcpHost_->GetValue().ToStdString(),udpHost_->GetValue().ToStdString(),tcpPort_->GetValue(),udpPort_->GetValue(),maxClients_->GetValue()};}
ReportingSettings SettingsDialog::reporting() const {auto r=reporting_;r.psk=psk_->GetValue();r.js8=js8_->GetValue();r.aprs=aprs_->GetValue();r.pskTcp=pskTcp_->GetValue();r.pskHost=pskHost_->GetValue().ToStdString();r.js8Host=js8Host_->GetValue().ToStdString();r.aprsHost=aprsHost_->GetValue().ToStdString();r.pskPort=pskPort_->GetValue();r.js8Port=js8Port_->GetValue();r.aprsPort=aprsPort_->GetValue();r.n1mm=n1mm_->GetValue();r.n3fjp=n3fjp_->GetValue();r.n1mmHost=n1mmHost_->GetValue().ToStdString();r.n3fjpHost=n3fjpHost_->GetValue().ToStdString();r.n1mmPort=n1mmPort_->GetValue();r.n3fjpPort=n3fjpPort_->GetValue();r.block.clear();std::istringstream words(spotBlock_->GetValue().Upper().ToStdString());std::string call;while(words>>call)r.block.push_back(call);return r;}
MessagingSettings SettingsDialog::messaging() const {
    auto result=messaging_;result.heartbeatMinutes=hbMinutes_->GetValue();result.cqMinutes=cqMinutes_->GetValue();result.watchdogMinutes=watchdogMinutes_->GetValue();result.callsignAgingMinutes=callAging_->GetValue();
    result.relay=relay_->GetValue();result.storeForward=storeForward_->GetValue();result.confirmation=confirmation_->GetValue();result.pauseDuringQso=pauseQso_->GetValue();result.heartbeatAnywhere=hbAnywhere_->GetValue();result.avoidAllcall=avoidAllcall_->GetValue();result.writeLogs=writeLogs_->GetValue();
    const auto words=[](wxString value) { value.Replace(","," ");value.Replace(";"," ");std::istringstream input(value.Upper().ToStdString(wxConvUTF8));std::vector<std::string> out;std::string word;while(input>>word)out.push_back(word);return out; };
    result.autoReplyOnStartup=autoOnStartup_->GetValue();result.activityAgingMinutes=activityAging_->GetValue();result.groups=words(groups_->GetValue());result.allow=words(allow_->GetValue());result.block=words(block_->GetValue());result.heartbeatBlock=words(hbBlock_->GetValue());result.heartbeatText=hbText_->GetValue().ToStdString(wxConvUTF8);result.cqText=cqText_->GetValue().ToStdString(wxConvUTF8);result.replyText=replyText_->GetValue().ToStdString(wxConvUTF8);return result;
}
UiPreferences SettingsDialog::preferences() const {
    auto r=ui_;r.notificationDevice=notificationDevice_->GetSelection()==0?"":notificationDevice_->GetStringSelection().ToStdString();r.notificationChannel=notificationChannel_->GetSelection();r.notificationsEnabled=notificationsEnabled_->GetValue();r.notifyCq=notifyCq_->GetValue();r.notifyHeartbeat=notifyHeartbeat_->GetValue();r.notifyWorked=notifyWorked_->GetValue();for(int k=0;k<7;++k)r.notificationFiles[k]=notificationFiles_[k]->GetPath().ToStdString();for(int theme=0;theme<2;++theme)for(int k=0;k<4;++k){const auto color=highlightColors_[theme][k]->GetColour();(theme?r.darkHighlights:r.lightHighlights)[k]=colorHex({color.Red(),color.Green(),color.Blue()});}r.operatorCall=operatorCall_->GetValue().Upper().ToStdString();r.region=region_->GetSelection();r.transmitDirected=immediate_->GetValue();r.txQsyAllowed=txQsy_->GetValue();r.avoidForcedIdentify=noIdentify_->GetValue();r.dynamicInfo=dynamicInfo_->GetValue();r.resetActivity=resetActivity_->GetValue();r.rxOnStartup=rxStartup_->GetValue();r.connectRigOnStartup=startupConnect_->GetValue();r.txOnConnect=startupTx_->GetValue();r.restoreDialOnMonitor=restoreDial_->GetValue();r.spellcheck=spellcheck_->GetValue();r.txPowerMemory=txMemory_->GetValue();r.tunePowerMemory=tuneMemory_->GetValue();r.primaryWords=primaryWords_->GetValue().ToStdString();r.secondaryWords=secondaryWords_->GetValue().ToStdString();r.eot=eot_->GetValue().ToStdString();r.mfi=mfi_->GetValue().ToStdString();r.theme=static_cast<UiTheme>(theme_->GetSelection());r.receivePoints=receiveFont_->GetValue();r.sendPoints=sendFont_->GetValue();r.activityPoints=activityFont_->GetValue();r.consoleFace=consoleFace_->GetStringSelection().ToStdString();r.frequencies=frequencyList_->GetValue().ToStdString();r.miles=miles_->GetValue();r.notifyNew=notifyNew_->GetValue();r.notifyDirected=notifyDirected_->GetValue();r.notifyAck=notifyAck_->GetValue();r.notifyInbox=notifyInbox_->GetValue();r.notificationSound=notificationSound_->GetValue();return r;
}
}
