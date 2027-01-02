// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/RadioEngine.h"
#include "services/Online.h"
#include <future>
#include "audio/OutputGain.h"
#include "audio/Permission.h"
#include "tci/TciClient.h"
#include <portaudio.h>
#include "audio/Runtime.h"
#include <sndfile.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <atomic>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <functional>
#include <stdexcept>
#include <filesystem>
#include <sstream>

namespace js8pro {
namespace {
std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
void writeWave(const std::string& path,const std::vector<std::int16_t>& samples){
    if(samples.empty())throw std::runtime_error("No receive audio window is available yet.");
    SF_INFO info{};info.channels=1;info.samplerate=12000;info.format=SF_FORMAT_WAV|SF_FORMAT_PCM_16;
    auto* file=sf_open(path.c_str(),SFM_WRITE,&info);if(!file)throw std::runtime_error(sf_strerror(nullptr));
    const auto count=sf_writef_short(file,samples.data(),samples.size());const int closed=sf_close(file);if(count!=static_cast<sf_count_t>(samples.size())||closed)throw std::runtime_error("Could not finish writing receive audio.");
}
std::string deviceName(int id) {
    const auto* device = Pa_GetDeviceInfo(id);
    const auto* host = device ? Pa_GetHostApiInfo(device->hostApi) : nullptr;
    return device ? std::string(host ? host->name : "Audio") + " · " + device->name : "";
}
void paCheck(PaError error) { if (error < 0) throw std::runtime_error(Pa_GetErrorText(error)); }
class PortAudioTransmit final : public TransmitAudio {
    PaStream* stream_ = nullptr;
    int channels_, selected_;
    std::vector<float> interleaved_;
public:
    PortAudioTransmit(int deviceId,const AudioConfiguration& cfg) : selected_(cfg.outputChannel) {
        const auto* device = Pa_GetDeviceInfo(deviceId);
        if (!device || device->maxOutputChannels <= (selected_==2?1:selected_)) throw std::runtime_error("Selected audio output/channel is unavailable.");
        channels_ = std::min(2,device->maxOutputChannels); interleaved_.resize(480*channels_);
        PaStreamParameters output{}; output.device = deviceId; output.channelCount = channels_;
        output.sampleFormat = paFloat32; output.suggestedLatency = device->defaultLowOutputLatency;
        paCheck(Pa_OpenStream(&stream_,nullptr,&output,48000,480,paNoFlag,nullptr,nullptr));
    }
    ~PortAudioTransmit() override { if(stream_) { abort(); Pa_CloseStream(stream_); } }
    double latencySeconds() const override { return Pa_GetStreamInfo(stream_)->outputLatency; }
    void start() override { paCheck(Pa_StartStream(stream_)); }
    void write(std::span<const float> mono) override {
        if(mono.size()>480) throw std::runtime_error("Output block exceeds 480 samples.");
        routeMonoOutput(mono,std::span(interleaved_).first(mono.size()*channels_),channels_,selected_);
        paCheck(Pa_WriteStream(stream_,interleaved_.data(),mono.size()));
    }
    void drain() override { paCheck(Pa_StopStream(stream_)); }
    void abort() noexcept override { Pa_AbortStream(stream_); }
};
class TciTransmit final : public TransmitAudio {
    std::shared_ptr<TciClient> client_;
public:
    explicit TciTransmit(std::shared_ptr<TciClient> client):client_(std::move(client)) { client_->startAudio(); }
    ~TciTransmit() override { abort(); }
    double latencySeconds() const override { return 512.0/48000; }
    void start() override { client_->startTransmitAudio(); }
    void write(std::span<const float> samples) override { client_->writeTransmitAudio(samples); }
    void drain() override { client_->drainTransmitAudio(); }
    void abort() noexcept override { client_->abortTransmitAudio(); }
};
struct Job {
    std::vector<std::int16_t> samples;
    EngineConfiguration configuration;
    std::int64_t utcMs = 0;
    Speed speed;
    std::uint64_t generation = 0;
    bool replay = false;
    bool autoSync=false;
};
struct Transmission {
    std::vector<WireFrame> frames;
    EngineConfiguration configuration;
    std::uint64_t generation;
    std::uint64_t rigToken;
    bool tune = false;
    std::uint64_t messageId=0,automaticId=0;
    std::string text;
    std::string sourceText;
    bool weatherReply=false;
    std::string recipient;
};
}

class RadioEngine::Impl {
public:
    mutable std::mutex configMutex, statusMutex;
    std::mutex eventMutex, jobMutex, transmitMutex, audioMutex;
    EngineConfiguration configuration;
    EngineStatus currentStatus;
    std::atomic<int> txLevel{-12},tuneLevel{-12};
    mutable std::mutex recordingMutex;std::vector<std::int16_t> lastAudio;
    std::shared_ptr<TciClient> tci;
    RigController rig;
    TransmitAudioFactory outputFactory;
    MessagingService messaging;
    std::uint64_t preparedId=0;std::string preparedText;int preparedOffset=-1;
    std::atomic<std::uint64_t> nextMessageId{1};
    std::deque<EngineEvent> events;
    std::deque<Job> jobs;
    std::deque<Transmission> transmissions;
    struct ActiveDraft {std::uint64_t id=0,generation=0,revision=0;EngineConfiguration cfg;std::vector<WireFrame> frames;std::string source,text,recipient;std::size_t started=0;bool allowed=false,manual=false;std::optional<std::pair<std::int64_t,int>> retune;} active;

    std::condition_variable_any jobReady, transmitReady;
    std::atomic<std::uint64_t> sourceGeneration{1}, transmitGeneration{1};
    std::atomic<bool> transmitting{false}, outputActive{false};
    bool pttTelemetryKnown=false,pttTelemetry=false; // transmitMutex
    bool audioInitialized = false;
    std::jthread inputThread, decodeThread, transmitThread,automationThread;

