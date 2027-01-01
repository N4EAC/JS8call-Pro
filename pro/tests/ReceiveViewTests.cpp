// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ReceiveView.h"
#include "core/TextReveal.h"
#include <cstdlib>
#include <iostream>
using namespace js8pro;
static void require(bool ok,const char* text){if(!ok){std::cerr<<text<<'\n';std::exit(1);}}
int main(){
    StationState station;station.settings.callsign="N4EAC/P";station.offsetHz=1500;
    Activity a;a.offsetHz=2300;a.to="N4EAC/P";
    require(receiveInView(a,station),"Full callsign traffic hidden off frequency");
    a.to="N4EAC";require(receiveInView(a,station),"Base callsign traffic hidden off frequency");
    for(const auto& recipient:{"K1ABC","@ALLCALL","@HB","N4EACX",""}){
        a.to=recipient;a.text="N4EAC/P mentioned in an unrelated conversation";
        require(!receiveInView(a,station),"Unrelated traffic leaked into main receive panel");
    }
    for(const auto& m:modes){a.speed=m.speed;a.offsetHz=1500+m.receiveThresholdHz;
        require(receiveInView(a,station),"Selected-channel partial decode hidden");
        ++a.offsetHz;require(!receiveInView(a,station),"Out-of-channel traffic accepted");
        a.offsetHz=1500-m.receiveThresholdHz;require(receiveInView(a,station),"Lower channel boundary hidden");
    }
    a.offsetHz=2300;station.offsetHz=2300;require(receiveInView(a,station),"Waterfall selection failed to reveal existing traffic");
    station.offsetHz=1500;require(!receiveInView(a,station),"Previous waterfall selection remained visible");
    a.transmitted=true;require(receiveInView(a,station),"Own live transmit echo hidden");
    a.transmitted=false;a.offsetHz=1500;a.dialHz=7078000;
    require(!receiveInView(a,station),"History from another band leaked through matching audio offset");
    a.dialHz=station.requestedDialHz-500;a.offsetHz=2000;require(receiveInView(a,station),"Same RF channel lost after dial/offset QSY");
    a.offsetHz=2300;a.dialHz=0;station.settings.callsign.clear();a.to.clear();require(!receiveInView(a,station),"Unset callsign matches empty recipient");

    TextReveal reveal;require(receiveCharacterIntervalMs==180,"Receive cadence changed");
    reveal.sync({{1,"HEL"},{2,"OTHER"}});require(reveal.visible(1).empty(),"Undecoded/display backlog shown immediately");
    require(reveal.advance()&&reveal.visible(1)=="H"&&reveal.visible(2).empty(),"Reveal did not begin in message order");
    reveal.sync({{1,"HELLO"},{2,"OTHER"}});require(reveal.visible(1)=="H","Partial update reset or rushed existing text");
    for(int i=0;i<4;++i)reveal.advance();require(reveal.visible(1)=="HELLO"&&reveal.visible(2).empty(),"Interleaved messages overtook first message");
    reveal.advance();require(reveal.visible(2)=="O","Next message did not progress");
    reveal.sync({{1,"HELLO!"},{2,"OTHER"},{3,"TX",false}});reveal.advance();
    require(reveal.visible(1)=="HELLO!"&&reveal.visible(2)=="O"&&reveal.visible(3)=="TX","Live extension or transmit echo is delayed incorrectly");
    reveal.sync({{4,"é中🙂"}});for(const auto& expected:{"é","é中","é中🙂"}){require(reveal.advance(),"UTF8 reveal stopped early");require(reveal.visible(4)==expected,"UTF8 character split into bytes");}
    require(!reveal.advance()&&reveal.visible(1).empty(),"Removed rows retained visible state");
    reveal.sync({{4,"é文"}});require(reveal.visible(4)=="é","Correction did not retain shared character prefix");reveal.advance();require(reveal.visible(4)=="é文","Corrected Unicode text failed to reveal");
    reveal.sync({{4,"é文"},{5,"HISTORY",false}});require(reveal.visible(5)=="HISTORY","Selected historical row needlessly retyped");
    std::cout<<"Receive channel/address filtering and ordered 180 ms Unicode reveal: PASS\n";
}
