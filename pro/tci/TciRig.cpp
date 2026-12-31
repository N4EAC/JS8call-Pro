// SPDX-License-Identifier: GPL-3.0-or-later
#include "tci/TciClient.h"
#include "rig/LegacyRigs.h"
namespace js8pro {
std::unique_ptr<RigBackend> makeHamlibBackend();
namespace {
class TciRig final : public RigBackend {
    std::shared_ptr<TciClient> client_;
    RigConfiguration cfg_;
public:
    explicit TciRig(std::shared_ptr<TciClient> client) : client_(std::move(client)) {}
    void open(const RigConfiguration& cfg) override { cfg_=cfg; client_->connect(cfg.device,cfg.tciReceiver); }
    void close() noexcept override { client_->disconnect(); }
    RigReading read() override { return client_->reading(); }
    void setDial(std::int64_t hz) override { client_->setDial(hz); }
    void setMode(RigMode mode) override { client_->setMode(mode); }
    void setSplit(bool on,std::int64_t hz) override { if(on) client_->setDial(hz,true); client_->setSplit(on); }
    void setPtt(bool on) override { if(cfg_.ptt!=PttMethod::Vox) client_->setPtt(on,cfg_.tciAudio); }
};
class RadioBackend final : public RigBackend {
    std::shared_ptr<TciClient> client_;
    std::unique_ptr<RigBackend> backend_;
public:
    explicit RadioBackend(std::shared_ptr<TciClient> client):client_(std::move(client)) {}
    void open(const RigConfiguration& cfg) override {
#ifdef _WIN32
        if(cfg.model==omniRigOneModel||cfg.model==omniRigTwoModel) { backend_=makeOmniRigBackend(); backend_->open(cfg); return; }
#endif
        backend_=cfg.model==tciRigModel ? std::unique_ptr<RigBackend>(std::make_unique<TciRig>(client_)) : (cfg.model==commanderRigModel || cfg.model==hrdRigModel) ? makeLegacyRigBackend() : makeHamlibBackend(); backend_->open(cfg); }
    void close() noexcept override { if(backend_) backend_->close(); }
    RigReading read() override { return backend_->read(); }
    void setDial(std::int64_t hz) override { backend_->setDial(hz); }
    void setMode(RigMode mode) override { backend_->setMode(mode); }
    void setSplit(bool on,std::int64_t hz) override { backend_->setSplit(on,hz); }
    void setPtt(bool on) override { if(backend_) backend_->setPtt(on); }
};
}
std::unique_ptr<RigBackend> makeRadioBackend(std::shared_ptr<TciClient> client) { return std::make_unique<RadioBackend>(std::move(client)); }
}
