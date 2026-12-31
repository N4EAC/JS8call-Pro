// SPDX-License-Identifier: GPL-3.0-or-later
#include "rig/LegacyRigs.h"
#include "upstream/DXLabSuiteCommanderTransceiver.hpp"
#include "upstream/HRDTransceiver.hpp"
#include <functional>
#include <QCoreApplication>
namespace js8pro {
std::unique_ptr<RigBackend> makeHamlibBackend();
namespace {
template<class T> class Exposed final : public T {
public:
    using T::T;
    using T::do_start; using T::do_stop; using T::do_frequency; using T::do_tx_frequency;
    using T::do_mode; using T::do_ptt; using T::poll;
};
class LegacyRig final : public RigBackend {
    std::unique_ptr<TransceiverBase> object_;
    std::unique_ptr<RigBackend> serialPtt_;
    RigConfiguration cfg_;
    std::function<void()> start_,stop_,poll_;
    std::function<void(std::int64_t)> dial_;
    std::function<void(RigMode)> mode_;
    std::function<void(bool,std::int64_t)> split_;
    std::function<void(bool)> ptt_;
    static Transceiver::MODE mode(RigMode m) { return m==RigMode::Unchanged ? Transceiver::UNK : m==RigMode::Usb ? Transceiver::USB : Transceiver::DIG_U; }
    template<class T> void attach(std::unique_ptr<T> p) {
        auto* rig=p.get();
        start_=[rig] { rig->do_start(); }; stop_=[rig] { rig->do_stop(); }; poll_=[rig] { rig->poll(); };
        dial_=[this,rig](auto hz) { rig->do_frequency(hz,mode(cfg_.mode),true); };
        mode_=[rig](auto m) { if(m!=RigMode::Unchanged) rig->do_mode(mode(m)); };
        split_=[this,rig](bool on,auto hz) { rig->do_tx_frequency(on ? hz : 0,mode(cfg_.mode),true); };
        ptt_=[rig](bool on) { rig->do_ptt(on); };
        object_=std::move(p);
    }
public:
    ~LegacyRig() override { close(); }
    void open(const RigConfiguration& cfg) override {
        cfg_=cfg;
        const auto endpoint=QString::fromStdString(cfg.device);
        if(cfg.model==commanderRigModel) attach(std::make_unique<Exposed<DXLabSuiteCommanderTransceiver>>(nullptr,endpoint,true,0));
        else attach(std::make_unique<Exposed<HRDTransceiver>>(nullptr,endpoint,true,cfg.dataPtt ? TransceiverFactory::TX_audio_source_rear : TransceiverFactory::TX_audio_source_front,0));
        if(cfg.ptt==PttMethod::Dtr||cfg.ptt==PttMethod::Rts) {
            if(cfg.pttDevice.empty()||cfg.pttDevice=="CAT") throw std::runtime_error("A network rig requires a separate serial DTR/RTS PTT port.");
            auto serial=cfg; serial.model=0; serial.device=""; serial.split=RigSplit::None; serial.mode=RigMode::Unchanged;
            serialPtt_=makeHamlibBackend(); serialPtt_->open(serial);
        }
        start_();
    }
    void close() noexcept override {
        try { if(stop_&&object_) stop_(); } catch(...) {}
        if(serialPtt_) { serialPtt_->close(); serialPtt_.reset(); }
        object_.reset();
    }
    RigReading read() override {
        poll_(); const auto s=object_->state();
        return {static_cast<std::int64_t>(s.frequency()),static_cast<std::int64_t>(s.tx_frequency()),enum_to_qstring(s.mode()).toStdString(),s.frequency()!=0,
            serialPtt_ ? serialPtt_->read().ptt : s.ptt(),cfg_.ptt!=PttMethod::Vox,s.split()};
    }
    void setDial(std::int64_t hz) override { dial_(hz); }
    void setMode(RigMode m) override { mode_(m); }
    void setSplit(bool on,std::int64_t hz) override { split_(on,hz); }
    void setPtt(bool on) override { if(serialPtt_) serialPtt_->setPtt(on); else if(cfg_.ptt==PttMethod::Cat&&ptt_&&object_) ptt_(on); }
};
}
namespace { std::unique_ptr<QCoreApplication> legacyApplication; }
void initializeLegacyRigRuntime() {
    // A Core application supplies Qt's DNS/runtime services; all visible UI is wxWidgets.
    static int count=1;
    static char name[]="js8call-pro";
    static char* arguments[]={name,nullptr};
    if(!QCoreApplication::instance()&&!legacyApplication) legacyApplication=std::make_unique<QCoreApplication>(count,arguments);
}
void shutdownLegacyRigRuntime() { legacyApplication.reset(); }
std::unique_ptr<RigBackend> makeLegacyRigBackend() { return std::make_unique<LegacyRig>(); }
}