    Impl(std::function<std::unique_ptr<RigBackend>()> rigFactory, TransmitAudioFactory factory)
        : tci(std::make_shared<TciClient>()),
          rig(rigFactory ? std::move(rigFactory) : [client=tci] { return makeRadioBackend(client); }), outputFactory(std::move(factory)) {
        decodeThread = std::jthread([this](std::stop_token stop) { decodeLoop(stop); });
        transmitThread = std::jthread([this](std::stop_token stop) { transmitLoop(stop); });
        automationThread = std::jthread([this](std::stop_token stop) { automationLoop(stop); });
    }
    ~Impl() {
        automationThread.request_stop(); automationThread.join();
        stopInput();
        ++transmitGeneration;
        transmitThread.request_stop(); transmitReady.notify_all(); transmitThread.join();
        decodeThread.request_stop(); jobReady.notify_all(); decodeThread.join();
        if (audioInitialized) releasePortAudio();
    }
    EngineConfiguration config() const { std::lock_guard lock(configMutex); return configuration; }
    EngineStatus status() const { std::lock_guard lock(statusMutex); return currentStatus; }
    void event(EngineEvent value) {
        std::lock_guard lock(eventMutex);
        if (events.size() >= 512) {
            const auto disposable = std::find_if(events.begin(), events.end(), [](const auto& e) { return std::holds_alternative<SpectrumFrame>(e)||std::holds_alternative<EngineStatus>(e)||std::holds_alternative<DecodeTelemetry>(e); });
            if(disposable!=events.end())events.erase(disposable);
            else if(std::holds_alternative<SpectrumFrame>(value)||std::holds_alternative<EngineStatus>(value)||std::holds_alternative<DecodeTelemetry>(value))return;
            // Message/PTT boundaries are lossless; transient display telemetry yields
            // first if the UI is delayed. Never discard half a lifecycle pair.
        }
        events.push_back(std::move(value));
    }
    bool controlledPttState(const EngineConfiguration& cfg) const {return cfg.rig.ptt==PttMethod::Vox?false:rig.state().ptt;}
    void reportPtt(bool on,bool force=false) {
        std::lock_guard lock(transmitMutex);
        if(force||!pttTelemetryKnown||on!=pttTelemetry){event(PttEvent{on,nowMs(),force});pttTelemetry=on;pttTelemetryKnown=true;}
    }
    void updateStatus(const std::function<void(EngineStatus&)>& update) {
        EngineStatus copy;
        { std::lock_guard lock(statusMutex); update(currentStatus); copy = currentStatus; }
        event(std::move(copy));
    }
    void initializeAudio() { // called only while audioMutex is held
        if (!audioInitialized) { paCheck(acquirePortAudio()); audioInitialized = true; }
    }
    int findDevice(const std::string& name, bool input) {
        if (name.empty()) return input ? Pa_GetDefaultInputDevice() : Pa_GetDefaultOutputDevice();
        const int count = Pa_GetDeviceCount(); paCheck(count);
        for (int i=0;i<count;++i) if (deviceName(i) == name) return i;
        throw std::runtime_error("Configured audio device is not available: " + name);
    }
    void stopInput() {
        ++sourceGeneration;
        if (inputThread.joinable()) { inputThread.request_stop(); inputThread.join(); }
        { std::lock_guard lock(jobMutex); jobs.clear(); }
        updateStatus([](auto& s) { s.monitoring = false; s.replay = false; s.message = "Input stopped."; });
    }
    void queue(Job job) {
        if (transmitting) return;
        { std::lock_guard lock(jobMutex);
          // Keep only the most recent pending window per speed if decode falls behind.
          std::erase_if(jobs, [&](const auto& old) { return old.speed == job.speed; });
          jobs.push_back(std::move(job));
        }
        jobReady.notify_one();
    }
    MessagingContext messageContext(const EngineConfiguration& cfg) const {
        const auto s=status();return {cfg.station,cfg.selectedCall,s.armed,s.monitoring,s.framesRemaining!=0||outputActive,s.replay,isReady().ok,cfg.eot};
    }
    Result isReady() const {
        if(config().autoSync)return {false,"Stop automatic drift before transmitting."};
        const auto cfg=config().rig;const auto state=rig.state();const auto valid=validateRigConfiguration(cfg);if(!valid.ok)return valid;
        if(outputActive)return {false,"Audio output is stopping; wait before sending again."};
        if(state.fault)return {false,"Rig fault: "+state.message};
        if(cfg.model||cfg.ptt!=PttMethod::Vox) {
            if(!state.connected||state.busy||rig.configuration()!=cfg)return {false,"Connect the configured CAT / PTT interface before enabling TX."};
            if(cfg.model&&!state.frequencyKnown)return {false,"Radio frequency is not confirmed."};
        }
        if(state.ptt||state.transmitActive)return {false,"Radio PTT is already active."};return {true,"Transmitter ready."};
    }
    Result enqueue(const EngineConfiguration& configuration,const std::string& original,bool tune=false,std::uint64_t automatic=0,bool weatherReply=false) {
        auto cfg=configuration;
        {std::lock_guard lock(transmitMutex);if(!automatic&&preparedId&&normalizedTransmitText(wireText(original))==normalizedTransmitText(preparedText)&&preparedOffset>=0)cfg.station.offsetHz=preparedOffset;}
        const auto generation=transmitGeneration.load();const auto text=normalizedTransmitText(wireText(messaging.expand(original,messageContext(cfg),nowMs(),false)));
        if(!tune&&text.size()>5&&std::all_of(text.begin(),text.end(),[first=text.front()](unsigned char c){return c==first||std::isspace(c);}))throw std::invalid_argument("Repeated-character transmission rejected (stuck key).");
        std::string recipient;
        auto frames=tune ? std::vector<WireFrame>{} : encodeMessage(cfg.station.settings,text,cfg.station.speed,cfg.selectedCall,cfg.forceIdentify,false,&recipient);
        if(!tune&&frames.empty())return {false,"Message did not produce any JS8 frames."};
        if(frames.size()>256)return {false,"Message is too long (maximum 256 frames)."};
        const int count=tune ? 1 : frames.size();const auto id=nextMessageId++;
        { std::lock_guard lock(transmitMutex);
            if(generation!=transmitGeneration||!transmissions.empty()||outputActive||status().framesRemaining)return {false,"A transmission is already active or was cancelled."};
            if(!automatic&&preparedId&&normalizedTransmitText(wireText(original))==normalizedTransmitText(preparedText)){automatic=preparedId;preparedId=0;preparedText.clear();}
            transmissions.push_back({std::move(frames),cfg,generation,rig.transmitToken(),tune,id,automatic,text,original,weatherReply,recipient});
            updateStatus([&](auto& s) { s.framesRemaining=count;s.tuning=tune;s.messageEnded=false;s.message=tune ? "Tuning queued" : "Message queued for the next JS8 cycle"; });
            if(!tune)event(TransmitEvent{id,text,"Queued",nowMs(),cfg.station.offsetHz,0,count,cfg.station.speed,automatic!=0});
        }
        if(!tune)messaging.framesPrepared(cfg.station.speed,nowMs());
        transmitReady.notify_one();return {true,"Message queued for the next JS8 cycle"};
    }
    void cancelTransmissions(bool disableModes=true) noexcept {
        ++transmitGeneration;rig.cancelTransmit();const auto cfg=config();messaging.cancel(disableModes,nowMs(),cfg.station.speed);
        if(!outputActive) { try { rig.testPtt(false); }catch(...){} }
        try {
            { std::lock_guard lock(transmitMutex);preparedId=0;preparedText.clear();for(const auto& tx:transmissions)if(!tx.tune)event(TransmitEvent{tx.messageId,tx.text,"Cancelled",nowMs(),tx.configuration.station.offsetHz,0,static_cast<int>(tx.frames.size()),tx.configuration.station.speed,tx.automaticId!=0});transmissions.clear();active={}; }
            updateStatus([](auto& s) { s.transmitting=false;s.framesRemaining=0;s.tuning=false;s.message="Transmit halted; pending queue cancelled."; });
        }catch(...){}
    }
    void automationLoop(std::stop_token stop) {
        std::future<std::string> weather;std::optional<WeatherReplyRequest> weatherRequest;
        while(!stop.stop_requested()) {
            try {
                const auto cfg=config();auto context=messageContext(cfg);
                if(weather.valid()&&weather.wait_for(std::chrono::seconds(0))==std::future_status::ready){
                    try{const auto text=weather.get();messaging.completeWeatherRequest(*weatherRequest,text,context,nowMs());}
                    catch(const std::exception& e){messaging.completeWeatherRequest(*weatherRequest,{},context,nowMs());updateStatus([&](auto& s){s.message=std::string("Weather reply: ")+e.what();});}weatherRequest.reset();
                }
                if(!weather.valid())if(auto request=messaging.takeWeatherRequest(context,nowMs())){weatherRequest=*request;const auto query=request->query;weather=std::async(std::launch::async,[query]{return fetchWeatherReply(query);});}
                if(auto request=messaging.next(context,nowMs())) {
                    auto outgoing=cfg;if(request->offsetHz>=0)outgoing.station.offsetHz=request->offsetHz;
                    try {
                        const auto result=enqueue(outgoing,request->text,false,request->id,request->weatherGeneration!=0);
                        if(!result.ok)messaging.defer(request->id,nowMs());
                    } catch(...) {
                        messaging.defer(request->id,nowMs());
                        throw;
                    }
                }
                if(auto prepared=messaging.prepare(context,nowMs())) {
                    {std::lock_guard lock(transmitMutex);preparedId=prepared->id;preparedText=wireText(prepared->text);preparedOffset=prepared->offsetHz;}
                    event(PreparedMessageEvent{prepared->text,prepared->reason});
                }
                if(messaging.status().watchdog&&status().armed) { cancelTransmissions();updateStatus([](auto& s) { s.armed=false;s.message="Idle watchdog: TX and automation disabled."; }); }
            }catch(const std::exception& e) { updateStatus([&](auto& s) { s.message=std::string("Messaging: ")+e.what(); }); }
            for(int i=0;i<10&&!stop.stop_requested();++i)std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    class Pipeline {
    public:
        Impl& owner;
        InputDsp dsp;
        std::deque<std::int16_t> ring;
        std::array<std::int64_t,modes.size()> cycles{};
        std::array<std::int64_t,modes.size()> lateCycles{};
        std::array<std::int64_t,modes.size()> syncSeconds{};
        std::int64_t anchor, total = 0, sinceSpectrum = 0;
        std::int64_t dialHz=0;
        std::uint64_t generation;
        bool replay;
        Pipeline(Impl& owner, std::int64_t anchor, std::uint64_t generation,bool replay=false)
            : owner(owner), anchor(anchor), generation(generation),replay(replay) {
            for (std::size_t i=0;i<modes.size();++i) cycles[i]=lateCycles[i]=anchor/(modes[i].periodSeconds*1000)-1;
        }
        void discontinuity(std::int64_t timestamp) {
            ring.clear(); total = sinceSpectrum = 0; anchor = timestamp;
            generation = ++owner.sourceGeneration;
            for (std::size_t i=0;i<modes.size();++i) cycles[i]=lateCycles[i]=anchor/(modes[i].periodSeconds*1000)-1;
            std::lock_guard lock(owner.jobMutex); owner.jobs.clear();
        }
        void append(std::span<const std::int16_t> samples, const EngineConfiguration& cfg) {
            if(dialHz&&dialHz!=cfg.station.requestedDialHz)discontinuity(anchor+total*1000/12000);
            dialHz=cfg.station.requestedDialHz;
            for (const auto sample : samples) { ring.push_back(sample); if (ring.size() > 372000) ring.pop_front(); }
            total += samples.size(); sinceSpectrum += samples.size();
            const auto shiftedNow = anchor + total*1000/12000 + cfg.station.driftMs;
            const int spectrumSamples=12000/std::clamp(cfg.spectrumFps,1,100);
            if (sinceSpectrum >= spectrumSamples) {
                sinceSpectrum %= spectrumSamples;
                const auto count = std::min<std::size_t>(4096, ring.size());
                std::vector<std::int16_t> tail(ring.end()-static_cast<std::ptrdiff_t>(count), ring.end());
                auto spectrum = dsp.spectrum(tail); spectrum.utcMs = shiftedNow; owner.event(std::move(spectrum));
            }
            for (std::size_t i=0;i<modes.size();++i) {
                const auto& m = modes[i]; const auto period = m.periodSeconds*1000LL;
                if(cfg.autoSync&&!replay&&(m.speed==Speed::Normal||m.speed==Speed::Slow)&&(cfg.multiDecode||m.speed==cfg.station.speed)) {
                    const auto second=shiftedNow/1000;const auto count=m.periodSeconds*12000LL;
                    if(second>syncSeconds[i]&&static_cast<std::int64_t>(ring.size())>=count){syncSeconds[i]=second;Job job;job.configuration=cfg;job.speed=m.speed;job.utcMs=shiftedNow-period;job.generation=generation;job.autoSync=true;job.samples.assign(ring.end()-count,ring.end());owner.queue(std::move(job));}
                    cycles[i]=lateCycles[i]=shiftedNow/period-1;continue;
                }
                if (!cfg.multiDecode && m.speed != cfg.station.speed) continue;
                const auto submit=[&](std::int64_t cycle,std::int64_t count){
                    const auto begin=(cycle*period-cfg.station.driftMs-anchor)*12,end=begin+count,oldest=total-static_cast<std::int64_t>(ring.size());
                    if(begin<oldest||begin<0||end>total)return;
                    Job job;job.configuration=cfg;job.speed=m.speed;job.utcMs=cycle*period;job.generation=generation;job.replay=replay;job.samples.assign(ring.begin()+(begin-oldest),ring.begin()+(end-oldest));owner.queue(std::move(job));
                };
                const auto needed=framesNeeded(m.speed);const auto early=(shiftedNow-needed/12)/period;
                if(early>cycles[i]){cycles[i]=early;submit(early,needed);}
                // Retry at the slot boundary for late signals. MessageEngine suppresses
                // frames already recovered by the upstream framesNeeded deadline.
                const auto late=shiftedNow/period-1;if(late>lateCycles[i]){lateCycles[i]=late;submit(late,m.periodSeconds*12000LL);}
            }
        }
    };

    void startInput() {
        stopInput();
        const auto cfg = config(); const auto generation = sourceGeneration.load();
        updateStatus([](auto& s) { s.message = "Opening audio input…"; });
        inputThread = std::jthread([this,cfg,generation](std::stop_token stop) {
            PaStream* stream = nullptr;
            try {
                if (cfg.audio.tciInput) {
                    if (cfg.rig.model != tciRigModel || !rig.state().connected) throw std::runtime_error("Connect a TCI radio before starting TCI RX audio.");
                    tci->startAudio(); Pipeline pipeline(*this,nowMs()-11,generation);
                    updateStatus([](auto& s) { s.monitoring = true; s.replay = false; s.message = "Receiving · TCI 48 kHz audio"; });
                    auto last = std::chrono::steady_clock::now(); bool txGap = false;
                    while (!stop.stop_requested()) {
                        const auto block = tci->receive(stop);
                        if (transmitting) { txGap = true; last = std::chrono::steady_clock::now(); continue; }
                        if (block.samples.empty()) {
                            if (!stop.stop_requested() && std::chrono::steady_clock::now()-last > std::chrono::seconds(3)) throw std::runtime_error("TCI RX audio stream stalled.");
                            continue;
                        }
                        if (txGap || block.discontinuity || std::chrono::steady_clock::now()-last > std::chrono::milliseconds(250)) pipeline.discontinuity(nowMs()-11);
                        txGap = false; last = std::chrono::steady_clock::now();
                        const auto live=config();pipeline.append(pipeline.dsp.downsample(block.samples,live.audio.inputGainDb),live);
                    }
                    tci->stopAudio(); return;
                }
                PaStreamParameters input{};
                { std::lock_guard lock(audioMutex); initializeAudio();
                  input.device = findDevice(cfg.audio.inputDevice, true);
                  const auto* device = Pa_GetDeviceInfo(input.device);
                  if (!device || device->maxInputChannels <= cfg.audio.inputChannel) throw std::runtime_error("Selected audio input/channel is unavailable.");
                  input.channelCount = std::min(2,device->maxInputChannels); input.sampleFormat = paFloat32;
                  input.suggestedLatency = device->defaultLowInputLatency;
                  paCheck(Pa_OpenStream(&stream, &input, nullptr, 48000, 480, paNoFlag, nullptr, nullptr));
                }
                paCheck(Pa_StartStream(stream));
                const auto* streamInfo = Pa_GetStreamInfo(stream);
                Pipeline pipeline(*this, nowMs()-static_cast<std::int64_t>(streamInfo->inputLatency*1000), generation);
                std::vector<float> interleaved(480*input.channelCount), mono(480);
                updateStatus([](auto& s) { s.monitoring = true; s.replay = false; s.message = "Receiving · 48 kHz audio input"; });
                while (!stop.stop_requested()) {
                    const auto error = Pa_ReadStream(stream, interleaved.data(), 480);
                    if (error != paInputOverflowed) paCheck(error);
                    else {
                        pipeline.discontinuity(nowMs()-static_cast<std::int64_t>(streamInfo->inputLatency*1000));
                        updateStatus([](auto& s) { s.message = "Input overflow: decoder timing reset after lost samples."; });
                    }
                    for (std::size_t i=0;i<mono.size();++i) mono[i] = interleaved[i*input.channelCount+cfg.audio.inputChannel];
                    const auto live=config();const auto samples = pipeline.dsp.downsample(mono,live.audio.inputGainDb); pipeline.append(samples,live);
                }
            } catch (const std::exception& e) {
                updateStatus([&](auto& s) { s.monitoring = false; s.message = std::string("Audio input: ")+e.what(); });
            }
            if (stream) { Pa_AbortStream(stream); std::lock_guard lock(audioMutex); Pa_CloseStream(stream); }
        });
    }
    void startReplay(const std::string& path, bool realtime) {
        stopInput(); const auto cfg = config(); const auto generation = sourceGeneration.load();
        inputThread = std::jthread([this,path,cfg,generation,realtime](std::stop_token stop) {
            SF_INFO info{}; SNDFILE* file = sf_open(path.c_str(), SFM_READ, &info);
            try {
                if (!file) throw std::runtime_error(sf_strerror(nullptr));
                if ((info.samplerate != 12000 && info.samplerate != 48000) || info.channels <= cfg.audio.inputChannel)
                    throw std::runtime_error("Replay requires 12 or 48 kHz audio and the selected input channel.");
                Pipeline pipeline(*this, nowMs()/30000*30000, generation,true);
                updateStatus([](auto& s) { s.monitoring = true; s.replay = true; s.message = "Replaying recorded audio"; });
                const int block = info.samplerate/10;
                std::vector<float> interleaved(block*info.channels), mono(block);const auto replayStart=std::chrono::steady_clock::now();std::int64_t replayFrames=0;
                while (!stop.stop_requested()) {
                    const auto frames = sf_readf_float(file, interleaved.data(), block);
                    if (!frames) break;
                    for (sf_count_t i=0;i<frames;++i) mono[i] = interleaved[i*info.channels+cfg.audio.inputChannel];
                    std::vector<std::int16_t> samples;
                    const auto live=config();
                    if (info.samplerate == 48000) samples = pipeline.dsp.downsample(std::span(mono).first(frames),live.audio.inputGainDb);
                    else samples=pipeline.dsp.convert12k(std::span(mono).first(frames),live.audio.inputGainDb);
                    pipeline.append(samples,live);
                    if(realtime){replayFrames+=frames;const auto deadline=replayStart+std::chrono::nanoseconds(replayFrames*1000000000LL/info.samplerate);while(!stop.stop_requested()&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_until(std::min(deadline,std::chrono::steady_clock::now()+std::chrono::milliseconds(10)));}
                }
                updateStatus([](auto& s) { s.monitoring = false; s.message = "Recorded audio replay complete"; });
            } catch (const std::exception& e) { updateStatus([&](auto& s) { s.monitoring = false; s.message = std::string("Replay: ")+e.what(); }); }
            if (file) sf_close(file);
        });
    }
    void decodeLoop(std::stop_token stop) {
        std::unique_ptr<JS8::Decoder> decoder;
        bool decoderProfile=false;std::int64_t decoderDial=0;
        MessageEngine messages;
        std::uint64_t previousGeneration = 0;
        std::map<std::uint64_t,std::int64_t> observed;
        const auto missing=[&]{if(previousGeneration!=sourceGeneration)return;for(auto a:messages.expire(nowMs(),config().missingFrameIndicator)){if(!a.replay){const auto first=observed.find(a.messageId);if(first!=observed.end())a.utcMs=first->second;a.lastUtcMs=a.observedMs;}a.dialHz=config().station.requestedDialHz;messaging.receive(a,messageContext(config()),nowMs());event(std::move(a));}};
        while (!stop.stop_requested()) {
            if(previousGeneration!=sourceGeneration){messages.clear();observed.clear();decoder.reset();previousGeneration=sourceGeneration;}
            missing();
            Job job;
            { std::unique_lock lock(jobMutex);
              if (!jobReady.wait_for(lock,stop,std::chrono::milliseconds(100),[&]{return !jobs.empty();})){if(stop.stop_requested())return;continue;}
              job = std::move(jobs.front()); jobs.pop_front();
            }
            if (job.generation != sourceGeneration||job.configuration.enhancedDecoder!=config().enhancedDecoder) continue;
            if (previousGeneration != job.generation) { messages.clear();observed.clear();previousGeneration = job.generation; }
            try {
                if(job.speed==job.configuration.station.speed){std::lock_guard lock(recordingMutex);lastAudio=job.samples;}
                updateStatus([](auto& s) { s.decoding = true; });
                if(decoder&&(decoderProfile!=job.configuration.enhancedDecoder||decoderDial!=job.configuration.station.requestedDialHz))decoder.reset();
                if (!decoder) decoder = std::make_unique<JS8::Decoder>();
                decoderProfile=job.configuration.enhancedDecoder;decoderDial=job.configuration.station.requestedDialHz;
                const auto& station = job.configuration.station;
                JS8::DecodeRequest request{job.samples, static_cast<int>(job.speed)};
                const int seconds = static_cast<int>((job.utcMs/1000)%86400);
                request.utc = seconds/3600*10000 + seconds/60%60*100 + seconds%60;
                request.offsetHz = station.offsetHz;
                request.enhanced=job.configuration.enhancedDecoder;
                request.syncStats=job.configuration.decodeAttempts;
                if (station.filterEnabled) {
                    const int center=job.configuration.filterCenterHz<0?station.offsetHz:job.configuration.filterCenterHz;
                    request.minimumHz = std::max(0, center-station.filterWidthHz/2);
                    request.maximumHz = std::min(5000, center+station.filterWidthHz/2);
                }
                DecodeTelemetry telemetry;telemetry.speed=job.speed;telemetry.utcMs=job.utcMs;telemetry.replay=job.replay;const auto start=std::chrono::steady_clock::now();
                decoder->decode(request, [&](const JS8::Event::Variant& value) {
                    if (job.generation != sourceGeneration||job.configuration.enhancedDecoder!=config().enhancedDecoder) return;
                    if(const auto* sync=std::get_if<JS8::Event::SyncState>(&value)){++telemetry.candidates;if(telemetry.marks.size()<128)telemetry.marks.push_back({static_cast<int>(sync->frequency),static_cast<Speed>(sync->mode),sync->type==JS8::Event::SyncState::Type::DECODED,sync->type==JS8::Event::SyncState::Type::CANDIDATE?sync->sync.candidate:0});}
                    if(const auto* finished=std::get_if<JS8::Event::DecodeFinished>(&value))telemetry.decoded=finished->decoded;
                    if (const auto* decoded = std::get_if<JS8::Event::Decoded>(&value)) {
                        const auto logContext=messageContext(config());const auto logTime=nowMs();
                        try{messaging.receiveFrame(*decoded,logContext,logTime,job.replay);}
                        catch(const std::exception& e){updateStatus([&](auto& s){s.message=std::string("Receive log: ")+e.what();});}
                        if (auto activity = messages.accept(*decoded, job.autoSync?static_cast<std::int64_t>(std::llround((job.utcMs+decoded->xdt*1000.0)/(mode(job.speed).periodSeconds*1000.0)))*mode(job.speed).periodSeconds*1000:job.utcMs,job.replay?job.utcMs:nowMs(),job.replay)) {
                            missing();
                            if(job.autoSync){const auto period=mode(job.speed).periodSeconds*1000LL;const auto phase=job.utcMs+static_cast<std::int64_t>(std::lround(decoded->xdt*1000));auto error=phase%period;if(error>period/2)error-=period;if(error< -period/2)error+=period;telemetry.driftCorrections.push_back(static_cast<int>((job.configuration.station.driftMs-error)%period));}
                            activity->replay=job.replay;activity->dialHz=job.configuration.station.requestedDialHz;
                            if(!job.replay){const auto now=nowMs();const auto [first,created]=observed.try_emplace(activity->messageId,now);activity->utcMs=first->second;activity->lastUtcMs=now;if(observed.size()>8192)observed.erase(observed.begin());}
                            auto context=messageContext(job.configuration);context.replay=job.replay;
                            event(*activity);
                            try{messaging.receiveDirectedLog(*activity,logContext,logTime);}
                            catch(const std::exception& e){updateStatus([&](auto& s){s.message=std::string("Directed log: ")+e.what();});}
                            try { messaging.receive(*activity,context,nowMs()); }
                            catch(const std::exception& e) { updateStatus([&](auto& s){s.message=std::string("Messaging store: ")+e.what();}); }
                        }
                    }
                });
                const auto& audio=job.configuration.audio;
                if(!job.replay&&!job.autoSync&&job.generation==sourceGeneration&&audio.saveAudio&&(!audio.recordingDirectory.empty())&&(audio.saveAudio==2||telemetry.decoded)){
                    try{std::filesystem::create_directories(audio.recordingDirectory);writeWave((std::filesystem::path(audio.recordingDirectory)/(std::to_string(job.utcMs)+"_"+std::to_string(int(job.speed))+".wav")).string(),job.samples);}catch(const std::exception& e){updateStatus([&](auto& s){s.message=std::string("Audio recording: ")+e.what();});}
                }
                telemetry.elapsedMs=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();event(std::move(telemetry));
                updateStatus([](auto& s) { s.decoding = false; });
            } catch (const std::exception& e) { updateStatus([&](auto& s) { s.decoding = false; s.message = std::string("Decoder: ")+e.what(); }); }
        }
    }
    void transmitLoop(std::stop_token stop) {
        while (!stop.stop_requested()) {
            Transmission tx;
            { std::unique_lock lock(transmitMutex);
              if (!transmitReady.wait(lock, stop, [&] { return !transmissions.empty(); })) return;
              tx = std::move(transmissions.front()); transmissions.pop_front(); outputActive = true;
              active={};active.id=tx.messageId;active.generation=tx.generation;active.cfg=tx.configuration;active.frames=tx.frames;active.source=tx.sourceText;active.text=tx.text;active.recipient=tx.recipient;active.manual=!tx.tune&&!tx.automaticId;active.allowed=!tx.tune&&!tx.automaticId&&tx.frames.size()>1&&tx.sourceText.find('<')==std::string::npos;
              if(active.allowed){const auto commands=commandCatalog();for(const auto& f:tx.frames){const auto unpacked=unpackFrame({0,0,0,1500,f.packed,f.bits,1.0f,int(tx.configuration.station.speed)});if(unpacked.directed.size()>2)for(const auto& c:commands)if(c.token==unpacked.directed[2]&&c.buffered)active.allowed=false;}}
            }
            std::unique_ptr<TransmitAudio> stream;
            bool completed = false, rigPrepared = false,started=false,lifecycleOpen=false,lifecycleEnded=false;
            const auto cancelled = [&] { return stop.stop_requested() || tx.generation != transmitGeneration || tx.rigToken != rig.transmitToken() || (tx.weatherReply&&!messaging.weatherTransmissionValid(tx.automaticId,messageContext(config()),nowMs(),started)); };
            const auto endMessage=[&]{if(lifecycleOpen){lifecycleOpen=false;lifecycleEnded=true;updateStatus([](auto& s){s.messageEnded=true;});event(TransmitLifecycleEvent{tx.messageId,false,nowMs()});}};
            std::vector<std::string> audioReports;
            int sentFrames=0;std::int64_t startedUtc=nowMs();std::string displayText;
            try {
                if (cancelled()) throw std::runtime_error("Transmission cancelled.");
                if(outputFactory) stream = outputFactory(tx.configuration.audio);
                else if(tx.configuration.audio.tciOutput) {
                    if(tx.configuration.rig.model != tciRigModel || !rig.state().connected) throw std::runtime_error("Connect the TCI radio before transmitting TCI audio.");
                    stream = std::make_unique<TciTransmit>(tci);
                }
                else {
                    std::lock_guard lock(audioMutex); initializeAudio();
                    stream = std::make_unique<PortAudioTransmit>(findDevice(tx.configuration.audio.outputDevice,false),tx.configuration.audio);
                }
                const auto& cfg = tx.configuration;
                const auto speed = cfg.station.speed;
                const std::int64_t period = mode(speed).periodSeconds*1000;
                const double latency = stream->latencySeconds();
                const auto clockNow = [&] { return nowMs()+cfg.station.driftMs; };
                const auto margin = cfg.rig.leadMs+1000+static_cast<std::int64_t>(latency*1000);
                auto target = ((clockNow()+margin+period-1)/period)*period+startDelayMs(speed);
                const auto waitUntil = [&](std::int64_t instant) {
                    while (!cancelled() && clockNow() < instant) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                };
                const bool controlled = cfg.rig.model || cfg.rig.ptt != PttMethod::Vox || rig.state().connected;
                InputDsp txDsp;
                std::vector<std::int16_t> txPreview;
                int previewShift=0;
                std::size_t previewSamples=0;
                OutputGain outputGain;
                std::array<float,480> adjusted{};
                const int baseLevel=tx.tune?cfg.audio.tuneAttenuationDb:cfg.audio.attenuationDb;
                const auto write = [&](std::span<const float> mono) {
                    for (std::size_t pos=0;pos<mono.size() && !cancelled();pos+=480) {
                        const auto count = std::min<std::size_t>(480, mono.size()-pos);
                        outputGain.targetDb((tx.tune?tuneLevel.load():txLevel.load())-baseLevel);
                        outputGain.apply(mono.subspan(pos,count),std::span(adjusted).first(count));
                        const auto block=std::span<const float>(adjusted).first(count);
                        stream->write(block);
                        const auto converted=txDsp.downsample(block);
                        txPreview.insert(txPreview.end(),converted.begin(),converted.end());
                        if(txPreview.size()>4096)txPreview.erase(txPreview.begin(),txPreview.end()-4096);
                        previewSamples+=count;
                        if(previewSamples>=4800) {
                            auto preview=txDsp.spectrum(txPreview);preview.transmitted=true;
                            preview.originHz=previewShift;preview.utcMs=clockNow();
                            event(std::move(preview));previewSamples=0;
                        }
                    }
                };
                auto count = tx.tune ? 1U : tx.frames.size();
                std::uint64_t revision=0;
                for (std::size_t i=0;i<count && !cancelled();++i,target+=period) {
                    std::optional<std::pair<std::int64_t,int>> retune;
                    {std::lock_guard lock(transmitMutex);if(active.id==tx.messageId){if(active.revision!=revision){tx.frames=active.frames;tx.text=active.text;tx.sourceText=active.source;tx.recipient=active.recipient;revision=active.revision;count=tx.frames.size();}retune=active.retune;active.retune.reset();active.started=i+1;}}
                    if(retune){if(rigPrepared){const auto result=rig.endTransmit();rigPrepared=false;reportPtt(rig.state().ptt);if(!result.ok)throw std::runtime_error(result.message);}transmitting=false;if(cfg.rig.model&&retune->first!=cfg.station.requestedDialHz){const auto result=rig.setDial(retune->first).get();if(!result.ok)throw std::runtime_error(result.message);}tx.configuration.station.requestedDialHz=retune->first;tx.configuration.station.offsetHz=retune->second;event(RetuneEvent{retune->first,retune->second});}

                    const int shift = cfg.rig.split == RigSplit::None ? 0 : (cfg.station.offsetHz/500)*500-1500;
                    const int audioOffset = cfg.station.offsetHz-shift;
                    std::vector<float> wave;
                    if (tx.tune) {
                        wave.resize(48000*30);
                        const double amplitude = std::pow(10.0,cfg.audio.tuneAttenuationDb/20.0);
                        for (std::size_t j=0;j<wave.size();++j) {
                            const double envelope = std::min({1.0,j/240.0,(wave.size()-1-j)/240.0});
                            wave[j] = amplitude*envelope*std::sin(2*3.14159265358979323846*audioOffset*j/48000.0);
                        }
                        target = clockNow()+margin; // TUNE does not wait for a JS8 slot.
                    } else wave = modulate(tx.frames[i],speed,audioOffset,cfg.audio.attenuationDb);
                    waitUntil(target-margin);
                    if (cancelled()) break;
                    if (controlled&&!rigPrepared) {
                        const auto prepared = rig.beginTransmit(tx.rigToken,cfg.station.requestedDialHz,cfg.station.offsetHz);
                        if (!prepared.result.ok) throw std::runtime_error(prepared.result.message);
                        rigPrepared = true;
                        reportPtt(cfg.rig.ptt==PttMethod::Vox?false:rig.state().ptt);
                        if (prepared.audioOffsetHz != audioOffset) throw std::runtime_error("Rig split configuration changed during transmission.");
                    }
                    const auto audioStart = target-static_cast<std::int64_t>(latency*1000);
                    if (clockNow()+cfg.rig.leadMs > audioStart) throw std::runtime_error("CAT/PTT preparation missed the transmit window. Send again.");
                    waitUntil(audioStart);
                    if (cancelled()) break;
                    transmitting = true;
                    updateStatus([&](auto& s) { s.transmitting = true; s.framesRemaining = count-i; s.tuning = tx.tune; s.message = tx.tune ? "Tuning (30-second limit)" : "Transmitting JS8"; });
                    if(!started)startedUtc=nowMs();started=true;
                    // PTT is published before the first keyed frame; VOX/manual
                    // paths report the software transmit state at audio start.
                    reportPtt(true);
                    if(!tx.tune&&!lifecycleEnded&&!lifecycleOpen){lifecycleOpen=true;event(TransmitLifecycleEvent{tx.messageId,true,nowMs()});}
                    if(!tx.tune) {
                        const auto& frame=tx.frames[i];
                        const JS8::Event::Decoded decoded{0,0,0.0f,static_cast<float>(cfg.station.offsetHz),frame.packed,frame.bits,1.0f,static_cast<int>(speed)};
                        displayText+=unpackFrame(decoded).text;
                        event(TransmitEvent{tx.messageId,tx.text,"Transmitting",startedUtc,cfg.station.offsetHz,static_cast<int>(i),static_cast<int>(count),cfg.station.speed,tx.automaticId!=0,displayText,frame.tones,tx.sourceText,tx.recipient});
                    }
                    previewShift=shift;txPreview.clear();previewSamples=0;
                    stream->start(); write(wave);
                    if (cancelled()) stream->abort(); else { stream->drain();++sentFrames; }
                    if(cfg.audio.tciOutput&&!outputFactory)audioReports.push_back(tci->transmitDiagnostics());
                    if(cancelled()||i+1==count)endMessage();
                    if (!cancelled()) waitUntil(clockNow()+cfg.rig.tailMs);
                    const bool holding=controlled&&cfg.rig.holdPtt&&!tx.tune&&i+1<count;
                    if (controlled&&!holding) {
                        const auto released = rig.endTransmit(); rigPrepared = false;
                        if (!released.ok) throw std::runtime_error(released.message);
                    }
                    if(!holding)reportPtt(controlled?rig.state().ptt:false,lifecycleEnded&&!tx.tune);
                    transmitting = holding;
                    updateStatus([&](auto& s) { s.transmitting = holding;s.tuning=false;if(holding)s.message="PTT held for the next JS8 frame"; });
                }
                completed = !cancelled();
            } catch (const std::exception& e) {
                if (!cancelled()) updateStatus([&](auto& s) { s.armed = false; s.transmitError=std::string("Audio output: ")+e.what(); s.message=s.transmitError; });
            }
            if(tx.configuration.audio.tciOutput&&!outputFactory) {
                const auto report=tci->transmitDiagnostics();
                if(audioReports.empty()||audioReports.back()!=report)audioReports.push_back(report);
            }
            transmitting = false;
            if (stream) { stream->abort(); std::lock_guard lock(audioMutex); stream.reset(); }
            const bool endedInCleanup=lifecycleOpen;
            endMessage(); // Abort/exception/stop before the final release, exactly once.
            const auto radioAfter = rig.state();
            const auto released = rigPrepared ? rig.endTransmit() : Result{!radioAfter.fault,radioAfter.message};
            if (!released.ok) updateStatus([&](auto& s) { s.armed = false; s.transmitError=released.message; s.message = released.message; });
            // Preserve true/unknown failed-release state; never invent an OFF.
            reportPtt(controlledPttState(tx.configuration),endedInCleanup&&!tx.tune);
            for(std::size_t frame=0;frame<audioReports.size();++frame)
                event(TransmitDiagnosticEvent{nowMs(),tx.messageId,std::string(tx.tune?"TUNE":"JS8")+" frame="+std::to_string(frame+1)+" "+audioReports[frame]});
            if(!tx.tune) {
                const bool success=completed&&released.ok;
                try { messaging.finished(tx.automaticId,tx.text,messageContext(tx.configuration),startedUtc,success,started,displayText); }
                catch(const std::exception& e) { updateStatus([&](auto& s) { s.message=std::string("Message log: ")+e.what(); }); }
                event(TransmitEvent{tx.messageId,tx.text,success ? "Sent" : cancelled() ? "Halted" : "Failed",startedUtc,tx.configuration.station.offsetHz,sentFrames,static_cast<int>(tx.frames.size()),tx.configuration.station.speed,tx.automaticId!=0,displayText,{},tx.sourceText,tx.recipient});
            }
            messaging.resetTimers(tx.configuration.station.speed,nowMs());
            {std::lock_guard lock(transmitMutex);if(active.id==tx.messageId)active={};outputActive=false;}
            if (tx.generation == transmitGeneration) updateStatus([&](auto& s) {
                s.transmitting = false; s.framesRemaining = 0; s.tuning = false;
                const auto radio = rig.state();
                if (radio.fault) { s.armed = false; s.message = "Rig fault: "+radio.message; }
                if (completed && released.ok) s.message = tx.tune ? "Tuning complete" : tx.configuration.rig.ptt == PttMethod::Vox ? "Message audio sent (VOX / manual PTT)" : "Message sent; PTT released";
            });
        }
    }
};

RadioEngine::RadioEngine(std::function<std::unique_ptr<RigBackend>()> rigFactory, TransmitAudioFactory outputFactory)
    : impl_(std::make_unique<Impl>(std::move(rigFactory),std::move(outputFactory))) {}
RadioEngine::~RadioEngine() = default;
void RadioEngine::configure(const EngineConfiguration& configuration) {
    impl_->txLevel=effectiveOutputDb(configuration.audio.attenuationDb,configuration.audio.txGainDb);
    impl_->tuneLevel=effectiveOutputDb(configuration.audio.tuneAttenuationDb,configuration.audio.tuneGainDb);
    EngineConfiguration previous;
    {std::lock_guard lock(impl_->configMutex);previous=impl_->configuration;impl_->configuration=configuration;impl_->configuration.rig.tciAudio=configuration.audio.tciOutput;}
    std::uint64_t abandon=0;
    {std::lock_guard lock(impl_->transmitMutex);if(impl_->preparedId&&(((!configuration.station.draft.empty()||!previous.station.draft.empty())&&normalizedTransmitText(wireText(configuration.station.draft))!=normalizedTransmitText(impl_->preparedText))||configuration.station.requestedDialHz!=previous.station.requestedDialHz||configuration.station.settings.callsign!=previous.station.settings.callsign)){abandon=impl_->preparedId;impl_->preparedId=0;impl_->preparedText.clear();}}
    if(abandon)impl_->messaging.abandon(abandon);
    impl_->messaging.updateContext(impl_->messageContext(configuration),nowMs());
    if(previous.station.requestedDialHz!=configuration.station.requestedDialHz)impl_->messaging.changeDial(previous.station.requestedDialHz,configuration.station.requestedDialHz);
}
EngineStatus RadioEngine::status() const { return impl_->status(); }
std::vector<AudioDevice> RadioEngine::devices() {
    std::lock_guard lock(impl_->audioMutex); impl_->initializeAudio();
    const int count = Pa_GetDeviceCount(); paCheck(count);
    std::vector<AudioDevice> devices;
    for (int i=0;i<count;++i) {
        const auto* device = Pa_GetDeviceInfo(i);
        devices.push_back({i,deviceName(i),device->maxInputChannels,device->maxOutputChannels});
    }
    return devices;
}
std::string RadioEngine::audioDiagnostics(){std::lock_guard lock(impl_->audioMutex);impl_->initializeAudio();std::ostringstream out;out<<inputAuthorizationContext();out<<"Microphone authorization: "<<authorizationName(inputAuthorization())<<"\nPortAudio: "<<Pa_GetVersionText()<<"\n";const int count=Pa_GetDeviceCount();paCheck(count);for(int i=0;i<count;++i){const auto* device=Pa_GetDeviceInfo(i);out<<"Device "<<i<<": "<<deviceName(i)<<"; inputs="<<device->maxInputChannels<<"; outputs="<<device->maxOutputChannels<<"; default rate="<<device->defaultSampleRate;if(i==Pa_GetDefaultInputDevice())out<<"; DEFAULT INPUT";if(i==Pa_GetDefaultOutputDevice())out<<"; DEFAULT OUTPUT";if(device->maxInputChannels){PaStreamParameters input{};input.device=i;input.channelCount=1;input.sampleFormat=paFloat32;input.suggestedLatency=device->defaultLowInputLatency;out<<"; 48 kHz mono input="<<(Pa_IsFormatSupported(&input,nullptr,48000)==paFormatIsSupported?"supported":"unsupported");}out<<"\n";}return out.str();}
Result RadioEngine::execute(const Command& command) {
    try {
        switch (command.operation) {
        case Operation::Monitor:
            if(command.number&&!canOpenInput(impl_->config().audio.tciInput,inputAuthorization()))return {false,"Microphone access is "+authorizationName(inputAuthorization())+". Use Settings → Audio → Microphone Access."};
            if (command.number) impl_->startInput(); else impl_->stopInput();
            return {true, command.number ? "Opening audio input…" : "Input stopped."};
        case Operation::SetDial:
            if (status().framesRemaining) return {false,"Halt transmission before changing frequency."};
            if (!impl_->config().rig.model) return {true,"Local dial updated (no CAT model selected)."};
            if (!rigState().connected) {
                if (impl_->config().rig.model) return {false,"Connect the configured CAT rig before setting its frequency."};
                return {true,"Local dial updated (CAT disconnected)."};
            }
            if (impl_->config().rig.model) impl_->rig.setDial(command.number);
            return {true,"CAT frequency request queued; waiting for readback."};
        case Operation::EnableTransmitter: {
            if (command.number) { const auto ready = transmitReady(); if (!ready.ok) return ready; }
            if (!command.number) halt();
            const auto radio=rigState();
            impl_->updateStatus([&](auto& s) { s.armed = command.number != 0; if(!s.armed&&radio.fault)s.transmitError="Rig fault: "+radio.message; if(s.armed)s.transmitError.clear(); s.message = s.armed ? "TX enabled" : "TX disabled"; });
            return {true, status().message};
        }
        case Operation::Tune:
        case Operation::Send: {
            const bool tune = command.operation == Operation::Tune;
            if (tune && !command.number) { halt(); return {true,"Tuning stopped."}; }
            const auto ready = transmitReady(); if (!ready.ok) return ready;
            if (!status().armed) return {false,"Enable TX audio before sending."};
            if (status().framesRemaining) return {false,"A message is already queued. Use Halt to cancel it."};
            return impl_->enqueue(impl_->config(),command.text,tune);
        }
        case Operation::RepeatCq:
        case Operation::AutoReply:
        case Operation::Heartbeat:
        case Operation::HeartbeatMode:
        case Operation::HeartbeatAck: {
            auto prefs=impl_->messaging.settings();
            if(command.operation==Operation::AutoReply)prefs.autoReply=command.number!=0;
            if(command.operation==Operation::RepeatCq){prefs.cqEnabled=command.number!=0;if(prefs.cqEnabled&&!prefs.cqMinutes)return {false,"Choose a CQ repeat interval first."};}
            if(command.operation==Operation::Heartbeat){prefs.heartbeats=command.number!=0;if(prefs.heartbeats)prefs.heartbeatNetworking=true;}
            if(command.operation==Operation::HeartbeatMode){prefs.heartbeatNetworking=command.number!=0;if(!prefs.heartbeatNetworking)prefs.heartbeats=false;}
            if(command.operation==Operation::HeartbeatAck)prefs.heartbeatAcks=command.number!=0;
            impl_->messaging.touch(nowMs());impl_->messaging.configure(prefs,nowMs(),impl_->config().station.speed,(command.operation==Operation::Heartbeat||command.operation==Operation::HeartbeatMode)&&!command.number);return {true,"Messaging mode updated."};
        }
        case Operation::MultiDecode: {
            std::lock_guard lock(impl_->configMutex); impl_->configuration.multiDecode = command.number != 0;
            return {true,"Decoder speed selection updated."};
        }
        case Operation::Halt: halt(); return {true,"Transmit halted."};
        default: return {false,"This radio operation has not been ported yet."};
        }
    } catch (const std::exception& e) { return {false,e.what()}; }
}
void RadioEngine::halt() noexcept { impl_->cancelTransmissions(false); }
Result RadioEngine::replay(const std::string& path, bool realtime) {
    if (status().framesRemaining) return {false,"Halt the queued transmission before replaying audio."};
    impl_->startReplay(path,realtime); return {true,"Opening recorded audio…"};
}
std::vector<EngineEvent> RadioEngine::poll() {
    for(auto& approval:impl_->messaging.pollApprovals(nowMs()))impl_->event(std::move(approval));
    // Serialize idle/test/external readback with worker ownership. UI polling must
    // never publish an OFF ahead of an already queued message's TX.END.
    std::lock_guard txLock(impl_->transmitMutex);
    if(!impl_->outputActive&&impl_->transmissions.empty()){
        const bool on=impl_->rig.state().ptt;
        if(!impl_->pttTelemetryKnown||on!=impl_->pttTelemetry){impl_->event(PttEvent{on,nowMs(),false});impl_->pttTelemetry=on;impl_->pttTelemetryKnown=true;}
    }
    std::lock_guard lock(impl_->eventMutex);
    std::vector<EngineEvent> result;
    while (!impl_->events.empty()) { result.push_back(std::move(impl_->events.front())); impl_->events.pop_front(); }
    return result;
}
Result RadioEngine::saveLastAudio(const std::string& path) const {try{std::vector<std::int16_t> samples;{std::lock_guard lock(impl_->recordingMutex);samples=impl_->lastAudio;}writeWave(path,samples);return {true,"Receive audio saved."};}catch(const std::exception& e){return {false,e.what()};}}
Result RadioEngine::transmitReady() const { return impl_->isReady(); }
void RadioEngine::openMessageStore(const std::string& path) { impl_->messaging.open(path); }
std::shared_ptr<MessageStore> RadioEngine::messageStore() const { return impl_->messaging.store(); }
void RadioEngine::configureMessaging(const MessagingSettings& prefs) { impl_->messaging.configure(prefs,nowMs(),impl_->config().station.speed); }
MessagingStatus RadioEngine::messagingStatus() const { return impl_->messaging.status(); }
void RadioEngine::noteUserActivity() { impl_->messaging.touch(nowMs()); }
void RadioEngine::clearHeard(const std::string& call,bool allBands){impl_->messaging.clearHeard(call,allBands);}
bool RadioEngine::approveMessage(std::uint64_t id,bool yes,bool remote,bool confirmationOnly) { return impl_->messaging.approve(id,yes,nowMs(),remote,confirmationOnly); }
Result RadioEngine::queueHeartbeat() { try { impl_->messaging.heartbeatNow(impl_->messageContext(impl_->config()),nowMs());return {true,"Heartbeat queued."}; }catch(const std::exception& e){return {false,e.what()};} }
std::string RadioEngine::expandMessage(const std::string& text) const { return impl_->messaging.expand(text,impl_->messageContext(impl_->config()),nowMs()); }
void RadioEngine::discardPrepared(){std::uint64_t id=0;{std::lock_guard lock(impl_->transmitMutex);id=impl_->preparedId;impl_->preparedId=0;impl_->preparedText.clear();}if(id)impl_->messaging.abandon(id);}
bool RadioEngine::canRetargetTransmit() const{std::lock_guard lock(impl_->transmitMutex);const auto& a=impl_->active;return a.manual&&a.generation==impl_->transmitGeneration&&a.started<a.frames.size();}
Result RadioEngine::retargetTransmit(std::int64_t dial,int offset){std::lock_guard lock(impl_->transmitMutex);auto& a=impl_->active;if(!a.manual||a.generation!=impl_->transmitGeneration||a.started>=a.frames.size())return {false,"No editable future manual frame is available for QSY."};if(dial<1||dial>100000000000LL||offset<100||offset>4500)return {false,"TX QSY is outside the supported frequency range."};a.retune=std::pair{dial,offset};return {true,"QSY scheduled for the next frame; current frame remains unchanged."};}
bool RadioEngine::typeaheadAllowed() const{std::lock_guard lock(impl_->transmitMutex);const auto& a=impl_->active;return a.allowed&&a.generation==impl_->transmitGeneration&&a.started&&a.started<a.frames.size();}
Result RadioEngine::appendTypeahead(const std::string& source){try{std::lock_guard lock(impl_->transmitMutex);auto& a=impl_->active;if(!a.allowed||a.generation!=impl_->transmitGeneration||!a.started||a.started>=a.frames.size())return {false,"Typeahead is closed for this message/frame."};if(source==a.source)return {true,{}};const auto text=normalizedTransmitText(wireText(source));std::string recipient;auto frames=encodeMessage(a.cfg.station.settings,text,a.cfg.station.speed,a.cfg.selectedCall,a.cfg.forceIdentify,false,&recipient);if(frames.size()>256||frames.size()<=a.started)return {false,"Typeahead exceeds the frame limit or the editable boundary."};for(std::size_t i=0;i<a.started;++i)if(frames[i].packed!=a.frames[i].packed||frames[i].bits!=a.frames[i].bits)return {false,"This edit would change a frame already prepared for transmission."};a.frames=std::move(frames);a.source=source;a.text=text;a.recipient=std::move(recipient);++a.revision;return {true,"Unsent text updated; prepared frames are unchanged."};}catch(const std::exception& e){return {false,e.what()};}}
Result RadioEngine::queueMessage(const std::string& text) {
    try {if(wireText(text).empty())return {false,"Message is empty."};const auto cfg=impl_->config();const auto expanded=normalizedTransmitText(wireText(impl_->messaging.expand(text,impl_->messageContext(cfg),nowMs(),false)));if(encodeMessage(cfg.station.settings,expanded,cfg.station.speed,{},cfg.forceIdentify).size()>256)return {false,"Message is too long (maximum 256 frames)."};impl_->messaging.messageNow(text,impl_->messageContext(impl_->config()),nowMs());return {true,"Message queued."};}
    catch(const std::exception& e){return {false,e.what()};}
}
Result RadioEngine::connectRig(const RigConfiguration& cfg) {
    if (status().framesRemaining || impl_->outputActive) return {false,"Halt transmission and wait for audio to stop before reconnecting the rig."};
    const auto valid = validateRigConfiguration(cfg); if (!valid.ok) return valid;
    halt(); impl_->updateStatus([](auto& s) { s.armed = false; });
    if (impl_->config().audio.tciInput && status().monitoring) impl_->stopInput();
    impl_->rig.connect(cfg); return {true,"Connecting CAT / PTT…"};
}
Result RadioEngine::disconnectRig() {
    if (status().framesRemaining || impl_->outputActive) return {false,"Halt transmission and wait for audio to stop before disconnecting the rig."};
    halt(); impl_->updateStatus([](auto& s) { s.armed = false; });
    if (impl_->config().audio.tciInput && status().monitoring) impl_->stopInput();
    // UI prevents disconnect while audio is active. Destructor joins audio before rig cleanup.
    impl_->rig.disconnect(); return {true,"Disconnecting CAT / PTT…"};
}
RigState RadioEngine::rigState() const { return impl_->rig.state(); }
RigConfiguration RadioEngine::connectedRigConfiguration() const { return impl_->rig.configuration(); }
Result RadioEngine::testPtt(bool on) {
    if (status().framesRemaining || status().armed || impl_->outputActive) return {false,"Disable TX before testing PTT."};
    impl_->rig.testPtt(on); return {true,on ? "PTT test requested (3-second limit)." : "PTT release requested."};
}
void RadioEngine::stop() { impl_->cancelTransmissions();impl_->updateStatus([](auto& s){s.armed=false;});impl_->stopInput(); }
}
