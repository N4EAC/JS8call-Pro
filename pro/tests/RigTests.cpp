// SPDX-License-Identifier: GPL-3.0-or-later
#include "rig/RigController.h"
#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>
using namespace js8pro;
namespace {
void require(bool ok,const char* message) { if(!ok) { std::cerr<<message<<'\n'; std::exit(1); } }
Result wait(std::future<Result> f) {
    require(f.wait_for(std::chrono::seconds(8))==std::future_status::ready,"Rig worker stalled"); return f.get();
}
struct FakeState {
    std::mutex mutex;
    std::condition_variable ready;
    RigReading reading{14078000,0,"USB",true,false,true,false};
    std::vector<std::string> log;
    bool failKey = false, failOff = false, holdKey = false, keyEntered = false, releaseKey = false, failRead = false, ignoreOff = false;
};
class FakeRig final : public RigBackend {
    std::shared_ptr<FakeState> state_;
public:
    explicit FakeRig(std::shared_ptr<FakeState> s) : state_(std::move(s)) {}
    void open(const RigConfiguration&) override { std::lock_guard l(state_->mutex); state_->log.push_back("open"); }
    void close() noexcept override { std::lock_guard l(state_->mutex); state_->log.push_back("close"); }
    RigReading read() override {
        std::lock_guard l(state_->mutex);
        if(state_->failRead) throw std::runtime_error("injected CAT read failure"); return state_->reading;
    }
    void setDial(std::int64_t hz) override { std::lock_guard l(state_->mutex); state_->log.push_back("dial:"+std::to_string(hz)); state_->reading.dialHz=hz; }
    void setMode(RigMode) override { std::lock_guard l(state_->mutex); state_->log.push_back("mode"); }
    void setSplit(bool on,std::int64_t hz) override {
        std::lock_guard l(state_->mutex); state_->log.push_back(on ? "split:on" : "split:off"); state_->reading.split=on; state_->reading.txHz=hz;
    }
    void setPtt(bool on) override {
        std::unique_lock l(state_->mutex);
        state_->log.push_back(on ? "ptt:on" : "ptt:off");
        if(!on && state_->failOff) throw std::runtime_error("injected OFF failure");
        if(on||!state_->ignoreOff) state_->reading.ptt=on;
        if(on) {
            state_->keyEntered=true; state_->ready.notify_all();
            if(state_->holdKey) state_->ready.wait(l,[&] { return state_->releaseKey; });
            if(state_->failKey) throw std::runtime_error("injected ON failure after keying");
        }
    }
};
std::unique_ptr<RigController> fake(std::shared_ptr<FakeState> s) {
    return std::make_unique<RigController>([s] { return std::make_unique<FakeRig>(s); });
}
RigConfiguration config() { RigConfiguration c; c.model=999; c.ptt=PttMethod::Cat; c.pollMs=100; return c; }
}
int main() {
    auto c=config(); c.ptt=PttMethod::Rts; c.pttDevice="CAT"; c.device="test"; c.handshake=3;
    require(!validateRigConfiguration(c).ok,"Shared RTS hardware handshake/PTT conflict accepted");
    c=config(); c.ptt=PttMethod::Dtr; c.pttDevice="CAT"; c.device="test"; c.dtr=2;
    require(!validateRigConfiguration(c).ok,"Forced DTR/PTT conflict accepted");
    c=config(); c.split=RigSplit::Emulated;
    auto data=std::make_shared<FakeState>(); auto rig=fake(data);
    require(wait(rig->connect(c)).ok,"Fake CAT connection failed");
    require(rig->state().frequencyKnown&&rig->state().dialHz==14078000,"CAT did not publish real readback");
    require(wait(rig->setDial(7078000)).ok&&rig->state().dialHz==7078000,"Dial request did not round trip through CAT");
    auto prepared=rig->beginTransmit(rig->transmitToken(),7078000,2200);
    require(prepared.result.ok&&prepared.audioOffsetHz==1700,"Fake It shift did not preserve RF frequency");
    require(rig->state().ptt,"PTT was not acknowledged");
    require(rig->endTransmit().ok,"PTT release / restore failed");
    {
        std::lock_guard l(data->mutex);
        require(!data->reading.ptt&&data->reading.dialHz==7078000,"RX frequency / PTT not restored");
        const auto key=std::find(data->log.begin(),data->log.end(),"ptt:on");
        const auto off=std::find(key,data->log.end(),"ptt:off");
        const auto restored=std::find(off,data->log.end(),"dial:7078000");
        require(key!=data->log.end()&&off!=data->log.end()&&restored!=data->log.end(),"RX was restored before PTT OFF");
    }
    const auto stale=rig->transmitToken(); rig->cancelTransmit();
    require(!rig->beginTransmit(stale,7078000,1500).result.ok,"Cancelled transmission was allowed to key");
    require(wait(rig->disconnect()).ok,"Disconnect failed");
    require(!rig->state().connected,"Disconnected radio still marked connected");

    // Cancellation while a PTT command is in flight must unkey before returning success to audio.
    data=std::make_shared<FakeState>(); rig=fake(data); c=config();
    require(wait(rig->connect(c)).ok,"Cancellation test setup failed");
    { std::lock_guard l(data->mutex); data->holdKey=true; }
    auto attempt=std::async(std::launch::async,[&] { return rig->beginTransmit(rig->transmitToken(),14078000,1500); });
    { std::unique_lock l(data->mutex); require(data->ready.wait_for(l,std::chrono::seconds(3),[&] { return data->keyEntered; }),"PTT did not enter backend"); }
    rig->cancelTransmit();
    { std::lock_guard l(data->mutex); data->releaseKey=true; } data->ready.notify_all();
    require(!attempt.get().result.ok,"Cancelled PTT command authorized audio");
    { std::lock_guard l(data->mutex); require(!data->reading.ptt,"Cancellation left PTT active"); }

    // Reject an external/manual transmission without changing the operator's PTT.
    data=std::make_shared<FakeState>(); rig=fake(data);
    require(wait(rig->connect(c)).ok,"External PTT test setup failed");
    { std::lock_guard l(data->mutex); data->reading.ptt=true; data->log.clear(); }
    require(!rig->beginTransmit(rig->transmitToken(),14078000,1500).result.ok,"External PTT was accepted as a new TX session");
    { std::lock_guard l(data->mutex); require(data->reading.ptt&&std::find(data->log.begin(),data->log.end(),"ptt:off")==data->log.end(),"Rejected TX altered external PTT"); }

    // A key command can fail after physically keying: always attempt OFF and inhibit TX.
    data=std::make_shared<FakeState>(); rig=fake(data);
    require(wait(rig->connect(c)).ok,"Failure test setup failed");
    { std::lock_guard l(data->mutex); data->failKey=true; }
    require(!rig->beginTransmit(rig->transmitToken(),14078000,1500).result.ok,"Failed PTT ON authorized audio");
    require(rig->state().fault&&!rig->state().connected,"PTT failure did not inhibit rig use");
    { std::lock_guard l(data->mutex); require(!data->reading.ptt,"PTT failure left radio keyed"); }

    data=std::make_shared<FakeState>(); rig=fake(data);
    require(wait(rig->connect(c)).ok,"OFF failure setup failed");
    require(rig->beginTransmit(rig->transmitToken(),14078000,1500).result.ok,"OFF failure key setup failed");
    { std::lock_guard l(data->mutex); data->failOff=true; }
    require(!rig->endTransmit().ok,"Failed PTT OFF reported success");
    require(rig->state().fault&&!rig->state().pttKnown,"Unconfirmed PTT release presented as confirmed");

    require(rig->state().transmitActive,"Failed release lost the conservative TX inhibition");
    require(!wait(rig->connect(c)).ok&&rig->state().transmitActive,"Failed reconnect cleared the PTT safety flag");
    { std::lock_guard l(data->mutex); data->failOff=false; data->ignoreOff=true; }
    require(!wait(rig->connect(c)).ok&&rig->state().transmitActive&&!rig->state().pttKnown,
        "Reconnect accepted a radio still reporting keyed after OFF");
    { std::lock_guard l(data->mutex); data->ignoreOff=false; data->reading.ptt=false; }
    require(wait(rig->connect(c)).ok,"Reconnect after failed PTT release failed");
    require(rig->state().connected&&!rig->state().fault&&rig->state().pttKnown&&!rig->state().ptt&&!rig->state().transmitActive,
        "Fresh RX acknowledgement left stale PTT / transmitActive state");
    require(rig->beginTransmit(rig->transmitToken(),14078000,1500).result.ok,"Stale internal TX flag blocked the next transmission");
    require(rig->endTransmit().ok&&!rig->state().transmitActive,"Reconnected TX did not release");

    // Explicit test PTT is bounded even if the settings dialog is left open.
    data=std::make_shared<FakeState>(); rig=fake(data);
    require(wait(rig->connect(c)).ok&&wait(rig->testPtt(true)).ok,"Test PTT failed");
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(rig->state().ptt&&std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(std::chrono::milliseconds(30));
    require(!rig->state().ptt,"Test PTT exceeded its watchdog");

    // Hardware knob changes are read rather than overwritten with the local target.
    { std::lock_guard l(data->mutex); data->reading.dialHz=10130000; }
    const auto pollDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(rig->state().dialHz!=10130000&&std::chrono::steady_clock::now()<pollDeadline) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    require(rig->state().dialHz==10130000,"External dial change did not reach telemetry");
    require(!rig->beginTransmit(rig->transmitToken(),14078000,1500).result.ok,"Queued TX ignored an external dial change");

    // Actual Hamlib driver, with its explicit in-process dummy (no serial/network/audio).
    RigController hamlib; RigConfiguration dummy; dummy.model=1; dummy.ptt=PttMethod::Cat; dummy.mode=RigMode::Usb;
    const auto connected=wait(hamlib.connect(dummy));
    if(!connected.ok) std::cerr<<connected.message<<'\n';
    require(connected.ok&&hamlib.state().simulated,"Hamlib dummy did not connect");
    require(wait(hamlib.setDial(14078000)).ok&&hamlib.state().dialHz==14078000,"Hamlib dummy frequency readback mismatch");
    require(hamlib.beginTransmit(hamlib.transmitToken(),14078000,1500).result.ok,"Hamlib CAT PTT failed");
    require(hamlib.state().ptt&&hamlib.endTransmit().ok&&!hamlib.state().ptt,"Hamlib PTT release failed");
    require(wait(hamlib.disconnect()).ok,"Hamlib disconnect failed");
    require(rigModels().size()>100,"Rig model catalog is incomplete");
    std::cout<<"CAT readback, split, PTT cancellation/failure/watchdog and Hamlib driver: PASS\n";
}
