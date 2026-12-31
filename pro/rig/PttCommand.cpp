// SPDX-License-Identifier: GPL-3.0-or-later
#include "rig/Options.h"
#include <QProcess>
namespace js8pro {
bool launchPttCommand(const std::string& source,bool on,std::string& error){if(source.empty())return true;auto command=QString::fromStdString(source).trimmed();if(command.isEmpty())return true;if(!command.contains("%1"))command+=" %1";command.replace("%1",on?"\"on\"":"\"off\"");auto args=QProcess::splitCommand(command);if(args.empty()){error="PTT command has no executable.";return false;}QProcess process;process.setProgram(args.takeFirst());process.setArguments(args);if(!process.startDetached()){error=process.errorString().toStdString();return false;}return true;}
}
