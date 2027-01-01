// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Version.h"
#include "services/Online.h"
#include <QSslSocket>
#include "ui/MainFrame.h"
#include "rig/LegacyRigs.h"
#include "ui/Capture.h"
#include "ui/Branding.h"
#include "core/Profiles.h"
#include "core/UserProfiles.h"
#include "ui/ConsoleFonts.h"
#include <wx/wx.h>
#include <wx/cmdline.h>
#include <wx/fileconf.h>
#include <wx/filename.h>
#include <wx/ffile.h>
#include <wx/snglinst.h>
#include <wx/stdpaths.h>
#include <cstdio>
#include <memory>
#include <algorithm>
#include <vector>
#include <filesystem>

class ProApp final : public wxApp {
public:
    bool OnInit() override {
        js8pro::initializeLegacyRigRuntime();
        SetAppName("JS8call Pro"); SetVendorName("JS8call Pro");
        wxInitAllImageHandlers();
#if wxCHECK_VERSION(3, 3, 0)
        SetAppearance(Appearance::Light);
#endif
        wxCmdLineParser parser(argc, argv);
        parser.AddSwitch("h", "help", "Show command line help", wxCMD_LINE_OPTION_HELP);
        parser.AddSwitch("", "version", "Show application version");
        parser.AddSwitch("", "check-tls", "Check bundled HTTPS support without a profile or radio");
        parser.AddSwitch("", "check-github", "Read public GitHub releases over HTTPS without a profile or radio");
        parser.AddOption("","profile-directory","Internal update relaunch profile path");
        parser.AddOption("","update-ack","Internal update startup acknowledgement");
        parser.AddOption("","user-name","Separate user profile");
        parser.AddSwitch("","safe-start","Start with CAT, RX and TX stopped");
        parser.AddOption("r","rig-name","Separate named rig instance and profile directory");
        parser.AddOption("c","config","Start an existing named Pro configuration");
        parser.AddOption("o","output","Append application diagnostics to a file");
        parser.AddSwitch("","test-mode","Store writable data in a separate temporary test directory");
        parser.AddSwitch("","list-configurations","List available Pro configurations and exit");
        parser.AddSwitch("", "smoke-test", "Exercise the UI without loading or writing a profile, then exit");
        parser.AddSwitch("", "preview", "Open the local UI without loading or writing a profile");
        parser.AddOption("", "font-options", "Save local installed monospaced-font samples to PNG, without opening a profile or radio");
        parser.AddOption("", "audio-input", "Input device name for the isolated audio check");parser.AddOption("", "audio-input-channel", "Input channel for the audio check (0 or 1)",wxCMD_LINE_VAL_NUMBER);
        parser.AddOption("", "check-audio", "Request microphone access and run a 3-second input-only check; save diagnostics to this path");
        parser.AddOption("", "capture-icon", "Save the active macOS application icon to PNG, without a profile, then exit");
        parser.AddOption("", "capture-ui", "Save the rendered client area to a PNG, without a profile, then exit");
        parser.AddOption("", "theme", "Initial LIGHT, DARK or GRAY UI theme");
        parser.AddOption("", "replay-wave", "Decode a local recorded 12/48 kHz audio file");
        parser.AddSwitch("", "replay-fast", "Process the recorded file without real-time pacing");
        parser.AddOption("", "capture-delay", "Delay before a capture/smoke check, in milliseconds",wxCMD_LINE_VAL_NUMBER);
        const int parsed = parser.Parse();
        if (parsed != 0) { noWindow_ = true; commandCode_ = parsed == -1 ? 0 : 2; return true; }
        if (parser.Found("version")) { std::puts(JS8PRO_TITLE " (" JS8PRO_RELEASE_TAG ")"); noWindow_ = true; return true; }
        if(parser.Found("check-tls")||parser.Found("check-github")){
            noWindow_=true;
            try{
                if(!QSslSocket::supportsSsl())throw std::runtime_error("No functional TLS backend in the Pro bundle.");
                std::puts("Pro HTTPS backend: PASS");
                if(parser.Found("check-github")){const auto data=js8pro::webRequest(QUrl("https://api.github.com/repos/N4EAC/JS8call-Pro/releases?per_page=100"),{},{},4*1024*1024,15000);js8pro::newerRelease(data,JS8PRO_RELEASE_TAG);std::puts("Public GitHub update request and release parsing: PASS");}
            }catch(const std::exception& e){std::fprintf(stderr,"Pro HTTPS check: %s\n",e.what());commandCode_=1;}
            return true;
        }
        wxString fontOptions;if(parser.Found("font-options",&fontOptions)){noWindow_=true;commandCode_=js8pro::saveFontOptions(fontOptions)?0:1;return true;}
        parser.Found("user-name",&userName_);
        parser.Found("rig-name",&rigName_);parser.Found("config",&configuration_);parser.Found("output",&output_);testMode_=parser.Found("test-mode");
        if((!userName_.empty()&&!js8pro::validProfileName(userName_.ToStdString()))||(!rigName_.empty()&&!js8pro::validProfileName(rigName_.ToStdString()))||(!configuration_.empty()&&!js8pro::validProfileName(configuration_.ToStdString()))){std::fprintf(stderr,"Invalid rig/configuration name. Use 1–64 letters, digits, spaces or ._()-; start with a letter/digit.\n");noWindow_=true;commandCode_=2;return true;}
        directory_=testMode_?wxFileName::GetTempDir()+"/js8call-pro-test-"+wxGetUserId():wxStandardPaths::Get().GetUserDataDir();
        usersDirectory_=directory_;
        const bool selecting=parser.Found("user-name")||parser.Found("rig-name")||parser.Found("profile-directory");
        const bool isolatedSelection=parser.Found("smoke-test")||parser.Found("preview")||parser.Found("capture-ui")||parser.Found("capture-icon")||parser.Found("check-audio");
        if(!selecting&&!isolatedSelection){wxFileConfig selection("JS8call Pro",{},usersDirectory_+"/active-profile.ini",{},wxCONFIG_USE_LOCAL_FILE);userName_=selection.Read("user",wxString{});rigName_=selection.Read("radio",wxString{});if((!userName_.empty()&&!js8pro::validProfileName(userName_.ToStdString()))||(!rigName_.empty()&&!js8pro::validProfileName(rigName_.ToStdString()))){userName_.clear();rigName_.clear();}}
        if(!userName_.empty())directory_+="/users/"+userName_;
        baseDirectory_=directory_;
        if(!rigName_.empty()){directory_+="/rigs/"+rigName_;SetAppName("JS8call Pro - "+rigName_);}
        wxString profileOverride;parser.Found("profile-directory",&profileOverride);parser.Found("update-ack",&updateAck_);
        if(!profileOverride.empty()){
            const auto root=std::filesystem::weakly_canonical(usersDirectory_.ToStdString()), selected=std::filesystem::weakly_canonical(profileOverride.ToStdString());const auto relative=selected.lexically_relative(root);
            if((!relative.empty()&&*relative.begin()=="..")||relative.empty()){std::fprintf(stderr,"Invalid update profile directory.\n");noWindow_=true;commandCode_=2;return true;}
            bool known=false;for(const auto& entry:js8pro::userRadioProfiles(root))if(std::filesystem::weakly_canonical(js8pro::userRadioPath(root,entry))==selected){known=true;userName_=wxString::FromUTF8(entry.user);rigName_=wxString::FromUTF8(entry.radio);break;}
            if(!known){std::fprintf(stderr,"Unknown update profile directory.\n");noWindow_=true;commandCode_=2;return true;}baseDirectory_=usersDirectory_+(userName_.empty()?wxString{}:"/users/"+userName_);directory_=profileOverride;
        }
        if(parser.Found("list-configurations")){for(const auto& name:js8pro::Profiles(directory_.ToStdString()).names())std::printf("%s\n",name.empty()?"Default":name.c_str());noWindow_=true;return true;}
        smoke_ = parser.Found("smoke-test");parser.Found("check-audio",&audioReport_);parser.Found("audio-input",&audioInput_);parser.Found("audio-input-channel",&audioChannel_);if(audioChannel_<0||audioChannel_>1){std::fprintf(stderr,"Audio input channel must be 0 or 1.\n");noWindow_=true;commandCode_=2;return true;}
        parser.Found("capture-ui", &capturePath_);
        parser.Found("capture-icon",&iconPath_);
        wxString theme, replay;
        parser.Found("theme",&theme); parser.Found("replay-wave",&replay);
        if (!theme.empty() && theme.Upper() != "LIGHT" && theme.Upper() != "DARK" && theme.Upper() != "GRAY") {
            std::fprintf(stderr,"Theme must be LIGHT, DARK or GRAY.\n"); noWindow_ = true; commandCode_ = 2; return true;
        }
        long captureDelay = replay.empty() ? 500 : 4000;
        parser.Found("capture-delay",&captureDelay);
        captureDelay = std::clamp(captureDelay,250L,60000L);
        expectActivity_ = !replay.empty();
        const bool isolated = smoke_ || parser.Found("preview") || !capturePath_.empty() || !iconPath_.empty()||!audioReport_.empty();
        if(!output_.empty()){trace_=std::fopen(output_.utf8_str(),"ab");if(!trace_){std::fprintf(stderr,"Cannot open diagnostic output.\n");noWindow_=true;commandCode_=2;return true;}wxLog::SetActiveTarget(new wxLogStderr(trace_));}
        else if (isolated) wxLog::SetActiveTarget(new wxLogStderr);
        if (!isolated) {
            const auto directory = directory_;
            if (!wxFileName::Mkdir(directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
                if (!wxDirExists(directory)) { wxLogError("Could not create JS8call Pro profile directory."); return false; }
            }
        }
        if(!isolated){
            const auto path=wxString::FromUTF8(js8pro::Profiles(directory_.ToStdString()).path(configuration_.ToStdString()));
            if(!configuration_.empty()&&!wxFileExists(path)){std::fprintf(stderr,"Named Pro configuration does not exist. Create it with File → Configurations first.\n");noWindow_=true;commandCode_=2;return true;}
            instance_ = std::make_unique<wxSingleInstanceChecker>("js8call-pro-" + wxGetUserId()+(userName_.empty()?wxString{}:"-user-"+userName_)+(rigName_.empty()?wxString{}:"-"+rigName_)+(testMode_?"-test":""));
            if (instance_->IsAnotherRunning()) { wxLogError("JS8call Pro is already running."); return false; }
            wxConfigBase::Set(new wxFileConfig("JS8call Pro", "JS8call Pro",
                path, {}, wxCONFIG_USE_LOCAL_FILE));
        }
        js8pro::MainFrame* frame=nullptr;
        try { frame=new js8pro::MainFrame(isolated,directory_,configuration_,[this](wxString name){restart_=true;restartConfiguration_=name;},baseDirectory_,[this](wxString name){restart_=true;restartRigName_=name;restartConfiguration_.clear();},usersDirectory_,[this](wxString user,wxString radio){restart_=true;userName_=user;rigName_=radio;{wxFileConfig selection("JS8call Pro",{},usersDirectory_+"/active-profile.ini",{},wxCONFIG_USE_LOCAL_FILE);selection.Write("user",user);selection.Write("radio",radio);selection.Flush();}restartRigName_.clear();restartConfiguration_.clear();}); } catch(const std::exception& e) { wxLogError("Could not open JS8call Pro: %s",wxString::FromUTF8(e.what()));noWindow_=true;commandCode_=1;return true; }
        if(parser.Found("safe-start"))frame->suppressStartup();
        SetTopWindow(frame); frame->Show();
        if(!updateAck_.empty()&&parser.Found("safe-start")){frame->CallAfter([this]{wxFileName file(updateAck_);if(file.GetFullName()!="started"||!file.GetPath().Contains(".js8pro-update-"))return;wxFFile ack(updateAck_,"w");ack.Write(JS8PRO_RELEASE_TAG);});}
        if (!theme.empty()) frame->setTheme(js8pro::parseTheme(theme.Upper().ToStdString()));
        if (!replay.empty()) frame->replayAudio(replay.ToStdString(wxConvUTF8),!parser.Found("replay-fast"));
        if(!audioReport_.empty())frame->CallAfter([this,frame]{frame->checkAudio(audioReport_.ToStdString(),[this,frame](bool pass){smokeCode_=pass?0:1;std::fprintf(stderr,"Input-only audio check: %s\n",pass?"PASS":"FAILED / NOT AUTHORIZED");frame->Close();},audioInput_.ToStdString(),audioChannel_);});
        if (smoke_ || !capturePath_.empty() || !iconPath_.empty()) {
            smokeTimer_.SetOwner(this);
            Bind(wxEVT_TIMER, [this, frame](wxTimerEvent&) {
                if(!smokeSettled_){
                    smokeCode_ = (!smoke_ || frame->smokeCheck()) ? 0 : 1;
                    if(smoke_){
                        std::fprintf(stderr,"JS8call Pro UI smoke test: %s\n",smokeCode_==0?"PASS":"FAIL");
                        // Let AppKit apply the final native appearance after theme-switch assertions.
                        smokeSettled_=true;smokeTimer_.StartOnce(200);return;
                    }
                }
                if (expectActivity_ && !frame->hasDecodedActivity()) { std::fprintf(stderr,"No decoded activity reached the UI.\n"); smokeCode_ = 1; }
                if (!capturePath_.empty()) {
                    const bool saved = js8pro::captureWindow(*frame, capturePath_);
                    std::fprintf(stderr, "Client-view capture: %s\n", saved ? "saved" : "FAILED");
                    if (!saved) smokeCode_ = 1;
                }
                if(!iconPath_.empty()&&!js8pro::captureApplicationIcon(iconPath_))smokeCode_=1;
                frame->Close();
            });
            smokeTimer_.StartOnce(captureDelay);
        }
        return true;
    }
    int OnRun() override {
        if (noWindow_) return commandCode_;
        const int result = wxApp::OnRun(); return (smoke_ || !capturePath_.empty() || !iconPath_.empty()||!audioReport_.empty()) ? smokeCode_ : result;
    }
    int OnExit() override {
        js8pro::shutdownLegacyRigRuntime();
        delete wxConfigBase::Set(nullptr);
        instance_.reset();
        if(trace_){delete wxLog::SetActiveTarget(new wxLogStderr);std::fclose(trace_);trace_=nullptr;}
        if(restart_){std::vector<std::wstring> arguments{wxStandardPaths::Get().GetExecutablePath().ToStdWstring(),L"--safe-start"};if(!userName_.empty()){arguments.push_back(L"--user-name");arguments.push_back(userName_.ToStdWstring());}const auto nextRig=restartRigName_.empty()?rigName_:restartRigName_;if(!nextRig.empty()){arguments.push_back(L"--rig-name");arguments.push_back(nextRig.ToStdWstring());}if(!restartConfiguration_.empty()){arguments.push_back(L"--config");arguments.push_back(restartConfiguration_.ToStdWstring());}if(testMode_)arguments.push_back(L"--test-mode");if(!output_.empty()){arguments.push_back(L"--output");arguments.push_back(output_.ToStdWstring());}std::vector<const wchar_t*> argv;for(const auto& a:arguments)argv.push_back(a.c_str());argv.push_back(nullptr);wxExecute(argv.data(),wxEXEC_ASYNC);}
        return wxApp::OnExit();
    }
private:
    bool smoke_ = false;
    bool smokeSettled_ = false;
    bool noWindow_ = false;
    int commandCode_ = 0;
    int smokeCode_ = 1;
    wxString capturePath_,iconPath_,audioReport_,audioInput_;long audioChannel_=0;
    bool expectActivity_ = false;
    wxTimer smokeTimer_;
    std::unique_ptr<wxSingleInstanceChecker> instance_;
    wxString updateAck_,userName_,usersDirectory_,rigName_,configuration_,restartConfiguration_,restartRigName_,directory_,baseDirectory_,output_;
    bool testMode_=false,restart_=false;
    std::FILE* trace_=nullptr;
};
wxIMPLEMENT_APP(ProApp);
