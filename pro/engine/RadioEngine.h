// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/Dsp.h"
#include "rig/RigController.h"
#include "engine/MessageEngine.h"
#include "messaging/Messaging.h"
#include <variant>
#include <memory>

namespace js8pro {
struct AudioDevice {
    int id = -1;
    std::string name;
    int inputs = 0, outputs = 0;
};
struct AudioConfiguration {
    std::string inputDevice, outputDevice;
    int inputChannel = 0, outputChannel = 0;
    int attenuationDb = -12;
    bool tciInput = false, tciOutput = false;
    int inputGainDb = 0;
    int saveAudio=0; // 0 off, 1 decoded windows, 2 all windows
    std::string recordingDirectory;
    int tuneAttenuationDb=-12;
    int txGainDb=0,tuneGainDb=0; // Relative trim; the saved absolute levels remain the baseline.
};
class TransmitAudio {
public:
    virtual ~TransmitAudio() = default;
    virtual double latencySeconds() const = 0;
    virtual void start() = 0;
    virtual void write(std::span<const float> mono) = 0;
    virtual void drain() = 0;
    virtual void abort() noexcept = 0;
};
using TransmitAudioFactory = std::function<std::unique_ptr<TransmitAudio>(const AudioConfiguration&)>;
struct EngineConfiguration {
    StationState station;
    AudioConfiguration audio;
    bool multiDecode = false;
    std::string selectedCall;
    RigConfiguration rig;
    bool autoSync=false,decodeAttempts=false;
    std::string missingFrameIndicator="……";
    bool forceIdentify=true;
    int filterCenterHz=-1,spectrumFps=10;
    bool enhancedDecoder=false;
    std::string eot="♢";
};
struct EngineStatus {
    bool monitoring = false, transmitting = false, armed = false, decoding = false, replay = false;
    int framesRemaining = 0;
    std::string message;
    std::string transmitError;
    bool tuning = false;
    bool messageEnded = false;
};
struct TransmitEvent {
    std::uint64_t id=0;
    std::string text,state;
    std::int64_t utcMs=0;
    int offsetHz=1500,framesSent=0,framesTotal=0;
    Speed speed=Speed::Normal;
    bool automatic=false;
    std::string displayText;
    std::array<int,79> tones{};
    std::string sourceText;
    std::string recipient; // From the actual encoded directed header, not text mentions.
};
// Ordered worker telemetry, independent of UI polling and transcript formatting.
struct TransmitLifecycleEvent {std::uint64_t id=0;bool start=false;std::int64_t utcMs=0;};
struct TransmitDiagnosticEvent {std::int64_t utcMs=0;std::uint64_t id=0;std::string text;};
struct PttEvent {bool on=false;std::int64_t utcMs=0;bool force=false;};
struct RetuneEvent {std::int64_t dialHz=0;int offsetHz=1500;};
struct PreparedMessageEvent {std::string text,reason;};
struct DecodeMark {int offsetHz=0;Speed speed=Speed::Normal;bool decoded=false;int score=0;};
struct DecodeTelemetry {Speed speed=Speed::Normal;std::int64_t utcMs=0;int elapsedMs=0,decoded=0,candidates=0;std::vector<DecodeMark> marks;std::vector<int> driftCorrections;bool replay=false;};
using EngineEvent = std::variant<SpectrumFrame, Activity, EngineStatus,TransmitEvent,PreparedMessageEvent,DecodeTelemetry,RetuneEvent,TransmitLifecycleEvent,PttEvent,ApprovalEvent,TransmitDiagnosticEvent>;

class RadioEngine final : public Engine {
public:
    explicit RadioEngine(std::function<std::unique_ptr<RigBackend>()> rigFactory = {}, TransmitAudioFactory outputFactory = {});
    ~RadioEngine();
    bool available() const noexcept override { return true; }
    Result execute(const Command&) override;
    void halt() noexcept override;
    void configure(const EngineConfiguration&);
    EngineStatus status() const;
    std::vector<AudioDevice> devices();
    std::string audioDiagnostics();
    Result replay(const std::string& path, bool realtime = true);
    std::vector<EngineEvent> poll();
    void stop();
    Result connectRig(const RigConfiguration&);
    Result disconnectRig();
    RigState rigState() const;
    RigConfiguration connectedRigConfiguration() const;
    Result testPtt(bool);
    Result transmitReady() const;
    void openMessageStore(const std::string& directory);
    std::shared_ptr<MessageStore> messageStore() const;
    void configureMessaging(const MessagingSettings&);
    MessagingStatus messagingStatus() const;
    void noteUserActivity();
    void clearHeard(const std::string& call={},bool allBands=false);
    bool approveMessage(std::uint64_t,bool,bool remote=false,bool confirmationOnly=false);
    Result queueHeartbeat();
    std::string expandMessage(const std::string&) const;
    Result queueMessage(const std::string&);
    void discardPrepared();
    bool typeaheadAllowed() const;
    bool canRetargetTransmit() const;
    Result retargetTransmit(std::int64_t dial,int offset);
    Result appendTypeahead(const std::string&);
    Result saveLastAudio(const std::string& path) const;
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
}
