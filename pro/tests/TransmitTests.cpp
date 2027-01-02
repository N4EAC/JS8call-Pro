// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/RadioEngine.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>
using namespace js8pro;
namespace {
void require(bool ok,const char* message) { if(!ok) { std::cerr<<message<<'\n'; std::exit(1); } }
template<class F> void until(F condition,const char* message) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
    while(!condition()&&std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(condition(),message);
}
struct Trace {
    std::mutex mutex;
    std::vector<std::string> events;
    bool ptt=false, failKey=false, failWrite=false, haltDuringWrite=false,softwareOnly=false;
    std::atomic<bool> failRelease{false},failReleaseOnWrite{false};
    std::atomic<bool> writing{false}, allowWrite{false};
    std::atomic<std::int64_t> dial{14078000};
    void add(std::string event) { std::lock_guard l(mutex); events.push_back(std::move(event)); }
};
class TestRig final : public RigBackend {
    std::shared_ptr<Trace> t_;
public:
    explicit TestRig(std::shared_ptr<Trace> t):t_(std::move(t)) {}
    void open(const RigConfiguration&) override { t_->add("connect"); }
    void close() noexcept override { t_->add("disconnect"); }
    RigReading read() override { std::lock_guard l(t_->mutex); return {t_->dial.load(),0,"USB",true,t_->ptt,true,false}; }
    void setDial(std::int64_t hz) override {std::lock_guard lock(t_->mutex);require(!t_->ptt,"CAT changed frequency while PTT remained keyed");t_->dial=hz;t_->events.push_back("dial:"+std::to_string(hz));}
    void setMode(RigMode) override {}
    void setSplit(bool,std::int64_t) override {}
    void setPtt(bool on) override {
        std::lock_guard l(t_->mutex); t_->events.push_back(on ? "ptt:on" : "ptt:off");if(!on&&t_->failRelease)throw std::runtime_error("injected release failure");t_->ptt=on;
        if(on&&t_->failKey) throw std::runtime_error("injected PTT failure");
    }
};
class TestAudio final : public TransmitAudio {
    std::shared_ptr<Trace> t_;
    bool first_=true;
public:
    explicit TestAudio(std::shared_ptr<Trace> t):t_(std::move(t)) { t_->add("audio:open"); }
    ~TestAudio() override { t_->add("audio:close"); }
    double latencySeconds() const override { return 0; }
    void start() override { std::lock_guard l(t_->mutex); require(t_->softwareOnly||t_->ptt,"Audio started before PTT acknowledgement"); t_->events.push_back("audio:start"); }
    void write(std::span<const float> samples) override {
        if(first_) {
            first_=false; t_->add("audio:write"); t_->writing=true;if(t_->failReleaseOnWrite)t_->failRelease=true;
            require(samples.size()<=480&&!samples.empty(),"Invalid PCM output block");
            if(t_->haltDuringWrite) until([&] { return t_->allowWrite.load(); },"Halt test did not release audio");
            if(t_->failWrite) throw std::runtime_error("injected audio underrun");
        }
    }
    void drain() override { t_->add("audio:drained"); }
    void abort() noexcept override { t_->add("audio:abort"); }
};
void checkLifecycle(const std::vector<EngineEvent>& events,bool expected,bool requireOff=true){
    bool ptt=false,open=false,ended=false,finalOff=false;int starts=0,ends=0;std::int64_t startUtc=0;
    for(const auto& event:events){
        if(const auto* p=std::get_if<PttEvent>(&event)){ptt=p->on;if(ended&&!ptt)finalOff=true;}
        if(const auto* e=std::get_if<TransmitLifecycleEvent>(&event)){if(e->start){require(ptt&&!open&&!ended,"TX.START did not follow keyed PTT or repeated between frames");open=true;++starts;startUtc=e->utcMs;}else{require(open&&e->utcMs>=startUtc,"TX.END missing its START or used an earlier timestamp");open=false;ended=true;++ends;}}
        if(const auto* frame=std::get_if<TransmitEvent>(&event))if(frame->state=="Transmitting")require(open&&ptt,"TX.FRAME arrived outside keyed message lifecycle");
    }
    require(starts==(expected?1:0)&&ends==starts&&!open,"TX lifecycle did not contain exactly one complete pair");if(expected&&requireOff)require(finalOff,"Final PTT OFF did not follow TX.END");
}
void run(bool failKey,bool failWrite,bool halt,bool message=false) {
    auto t=std::make_shared<Trace>(); t->failKey=failKey; t->failWrite=failWrite; t->haltDuringWrite=halt;
    RadioEngine engine([t] { return std::make_unique<TestRig>(t); },[t](const auto&) { return std::make_unique<TestAudio>(t); });
    EngineConfiguration cfg; cfg.rig.model=999; cfg.rig.ptt=PttMethod::Cat; cfg.rig.leadMs=20; cfg.rig.tailMs=0; cfg.rig.pollMs=100;
    cfg.station.settings={"K1ABC","EM73",{}, {}};cfg.station.speed=Speed::Turbo;engine.configure(cfg); require(engine.connectRig(cfg.rig).ok,"TX rig connection request failed");
    until([&] { return engine.rigState().connected; },"TX rig did not connect");
    require(engine.execute({Operation::EnableTransmitter,1}).ok,"TX did not enable");
    require(engine.execute(message?Command{Operation::Send,0,"CQ"}:Command{Operation::Tune,1}).ok,"TX did not queue");if(!message)require(engine.status().tuning,"Queued TUNE state was not visible immediately");
    if(halt) {
        until([&] { return t->writing.load(); },"TUNE never reached output");
        engine.halt(); t->allowWrite=true;
        until([&] { std::lock_guard l(t->mutex); return !t->ptt; },"Halt left PTT active");
    } else until([&] { return engine.status().framesRemaining==0; },"TX did not finish");
    until([&] { return !engine.rigState().transmitActive; },"TX session did not release");
    {
        std::lock_guard l(t->mutex);
        require(!t->ptt,"Output completion left radio keyed");
        const auto key=std::find(t->events.begin(),t->events.end(),"ptt:on");
        require(key!=t->events.end(),"TX never attempted PTT");
        const auto off=std::find(key,t->events.end(),"ptt:off");
        require(off!=t->events.end(),"TX never released PTT");
        const auto start=std::find(key,t->events.end(),"audio:start");
        if(failKey) require(start==t->events.end(),"PTT failure was followed by audio");
        else {
            require(start!=t->events.end()&&start<off,"PTT/audio ordering is invalid");
            const auto stopped=std::find(start,t->events.end(),(failWrite||halt) ? "audio:abort" : "audio:drained");
            require(stopped!=t->events.end()&&stopped<off,"PTT was released before audio stopped");
        }
    }
    if(failKey||failWrite) require(!engine.status().armed,"TX fault did not disarm transmitter");
    if(!failKey&&!failWrite&&!halt)require(engine.status().armed,"Successful CQ/TUNE unexpectedly disarmed TX");
    if(failWrite)require(!engine.status().transmitError.empty(),"Output fault reason did not survive cleanup");
    const auto events=engine.poll();
    if(!failKey&&!failWrite){bool preview=false;for(const auto& e:events)if(const auto* f=std::get_if<SpectrumFrame>(&e))preview|=f->transmitted&&!f->db.empty();require(preview||halt,"TX did not publish a local audio spectrum");}
    checkLifecycle(events,message&&!failKey);engine.stop();
}
}
int main() {
    run(false,false,false); run(true,false,false); run(false,true,false); run(false,false,true);run(false,false,false,true);run(true,false,false,true);run(false,true,false,true);run(false,false,true,true);
    {
        auto trace=std::make_shared<Trace>();RadioEngine engine([trace]{return std::make_unique<TestRig>(trace);},[trace](const auto&){return std::make_unique<TestAudio>(trace);});
        EngineConfiguration cfg;cfg.station.settings={"K1ABC","EM73",{}, {}};cfg.station.speed=Speed::Turbo;cfg.rig.model=999;cfg.rig.ptt=PttMethod::Cat;cfg.rig.leadMs=20;cfg.rig.tailMs=0;engine.configure(cfg);engine.connectRig(cfg.rig);
        until([&]{return engine.rigState().connected;},"Prepared-message rig did not connect");
        MessagingSettings prefs;prefs.autoReply=false;engine.configureMessaging(prefs);require(engine.queueMessage("W9XYZ SNR -12").ok,"External message did not queue");
        std::string text;until([&]{for(const auto& e:engine.poll())if(const auto* p=std::get_if<PreparedMessageEvent>(&e))text=p->text;return !text.empty();},"AUTO-off message did not reach the draft event");
        {std::lock_guard lock(trace->mutex);require(!trace->ptt&&engine.status().framesRemaining==0,"Preparing a draft keyed the radio");}
        cfg.station.draft=text;engine.configure(cfg);require(engine.execute({Operation::EnableTransmitter,1}).ok&&engine.execute({Operation::Send,0,text}).ok,"Manual send of a prepared message failed");
        until([&]{return engine.status().framesRemaining==0;},"Prepared message did not complete after explicit Send");const auto events=engine.poll();checkLifecycle(events,true);bool sent=false,recipient=false;for(const auto& e:events)if(const auto* tx=std::get_if<TransmitEvent>(&e)){sent|=tx->state=="Sent";if(tx->state=="Transmitting"){require(tx->recipient=="W9XYZ","Started frame lost its encoder-supplied recipient");recipient=true;}if(tx->state=="Sent")require(tx->recipient=="W9XYZ","Completion lost the encoded recipient");}require(sent&&recipient,"Prepared message had no completion/recipient event");engine.stop();
    }
    {
        auto trace=std::make_shared<Trace>();RadioEngine engine([trace]{return std::make_unique<TestRig>(trace);},[trace](const auto&){return std::make_unique<TestAudio>(trace);});
        EngineConfiguration cfg;cfg.station.settings={"K1ABC","EM73",{}, {}};cfg.station.speed=Speed::Normal;cfg.station.offsetHz=1500;cfg.rig.model=999;cfg.rig.ptt=PttMethod::Cat;engine.configure(cfg);engine.connectRig(cfg.rig);
        until([&]{return engine.rigState().connected;},"Heartbeat preparation rig did not connect");
        MessagingSettings prefs;prefs.autoReply=true;engine.configureMessaging(prefs);require(engine.queueHeartbeat().ok,"Immediate heartbeat did not queue");
        std::string text;until([&]{for(const auto& e:engine.poll())if(const auto* p=std::get_if<PreparedMessageEvent>(&e))text=p->text;return !text.empty();},"Unarmed heartbeat never reached the composer event");
        require(text=="K1ABC: HEARTBEAT EM73"&&!engine.status().armed&&!engine.status().framesRemaining,"Preparing heartbeat armed or transmitted without approval");
        cfg.station.draft=text;engine.configure(cfg);require(engine.execute({Operation::EnableTransmitter,1}).ok&&engine.execute({Operation::Send,0,text}).ok,"Prepared heartbeat Send failed");
        bool queued=false;for(const auto& e:engine.poll())if(const auto* tx=std::get_if<TransmitEvent>(&e))if(tx->state=="Queued"){queued=true;require(tx->offsetHz>=500&&tx->offsetHz<=1000&&tx->automatic,"Prepared HB lost its heartbeat offset or delivery identity");}
        require(queued,"Prepared heartbeat did not reach the transmitter");engine.halt();engine.stop();
    }
    for(int scenario=0;scenario<3;++scenario){
        auto trace=std::make_shared<Trace>();trace->haltDuringWrite=true;RadioEngine engine([trace]{return std::make_unique<TestRig>(trace);},[trace](const auto&){return std::make_unique<TestAudio>(trace);});EngineConfiguration cfg;cfg.station.settings={"K1ABC","EM73",{}, {}};cfg.station.speed=Speed::Turbo;cfg.rig.model=999;cfg.rig.ptt=PttMethod::Cat;cfg.rig.leadMs=20;cfg.rig.tailMs=0;cfg.rig.holdPtt=true;engine.configure(cfg);engine.connectRig(cfg.rig);until([&]{return engine.rigState().connected;},"Held-PTT rig did not connect");const std::string original=scenario==2?"W9XYZ MSG TEST MESSAGE":"HELLO THIS IS A MESSAGE";require(engine.execute({Operation::EnableTransmitter,1}).ok&&engine.execute({Operation::Send,0,original}).ok,"Held/typeahead TX did not queue");until([&]{return trace->writing.load();},"Held/typeahead TX did not reach first frame");std::string finalText=original;
        if(scenario==0){require(engine.typeaheadAllowed(),"Free-text typeahead unavailable before future frame");require(!engine.appendTypeahead("CHANGED PREFIX").ok,"Typeahead modified the prepared/sent prefix");finalText+=" WITH TYPEAHEAD";require(engine.appendTypeahead(finalText).ok,"Valid appended typeahead rejected");finalText=original+" WITH EDITED TEXT";require(engine.appendTypeahead(finalText).ok,"Editing unsent suffix was rejected");require(engine.appendTypeahead(finalText+" TEMPORARY").ok&&engine.appendTypeahead(finalText).ok,"Deleting an unsent suffix was rejected");require(engine.retargetTransmit(14078100,1600).ok,"Between-frame QSY was rejected");}
        if(scenario==2)require(!engine.typeaheadAllowed()&&!engine.appendTypeahead(original+" CHANGED").ok,"Checksummed MSG allowed typeahead");
        trace->allowWrite=true;
        if(scenario==1){until([&]{std::lock_guard lock(trace->mutex);return std::find(trace->events.begin(),trace->events.end(),"audio:drained")!=trace->events.end();},"First held frame did not drain");require(engine.rigState().ptt,"PTT was dropped between held frames");engine.halt();}
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(40);while((engine.status().framesRemaining||engine.rigState().ptt||engine.rigState().transmitActive)&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(10));if(engine.status().framesRemaining||engine.rigState().ptt)std::cerr<<"scenario="<<scenario<<" engine="<<engine.status().message<<" rig="<<engine.rigState().message<<"\n";require(!engine.status().framesRemaining&&!engine.rigState().ptt,"Held/typeahead transmission did not release PTT");
        const auto timeline=engine.poll();checkLifecycle(timeline,true);
        if(scenario==0){const auto expected=encodeMessage(cfg.station.settings,finalText,cfg.station.speed);std::vector<TransmitEvent> printed;bool complete=false,retuned=false;for(const auto& event:timeline){if(const auto* tx=std::get_if<TransmitEvent>(&event)){if(tx->state=="Transmitting")printed.push_back(*tx);if(tx->state=="Sent")complete=tx->sourceText==finalText;}if(const auto* qsy=std::get_if<RetuneEvent>(&event))retuned=qsy->dialHz==14078100&&qsy->offsetHz==1600;}require(complete&&retuned&&printed.size()==expected.size(),"Typeahead/QSY lost message completion or frames");for(std::size_t n=0;n<expected.size();++n)require(printed[n].tones==expected[n].tones,"Typeahead changed a reserved frame or tone array");require(printed.front().offsetHz==1500&&printed.back().offsetHz==1600,"Queued QSY altered the current frame instead of future frames");}
        {std::lock_guard lock(trace->mutex);const auto first=std::find(trace->events.begin(),trace->events.end(),"ptt:on");const auto keys=std::count(first,trace->events.end(),"ptt:on");require(keys==(scenario==0?2:1),"Held PTT cycled unexpectedly or QSY failed to release/rekey");}engine.stop();
    }
    {
        auto trace=std::make_shared<Trace>();trace->softwareOnly=true;RadioEngine engine({},[trace](const auto&){return std::make_unique<TestAudio>(trace);});EngineConfiguration cfg;cfg.station.settings={"K1ABC","EM73",{}, {}};cfg.station.speed=Speed::Turbo;engine.configure(cfg);require(engine.execute({Operation::EnableTransmitter,1}).ok&&engine.execute({Operation::Send,0,"CQ"}).ok,"VOX message did not queue");until([&]{return !engine.status().framesRemaining;},"VOX message did not complete");checkLifecycle(engine.poll(),true);require(!engine.rigState().ptt,"Software-only VOX invented physical CAT PTT");engine.stop();
    }
    {
        auto trace=std::make_shared<Trace>();RadioEngine engine([trace]{return std::make_unique<TestRig>(trace);},[trace](const auto&){trace->writing=true;until([&]{return trace->allowWrite.load();},"Pre-key cancellation did not release factory");return std::make_unique<TestAudio>(trace);});EngineConfiguration cfg;cfg.station.settings={"K1ABC","EM73",{}, {}};cfg.station.speed=Speed::Turbo;cfg.rig.model=999;cfg.rig.ptt=PttMethod::Cat;engine.configure(cfg);engine.connectRig(cfg.rig);until([&]{return engine.rigState().connected;},"Pre-key rig did not connect");require(engine.execute({Operation::EnableTransmitter,1}).ok&&engine.execute({Operation::Send,0,"CQ"}).ok,"Pre-key message did not queue");until([&]{return trace->writing.load();},"Pre-key factory did not begin");engine.halt();trace->allowWrite=true;until([&]{return engine.transmitReady().ok;},"Pre-key cancellation did not finish");checkLifecycle(engine.poll(),false);{std::lock_guard lock(trace->mutex);require(std::find(trace->events.begin(),trace->events.end(),"ptt:on")==trace->events.end(),"Cancelled pre-key message keyed PTT");}engine.stop();
    }
    {
        auto trace=std::make_shared<Trace>();trace->failReleaseOnWrite=true;RadioEngine engine([trace]{return std::make_unique<TestRig>(trace);},[trace](const auto&){return std::make_unique<TestAudio>(trace);});EngineConfiguration cfg;cfg.station.settings={"K1ABC","EM73",{}, {}};cfg.station.speed=Speed::Turbo;cfg.rig.model=999;cfg.rig.ptt=PttMethod::Cat;engine.configure(cfg);engine.connectRig(cfg.rig);until([&]{return engine.rigState().connected;},"Release-fault rig did not connect");require(engine.execute({Operation::EnableTransmitter,1}).ok&&engine.execute({Operation::Send,0,"CQ"}).ok,"Release-fault message did not queue");until([&]{return !engine.status().framesRemaining;},"Release-fault message did not terminate");const auto timeline=engine.poll();checkLifecycle(timeline,true,false);bool afterEnd=false;for(const auto& event:timeline){if(const auto* end=std::get_if<TransmitLifecycleEvent>(&event))afterEnd|=!end->start;if(const auto* ptt=std::get_if<PttEvent>(&event))if(afterEnd)require(ptt->on,"Failed release fabricated final PTT OFF");}require(engine.rigState().fault&&engine.rigState().ptt&&!engine.status().armed,"Failed release did not preserve keyed fault/disarm");trace->failRelease=false;trace->failReleaseOnWrite=false;engine.connectRig(cfg.rig);until([&]{return engine.rigState().connected&&!engine.rigState().fault&&!engine.rigState().ptt;},"Release-fault recovery did not confirm OFF");bool recovered=false;for(const auto& event:engine.poll())if(const auto* ptt=std::get_if<PttEvent>(&event))recovered|=!ptt->on;require(recovered,"Confirmed reconnect OFF was not published");engine.stop();
    }
    std::cout<<"Audio/PTT ordering, key failure, audio failure and Halt: PASS\n";
}
