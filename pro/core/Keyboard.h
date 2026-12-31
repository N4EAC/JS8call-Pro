// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
namespace js8pro {
enum class KeyAction {None,Halt,Settings,Frequency,Waterfall,WaterfallControls,Log,Band,Calls,Fullscreen,NudgeDown,NudgeUp,FocusReply,FocusReceive,FocusBand,FocusCalls,Send,FontUp,FontDown,Help};
struct KeyInput {int character=0,function=0;bool control=false,alt=false,shift=false,composer=false,editable=true,waterfall=false;};
KeyAction keyAction(const KeyInput&);
std::vector<std::pair<std::string,std::string>> keyboardShortcuts();
}
