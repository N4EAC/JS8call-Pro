// SPDX-License-Identifier: GPL-3.0-or-later
#include "rig/RigController.h"
#include "network/Api.h"
#include "core/Profiles.h"
#include "Message.hpp"
#include <QCoreApplication>
#include <boost/asio.hpp>
#include <atomic>
#include <thread>
#include <iostream>
#include <filesystem>
#include <fstream>
static_assert(QT_VERSION_MAJOR==6);
using namespace js8pro;namespace asio=boost::asio;using tcp=asio::ip::tcp;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void until(F fn){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!fn()){if(std::chrono::steady_clock::now()>end)throw std::runtime_error("Recovery timeout");std::this_thread::sleep_for(std::chrono::milliseconds(5));}}
struct Backend:RigBackend{std::shared_ptr<std::atomic<bool>> fail;RigReading value{14078000,0,"USB",true,false,true,false};explicit Backend(std::shared_ptr<std::atomic<bool>> f):fail(f){}void open(const RigConfiguration&)override{}void close()noexcept override{}RigReading read()override{if(*fail)throw std::runtime_error("Injected CAT read failure");return value;}void setDial(std::int64_t hz)override{value.dialHz=hz;}void setMode(RigMode)override{}void setSplit(bool s,std::int64_t hz)override{value.split=s;value.txHz=hz;}void setPtt(bool v)override{value.ptt=v;}};
int main(int argc,char** argv){try{QCoreApplication app(argc,argv);auto fail=std::make_shared<std::atomic<bool>>(false);RigController rig([fail]{return std::make_unique<Backend>(fail);});RigConfiguration cfg;cfg.model=999;cfg.pollMs=100;cfg.leadMs=cfg.tailMs=0;cfg.ptt=PttMethod::Cat;
    const int seconds=argc==3&&std::string(argv[1])=="--soak-seconds"?std::stoi(argv[2]):0;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);int completed=0;
    asio::io_context io;tcp::acceptor port(io,{asio::ip::address_v4::loopback(),0});const auto number=port.local_endpoint().port();port.close();ApiService api;ApiSettings settings;settings.tcp=true;settings.acceptTcp=true;settings.tcpPort=number;
    for(int cycle=0;seconds?std::chrono::steady_clock::now()<deadline:cycle<20;++cycle){*fail=false;require(rig.connect(cfg).get().ok,"Reconnect failed");require(rig.state().connected&&!rig.state().fault&&!rig.state().ptt,"Reconnect restored unsafe/stale state");require(rig.setDial(14078000+cycle).get().ok,"Recovered CAT command failed");if(cycle%5==0){require(rig.beginTransmit(rig.transmitToken(),14078000+cycle,1500).result.ok&&rig.state().ptt,"Recovered rig failed mock PTT");require(rig.endTransmit().ok&&!rig.state().ptt,"Recovered rig left mock PTT on");}*fail=true;until([&]{return rig.state().fault;});require(!rig.beginTransmit(rig.transmitToken(),14078000+cycle,1500).result.ok,"Faulted rig accepted TX");*fail=false;require(rig.disconnect().get().ok,"Fault cleanup failed");
        api.configure(settings);{tcp::socket partial(io);partial.connect({asio::ip::address_v4::loopback(),number});asio::write(partial,asio::buffer("{\"type\":",8));}tcp::socket clean(io);clean.connect({asio::ip::address_v4::loopback(),number});const auto packet=Message("STATION.GET_CALLSIGN","",{{"_ID",cycle}}).toJson()+"\n";asio::write(clean,asio::buffer(packet.data(),packet.size()));std::vector<ApiRequest> requests;until([&]{auto incoming=api.poll();requests.insert(requests.end(),incoming.begin(),incoming.end());return !requests.empty();});require(requests.size()==1&&requests.front().type=="STATION.GET_CALLSIGN","Closed-client partial data contaminated a new connection");clean.close();auto off=settings;off.tcp=false;api.configure(off);++completed;if(seconds&&completed%100==0)std::cout<<"recovery cycles="<<completed<<std::endl;
    }
    std::cout<<completed<<" CAT fault/reconnect and API partial-client/rebind recovery cycles: PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
