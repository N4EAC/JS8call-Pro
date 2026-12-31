// SPDX-License-Identifier: GPL-3.0-or-later
// Regression for JS8Call-improved a4233d3: decoder must honor dictionary lengths.
#include "codec/upstream/jsc.h"
#include <QString>
#include <cstring>
#include <iostream>
#include <cstdlib>
namespace {void require(bool value,const char* text){if(!value){std::cerr<<text<<'\n';std::exit(1);}}}
int main(){
    int shortened=0;
    for(quint32 index=0;index<JSC::size;++index){
        const auto& entry=JSC::map[index];const auto length=std::strlen(entry.str);
        require(entry.size>=0&&std::size_t(entry.size)<=length,"Dictionary length exceeds the available text");
        if(std::size_t(entry.size)!=length)++shortened;
        const auto bits=JSC::codeword(index,false,4,7,9);
        require(JSC::decompress(bits)==QString::fromLatin1(entry.str,entry.size),"Decoded dictionary entry did not honor the mapped length");
    }
    require(shortened==2,"Dictionary mismatch inventory changed; review the length correction");
    for(const char* text:{"ROSIDS","@ALLCALL","ROSIDS @ALLCALL ROSIDS","HELLO  ROSIDS  WORLD"}){
        Codeword bits;for(const auto& part:JSC::compress(QString::fromLatin1(text)))bits+=part.first;
        require(JSC::decompress(bits)==QString::fromLatin1(text),"Dictionary round trip duplicated a shortened word suffix");
    }
    std::cout<<"262144 dictionary entries and shortened-word round trips: PASS\n";
}
