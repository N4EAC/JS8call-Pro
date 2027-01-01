// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/OnlineTools.h"
#include "services/Online.h"
#include "ui/Theme.h"
#include "core/Version.h"
#include <wx/wx.h>
#include <wx/config.h>
#include <wx/spinctrl.h>
#include <wx/progdlg.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <chrono>
#include <thread>
#include <algorithm>
#ifdef __APPLE__
#include <unistd.h>
#endif
namespace js8pro {
namespace {
QString q(const wxString& s){return QString::fromUtf8(s.utf8_str().data());}wxString w(const QString& s){return wxString::FromUTF8(s.toUtf8().constData());}
template<class F>auto task(wxWindow* parent,const wxString& label,F fn){auto future=std::async(std::launch::async,std::move(fn));wxProgressDialog progress("JS8call Pro",label,100,parent,wxPD_APP_MODAL|wxPD_ELAPSED_TIME);while(future.wait_for(std::chrono::milliseconds(40))!=std::future_status::ready)progress.Pulse();return future.get();}
void error(wxWindow* p,const std::exception& e){wxMessageBox(wxString::FromUTF8(e.what()),"JS8call Pro",wxOK|wxICON_WARNING,p);}
wxTextCtrl* field(wxDialog& d,wxBoxSizer* layout,const char* label,long style=0){layout->Add(new wxStaticText(&d,wxID_ANY,label),0,wxLEFT|wxRIGHT|wxTOP,12);auto* t=new wxTextCtrl(&d,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,style);layout->Add(t,style&wxTE_MULTILINE?1:0,wxEXPAND|wxALL,12);return t;}
void saveFile(const QString& path,const QByteArray& bytes){QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())throw std::runtime_error("Cannot save update staging file.");}
}
class OnlineTools::Impl {public:std::future<QString> weatherJob;std::future<QByteArray> updateJob;QString bulletin;std::int64_t nextWeather=0,nextUpdate=0;bool checked=false;};
OnlineTools::OnlineTools():impl_(std::make_unique<Impl>()){}OnlineTools::~OnlineTools()=default;
void OnlineTools::reportIssue(wxWindow* parent,UiTheme theme){
    wxDialog d(parent,wxID_ANY,"Report an Issue — N4EAC/JS8call-Pro",wxDefaultPosition,wxSize(650,680),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* layout=new wxBoxSizer(wxVERTICAL);
    auto* name=field(d,layout,"YOUR NAME (required)");auto* email=field(d,layout,"EMAIL ADDRESS (required; published in the public issue)");auto* title=field(d,layout,"ISSUE TITLE");auto* details=field(d,layout,"WHAT HAPPENED / STEPS TO REPRODUCE",wxTE_MULTILINE);auto* token=field(d,layout,"GITHUB TOKEN — Issues: write on N4EAC/JS8call-Pro (never saved)",wxTE_PASSWORD);
    auto* consent=new wxCheckBox(&d,wxID_ANY,"I agree to publish my name, email and report in public GitHub Issues.");layout->Add(consent,0,wxALL,12);layout->Add(new wxStaticText(&d,wxID_ANY,"Only this report and the Pro build number are sent. No logs or radio settings are attached."),0,wxALL,12);
    auto* actions=new wxBoxSizer(wxHORIZONTAL);auto* check=new wxButton(&d,wxID_ANY,"CHECK CONNECTION");actions->Add(check,0,wxALL,6);auto* submit=new wxButton(&d,wxID_ANY,"REVIEW & SUBMIT");actions->Add(submit,0,wxALL,6);auto* cancel=new wxButton(&d,wxID_CANCEL,"CLOSE");actions->Add(cancel,0,wxALL,6);layout->Add(actions,0,wxALL,6);d.SetSizer(layout);applyWindowTheme(d,theme);d.CentreOnParent();
    check->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){try{task(&d,"Checking the public Pro repository…",[]{return webRequest(QUrl("https://api.github.com/repos/N4EAC/JS8call-Pro"));});wxMessageBox("GitHub connection succeeded.","Report an Issue",wxOK,&d);}catch(const std::exception& e){error(&d,e);}});
    submit->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){try{const auto payload=issueBody(q(name->GetValue()),q(email->GetValue()),q(title->GetValue()),q(details->GetValue()));if(!consent->GetValue()||token->GetValue().empty())throw std::runtime_error("Enter a GitHub token and accept the public-report disclosure.");wxDialog preview(&d,wxID_ANY,"Review public report",wxDefaultPosition,wxSize(620,520),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* box=new wxBoxSizer(wxVERTICAL);box->Add(new wxTextCtrl(&preview,wxID_ANY,w(payload.value("title").toString()+"\n\n"+payload.value("body").toString()),wxDefaultPosition,wxDefaultSize,wxTE_MULTILINE|wxTE_READONLY),1,wxEXPAND|wxALL,12);box->Add(preview.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,12);preview.SetSizer(box);preview.FindWindow(wxID_OK)->SetLabel("POST PUBLIC ISSUE");applyWindowTheme(preview,theme);if(preview.ShowModal()!=wxID_OK)return;auto credential=q(token->GetValue()).toUtf8();const auto data=QJsonDocument(payload).toJson(QJsonDocument::Compact);auto response=task(&d,"Posting the issue once…",[data,credential]{return webRequest(QUrl("https://api.github.com/repos/N4EAC/JS8call-Pro/issues"),data,credential);});credential.fill(0);token->Clear();const auto url=QJsonDocument::fromJson(response).object().value("html_url").toString();if(!url.startsWith("https://github.com/N4EAC/JS8call-Pro/issues/"))throw std::runtime_error("GitHub did not return an issue link. Check Issues before resubmitting.");wxMessageBox("Report posted:\n"+w(url),"Issue created",wxOK,&d);}catch(const std::exception& e){error(&d,e);}});d.ShowModal();token->Clear();
}
bool OnlineTools::updates(wxWindow* parent,UiTheme theme,const std::function<bool()>& idle,const wxString& profile,const wxString& configuration){
    wxDialog d(parent,wxID_ANY,"Pro Updates",wxDefaultPosition,wxSize(570,250));auto* layout=new wxBoxSizer(wxVERTICAL);auto* config=wxConfigBase::Get(false);auto* automatic=new wxCheckBox(&d,wxID_ANY,"Check GitHub for updates daily (including BETA releases)");automatic->SetValue(config?config->ReadBool("updates/check",true):true);layout->Add(new wxStaticText(&d,wxID_ANY,JS8PRO_TITLE "\nUpdates: N4EAC/JS8call-Pro\nSettings and histories are stored outside the application."),0,wxALL,16);layout->Add(automatic,0,wxALL,16);layout->Add(d.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,12);d.SetSizer(layout);d.FindWindow(wxID_OK)->SetLabel("CHECK NOW");applyWindowTheme(d,theme);d.CentreOnParent();const auto choice=d.ShowModal();if(config){config->Write("updates/check",automatic->GetValue());config->Flush();}if(choice!=wxID_OK)return false;
    try{auto data=task(parent,"Checking official Pro releases…",[]{return webRequest(QUrl("https://api.github.com/repos/N4EAC/JS8call-Pro/releases?per_page=100"));});auto release=newerRelease(data,JS8PRO_RELEASE_TAG);if(!release){wxMessageBox("This Pro build is up to date.","Pro Updates",wxOK,parent);return false;}
        if(!idle())throw std::runtime_error("Stop transmission and clear queued frames before installing an update.");
        if(wxMessageBox("Install "+w(release->tag)+" and relaunch Pro?\nThe previous app bundle is removed after successful startup. Your settings remain. Pro restarts with CAT, RX and TX stopped.","Pro Updates",wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,parent)!=wxYES)return false;
#ifdef __APPLE__
        auto target=QFileInfo(QFileInfo(q(wxStandardPaths::Get().GetExecutablePath())).absolutePath()+"/../..").canonicalFilePath();if(!target.endsWith(".app")||!QFileInfo(target).isDir())throw std::runtime_error("Run Pro from an installed application bundle first.");validateUpdateBundle(target,false);if(::access(QFileInfo(target).absolutePath().toUtf8().constData(),W_OK)!=0)throw std::runtime_error("The application directory is not writable. Install the release manually.");
        QTemporaryDir staging(QFileInfo(target).absolutePath()+"/.js8pro-update-XXXXXX");if(!staging.isValid())throw std::runtime_error("Cannot stage an update beside Pro.");const auto stage=staging.path();
        task(parent,"Downloading and validating the Pro update…",[=]{const auto archive=webRequest(QUrl(release->assetUrl),{},{},release->size+1);if(archive.size()!=release->size||"sha256:"+QCryptographicHash::hash(archive,QCryptographicHash::Sha256).toHex()!=release->digest.toUtf8())throw std::runtime_error("Update checksum mismatch.");saveFile(stage+"/update.zip",archive);extractUpdate(stage+"/update.zip",stage+"/unpacked");validateUpdateBundle(stage+"/unpacked/JS8call Pro.app");return true;});
        QStringList args; // Preserve exact profile arguments; no setting files are changed.
        // The user profile directory is resolved by the app's internal --profile-directory option.
        if(!profile.empty())args<<"--profile-directory"<<q(profile);if(!configuration.empty())args<<"--config"<<q(configuration);
        if(!idle())throw std::runtime_error("Transmission began while preparing the update. Stop TX and check again.");
        const auto script=updateScript(stage+"/unpacked/JS8call Pro.app",target,stage+"/previous.app",stage+"/started",::getpid(),args);saveFile(stage+"/apply.sh",script.toUtf8());
        if(!QProcess::startDetached("/bin/sh",{stage+"/apply.sh"}))throw std::runtime_error("Cannot start the update installer.");staging.setAutoRemove(false);return true;
#else
        throw std::runtime_error("Automatic installation is currently available for macOS arm64. Download the release from GitHub.");
#endif
    }catch(const std::exception& e){error(parent,e);}return false;
}
void OnlineTools::weather(wxWindow* parent,UiTheme theme,const wxString& grid,const std::function<void(wxString)>& insert,bool repliesEnabled,const std::function<void(bool)>& setReplies){
    wxDialog d(parent,wxID_ANY,"Weather Bulletin",wxDefaultPosition,wxSize(650,570),wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* layout=new wxBoxSizer(wxVERTICAL);auto* config=wxConfigBase::Get(false);auto* location=field(d,layout,"LOCATION — grid or latitude,longitude (default: station grid)");location->SetValue(config?config->Read("weather/location",grid):grid);auto* day=new wxSpinCtrl(&d,wxID_ANY,"0",wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,0,5);layout->Add(new wxStaticText(&d,wxID_ANY,"Forecast day (0 = today UTC, up to 5)"),0,wxLEFT,12);layout->Add(day,0,wxALL,12);auto* enabled=new wxCheckBox(&d,wxID_ANY,"Automatically prepare a bulletin draft every");enabled->SetValue(config&&config->ReadBool("weather/enabled",false));auto* interval=new wxSpinCtrl(&d,wxID_ANY,{},wxDefaultPosition,wxDefaultSize,wxSP_ARROW_KEYS,15,1440,config?config->ReadLong("weather/minutes",60):60);auto* schedule=new wxBoxSizer(wxHORIZONTAL);schedule->Add(enabled,1,wxALIGN_CENTER_VERTICAL);schedule->Add(interval,0);schedule->Add(new wxStaticText(&d,wxID_ANY," min"),0,wxALIGN_CENTER_VERTICAL);layout->Add(schedule,0,wxEXPAND|wxALL,12);auto* replies=new wxCheckBox(&d,wxID_ANY,"Automatic replies to directed WX? / WIND? queries (requires AUTO + RX + TX)");replies->SetValue(repliesEnabled);layout->Add(replies,0,wxLEFT|wxRIGHT|wxBOTTOM,12);auto* preview=field(d,layout,"BULLETIN — UTC, Celsius, mm, km/h; forecast source Open-Meteo",wxTE_MULTILINE|wxTE_READONLY);preview->SetValue(w(impl_->bulletin));auto* fetch=new wxButton(&d,wxID_ANY,"FETCH FORECAST");layout->Add(fetch,0,wxLEFT,12);layout->Add(new wxStaticText(&d,wxID_ANY,"Scheduled bulletins remain drafts. Query replies are separately opt-in and use AUTO/TX gates.\nSee Help → Weather Help for syntax and limits. Forecast data: open-meteo.com"),0,wxALL,12);layout->Add(d.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,12);d.SetSizer(layout);d.FindWindow(wxID_OK)->SetLabel("SAVE / INSERT DRAFT");applyWindowTheme(d,theme);d.CentreOnParent();
    fetch->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){try{const auto l=weatherLocation(q(location->GetValue()));const int n=day->GetValue();impl_->bulletin=task(&d,"Fetching the forecast…",[l,n]{return weatherBulletin(webRequest(weatherUrl(l)),l,n);});preview->SetValue(w(impl_->bulletin));}catch(const std::exception& e){error(&d,e);}});
    if(d.ShowModal()==wxID_OK){try{if(!replies->GetValue()&&setReplies)setReplies(false);weatherLocation(q(location->GetValue()));if(config){config->Write("weather/location",location->GetValue());config->Write("weather/day",day->GetValue());config->Write("weather/enabled",enabled->GetValue());config->Write("weather/minutes",interval->GetValue());config->Flush();}if(setReplies)setReplies(replies->GetValue());impl_->nextWeather=wxGetUTCTime()+interval->GetValue()*60;if(!preview->GetValue().empty())insert(preview->GetValue());}catch(const std::exception& e){error(parent,e);}}
}
void OnlineTools::tick(bool isolated,const wxString& grid,const std::function<void(wxString)>& notice){
    if(isolated)return;auto* cfg=wxConfigBase::Get(false);if(!cfg)return;const auto now=wxGetUTCTime();
    if(impl_->weatherJob.valid()&&impl_->weatherJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){try{impl_->bulletin=impl_->weatherJob.get();notice("Weather bulletin draft ready: "+w(impl_->bulletin));}catch(const std::exception& e){notice("Weather bulletin: "+wxString::FromUTF8(e.what()));}}
    if(cfg->ReadBool("weather/enabled",false)&&now>=impl_->nextWeather&&!impl_->weatherJob.valid()){impl_->nextWeather=now+std::clamp(cfg->ReadLong("weather/minutes",60),15L,1440L)*60;try{const auto l=weatherLocation(q(cfg->Read("weather/location",grid)));const int day=cfg->ReadLong("weather/day",0);impl_->weatherJob=std::async(std::launch::async,[l,day]{return weatherBulletin(webRequest(weatherUrl(l)),l,day);});}catch(const std::exception& e){notice(wxString::FromUTF8(e.what()));}}
    if(impl_->updateJob.valid()&&impl_->updateJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){try{const auto r=newerRelease(impl_->updateJob.get(),JS8PRO_RELEASE_TAG);if(r)notice("Pro update available: "+w(r->tag)+" — Help → Check for Updates");}catch(const std::exception& e){notice("Update check: "+wxString::FromUTF8(e.what()));}}
    if(cfg->ReadBool("updates/check",true)&&now>=impl_->nextUpdate&&!impl_->updateJob.valid()){impl_->nextUpdate=now+86400;const auto last=cfg->ReadLong("updates/lastCheck",0);if(last>now-86400&&last<=now){impl_->nextUpdate=last+86400;return;}cfg->Write("updates/lastCheck",static_cast<long>(now));cfg->Flush();impl_->updateJob=std::async(std::launch::async,[]{return webRequest(QUrl("https://api.github.com/repos/N4EAC/JS8call-Pro/releases?per_page=100"));});}
}
}
