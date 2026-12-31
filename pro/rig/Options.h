// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rig/RigController.h"
namespace js8pro {
std::int64_t calibratedFrequency(std::int64_t,const RigConfiguration&,bool inverse=false);
std::unique_ptr<RigBackend> configuredBackend(std::unique_ptr<RigBackend>);
bool launchPttCommand(const std::string&,bool,std::string& error);
}
