// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace js8pro {
inline constexpr int receiveCharacterIntervalMs=180;
struct RevealLine {std::uint64_t id;std::string text;bool animate=true;};
class TextReveal {
    struct State {std::string text;std::size_t visible=0;};
    std::map<std::uint64_t,State> lines_;std::vector<std::uint64_t> order_;bool immediate_=false;
public:
    void immediate(bool value){immediate_=value;if(value)for(auto& [id,s]:lines_)s.visible=s.text.size();}
    void sync(const std::vector<RevealLine>& lines){
        std::set<std::uint64_t> retained;order_.clear();
        for(const auto& line:lines){
            auto& s=lines_[line.id];std::size_t prefix=0;
            while(prefix<s.text.size()&&prefix<line.text.size()&&s.text[prefix]==line.text[prefix])++prefix;
            while(prefix<line.text.size()&&prefix>0&&(static_cast<unsigned char>(line.text[prefix])&0xc0)==0x80)--prefix;
            s.visible=std::min(s.visible,prefix);s.text=line.text;
            if(immediate_||!line.animate)s.visible=s.text.size();
            retained.insert(line.id);order_.push_back(line.id);
        }
        std::erase_if(lines_,[&](const auto& item){return !retained.contains(item.first);});
    }
    bool advance(){
        for(const auto id:order_){auto& s=lines_.at(id);if(s.visible==s.text.size())continue;
            ++s.visible;while(s.visible<s.text.size()&&(static_cast<unsigned char>(s.text[s.visible])&0xc0)==0x80)++s.visible;
            return true;
        }return false;
    }
    std::string visible(std::uint64_t id)const{const auto i=lines_.find(id);return i==lines_.end()?std::string{}:i->second.text.substr(0,i->second.visible);}
};
}
