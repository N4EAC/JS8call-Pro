// SPDX-License-Identifier: GPL-3.0-or-later
// Native adaptation of upstream HamlibTransceiver.cpp configuration and CAT/PTT operations.
#include "rig/RigController.h"
#include "tci/TciClient.h"
#include "rig/LegacyRigs.h"
#include <hamlib/rig.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <stdexcept>

namespace js8pro {
namespace {
void check(int rc, const char* operation) {
    if (rc != RIG_OK) throw std::runtime_error(std::string(operation)+": "+rigerror(rc));
}
void initialize() {
    static std::once_flag once;
    std::call_once(once,[] { rig_set_debug(RIG_DEBUG_NONE); rig_load_all_backends(); });
}
class HamlibBackend final : public RigBackend {
    RIG* rig_ = nullptr;
    RigConfiguration config_;
    void conf(const char* name, const std::string& value) {
        const auto token = rig_token_lookup(rig_,name);
        if (token == RIG_CONF_END) throw std::runtime_error(std::string("Unsupported rig setting: ")+name);
        check(rig_set_conf(rig_,token,value.c_str()),name);
    }
public:
    ~HamlibBackend() override { close(); }
    void open(const RigConfiguration& cfg) override {
        initialize(); config_ = cfg;
        rig_ = rig_init(cfg.model ? cfg.model : RIG_MODEL_DUMMY);
        if (!rig_) throw std::runtime_error("Hamlib could not initialize this rig model.");
        try {
            const auto port = rig_get_caps_int(cfg.model ? cfg.model : RIG_MODEL_DUMMY,RIG_CAPS_PORT_TYPE);
            if (!cfg.device.empty()) conf("rig_pathname",cfg.device);
            if (port == RIG_PORT_SERIAL) {
                conf("serial_speed",std::to_string(cfg.baud));
                if (cfg.dataBits) conf("data_bits",std::to_string(cfg.dataBits));
                if (cfg.stopBits) conf("stop_bits",std::to_string(cfg.stopBits));
                if (cfg.handshake) conf("serial_handshake",cfg.handshake == 1 ? "None" : cfg.handshake == 2 ? "XONXOFF" : "Hardware");
                if (cfg.dtr) conf("dtr_state",cfg.dtr == 2 ? "ON" : "OFF");
                if (cfg.rts) conf("rts_state",cfg.rts == 2 ? "ON" : "OFF");
            }
            // Bound a non-responsive rig's individual operations; never retry an ON indefinitely.
            conf("timeout","500"); conf("retry","1");
            if (cfg.ptt == PttMethod::Vox) conf("ptt_type","None");
            else if (cfg.ptt == PttMethod::Cat) {
                const auto ptt = rig_get_caps_int(cfg.model,RIG_CAPS_PTT_TYPE);
                if (ptt != RIG_PTT_RIG && ptt != RIG_PTT_RIG_MICDATA)
                    throw std::runtime_error("Selected model does not support CAT PTT; choose VOX, DTR or RTS.");
                conf("ptt_type",ptt == RIG_PTT_RIG_MICDATA ? "RIGMICDATA" : "RIG");
            } else {
                const bool shared = cfg.pttDevice.empty() || cfg.pttDevice == "CAT" || cfg.pttDevice == cfg.device;
                if (cfg.model && shared && port != RIG_PORT_SERIAL) throw std::runtime_error("DTR/RTS requires a separate serial PTT port for a network/USB CAT rig.");
                conf("ptt_type",cfg.ptt == PttMethod::Dtr ? "DTR" : "RTS");
                if (!cfg.pttDevice.empty() && cfg.pttDevice != "CAT") conf("ptt_pathname",cfg.pttDevice);
                else if (!cfg.device.empty()) conf("ptt_pathname",cfg.device);
            }
            check(rig_open(rig_),"Opening rig");
            rig_set_cache_timeout_ms(rig_,HAMLIB_CACHE_ALL,0);
        } catch (...) { close(); throw; }
    }
    void close() noexcept override {
        if (rig_) { rig_close(rig_); rig_cleanup(rig_); rig_ = nullptr; }
    }
    RigReading read() override {
        RigReading r;
        if (config_.model) {
            freq_t frequency = 0;
            check(rig_get_freq(rig_,RIG_VFO_CURR,&frequency),"Reading dial frequency");
            if (!std::isfinite(frequency) || frequency < 1 || frequency > 100000000000.0)
                throw std::runtime_error("Rig returned an invalid dial frequency.");
            r.dialHz = std::llround(frequency); r.frequencyKnown = true;
            rmode_t mode; pbwidth_t width;
            if (rig_get_mode(rig_,RIG_VFO_CURR,&mode,&width) == RIG_OK) r.mode = rig_strrmode(mode);
            split_t split; vfo_t txVfo;
            if (rig_get_split_vfo(rig_,RIG_VFO_CURR,&split,&txVfo) == RIG_OK) {
                r.split = split == RIG_SPLIT_ON;
                if (r.split && rig_get_split_freq(rig_,RIG_VFO_CURR,&frequency) == RIG_OK) r.txHz = std::llround(frequency);
            }
        }
        ptt_t ptt;
        if (config_.ptt != PttMethod::Vox && rig_get_ptt(rig_,RIG_VFO_CURR,&ptt) == RIG_OK) {
            r.pttKnown = true; r.ptt = ptt != RIG_PTT_OFF;
        }
        return r;
    }
    void setDial(std::int64_t hz) override { check(rig_set_freq(rig_,RIG_VFO_CURR,hz),"Setting dial frequency"); }
    void setMode(RigMode requested) override {
        if (requested == RigMode::Unchanged) return;
        const auto target = requested == RigMode::Usb ? RIG_MODE_USB : RIG_MODE_PKTUSB;
        rmode_t current; pbwidth_t width;
        check(rig_get_mode(rig_,RIG_VFO_CURR,&current,&width),"Reading rig mode");
        if (current != target) check(rig_set_mode(rig_,RIG_VFO_CURR,target,RIG_PASSBAND_NOCHANGE),"Setting rig mode");
    }
    void setSplit(bool enabled, std::int64_t txHz) override {
        vfo_t rxVfo = RIG_VFO_A;
        const int vfoResult = rig_get_vfo(rig_,&rxVfo);
        if (vfoResult != RIG_OK && vfoResult != -RIG_ENAVAIL && vfoResult != -RIG_ENIMPL) check(vfoResult,"Reading VFO");
        const auto txVfo = rxVfo == RIG_VFO_MAIN ? RIG_VFO_SUB : rxVfo == RIG_VFO_SUB ? RIG_VFO_MAIN : rxVfo == RIG_VFO_B ? RIG_VFO_A : RIG_VFO_B;
        const auto rc = rig_set_split_vfo(rig_,RIG_VFO_CURR,enabled ? RIG_SPLIT_ON : RIG_SPLIT_OFF,txVfo);
        if (!enabled && (rc == -RIG_ENAVAIL || rc == -RIG_ENIMPL)) return;
        check(rc,enabled ? "Enabling rig split" : "Disabling rig split");
        if (enabled) {
            check(rig_set_split_freq(rig_,RIG_VFO_CURR,txHz),"Setting split TX frequency");
            if (config_.mode != RigMode::Unchanged)
                check(rig_set_split_mode(rig_,RIG_VFO_CURR,config_.mode == RigMode::Usb ? RIG_MODE_USB : RIG_MODE_PKTUSB,RIG_PASSBAND_NOCHANGE),"Setting split TX mode");
            freq_t confirmed = 0;
            check(rig_get_split_freq(rig_,RIG_VFO_CURR,&confirmed),"Reading split TX frequency");
            if (std::llabs(std::llround(confirmed)-txHz)>2) throw std::runtime_error("Radio did not confirm the split TX frequency.");
        }
    }
    void setPtt(bool on) override {
        if (config_.ptt == PttMethod::Vox) return;
        const bool data = config_.ptt == PttMethod::Cat && config_.dataPtt && rig_get_caps_int(config_.model,RIG_CAPS_PTT_TYPE) == RIG_PTT_RIG_MICDATA;
        check(rig_set_ptt(rig_,RIG_VFO_CURR,on ? (data ? RIG_PTT_ON_DATA : RIG_PTT_ON) : RIG_PTT_OFF),on ? "PTT ON" : "PTT OFF");
    }
};
}
std::unique_ptr<RigBackend> makeHamlibBackend() { return std::make_unique<HamlibBackend>(); }
std::vector<RigModel> rigModels() {
    initialize(); std::vector<RigModel> models;
    rig_list_foreach_model([](rig_model_t id,void* opaque) {
#ifdef RIG_MODEL_DUMMY_NOVFO
        if (id == RIG_MODEL_DUMMY_NOVFO) return 1;
#endif
        auto& list = *static_cast<std::vector<RigModel>*>(opaque);
        const auto ptt = rig_get_caps_int(id,RIG_CAPS_PTT_TYPE);
        const auto name = id == RIG_MODEL_DUMMY ? "Hamlib Dummy (SIMULATOR)" :
            std::string(rig_get_caps_cptr(id,RIG_CAPS_MFG_NAME_CPTR))+" "+rig_get_caps_cptr(id,RIG_CAPS_MODEL_NAME_CPTR);
        list.push_back({static_cast<int>(id),name,static_cast<int>(rig_get_caps_int(id,RIG_CAPS_PORT_TYPE)),ptt == RIG_PTT_RIG || ptt == RIG_PTT_RIG_MICDATA,ptt == RIG_PTT_RIG_MICDATA});
        return 1;
    },&models);
    std::sort(models.begin(),models.end(),[](const auto& a,const auto& b) { return a.name < b.name; });
#ifdef _WIN32
    models.insert(models.begin(),{omniRigOneModel,"OmniRig Rig 1",0,true,false});
    models.insert(models.begin(),{omniRigTwoModel,"OmniRig Rig 2",0,true,false});
#endif
    models.insert(models.begin(),{commanderRigModel,"DX Lab Suite Commander",2,true,false});
    models.insert(models.begin(),{hrdRigModel,"Ham Radio Deluxe",2,true,true});
    models.insert(models.begin(),{tciRigModel,"TCI (ExpertSDR / compatible)",2,true,false});
    models.insert(models.begin(),{0,"None (VOX / serial PTT only)",0,false,false}); return models;
}
std::vector<std::string> serialPorts() {
    std::vector<std::string> ports;
#ifndef _WIN32
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator("/dev",error)) {
        const auto name = entry.path().filename().string();
        if (name.starts_with("cu.") || name.starts_with("ttyUSB") || name.starts_with("ttyACM") || name.starts_with("ttyS")) ports.push_back(entry.path().string());
    }
#else
    for (int i=1;i<=32;++i) ports.push_back("COM"+std::to_string(i));
#endif
    std::sort(ports.begin(),ports.end()); return ports;
}
}
