// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Profiles.h"
#include <filesystem>
#include <algorithm>
#include <tuple>
#include <vector>
#include <stdexcept>
namespace js8pro {
struct UserRadio { std::string user,radio; };
inline std::filesystem::path userRadioPath(const std::filesystem::path& root,const UserRadio& p){
    if((!p.user.empty()&&!validProfileName(p.user))||(!p.radio.empty()&&!validProfileName(p.radio)))throw std::invalid_argument("Invalid user or radio name.");
    auto path=p.user.empty()?root:root/"users"/p.user;
    return p.radio.empty()?path:path/"rigs"/p.radio;
}
inline std::vector<UserRadio> userRadioProfiles(const std::filesystem::path& root){
    std::vector<UserRadio> out{{{}, {}}};
    const auto radios=[&](const std::filesystem::path& base,const std::string& user){if(std::filesystem::is_directory(base/"rigs"))for(const auto& e:std::filesystem::directory_iterator(base/"rigs"))if(e.is_directory()&&!e.is_symlink()&&validProfileName(e.path().filename().string()))out.push_back({user,e.path().filename().string()});};
    radios(root,{});if(std::filesystem::is_directory(root/"users"))for(const auto& e:std::filesystem::directory_iterator(root/"users"))if(e.is_directory()&&!e.is_symlink()&&validProfileName(e.path().filename().string())){out.push_back({e.path().filename().string(),{}});radios(e.path(),e.path().filename().string());}
    std::sort(out.begin()+1,out.end(),[](const auto& a,const auto& b){return std::tie(a.user,a.radio)<std::tie(b.user,b.radio);});return out;
}
}
