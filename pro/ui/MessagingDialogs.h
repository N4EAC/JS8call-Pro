// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/RadioEngine.h"
#include "core/Appearance.h"
#include <optional>
#include <wx/dialog.h>
#include <functional>
class wxStaticText;
class wxWindow;
namespace js8pro {
class ReplyConfirmation final:public wxDialog {
public:
    ReplyConfirmation(wxWindow*,const PendingMessage&,UiTheme,std::function<void(bool)>);
    std::uint64_t messageId() const {return request_.id;}
    void update(const PendingMessage*,std::int64_t nowMs);
    void withdraw();
private:
    void answer(bool);
    PendingMessage request_;
    std::function<void(bool)> reply_;
    wxStaticText* countdown_=nullptr;
    bool resolved_=false;
};
std::optional<std::string> inboxDialog(wxWindow*,std::shared_ptr<MessageStore>,const StationSettings&,UiTheme,const std::string& callsign={},std::function<void(wxDialog&)> inspect={});
std::optional<std::string> savedMessagesDialog(wxWindow*,std::shared_ptr<MessageStore>,UiTheme);
void qsoDialog(wxWindow*,std::shared_ptr<MessageStore>,QsoEntry,UiTheme,bool preview=false);
void logbookDialog(wxWindow*,std::shared_ptr<MessageStore>,UiTheme);
void pendingMessagesDialog(wxWindow*,RadioEngine&,UiTheme);
}
