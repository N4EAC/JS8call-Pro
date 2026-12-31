// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/RadioEngine.h"
#include "core/Appearance.h"
#include <iostream>
#include <cstdlib>
#include <thread>
#include <cmath>
#include <sndfile.h>
#include <filesystem>

using namespace js8pro;
namespace {
constexpr std::int64_t epoch=1700000000000LL;
void require(bool value, const char* message) { if(!value) { std::cerr<<message<<'\n';std::exit(1); } }
JS8::Event::Decoded decoded(const WireFrame& frame, int utc=0) {
    return {utc,-12,.2f,1500,frame.packed,frame.bits,1.0f,0};
}
}
int main(int argc,char** argv) {
    if(argc==3&&std::string(argv[2])=="--realtime"){
        RadioEngine engine;EngineConfiguration cfg;engine.configure(cfg);require(engine.replay(argv[1],true).ok,"Real-time replay did not start");const auto start=std::chrono::steady_clock::now();bool monitoring=false;double replayEnd=-1;int spectra=0,decodedCount=0;while(std::chrono::steady_clock::now()-start<std::chrono::seconds(45)){for(const auto& event:engine.poll()){if(std::holds_alternative<SpectrumFrame>(event))++spectra;if(std::holds_alternative<Activity>(event))++decodedCount;if(const auto* telemetry=std::get_if<DecodeTelemetry>(&event))std::cout<<"Replay decode at "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s: "<<telemetry->decoded<<std::endl;}monitoring|=engine.status().monitoring;if(monitoring&&!engine.status().monitoring&&replayEnd<0)replayEnd=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();if(replayEnd>=0&&decodedCount)break;std::this_thread::sleep_for(std::chrono::milliseconds(10));}engine.stop();const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();SF_INFO fileInfo{};auto* wave=sf_open(argv[1],SFM_READ,&fileInfo);require(wave,"Could not read replay duration");const auto duration=fileInfo.frames/double(fileInfo.samplerate);sf_close(wave);require(replayEnd>=duration-.25&&replayEnd<=duration+1,"Real-time replay accumulated pacing drift");std::cout<<"Real-time replay elapsed="<<elapsed<<" input-finished="<<replayEnd<<" spectra="<<spectra<<" decoded="<<decodedCount<<std::endl;require(decodedCount>0&&spectra>=140,"Real-time replay lost decoded activity or spectra");return 0;
    }
    require(argc==2,"Expected fixture path");
    for (const auto theme : {UiTheme::Light,UiTheme::Dark}) {
        const auto& p=palette(theme);
        require(contrast(p.text,p.field)>=7,"Theme field text contrast failed");
        require(contrast(p.text,p.surface)>=7,"Theme console text contrast failed");
        require(contrast(p.secondary,p.field)>=4.5,"Theme secondary text contrast failed");
        require(contrast(p.disabled,p.surface)>=4.5,"Theme disabled text contrast failed");
        require(contrast({255,255,255},p.primaryTop)>=4.5,"Primary button contrast failed");
        require(contrast({255,255,255},p.dangerTop)>=4.5,"Halt button contrast failed");
    }
    StationSettings station{"K1ABC","EM73","TEST STATION","READY"};
    {
        InputDsp dsp;std::vector<float> input(4800,.1f);
        auto samples=dsp.downsample(input,6);const auto gained=dsp.spectrum(samples);
        require(std::abs(gained.rmsDbfs-(-14))<.1&&!gained.clipped,"Input gain did not reach receive PCM and meter telemetry");
        input.assign(4800,.7f);samples=dsp.downsample(input,6);
        require(dsp.spectrum(samples).clipped,"Input overrange did not set the clip indicator");
        input.assign(4800,.1f);samples=dsp.downsample(input,0);
        require(!dsp.spectrum(samples).clipped,"Clip flag did not clear for the next input block");
        input.assign(1200,.1f);samples=dsp.convert12k(input,-6);
        require(std::abs(dsp.spectrum(samples).rmsDbfs-(-26))<.1,"12 kHz replay bypassed input gain");
    }
    require(validCallsign(station.callsign) && !validCallsign("INVALID"),"Upstream callsign validation failed");
    for(const auto& mode:modes)for(const auto& from:{"K1ABC","K1ABC/P"})for(const auto& to:{"N0CALL","N0CALL/P","EA/N0CALL"}){
        const auto frames=encodeMessage({from,"EM73",{},{}},std::string(to)+" MSG THIS MESSAGE PRESERVES  TWO SPACES",mode.speed);MessageEngine engine;std::optional<Activity> a;int slot=0;
        for(const auto& frame:frames){auto d=decoded(frame);d.mode=static_cast<int>(mode.speed);a=engine.accept(d,1700000000000LL+slot++*mode.periodSeconds*1000);}
        require(a&&a->complete&&a->checksumValid&&a->sequenceValid&&a->from==from&&a->to==to&&a->payload=="THIS MESSAGE PRESERVES  TWO SPACES","Compound sender/recipient or buffered whitespace/CRC reconstruction failed");
    }
    {
        auto frames=encodeMessage(station,"HELLO  BRAVE NEW WORLD",Speed::Normal);MessageEngine engine;std::optional<Activity> a;int slot=0;
        for(const auto& f:frames)a=engine.accept(decoded(f),1700000000000LL+slot++*15000);
        require(a&&a->from==station.callsign&&a->text.find("HELLO  BRAVE")!=std::string::npos,"Identified free text lost its callsign or spaces");
        frames=encodeMessage(station,"N0CALL MSG LONG MESSAGE WITH SEVERAL DATA FRAMES TO EXERCISE PACKET LOSS AND INVALID CRC",Speed::Normal);require(frames.size()>3,"Packet-loss fixture is too short");engine.clear();slot=0;
        for(std::size_t i=0;i<frames.size();++i){if(i!=2)a=engine.accept(decoded(frames[i]),1700000000000LL+i*15000);}
        require(a&&a->complete&&!a->sequenceValid&&!a->checksumValid,"Missing data frame was accepted as an intact message");
        engine.clear();const auto first=engine.accept(decoded(frames.front()),epoch,epoch+13640);require(first.has_value(),"Missing-frame fixture did not start");
        require(engine.expire(epoch+13640+22499,"……").empty(),"Missing frame was marked before 1.5 receive cycles");const auto expired=engine.expire(epoch+13640+22501,"……");require(expired.size()==1&&expired[0].messageId==first->messageId&&expired[0].missingFrame&&!expired[0].sequenceValid&&expired[0].frameText=="……","Missing-frame timeout/identity/indicator changed");require(engine.expire(epoch+60000,"……").empty(),"Missing-frame indicator repeated");
    }
    for(const auto& m:modes) {
        const std::string text="FORECAST FOR HOLLY SPRINGS 26-12-31 HPA HUMIDITY: 75 PERCENT HAVING A TCI TX AUDIO PROBLEM";
        const auto frames=encodeMessage(station,text,m.speed);
        MessageEngine messages;std::optional<Activity> activity;std::uint64_t id=0;
        const int drift=m.speed==Speed::Turbo?12:m.speed==Speed::Fast?7:4;
        const auto other=encodeMessage({"W9XYZ","EN50",{},{}},"HEARTBEAT EN50",m.speed);
        for(std::size_t i=0;i<frames.size();++i) {
            auto d=decoded(frames[i]);d.mode=int(m.speed);d.frequency=1500+i*drift;
            activity=messages.accept(d,epoch+i*m.periodSeconds*1000);
            require(activity.has_value(),"Drifting multi-frame message was discarded");
            if(!id)id=activity->messageId;
            require(activity->messageId==id,"Frequency drift split one message into separate transcript entries");
            for(const auto& frame:other){auto hb=decoded(frame);hb.mode=int(m.speed);hb.frequency=2500;messages.accept(hb,epoch+i*m.periodSeconds*1000);}
        }
        if(activity)std::cout<<"Drift "<<m.name<<": from="<<activity->from<<" complete="<<activity->complete<<" sequence="<<activity->sequenceValid<<" text="<<activity->text<<std::endl;
        require(activity&&activity->complete&&activity->sequenceValid&&activity->from==station.callsign&&activity->text.find(text)!=std::string::npos,"Drifting message lost sender, text or completion");
    }
    for(const auto& text:{"HEARTBEAT EM73","HB EM73","CQ CQ CQ EM73","CQ DX EM73","N0CALL HEARTBEAT SNR -12","N0CALL ACK"}) {
        const auto frames=encodeMessage(station,text,Speed::Normal);MessageEngine messages;std::optional<Activity> a;std::string reference;int slot=0;
        for(const auto& frame:frames){auto event=decoded(frame);reference+=unpackFrame(event).text;a=messages.accept(event,1700000000000LL+slot++*15000);}
        require(a&&a->complete&&oneLine(a->text)==oneLine(reference),"CQ/HB/ACK activity text differs from the upstream frame display");
        require(a->text.starts_with("K1ABC:"),"Band activity lost the sending callsign");
    }
    for (const auto& mode : modes) {
        const auto frames=encodeMessage(station,"CQ EM73",mode.speed);
        require(!frames.empty(),"Codec produced no CQ frames");
        const auto& frame=frames.front();
        for(const int tone:frame.tones) require(tone>=0&&tone<=7,"Modem returned an invalid tone");
        const auto audio=modulate(frame,mode.speed,1500,-12);
        std::vector<float> cycle(mode.periodSeconds*48000,0);
        const auto delay=startDelayMs(mode.speed)*48;
        require(delay+audio.size()<=cycle.size(),"Modulated audio exceeds its cycle");
        std::copy(audio.begin(),audio.end(),cycle.begin()+delay);
        InputDsp dsp;
        const auto samples=dsp.downsample(cycle);
        JS8::Decoder decoder; bool recovered=false;
        decoder.decode({samples,static_cast<int>(mode.speed)},[&](const JS8::Event::Variant& event) {
            if(const auto* result=std::get_if<JS8::Event::Decoded>(&event))
                if(result->data==frame.packed&&result->type==frame.bits) recovered=true;
        });
        require(recovered,"Synthesized JS8 waveform did not decode to its original frame");
        std::cout<<mode.name<<": PCM/codec/modem round trip passed\n";
    }
    {
        StationSettings identity{"N4EAC","FM18FW",{}, {}};
        const auto frames=encodeMessage(identity,"CQ FM18FW",Speed::Normal);
        MessageEngine messages; std::optional<Activity> last; std::uint64_t id=0; int slot=0;
        for (const auto& frame:frames) {
            last=messages.accept(decoded(frame,slot*15),1700000000000LL+slot*15000);
            require(last.has_value(),"CQ frame was discarded");
            if(!id) id=last->messageId;
            require(last->messageId==id,"One CQ message was split into separate transcript entries");
            ++slot;
        }
        require(last&&last->complete&&last->text.find("FM18FW")!=std::string::npos,"CQ grid was not assembled into its original message");
        std::cout<<"CQ transcript assembly: "<<last->text<<" ("<<frames.size()<<" frames, one message)\n";
    }
    for (const auto& identity : {std::string("K1ABC"),std::string("K1ABC/P")}) {
        station.callsign=identity;
        const auto frames=encodeMessage(station,"N0CALL MSG HELLO FROM PRO",Speed::Normal);
        MessageEngine messages; std::optional<Activity> last;
        int slot=0;
        for(const auto& frame:frames) {
            const auto event=decoded(frame,slot*15);
            last=messages.accept(event,slot++*15000);
            require(!messages.accept(event,(slot-1)*15000),"Duplicate frame was appended twice");
        }
        if(last) std::cout<<"Assembled: "<<last->text<<" from="<<last->from<<" to="<<last->to<<" valid="<<last->checksumValid<<'\n';
        require(last&&last->complete&&last->checksumValid,"Directed message did not complete with a valid checksum");
        require(last->from==identity&&last->to=="N0CALL"&&last->text.find("HELLO FROM PRO")!=std::string::npos,"Message assembly lost its sender, destination or body");
    }
    std::string bad="BROKEN XXX";
    {
        MessageEngine messages;
        auto event=decoded(encodeMessage(station,"CQ EM73",Speed::Normal).front());
        require(messages.accept(event,0).has_value(),"Initial frame was discarded");
        event.frequency+=200;
        require(messages.accept(event,0).has_value(),"Identical payloads at different frequencies were incorrectly merged");
        require(!messages.accept(event,0),"Duplicate at the same frequency was not suppressed");
    }
    require(!validateMessagePayload(" MSG",bad),"Invalid message CRC was accepted");
    RadioEngine engine; EngineConfiguration cfg; cfg.station.speed=Speed::Normal;const auto replayOutput=std::filesystem::temp_directory_path()/("pro-no-replay-save-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));cfg.audio.saveAudio=2;cfg.audio.recordingDirectory=replayOutput.string();engine.configure(cfg);
    require(!engine.status().armed&&!engine.status().monitoring,"Engine opened a device automatically");
    require(!engine.execute({Operation::Send,0,"TEST"}).ok,"Unarmed TX was accepted");
    require(engine.replay(argv[1],false).ok,"WAV replay failed to start");
    bool activity=false,spectrum=false;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(40);
    while(std::chrono::steady_clock::now()<deadline&&(!activity||!spectrum)) {
        for(auto& event:engine.poll()) {
            activity=activity||std::holds_alternative<Activity>(event);
            if(const auto* frame=std::get_if<SpectrumFrame>(&event)) {
                require(frame->db.size()==2049&&std::isfinite(frame->rmsDbfs),"Invalid spectrum telemetry"); spectrum=true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    engine.stop();
    require(!std::filesystem::exists(replayOutput),"Replay automatically created live audio recordings");
    const auto saved=std::filesystem::temp_directory_path()/("pro-receive-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".wav");require(engine.saveLastAudio(saved.string()).ok,"Receive audio export failed");SF_INFO info{};auto* wave=sf_open(saved.string().c_str(),SFM_READ,&info);require(wave&&info.samplerate==12000&&info.channels==1&&info.frames>12000,"Receive WAV is not usable 12 kHz mono PCM");sf_close(wave);std::filesystem::remove(saved);
    require(activity&&spectrum,"Real recorded audio did not produce both decoded activity and spectrum events");
    std::cout<<"Real-audio event pipeline and theme contrast: PASS\n";
}
