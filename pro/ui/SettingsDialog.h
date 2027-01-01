// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Station.h"
#include "audio/Notification.h"
#include "engine/RadioEngine.h"
#include "core/Appearance.h"
#include "network/Api.h"
#include "reporting/Reporting.h"
#include <wx/dialog.h>
#include <wx/timer.h>

class wxTextCtrl;
class wxChoice;
class wxSpinCtrl;
class wxSpinCtrlDouble;
class wxComboBox;
class wxToggleButton;
class wxStaticText;
class wxCheckBox;
class wxColourPickerCtrl;
class wxFilePickerCtrl;
namespace js8pro {
class SettingsDialog final : public wxDialog {
public:
    SettingsDialog(wxWindow* parent, const StationSettings& settings,
        const AudioConfiguration& audio = {}, const std::vector<AudioDevice>& devices = {}, UiPreferences ui = {},
        const RigConfiguration& rig = {}, RadioEngine* engine = nullptr,MessagingSettings messaging = {},ApiSettings api = {},ReportingSettings reporting = {});
    ~SettingsDialog() override;
    RigConfiguration rig() const;
    bool testedRig() const { return testedRig_; }
    StationSettings settings() const;
    AudioConfiguration audio() const;
    UiPreferences preferences() const;
    MessagingSettings messaging() const;
    ApiSettings api() const;
    ReportingSettings reporting() const;
private:
    NotificationPlayer notificationPreview_;
    AudioConfiguration initialAudio_;
    MessagingSettings messaging_;
    UiPreferences ui_;
    ReportingSettings reporting_;
    wxCheckBox *notificationsEnabled_,*notifyCq_,*notifyHeartbeat_,*notifyWorked_;
    wxFilePickerCtrl* notificationFiles_[7];
    wxChoice *notificationDevice_,*notificationChannel_;
    wxCheckBox *psk_,*js8_,*aprs_,*pskTcp_,*miles_,*notifyNew_,*notifyDirected_,*notifyAck_,*notifyInbox_,*notificationSound_;
    wxTextCtrl *pskHost_,*js8Host_,*aprsHost_,*spotBlock_,*frequencyList_;
    wxSpinCtrl *pskPort_,*js8Port_,*aprsPort_;
    wxTextCtrl *eot_,*mfi_;
    wxCheckBox *n1mm_,*n3fjp_;
    wxTextCtrl *n1mmHost_,*n3fjpHost_;
    wxSpinCtrl *n1mmPort_,*n3fjpPort_;
    wxCheckBox *apiTcp_,*apiUdp_,*acceptTcp_,*acceptUdp_;
    wxTextCtrl *tcpHost_,*udpHost_;
    wxSpinCtrl *tcpPort_,*udpPort_,*maxClients_;
    wxSpinCtrl *hbMinutes_,*cqMinutes_,*watchdogMinutes_,*callAging_,*activityAging_;
    wxCheckBox *relay_,*storeForward_,*confirmation_,*pauseQso_,*hbAnywhere_,*avoidAllcall_,*writeLogs_,*autoOnStartup_;
    wxTextCtrl *groups_,*allow_,*block_,*hbBlock_,*hbText_,*cqText_,*replyText_;
    std::vector<RigModel> models_;
    RadioEngine* engine_ = nullptr;
    bool testedRig_ = false;
    wxTimer rigTimer_{this};
    wxChoice *rigModel_, *handshake_, *dataBits_, *stopBits_, *dtr_, *rts_, *ptt_, *rigMode_, *split_, *txSource_;
    wxComboBox *rigDevice_, *pttDevice_;
    wxSpinCtrl *baud_, *poll_, *lead_, *tail_, *tciReceiver_;
    wxStaticText* rigStatus_;
    wxToggleButton* testPtt_;
    wxChoice* saveAudio_;
    wxTextCtrl* recordingDirectory_;
    wxSpinCtrlDouble *calibrationHz_,*calibrationPpm_;
    wxTextCtrl* pttCommand_;wxCheckBox* holdPtt_;
    wxCheckBox *startupConnect_,*startupTx_,*restoreDial_,*txQsy_,*immediate_,*noIdentify_,*dynamicInfo_,*resetActivity_,*rxStartup_,*spellcheck_,*txMemory_,*tuneMemory_;
    wxTextCtrl *operatorCall_,*primaryWords_,*secondaryWords_;
    wxChoice* region_;
    wxColourPickerCtrl* highlightColors_[2][4];
    wxTextCtrl* call_;
    wxTextCtrl* grid_;
    wxTextCtrl* info_;
    wxTextCtrl* status_;
    wxChoice *input_, *output_, *inputChannel_, *outputChannel_, *theme_, *inputTransport_, *outputTransport_;
    wxSpinCtrl *tuneAttenuation_, *attenuation_, *inputGain_, *receiveFont_, *sendFont_, *activityFont_;
    wxChoice* consoleFace_;
};
}
