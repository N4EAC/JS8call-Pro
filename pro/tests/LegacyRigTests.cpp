// SPDX-License-Identifier: GPL-3.0-or-later
#include "rig/LegacyRigs.h"
#include "tci/TciClient.h"
#include <boost/asio.hpp>
#include <array>
#include <deque>
#include <cmath>
#include <atomic>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <thread>
using namespace js8pro;
namespace asio=boost::asio; using tcp=asio::ip::tcp;
namespace {
void require(bool ok,const char* text) { if(!ok) { std::cerr<<text<<'\n';std::exit(1); } }
class Commander {
    asio::io_context io;
    tcp::acceptor listener{io,{asio::ip::make_address("127.0.0.1"),0}};
    tcp::socket socket{io};
    std::array<char,4096> block;
    std::string input;
    std::deque<std::string> output;
    std::jthread thread;
    std::int64_t frequency=14078000,txFrequency=14078000;
    bool transmitting=false,split=false;
    std::string mode="USB";
    static std::string field(const std::string& p,const std::string& name) {
        const auto start=p.find("<"+name+":"); if(start==std::string::npos) return {};
        const auto colon=p.find(':',start),end=p.find('>',colon);
        return p.substr(end+1,std::stoul(p.substr(colon+1,end-colon-1)));
    }
    static std::int64_t hz(std::string text) { std::erase(text,','); return std::llround(std::stod(text)*1000); }
    void reply(const std::string& name,const std::string& value) {
        output.push_back("<"+name+":"+std::to_string(value.size())+">"+value); if(output.size()==1) write();
    }
    void write() { asio::async_write(socket,asio::buffer(output.front()),[this](auto error,std::size_t) { if(error)return;output.pop_front();if(!output.empty())write(); }); }
    void command(const std::string& name,const std::string& parameters) {
        const auto f=[](auto n) { std::ostringstream s;s<<std::fixed<<std::setprecision(3)<<n/1000.0;return s.str(); };
        if(name=="CmdGetFreq") reply("CmdFreq",f(frequency));
        else if(name=="CmdGetTXFreq") reply("CmdTXFreq",f(txFrequency));
        else if(name=="CmdSetFreq"||name=="CmdSetFreqMode") { frequency=hz(field(parameters,"xcvrfreq")); const auto m=field(parameters,"xcvrmode");if(!m.empty())mode=m; }
        else if(name=="CmdQSXSplit") { txFrequency=hz(field(parameters,"xcvrfreq"));split=true; }
        else if(name=="CmdSplit") split=false;
        else if(name=="CmdSendSplit") reply("CmdSplit",split ? "ON" : "OFF");
        else if(name=="CmdSendMode") reply("CmdMode",mode);
        else if(name=="CmdSetMode") mode=field(parameters,"1");
        else if(name=="CmdTX") transmitting=true;
        else if(name=="CmdRX") transmitting=false;
        else if(name=="CmdSendTx") reply("CmdTX",transmitting ? "ON" : "OFF");
    }
    void read() {
        socket.async_read_some(asio::buffer(block),[this](auto error,std::size_t size) {
            if(error)return;input.append(block.data(),size);
            while(input.starts_with("<command:")) {
                const auto end=input.find('>');if(end==std::string::npos)break;
                const auto nameLength=std::stoul(input.substr(9,end-9));
                const auto parameterStart=end+1+nameLength;
                if(input.size()<parameterStart+12)break;
                const auto parameterEnd=input.find('>',parameterStart);if(parameterEnd==std::string::npos)break;
                const auto length=std::stoul(input.substr(parameterStart+12,parameterEnd-parameterStart-12));
                if(input.size()<parameterEnd+1+length)break;
                command(input.substr(end+1,nameLength),input.substr(parameterEnd+1,length)); input.erase(0,parameterEnd+1+length);
            }
            read();
        });
    }
public:
    std::string endpoint() const { return "127.0.0.1:"+std::to_string(listener.local_endpoint().port()); }
    Commander() { listener.async_accept(socket,[this](auto e) { if(!e)read(); });thread=std::jthread([this]{io.run();}); }
    ~Commander() { io.stop();if(thread.joinable())thread.join(); }
};
}
int main() {
    initializeLegacyRigRuntime();
    struct RuntimeCleanup { ~RuntimeCleanup() { shutdownLegacyRigRuntime(); } } runtimeCleanup;
    Commander server;
    RigController rig([] { return makeRadioBackend(std::make_shared<TciClient>()); });
    RigConfiguration cfg;cfg.model=commanderRigModel;cfg.device=server.endpoint();cfg.ptt=PttMethod::Cat;cfg.pollMs=100;
    auto connected=rig.connect(cfg).get(); if(!connected.ok)std::cerr<<connected.message<<'\n';require(connected.ok,"Original Commander driver did not connect");
    require(rig.setDial(7078000).get().ok&&rig.state().dialHz==7078000,"Original Commander frequency readback failed");
    require(rig.beginTransmit(rig.transmitToken(),7078000,1500).result.ok,"Original Commander PTT failed");
    require(rig.state().ptt&&rig.endTransmit().ok&&!rig.state().ptt,"Original Commander PTT release failed");
    require(rig.disconnect().get().ok,"Original Commander disconnect failed");
    std::cout<<"Original JS8Call Commander protocol, frequency and PTT: PASS\n";
}
