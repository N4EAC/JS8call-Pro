// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/OutputGain.h"
#include "engine/RadioEngine.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>
using namespace js8pro;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class F>void until(F condition,const char* why){const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(12);while(!condition()&&std::chrono::steady_clock::now()<limit)std::this_thread::sleep_for(std::chrono::milliseconds(5));require(condition(),why);}
struct State{std::mutex mutex;std::condition_variable ready;bool first=false,release=false;std::vector<float> peaks;};
class MockRig:public RigBackend{
    RigReading value_{14078000,0,"USB",true,false,true,false};
public:
    void open(const RigConfiguration&)override{}void close()noexcept override{}
    RigReading read()override{return value_;}void setDial(std::int64_t hz)override{value_.dialHz=hz;}
    void setMode(RigMode)override{}void setSplit(bool on,std::int64_t hz)override{value_.split=on;value_.txHz=hz;}void setPtt(bool on)override{value_.ptt=on;}
};
class Output:public TransmitAudio{
    std::shared_ptr<State> state_;
public:
    explicit Output(std::shared_ptr<State> state):state_(std::move(state)){}
    double latencySeconds()const override{return 0;}void start()override{}
    void write(std::span<const float> samples)override{
        std::unique_lock lock(state_->mutex);
        if(!state_->first){state_->first=true;state_->ready.notify_all();state_->ready.wait(lock,[&]{return state_->release;});}
        if(state_->peaks.size()<8){float peak=0;for(float s:samples)peak=std::max(peak,std::abs(s));state_->peaks.push_back(peak);}
    }
    void drain()override{}void abort()noexcept override{}
};
void live(bool tune){
    auto state=std::make_shared<State>();
    RadioEngine engine([]{return std::make_unique<MockRig>();},[state](const auto&){return std::make_unique<Output>(state);});
    EngineConfiguration cfg;cfg.station.settings={"N0CALL","EM73",{}, {}};cfg.station.speed=Speed::Turbo;
    cfg.rig.model=999;cfg.rig.ptt=PttMethod::Cat;cfg.rig.leadMs=cfg.rig.tailMs=0;cfg.rig.pollMs=100;
    cfg.audio.attenuationDb=cfg.audio.tuneAttenuationDb=-12;engine.configure(cfg);
    require(engine.connectRig(cfg.rig).ok,"mock rig rejected gain test");until([&]{return engine.rigState().connected;},"mock gain rig did not connect");
    require(engine.execute({Operation::EnableTransmitter,1}).ok,"mock gain output did not arm");
    require(engine.execute(tune?Command{Operation::Tune,1}:Command{Operation::Send,0,"HELLO"}).ok,"mock gain message did not start");
    until([&]{std::lock_guard lock(state->mutex);return state->first;},"mock output received no samples");
    if(tune)cfg.audio.tuneGainDb=-12;else cfg.audio.txGainDb=-12;
    engine.configure(cfg);
    {std::lock_guard lock(state->mutex);state->release=true;}state->ready.notify_all();
    until([&]{std::lock_guard lock(state->mutex);return state->peaks.size()>=6;},"live output stalled after gain change");
    engine.halt();until([&]{return !engine.rigState().ptt;},"mock PTT did not release after gain test");
    std::lock_guard lock(state->mutex);
    require(state->peaks[0]>.24f&&state->peaks[0]<.253f,"queued base output level changed unexpectedly");
    require(state->peaks[3]>.060f&&state->peaks[3]<.064f,"gain knob failed to change an active waveform");
    std::cout<<(tune?"TUNE":"JS8")<<" live gain: peak "<<state->peaks[0]<<" -> "<<state->peaks[3]<<"; mock PTT OFF\n";
}
}
int main(){try{
    require(effectiveOutputDb(-12,0)==-12&&effectiveOutputDb(-12,6)==-6&&effectiveOutputDb(-12,-6)==-18&&effectiveOutputDb(-12,24)==0&&effectiveOutputDb(-60,-24)==-60,"relative trim/full-scale bounds changed saved base levels");
    OutputGain gain;std::vector<float> source(480,.5f),out(480);
    gain.apply(source,out);require(source==out,"unchanged gain is not bit-exact");
    gain.targetDb(-12);gain.apply(source,out);
    for(unsigned i=1;i<240;++i)require(out[i]<=out[i-1]&&out[i]>=0,"gain ramp is not monotonic");
    require(std::abs(out[239]-.5f*std::pow(10.f,-12/20.f))<1e-6f&&out[239]==out.back(),"gain did not settle in 5ms");
    gain.targetDb(0);gain.apply(source,out);require(out.back()==.5f,"gain reset altered unity output");
    live(true);live(false);
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
