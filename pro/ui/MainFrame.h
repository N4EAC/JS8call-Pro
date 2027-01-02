// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Station.h"
#include "core/StationMap.h"
#include "ui/WorldMap.h"
#include "core/DynamicStation.h"
#include "core/Appearance.h"
#include "core/ActivityView.h"
#include "core/CallMetadata.h"
#include "core/TextReveal.h"
#include "engine/RadioEngine.h"
#include "network/Api.h"
#include "ui/OnlineTools.h"
#include "reporting/Reporting.h"
#include "core/Frequency.h"
#include "core/BandHopping.h"
#include "audio/Notification.h"
#include <wx/frame.h>
#include <wx/timer.h>
#include <wx/weakref.h>
#include <functional>
#include <map>
#include <set>

class wxConfigBase;
class wxMenu;
class wxChoice;
class wxDataViewListCtrl;
class wxPanel;
class wxSpinCtrl;
class wxStaticText;
class wxTextCtrl;
class wxCheckBox;
class wxSplitterWindow;
class wxGauge;
class wxDialog;
namespace js8pro {
class Waterfall;
class AnalogVuMeter;
class ConsoleButton;
class ConsoleReadout;
class SlotProgress;
class InputGainKnob;
class ReplyConfirmation;
class MainFrame final : public wxFrame {
public:
    explicit MainFrame(bool smokeTest,const wxString& profileRoot={},const wxString& configuration={},std::function<void(wxString)> switchProfile={},const wxString& baseRoot={},std::function<void(wxString)> switchRig={},const wxString& usersRoot={},std::function<void(wxString,wxString)> switchUserRadio={});
    void suppressStartup(){startupSuppressed_=true;startupTxPending_=false;}
    bool smokeCheck();
    void setTheme(UiTheme);
    Result replayAudio(const std::string& path, bool realtime = true);
    void checkAudio(const std::string& report,std::function<void(bool)> done,const std::string& inputDevice={},int inputChannel=0);
    bool hasDecodedActivity() const { return !bandActivity_.empty(); }
private:
    void userProfiles();
    void buildMenus();
    wxPanel* buildFrequency(wxWindow* parent);
    wxPanel* buildOperatingControls(wxWindow* parent);
    wxPanel* buildActivities(wxWindow* parent);
    wxPanel* buildComposition(wxWindow* parent);
    wxPanel* buildWaterfall(wxWindow* parent);
    wxPanel* buildAudioControls(wxWindow* parent);
    void apply(Command command, bool announce = true);
    void refreshState();
    void tick();
    void openSettings();
    Result configureStationSettings(const StationSettings&,bool dynamic);
    void loadSettings();
    void saveSettings();
    void draft(const wxString& text);
    void setPaneVisible(wxWindow* pane, bool visible);
    void setActivityVisible(bool band, bool visible);
    void configureEngine();
    void updateEngineStatus();
    void receiveActivity(const Activity&);
    void renderActivities();
    void activityAgingDialog(bool calls);
    ActivityInbox activityInbox_;
    std::uint64_t activityInboxRevision_=~std::uint64_t{};
    std::string activityInboxStation_;
    void renderTranscript();
    void applyFonts();
    void changeFont(int panel, int delta);
    void fontSettings();
    void openInbox();
    void openQso();
    QsoEntry selectedQso() const;
    void savedMenu(wxWindow*);
    void receiveTransmit(const TransmitEvent&);
    void heartbeatMenu(wxWindow*);
    void cqMenu(wxWindow*);
    void heartbeatButton();
    void cqButton();
    void sendCqNow();
    ApiState apiState() const;
    void processApi();
    void handleApiRequest(const ApiRequest&);
    void clearReceiveActivity();
    void rebuildBands();
    void refreshContacts();
    wxString bandActivityTip(unsigned row,unsigned column) const;
    wxString callActivityTip(unsigned row,unsigned column) const;
    void activityMenu(bool calls);
    void sortMenu(bool calls,wxWindow* anchor);
    void notify(const wxString& title,const wxString& text);
    void waterfallSettings();
    bool paletteSettings();
    void waterfallMenu(int);
    wxMenu* waterfallPopupMenu(int);
    void centerReceiveFilter(int hz,bool enable=true);
    void qsy();
    void configurations();
    void compose(const wxString&,bool complete=true,bool replace=false);
    void selectBandStation(int row);
    void clearSelectedStation();
    void unselectStation();
    void updateSelectionControls();
    void activateSelectedStation();
    wxMenu* directedMenu();
    void composerMenu();
    void insertMessage(const wxString&);
    void addStation();
    bool addStationAddress(const std::string&);
    void removeStationAddress(const std::string&);
    void receiveMenu();
    void sessionSave();
    void sessionLoad();
    void layoutRestore();
    void fitPanelSizes();
    void loadPanelSizes(wxConfigBase&);
    void savePanelSizes(wxConfigBase&);
    void schedulePanelFit();
    int bandWidth_=0,callsWidth_=0,receiveShare_=550;
    bool callsWidthLocked_=true;
    wxSplitterWindow* activeDivider_=nullptr;
    bool fittingPanels_=false,panelFitPending_=false,layoutReady_=false;
    wxPoint normalPosition_; wxSize normalClientSize_;
    void syncApprovals(const MessagingStatus&);
    wxWeakRef<ReplyConfirmation> replyConfirmation_;
    void keyboardHelp();
    void keyboardCommand(int);
    void updateComposerStats();
    void bandHoppingSettings();
    void tickBandHopping();
    void importOriginal();

