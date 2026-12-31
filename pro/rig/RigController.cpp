// SPDX-License-Identifier: GPL-3.0-or-later
#include "rig/RigController.h"
#include "rig/Options.h"
#include "tci/TciClient.h"
#include "rig/LegacyRigs.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <stdexcept>
#include <cmath>

namespace js8pro {
namespace { struct Rejected : std::runtime_error { using std::runtime_error::runtime_error; }; }
std::unique_ptr<RigBackend> makeHamlibBackend();
Result validateRigConfiguration(const RigConfiguration& c) {
    if(!std::isfinite(c.calibrationHz)||!std::isfinite(c.calibrationPpm)||std::abs(c.calibrationHz)>99999.99||std::abs(c.calibrationPpm)>999.9999)return {false,"Frequency calibration is out of range."};
    if (c.tciReceiver < 0 || c.tciReceiver > 1) return {false,"TCI receiver must be 0 or 1."};
    if (c.model == tciRigModel && (c.ptt == PttMethod::Dtr || c.ptt == PttMethod::Rts)) return {false,"Choose CAT PTT or VOX for a TCI radio."};
    if (c.tciAudio && (c.model != tciRigModel || c.ptt != PttMethod::Cat)) return {false,"TCI transmit audio requires the TCI rig and CAT PTT."};
    if (c.model < 0 || c.baud < 1 || c.pollMs < 100 || c.pollMs > 60000 || c.leadMs < 0 || c.leadMs > 3000 || c.tailMs < 0 || c.tailMs > 3000)
        return {false,"Invalid rig baud rate, polling interval or PTT timing."};
    if ((c.dataBits != 0 && c.dataBits != 7 && c.dataBits != 8) || c.stopBits < 0 || c.stopBits > 2 || c.handshake < 0 || c.handshake > 3 || c.dtr < 0 || c.dtr > 2 || c.rts < 0 || c.rts > 2)
        return {false,"Invalid serial framing or control-line setting."};
    if (static_cast<int>(c.ptt) < 0 || static_cast<int>(c.ptt) > 3 || static_cast<int>(c.mode) < 0 || static_cast<int>(c.mode) > 2 || static_cast<int>(c.split) < 0 || static_cast<int>(c.split) > 2)
        return {false,"Invalid rig mode, split or PTT method."};
    if (c.model == 0 && (c.ptt == PttMethod::Cat || c.split != RigSplit::None || c.mode != RigMode::Unchanged))
        return {false,"CAT PTT, mode control and split require a CAT rig model."};
    if ((c.ptt == PttMethod::Dtr || c.ptt == PttMethod::Rts) && (c.pttDevice.empty() || c.pttDevice == "CAT") && c.device.empty() && !(c.pttDevice == "CAT" && (c.model == omniRigOneModel || c.model == omniRigTwoModel)))
        return {false,"Select a serial PTT port, or a CAT device when using the CAT port."};
    const bool shared = c.pttDevice.empty() || c.pttDevice == "CAT" || c.pttDevice == c.device;
    if ((c.handshake == 3 && c.rts) || (shared && c.ptt == PttMethod::Rts && (c.handshake == 3 || c.rts)) || (shared && c.ptt == PttMethod::Dtr && c.dtr))
        return {false,"Serial PTT conflicts with hardware handshake or a forced control-line state."};
    return {true,"Rig settings valid."};
}
class RigController::Impl {
public:
    mutable std::mutex stateMutex;
    RigState current;
    RigConfiguration config;
    std::mutex queueMutex;
    std::condition_variable_any ready;
    std::deque<std::function<void()>> tasks;
    std::atomic<std::uint64_t> epoch{1};
    std::function<std::unique_ptr<RigBackend>()> factory;
    std::unique_ptr<RigBackend> backend;
    bool txActive = false, changedSplit = false, changedDial = false;
    RigReading saved;
    std::chrono::steady_clock::time_point testDeadline{};
    std::jthread worker;
    explicit Impl(std::function<std::unique_ptr<RigBackend>()> f) : factory(std::move(f)) {
        worker = std::jthread([this](std::stop_token stop) { loop(stop); });
    }
    ~Impl() { worker.request_stop(); ready.notify_all(); worker.join(); }
    void publish(const std::function<void(RigState&)>& edit) {
        std::lock_guard lock(stateMutex); edit(current); ++current.revision;
    }
    RigState state() const { std::lock_guard lock(stateMutex); return current; }
    RigConfiguration settings() const { std::lock_guard lock(stateMutex); return config; }
    void enqueue(std::function<void()> task, bool priority = false) {
        { std::lock_guard lock(queueMutex); if (priority) tasks.push_front(std::move(task)); else tasks.push_back(std::move(task)); }
        ready.notify_one();
    }
    RigReading read() {
        const auto reading = backend->read();
        publish([&](auto& s) {
            static_cast<RigReading&>(s) = reading;
            // Serial PTT often has no readback; a successful set is our only acknowledgement.
            if (!reading.pttKnown && settingsPtt() != PttMethod::Vox) { s.ptt = txActive; s.pttKnown = true; }
        });
        return reading;
    }
    PttMethod settingsPtt() const { return config.ptt; } // worker owns configuration writes
    void finish() {
        testDeadline = {};
        if (!backend) return;
        // Never restore frequencies while the rig might still be keyed.
        backend->setPtt(false);
        txActive = false;
        publish([&](auto& s) { s.ptt = false; s.pttKnown = config.ptt != PttMethod::Vox; });
        if (changedDial) { backend->setDial(saved.dialHz); changedDial = false; }
        if (changedSplit) { backend->setSplit(saved.split,saved.txHz); changedSplit = false; }
        read();
        publish([](auto& s) { s.transmitActive = false; });
    }
    Result failure(const std::exception& error) {
        std::string message = error.what();
        const auto previous = state();
        bool off = !backend && (!previous.fault || (previous.pttKnown && !previous.ptt));
        if (backend) {
            try {
                backend->setPtt(false);
                const auto reading=backend->read();
                if(reading.pttKnown&&reading.ptt) throw std::runtime_error("Radio still reports PTT active.");
                off = true; txActive = false;
            }
            catch (const std::exception& e) { message += std::string("; PTT release failed: ")+e.what(); }
            if (off) {
                try {
                    if (changedDial) backend->setDial(saved.dialHz);
                    if (changedSplit) backend->setSplit(saved.split,saved.txHz);
                } catch (const std::exception& e) { message += std::string("; RX restore failed: ")+e.what(); }
            }
            backend->close(); backend.reset();
        }
        changedDial = changedSplit = false; testDeadline = {}; ++epoch;
        publish([&](auto& s) { s.connected = false; s.busy = false; s.fault = true; s.transmitActive = !off; s.frequencyKnown = false; s.pttKnown = off; if(off) s.ptt = false; s.message = message; });
        return {false,message};
    }
    template<class F> std::future<Result> resultTask(F operation, bool priority = false) {
        auto promise = std::make_shared<std::promise<Result>>(); auto future = promise->get_future();
        enqueue([this,promise,operation=std::move(operation)] {
            try { operation(); promise->set_value({true,state().message}); }
            catch (const Rejected& e) { publish([&](auto& s) { s.message = e.what(); }); promise->set_value({false,e.what()}); }
            catch (const std::exception& e) { promise->set_value(failure(e)); }
        },priority);
        return future;
    }
    void loop(std::stop_token stop) {
        auto nextPoll = std::chrono::steady_clock::now();
        while (!stop.stop_requested()) {
            std::function<void()> task;
            { std::unique_lock lock(queueMutex);
                ready.wait_for(lock,stop,std::chrono::milliseconds(50),[&] { return !tasks.empty(); });
                if (!tasks.empty()) { task = std::move(tasks.front()); tasks.pop_front(); }
            }
            if (task) task();
            const auto now = std::chrono::steady_clock::now();
            try {
                if (testDeadline != std::chrono::steady_clock::time_point{} && now >= testDeadline) {
                    finish(); publish([](auto& s) { s.message = "PTT test complete (released)."; });
                }
                if (backend && now >= nextPoll) {
                    read(); nextPoll = now+std::chrono::milliseconds(config.pollMs);
                }
            } catch (const std::exception& e) { failure(e); }
        }
        try { finish(); } catch (const std::exception& e) { failure(e); }
        if (backend) { backend->close(); backend.reset(); }
        // Resolve commands left behind during shutdown.
        std::deque<std::function<void()>> pending;
        { std::lock_guard lock(queueMutex); pending.swap(tasks); }
        // Destruction of their promises reports broken_promise to waiting callers.
    }
};
RigController::RigController(std::function<std::unique_ptr<RigBackend>()> factory)
    : impl_(std::make_unique<Impl>(factory ? std::move(factory) : [] { return makeRadioBackend(std::make_shared<TciClient>()); })) {}
RigController::~RigController() = default;
RigState RigController::state() const { return impl_->state(); }
RigConfiguration RigController::configuration() const { return impl_->settings(); }
std::uint64_t RigController::transmitToken() const { return impl_->epoch.load(); }
std::future<Result> RigController::connect(RigConfiguration cfg) {
    const auto token = ++impl_->epoch;
    impl_->publish([](auto& s) { s.busy = true; s.message = "Connecting CAT / PTT…"; });
    return impl_->resultTask([this,cfg,token] {
        if (token != impl_->epoch) return;
        const auto valid = validateRigConfiguration(cfg); if (!valid.ok) throw std::runtime_error(valid.message);
        impl_->finish(); if (impl_->backend) impl_->backend->close();
        impl_->backend.reset();
        { std::lock_guard lock(impl_->stateMutex); impl_->config = cfg; }
        impl_->backend = configuredBackend(impl_->factory()); impl_->backend->open(cfg);
        impl_->backend->setPtt(false);
        const auto reading=impl_->read();
        if(reading.pttKnown&&reading.ptt) throw std::runtime_error("Radio still reports PTT active after reconnect.");
        // A failed release keeps TX inhibited across a lost connection. Only a
        // successful new OFF command and fresh readback establish a new RX session.
        impl_->txActive=false;
        impl_->publish([&](auto& s) { s.connected = true; s.busy = false; s.fault = false; s.transmitActive = false; s.ptt = false; s.pttKnown = reading.pttKnown || cfg.ptt != PttMethod::Vox; s.simulated = cfg.model == 1; s.message = cfg.model == 1 ? "CAT simulator connected" : cfg.model ? "CAT connected" : "Serial PTT / VOX ready (no CAT)"; });
    });
}
std::future<Result> RigController::disconnect() {
    const auto token = ++impl_->epoch;
    return impl_->resultTask([this,token] {
        if (token != impl_->epoch) return;
        impl_->finish(); if (impl_->backend) impl_->backend->close(); impl_->backend.reset();
        impl_->publish([](auto& s) { const auto revision = s.revision; s = {}; s.revision = revision; s.message = "CAT disconnected"; });
    },true);
}
std::future<Result> RigController::setDial(std::int64_t hz) {
    const auto token = transmitToken();
    return impl_->resultTask([this,hz,token] {
        if (token != impl_->epoch || !impl_->backend || !impl_->config.model) throw Rejected("CAT is not connected.");
        if (hz < 1 || hz > 100000000000LL) throw Rejected("Dial frequency is out of range.");
        if (impl_->txActive) throw Rejected("Halt transmission before changing the dial.");
        const auto before = impl_->backend->read();
        if (before.pttKnown && before.ptt) throw Rejected("Radio is keyed; dial change rejected.");
        impl_->backend->setDial(hz); impl_->backend->setMode(impl_->config.mode);
        impl_->backend->setDial(hz);
        impl_->read();
        if (std::llabs(impl_->state().dialHz-hz)>2) throw std::runtime_error("Radio did not confirm the requested dial frequency.");
        impl_->publish([](auto& s) { s.message = "CAT frequency confirmed"; });
    });
}
TxPreparation RigController::beginTransmit(std::uint64_t token, std::int64_t expectedDial, int offsetHz) {
    auto promise = std::make_shared<std::promise<TxPreparation>>(); auto future = promise->get_future();
    impl_->enqueue([this,promise,token,expectedDial,offsetHz] {
        try {
            if (token != impl_->epoch) { promise->set_value({{false,"Transmission cancelled."},offsetHz}); return; }
            if (!impl_->backend) throw std::runtime_error("Rig / PTT is disconnected.");
            if (impl_->txActive) throw Rejected("PTT is already active.");
            impl_->saved = impl_->backend->read();
            impl_->publish([&](auto& s) { static_cast<RigReading&>(s) = impl_->saved; });
            if (impl_->saved.pttKnown && impl_->saved.ptt) throw Rejected("The radio is already transmitting.");
            if (impl_->config.model && (!impl_->saved.frequencyKnown || std::llabs(impl_->saved.dialHz-expectedDial)>2))
                throw Rejected("Radio dial changed after the message was queued. Review the frequency and send again.");
            if (impl_->saved.split && impl_->saved.txHz < 1) throw std::runtime_error("Cannot read the existing split TX frequency; disable split on the radio first.");
            impl_->txActive = true;
            impl_->publish([](auto& s) { s.transmitActive = true; });
            impl_->backend->setMode(impl_->config.mode);
            const auto cfg = impl_->config;
            if (cfg.model && cfg.mode != RigMode::Unchanged) impl_->backend->setDial(expectedDial);
            const int shift = cfg.split == RigSplit::None ? 0 : (offsetHz/500)*500-1500;
            if (cfg.model) {
                impl_->changedSplit = true;
                impl_->backend->setSplit(cfg.split == RigSplit::Rig,expectedDial+shift);
                if (cfg.split == RigSplit::Emulated && shift) {
                    impl_->changedDial = true; impl_->backend->setDial(expectedDial+shift);
                }
            }
            if (cfg.model) {
                const auto verified = impl_->backend->read();
                const auto expectedRx = expectedDial+(cfg.split == RigSplit::Emulated ? shift : 0);
                if (!verified.frequencyKnown || std::llabs(verified.dialHz-expectedRx)>2)
                    throw std::runtime_error("Radio did not confirm the transmit dial frequency.");
            }
            if (token != impl_->epoch) { impl_->finish(); promise->set_value({{false,"Transmission cancelled."},offsetHz}); return; }
            impl_->backend->setPtt(true);
            if (token != impl_->epoch) { impl_->finish(); promise->set_value({{false,"Transmission cancelled."},offsetHz}); return; }
            impl_->publish([&](auto& s) { s.ptt = cfg.ptt != PttMethod::Vox; s.pttKnown = cfg.ptt != PttMethod::Vox; s.message = cfg.ptt == PttMethod::Vox ? "TX audio (VOX / manual PTT)" : "PTT active"; });
            promise->set_value({{true,"Rig prepared for transmission."},offsetHz-shift});
        } catch (const Rejected& e) { impl_->publish([&](auto& s) { s.message = e.what(); }); promise->set_value({{false,e.what()},offsetHz}); }
        catch (const std::exception& e) { promise->set_value({impl_->failure(e),offsetHz}); }
    });
    return future.get();
}
Result RigController::endTransmit() {
    const auto snapshot = state();
    if (snapshot.fault && !snapshot.connected) return {false,snapshot.message};
    return impl_->resultTask([this] { if (impl_->state().fault) throw std::runtime_error(impl_->state().message); impl_->finish(); impl_->publish([](auto& s) { s.message = "PTT released; receive restored"; }); },true).get();
}
void RigController::cancelTransmit() noexcept {
    ++impl_->epoch;
    // The audio worker drains/aborts its stream before endTransmit releases PTT.
    // Cancelling a queued key operation is immediate through epoch validation.
}
std::future<Result> RigController::testPtt(bool on) {
    if (!on) { cancelTransmit(); return impl_->resultTask([this] { impl_->finish(); },true); }
    const auto token = transmitToken();
    return impl_->resultTask([this,token] {
        if (token != impl_->epoch) return;
        if (!impl_->backend) throw std::runtime_error("Connect CAT / PTT before testing PTT.");
        if (impl_->config.ptt == PttMethod::Vox) throw std::runtime_error("VOX has no controllable PTT line.");
        impl_->saved = impl_->backend->read();
        if (impl_->saved.pttKnown && impl_->saved.ptt) throw std::runtime_error("Radio is already keyed.");
        impl_->txActive = true; impl_->backend->setPtt(true);
        if (token != impl_->epoch) { impl_->finish(); return; }
        impl_->testDeadline = std::chrono::steady_clock::now()+std::chrono::seconds(3);
        impl_->publish([](auto& s) { s.ptt = s.pttKnown = s.transmitActive = true; s.message = "PTT TEST ON — auto release in 3 seconds"; });
    });
}
}
