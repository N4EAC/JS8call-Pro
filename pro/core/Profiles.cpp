// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Profiles.h"
#include <filesystem>
#include <fstream>
#include <regex>
#include <algorithm>
#include <stdexcept>
#include <chrono>
namespace js8pro {
bool validProfileName(const std::string& name){return std::regex_match(name,std::regex("[A-Za-z0-9][A-Za-z0-9 ._()-]{0,63}"))&&name!="Default";}
std::string Profiles::path(const std::string& name) const{if(!name.empty()&&!validProfileName(name))throw std::invalid_argument("Configuration names must start with a letter/digit and contain at most 64 letters, digits, spaces or ._()-.");return (name.empty()?std::filesystem::path(directory_)/"settings.ini":std::filesystem::path(directory_)/"configurations"/name/"settings.ini").string();}
std::vector<std::string> Profiles::names() const{std::vector<std::string> out{std::string{}};const auto root=std::filesystem::path(directory_)/"configurations";if(std::filesystem::exists(root))for(const auto& e:std::filesystem::directory_iterator(root))if(e.is_directory()&&validProfileName(e.path().filename().string())&&std::filesystem::is_regular_file(e.path()/"settings.ini"))out.push_back(e.path().filename().string());std::sort(out.begin()+1,out.end());return out;}
void Profiles::clone(const std::string& source,const std::string& destination){if(destination.empty())throw std::invalid_argument("Choose a name for the new configuration.");const auto from=path(source),to=path(destination);if(std::filesystem::exists(to))throw std::runtime_error("Configuration already exists.");std::filesystem::create_directories(std::filesystem::path(to).parent_path());if(std::filesystem::exists(from))std::filesystem::copy_file(from,to);else std::ofstream(to).close();}
void Profiles::rename(const std::string& source,const std::string& destination,const std::string& active){if(source.empty()||source==active||destination.empty())throw std::invalid_argument("Switch away from this configuration before renaming it.");const auto from=std::filesystem::path(path(source)).parent_path(),to=std::filesystem::path(path(destination)).parent_path();if(std::filesystem::exists(to))throw std::runtime_error("Configuration already exists.");std::filesystem::rename(from,to);}
void Profiles::erase(const std::string& name,const std::string& active){if(name.empty()||name==active)throw std::invalid_argument("The active/default configuration cannot be deleted.");const auto file=std::filesystem::path(path(name));std::filesystem::remove(file);std::error_code error;std::filesystem::remove(file.parent_path(),error);}
namespace {
void publishProfile(const std::filesystem::path& target,const std::string& bytes){
    std::filesystem::create_directories(target.parent_path());const auto stage=target.string()+".stage";try{std::ofstream file(stage,std::ios::binary|std::ios::trunc);file<<bytes;file.close();if(!file)throw std::runtime_error("Cannot write configuration staging file.");std::filesystem::rename(stage,target);}catch(...){std::filesystem::remove(stage);throw;}
}
std::string readProfile(const std::filesystem::path& path){std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error("Configuration file is unavailable.");return {std::istreambuf_iterator<char>(in),{}};}
std::filesystem::path backupProfile(const std::filesystem::path& directory,const std::string& name,const std::filesystem::path& target){const auto folder=directory/"profile-backups"/(name.empty()?"Default":name);std::filesystem::create_directories(folder);const auto backup=folder/(std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+".ini");if(std::filesystem::exists(target))std::filesystem::copy_file(target,backup);return backup;}
}
void Profiles::replace(const std::string& source,const std::string& destination,const std::string& active){if(source==destination||destination==active)throw std::invalid_argument("Choose a different inactive destination configuration.");const auto bytes=readProfile(path(source));const auto to=path(destination);backupProfile(directory_,destination,to);publishProfile(to,bytes);}
void Profiles::reset(const std::string& name,const std::string& active){if(name==active)throw std::invalid_argument("Switch away from this configuration before resetting it.");const auto to=path(name);backupProfile(directory_,name,to);publishProfile(to,"");}
void Profiles::restore(const std::string& name,const std::string& active){if(name==active)throw std::invalid_argument("Switch away from this configuration before restoring it.");const auto folder=std::filesystem::path(directory_)/"profile-backups"/(name.empty()?"Default":name);std::filesystem::path latest;if(std::filesystem::exists(folder))for(const auto& file:std::filesystem::directory_iterator(folder))if(file.is_regular_file()&&file.path().extension()==".ini"&&(latest.empty()||file.path().filename()>latest.filename()))latest=file.path();if(latest.empty())throw std::runtime_error("No configuration backup is available.");const auto bytes=readProfile(latest);const auto target=path(name);backupProfile(directory_,name,target);publishProfile(target,bytes);}

}