    bool hoppingEnabled_=false;std::vector<HopWindow> hopWindows_;BandHopper bandHopper_;
    wxDialog* hopNotice_=nullptr;std::function<void(bool)> answerHop_;
    NotificationPlayer notificationPlayer_;
    RadioEngine engine_;
    ApiService api_;
    ApiSettings apiSettings_;
    ReportingService reportingService_;
    ReportingSettings reportingSettings_,appliedReporting_;
    StationSettings reportingStation_;
    std::vector<FrequencyPreset> frequencies_;
    std::vector<Activity> bandRows_,callRows_;
    std::string activityBand_;
    std::map<std::string,std::pair<std::map<std::pair<int,int>,Activity>,std::map<std::string,Activity>>> bandCache_;
    std::map<std::string,Contact> contacts_;
    LoggedCalls worked_;
    std::uint64_t metadataRevision_=0;
    std::optional<StationSettings> persistentStation_;
    DynamicStation dynamicStation_;
    Station station_{engine_};
    AudioConfiguration audio_;
    std::optional<std::pair<std::int64_t,int>> pendingRetune_;
    std::map<std::string,int> txLevels_,tuneLevels_;
    RigConfiguration rig_;
    std::uint64_t rigRevision_ = 0;
    UiPreferences preferences_;
    MessagingSettings initialMessaging_;
    std::int64_t lastOwnTransmitMs_ = 0;
    bool multiDecode_ = true;
    bool autoSync_=false;
    int syncDecodesLeft_=0,driftAverage_=0,driftObservations_=0;
    DecodeTelemetry decodeTelemetry_;
    std::string selectedCall_;
    std::map<std::string,std::int64_t> callSelectedTimes_;
    std::optional<int> automaticTxOffset_;
    std::uint64_t automaticTxId_=0;
    void showTransmitOffset();
    bool renderingActivities_=false;
    std::map<std::pair<int,int>, Activity> bandActivity_;
    std::map<std::string, Activity> callActivity_;
    std::vector<Activity> transcript_;
    TextReveal receiveReveal_;
    std::set<std::uint64_t> receiveVisibleIds_;
    bool firstReceiveRender_=true,receiveFilter_=true;
    int receiveSelection_=-1;
    std::int64_t receiveDial_=0;
    std::string receiveCall_,decodedReceiveText_;
    bool smokeTest_;
    bool startupSuppressed_=false;
    bool startupTxPending_=false,startupRxPending_=false;std::int64_t lastMonitoredDial_=0;
    bool inputPermissionPending_=false;
    bool audioChecking_=false;std::int64_t audioCheckDeadline_=0;int audioCheckSpectra_=0;float audioCheckRms_=-120;
    std::string loggedTransmitError_;
    std::string audioCheckReport_;std::function<void(bool)> audioCheckDone_;
    void finishAudioCheck(const std::string& error={});
    ConsoleButton* cq_=nullptr;
    wxStaticText* composerStats_=nullptr;
    std::int64_t composerChanged_=0,lastSessionSave_=0;
    wxString profileRoot_,configuration_,baseRoot_,usersRoot_;
    std::function<void(wxString,wxString)> switchUserRadio_;
    std::string importedTranscript_;
    std::function<void(wxString)> switchRig_;
    std::function<void(wxString)> switchProfile_;
    OnlineTools online_;
    wxTimer timer_{this};
    wxTimer receivePrinterTimer_{this};
    wxLongLong_t lastAgeSecond_ = 0;
    wxPanel* root_ = nullptr;
    wxPanel* frequencyPane_ = nullptr;
    wxPanel* activitiesPane_ = nullptr;
    wxPanel* chatPane_=nullptr;
    wxPanel* bandPane_ = nullptr;
    wxPanel* callsPane_ = nullptr;
    wxPanel* callActivityPane_ = nullptr;
    wxPanel* leftConsolePane_ = nullptr;
    wxPanel* waterfallPane_ = nullptr;
    wxPanel* waterfallControls_ = nullptr;
    wxPanel* timingControls_ = nullptr;
    wxSplitterWindow* activities_ = nullptr;
    wxSplitterWindow *chatCalls_=nullptr,*chatText_=nullptr;
    bool bandVisible_ = true;
    bool callsVisible_ = true;
    wxChoice* band_ = nullptr;
    wxChoice* speed_ = nullptr;
    wxChoice* themeChoice_ = nullptr;
    wxTextCtrl* dial_ = nullptr;
    SlotProgress* slotProgress_=nullptr;
    wxStaticText* utc_ = nullptr;
    StationMap stationMap_;
    WorldMap* mapWindow_=nullptr;
    std::uint64_t mapRevision_=0;
    void showMap();
    wxStaticText* bandHeading_ = nullptr;
    wxStaticText* callsHeading_ = nullptr;
    ConsoleButton* unselect_ = nullptr;
    ConsoleButton* clearCalls_ = nullptr;
    wxDataViewListCtrl* bandTable_ = nullptr;
    wxDataViewListCtrl* callTable_ = nullptr;
    wxTextCtrl* receive_ = nullptr;
    wxTextCtrl* composer_ = nullptr;
    wxSpinCtrl* offset_ = nullptr;
    wxSpinCtrl* filterWidth_ = nullptr;
    wxSpinCtrl* drift_ = nullptr;
    wxCheckBox* filter_ = nullptr;
    AnalogVuMeter* inputMeter_ = nullptr;
    InputGainKnob* inputGain_ = nullptr;
    InputGainKnob* txGain_ = nullptr;
    ConsoleReadout* engineState_ = nullptr;
    ConsoleButton* cat_ = nullptr;
    ConsoleButton* tune_ = nullptr;
    ConsoleButton* spot_ = nullptr;
    ConsoleButton* autoSyncButton_ = nullptr;
    ConsoleButton* qsyButton_ = nullptr;
    ConsoleButton *autoReply_=nullptr,*heartbeatMode_=nullptr,*heartbeatAck_=nullptr,*inboxButton_=nullptr,*queueButton_=nullptr;
    ConsoleButton* rx_ = nullptr;
    ConsoleButton* tx_ = nullptr;
    ConsoleButton* reply_ = nullptr;
    ConsoleButton* snr_ = nullptr;
    ConsoleButton* info_ = nullptr;
    ConsoleButton* status_ = nullptr;
    ConsoleButton* directed_ = nullptr;
    ConsoleButton* send_ = nullptr;
    ConsoleButton* hb_ = nullptr;
    Waterfall* waterfall_ = nullptr;
};
}
