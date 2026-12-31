// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "messaging/Store.h"
#include <map>
namespace js8pro {
struct OriginalSettings {
    std::string source,configuration,receiveText;
    std::map<std::string,std::string> values;
    std::vector<std::string> macros,warnings;
    std::vector<Activity> activity;
    std::vector<Contact> contacts;
};
struct ImportResult {int inbox=0,qsos=0,saved=0,calls=0;std::vector<std::string> warnings;std::string directory;};
std::vector<std::string> originalConfigurations(const std::string& ini);
OriginalSettings inspectOriginal(const std::string& ini,const std::string& configuration={});
std::vector<QsoEntry> readAdif(const std::string&,std::vector<std::string>& warnings);
ImportResult importOriginal(const OriginalSettings&,const std::string& historyDirectory,const std::string& newDirectory);
std::vector<Activity> importedActivity(const std::string& directory);
std::string importedReceiveText(const std::string& directory);
}
