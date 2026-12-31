// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/MessageEngine.h"
namespace js8pro {
struct SessionData {std::vector<Activity> band,calls,transcript;std::string prefix,draft;};
std::string encodeSession(const SessionData&);
SessionData decodeSession(const std::string&);
}
