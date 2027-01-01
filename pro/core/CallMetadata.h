// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "messaging/Store.h"
namespace js8pro {
struct LoggedCall {std::string grid,date,name,comments;};
using LoggedCalls=std::map<std::string,LoggedCall>;
// Input order is log insertion/file order, not QSO date order.
LoggedCalls loggedCalls(const std::vector<QsoEntry>&);
struct CallMetadata {std::string grid,date,name,comments;bool worked=false;};
CallMetadata callMetadata(const std::string& call,const std::string& liveGrid,const LoggedCalls&,const std::map<std::string,Contact>&);
}
