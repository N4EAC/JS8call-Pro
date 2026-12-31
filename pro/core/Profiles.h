// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
namespace js8pro {
bool validProfileName(const std::string&);
class Profiles {
public:
    explicit Profiles(std::string directory):directory_(std::move(directory)){}
    std::vector<std::string> names() const;
    std::string path(const std::string& name={}) const;
    void clone(const std::string& source,const std::string& destination);
    void rename(const std::string& source,const std::string& destination,const std::string& active);
    void erase(const std::string& name,const std::string& active);
    void replace(const std::string& source,const std::string& destination,const std::string& active);
    void reset(const std::string& name,const std::string& active);
    void restore(const std::string& name,const std::string& active);
private:
    std::string directory_;
};
}
