// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Appearance.h"
#include <wx/string.h>
#include <functional>
#include <future>
#include <memory>
class wxWindow;
namespace js8pro {
class OnlineTools {
public:
    OnlineTools();~OnlineTools();
    void reportIssue(wxWindow*,UiTheme);
    bool updates(wxWindow*,UiTheme,const std::function<bool()>& idle,const wxString& profile,const wxString& configuration);
    void weather(wxWindow*,UiTheme,const wxString& grid,const std::function<void(wxString)>& insert,bool repliesEnabled=false,const std::function<void(bool)>& setReplies={});
    void tick(bool isolated,const wxString& grid,const std::function<void(wxString)>& notice);
private: class Impl;std::unique_ptr<Impl> impl_;
};
}
