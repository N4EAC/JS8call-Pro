// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Station.h"
#include <functional>
#include <future>
#include <memory>
#include <vector>

namespace js8pro {
enum class PttMethod { Vox, Cat, Dtr, Rts };
enum class RigMode { Unchanged, Usb, DataUsb };
enum class RigSplit { None, Rig, Emulated };
struct RigConfiguration {
    int model = 0; // 0 = no CAT; Hamlib dummy is a separate, explicit simulator.
    std::string device, pttDevice;
    int baud = 9600, dataBits = 0, stopBits = 0, handshake = 0;
    int dtr = 0, rts = 0; // default / low / high
    PttMethod ptt = PttMethod::Vox;
    bool dataPtt = false;
    RigMode mode = RigMode::Unchanged;
    RigSplit split = RigSplit::None;
    int pollMs = 1000, leadMs = 200, tailMs = 100;
    int tciReceiver = 0;
    bool tciAudio = false;
    bool holdPtt=false;
    double calibrationHz=0,calibrationPpm=0;
    std::string pttCommand;
    bool operator==(const RigConfiguration&) const = default;
};
struct RigModel { int id; std::string name; int portType; bool catPtt, dataPtt; };
struct RigReading {
    std::int64_t dialHz = 0, txHz = 0;
    std::string mode;
    bool frequencyKnown = false, ptt = false, pttKnown = false, split = false;
};
struct RigState : RigReading {
    bool connected = false, busy = false, fault = false, simulated = false, transmitActive = false;
    std::uint64_t revision = 0;
    std::string message = "CAT disconnected";
};
struct TxPreparation { Result result; int audioOffsetHz = 1500; };
// All backend calls are confined to the controller worker, including PTT.
class RigBackend {
public:
    virtual ~RigBackend() = default;
    virtual void open(const RigConfiguration&) = 0;
    virtual void close() noexcept = 0;
    virtual RigReading read() = 0;
    virtual void setDial(std::int64_t) = 0;
    virtual void setMode(RigMode) = 0;
    virtual void setSplit(bool, std::int64_t) = 0;
    virtual void setPtt(bool) = 0;
};
std::vector<RigModel> rigModels();
std::vector<std::string> serialPorts();
Result validateRigConfiguration(const RigConfiguration&);
class RigController {
public:
    explicit RigController(std::function<std::unique_ptr<RigBackend>()> factory = {});
    ~RigController();
    std::future<Result> connect(RigConfiguration);
    std::future<Result> disconnect();
    std::future<Result> setDial(std::int64_t);
    RigState state() const;
    RigConfiguration configuration() const;
    std::uint64_t transmitToken() const;
    TxPreparation beginTransmit(std::uint64_t token, std::int64_t expectedDial, int offsetHz);
    Result endTransmit();
    void cancelTransmit() noexcept;
    std::future<Result> testPtt(bool on); // Explicit test, automatically released after 3 seconds.
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
}
