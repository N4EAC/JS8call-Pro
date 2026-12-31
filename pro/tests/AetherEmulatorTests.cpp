// SPDX-License-Identifier: GPL-3.0-or-later
#include "tci_emulator/Server.h"
#include "tci/TciClient.h"
#include "engine/RadioEngine.h"
#include <chrono>
#include <iostream>
#include <thread>
#include <string>
#include <filesystem>
#include <fstream>

using namespace js8pro;
using namespace aether_test;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class F>void until(F condition,const char* why){
    const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!condition()&&std::chrono::steady_clock::now()<limit)std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(condition(),why);
}
std::vector<float> tone(std::size_t count,double hz=1824){
    std::vector<float> result(count);
    for(std::size_t i=0;i<count;++i)result[i]=.7943282347*std::sin(2*3.14159265358979323846*hz*i/48000.);
    return result;
}
void modelContract(){
    const auto source=tone(48000*3);
    Playback reference;
    for(std::size_t at=0;at<source.size();at+=1024)reference.accept(wsjtReply(std::span(source).subspan(at,std::min<std::size_t>(1024,source.size()-at))));
    require(reference.sourceFrames==source.size()&&reference.samples.size()==source.size()/2,"Independent WSJT layout lost duration");
    const auto snr=toneSnr(reference.samples,1824);
    require(snr>75&&reference.clips==0,"Reference tone is not clean in emulator");
    require(reference.ignoredBytes==source.size()*8,"Reference unused payload compatibility was not exercised");

    // Negative control: deliberately reorder native packets. 1824Hz is NOT an
    // integral number of cycles per 128-sample packet, unlike a 1500Hz tone.
    auto packets=reference.datagrams;
    for(std::size_t i=8;i+4<packets.size();i+=16)std::swap(packets[i],packets[i+3]);
    std::vector<std::int16_t> reordered;
    for(const auto& packet:packets)reordered.insert(reordered.end(),packet.samples.begin(),packet.samples.end());
    const auto damaged=toneSnr(reordered,1824);
    require(damaged<20,"Playback detector missed native packet-order corruption");

    // Reproduce the float mono ambiguity without assuming Pro's wire framing.
    std::vector<std::uint8_t> silence(64+1024*4,0);
    word(silence,1,48000);word(silence,2,3);word(silence,5,1024);word(silence,6,2);word(silence,7,1);
    Playback ambiguous;ambiguous.accept(silence);
    require(ambiguous.sourceFrames==512,"Reference channel inference was not reproduced");
    Playback paired;paired.accept(wsjtReply(std::vector<float>(1024,0)));
    require(paired.sourceFrames==1024,"Reference stereo silence lost duration");
    std::cout<<"Model controls: reference SNR="<<snr<<" dB, reordered SNR="<<damaged<<" dB; float-mono silence 1024->"<<ambiguous.sourceFrames<<" frames, reference silence="<<paired.sourceFrames<<std::endl;
}
void silenceContract(){
    Server server;TciClient client;client.connect(server.endpoint(),0);client.startAudio();
    client.setPtt(true,true);client.startTransmitAudio();
    const std::vector<float> silence(48000,0);
    client.writeTransmitAudio(std::span(silence).first(24000));
    client.writeTransmitAudio(std::span(silence).subspan(24000));
    client.drainTransmitAudio();client.setPtt(false,true);
    const auto result=server.snapshot();
    require(result.error.empty(),"Emulator rejected Pro silence");
    require(result.playback.sourceFrames==result.replies*1024,"Pro's reply duration collapsed in Aether-compatible interpretation");
    require(result.playback.samples.size()==result.replies*512,"Pro silence native playback rate is wrong");
    std::cout<<"Pro silence: "<<result.replies<<" replies, "<<result.playback.sourceFrames<<" source frames, full clock duration preserved\n";
}
void tuneContract(){
    Server server;RadioEngine engine;EngineConfiguration cfg;
    cfg.station.settings={"N0CALL","EM73",{}, {}};cfg.station.offsetHz=1824;
    cfg.rig.model=tciRigModel;cfg.rig.device=server.endpoint();cfg.rig.ptt=PttMethod::Cat;cfg.rig.tciAudio=true;
    cfg.audio.tciInput=cfg.audio.tciOutput=true;cfg.audio.tuneAttenuationDb=-2;
    engine.configure(cfg);require(engine.connectRig(cfg.rig).ok,"Emulated rig rejected engine connection");
    until([&]{return engine.rigState().connected;},"Engine did not connect to emulator");
    require(engine.execute({Operation::EnableTransmitter,1}).ok,"Emulator TX arm failed");
    require(engine.execute({Operation::Tune,1}).ok,"Emulator TUNE rejected");
    until([&]{const auto r=server.snapshot();const auto& p=r.playback.samples;const auto first=std::find_if(p.begin(),p.end(),[](auto v){return std::abs(int(v))>100;});return first!=p.end()&&p.end()-first>=72000;},"Emulator TUNE did not reach three seconds of active native PCM");
    require(engine.execute({Operation::Halt}).ok,"Emulator HALT rejected");
    until([&]{return !engine.rigState().ptt;},"Emulator did not release PTT");
    engine.stop();
    const auto result=server.snapshot();require(result.error.empty(),"Emulator rejected TUNE payload");
    const auto& pcm=result.playback.samples;
    const auto first=std::find_if(pcm.begin(),pcm.end(),[](auto v){return std::abs(int(v))>100;});
    const auto begin=std::size_t(first-pcm.begin());
    require(begin+60000<pcm.size(),"Insufficient active TUNE for playback fit");
    const auto snr=toneSnr(std::span(pcm).subspan(begin,60000),1824);
    require(snr>75&&result.playback.clips==0,"Real Pro TUNE is distorted in the independent playback model");
    require(!result.keyed,"Emulator stayed keyed after HALT");
    std::cout<<"Real RadioEngine TUNE -> emulator playback: "<<pcm.size()<<" native frames; SNR="<<snr<<" dB; clips="<<result.playback.clips<<"; mock PTT OFF\n";
}
void js8Contract(){
    const auto frames=encodeMessage({"N0CALL","EM73",{},{}},"K1ABC SNR +10",Speed::Turbo);
    std::vector<float> source;
    for(const auto& frame:frames){const auto wave=modulate(frame,Speed::Turbo,1824,-2);source.insert(source.end(),wave.begin(),wave.end());}
    Server server;TciClient client;client.connect(server.endpoint(),0);client.startAudio();client.setPtt(true,true);client.startTransmitAudio();
    for(std::size_t at=0;at<source.size();at+=480)client.writeTransmitAudio(std::span(source).subspan(at,std::min<std::size_t>(480,source.size()-at)));
    client.drainTransmitAudio();client.setPtt(false,true);
    const auto result=server.snapshot();
    require(result.error.empty()&&!result.keyed,"Emulator JS8 failed to finish/release");
    require(result.playback.sourceFrames==result.replies*1024,"JS8 reply changed duration after server interpretation");
    const auto& received=result.playback.inputMono;
    require(std::search(received.begin(),received.end(),source.begin(),source.end())!=received.end(),"Server interpretation changed JS8 phase/sample order or omitted source frames");
    require(result.playback.clips==0,"JS8 clips in native playback model");
    std::cout<<"JS8 -> emulator: "<<frames.size()<<" wire frames, "<<source.size()<<" exact source samples after channel interpretation, no clipping\n";
}
int main(int argc,char** argv){
    try{
        modelContract();
        if(argc>1&&std::string(argv[1])=="--model-only")return 0;
        if(argc>1&&std::string(argv[1])=="--tune-only"){tuneContract();return 0;}
        silenceContract();tuneContract();js8Contract();
    }catch(const std::exception& e){std::cerr<<"Aether-compatible emulator: "<<e.what()<<'\n';return 1;}
}
