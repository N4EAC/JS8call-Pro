// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Keyboard.h"
#include <cctype>
namespace js8pro {
KeyAction keyAction(const KeyInput& k){if(k.character==27)return KeyAction::Halt;if(k.control&&k.alt){switch(std::toupper(k.character)){case 'M':return KeyAction::FocusReply;case 'R':return KeyAction::FocusReceive;case 'B':return KeyAction::FocusBand;case 'A':return KeyAction::FocusCalls;}}
    if(k.composer&&k.editable&&(k.character==13||k.character==10)&&!k.shift)return KeyAction::Send;
    if(k.control&&!k.alt){if(k.character=='+'||k.character=='=')return KeyAction::FontUp;if(k.character=='-')return KeyAction::FontDown;}
    if(k.control||k.alt)return KeyAction::None;if(k.waterfall&&!k.shift&&k.function==11)return KeyAction::NudgeDown;if(k.waterfall&&!k.shift&&k.function==12)return KeyAction::NudgeUp;
    if(k.shift)return k.function==4?KeyAction::WaterfallControls:KeyAction::None;
    switch(k.function){case 1:return KeyAction::Help;case 2:return KeyAction::Settings;case 3:return KeyAction::Frequency;case 4:return KeyAction::Waterfall;case 5:return KeyAction::Log;case 7:return KeyAction::Band;case 8:return KeyAction::Calls;case 11:return KeyAction::Fullscreen;default:return KeyAction::None;}}
std::vector<std::pair<std::string,std::string>> keyboardShortcuts(){return {{"Esc","Halt transmission and clear automatic TX queue"},{"Enter / Return","Send from the editable composer; TX Enable is required"},{"Shift+Enter","Insert a line break in the composer"},{"F2","Settings"},{"F3","Show/hide frequency and clock"},{"F4","Show/hide waterfall"},{"Shift+F4","Show/hide waterfall controls"},{"F5","Log QSO"},{"F7","Show/hide band activity"},{"F8","Show/hide call activity"},{"F11","Fullscreen; with waterfall focus, decrease offset 1 Hz"},{"F12 (waterfall focus)","Increase offset 1 Hz"},{"Wheel over waterfall","Tune on the 10 Hz grid"},{"Ctrl/Cmd+wheel over waterfall","Tune by 1 Hz"},{"Ctrl/Cmd+Alt+M / R","Focus reply / receive area"},{"Ctrl/Cmd+Alt+B / A","Focus band / call activity"},{"Ctrl/Cmd+O","Open recorded audio"},{"Ctrl/Cmd + + / − / mouse wheel","Resize focused console text"},{"F1","Keyboard shortcuts"}};}
}
