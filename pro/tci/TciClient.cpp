// SPDX-License-Identifier: GPL-3.0-or-later
// Protocol implementation from Expert Electronics TCI 2.1 specification (64-byte compatible audio header).
#include "tci/TciClient.h"
#include "tci/TxAudioBuffer.h"
#include "tci/TciWriteQueue.h"
#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/beast/websocket.hpp>
#include <algorithm>
#include <atomic>
#include <bit>
#include <charconv>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <map>
#include <cctype>
#include <thread>
#include <sstream>
#include <iomanip>

namespace js8pro {
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace websocket = beast::websocket;
using tcp = asio::ip::tcp;
namespace {
std::uint32_t u32(std::span<const std::uint8_t> bytes,std::size_t word) {
    const auto i=word*4; if(i+4>bytes.size()) throw std::runtime_error("Truncated TCI header.");
    return bytes[i]|(std::uint32_t(bytes[i+1])<<8)|(std::uint32_t(bytes[i+2])<<16)|(std::uint32_t(bytes[i+3])<<24);
}
void put(std::vector<std::uint8_t>& bytes,std::size_t word,std::uint32_t value) {
    for(int j=0;j<4;++j) bytes[word*4+j]=static_cast<std::uint8_t>(value>>(8*j));
}
std::int64_t number(const std::string& text) {
    std::int64_t value=0; const auto r=std::from_chars(text.data(),text.data()+text.size(),value);
    if(r.ec!=std::errc{}||r.ptr!=text.data()+text.size()) throw std::runtime_error("Invalid TCI numeric argument."); return value;
}
std::vector<std::string> split(const std::string& text,char delimiter) {
    std::vector<std::string> result; std::size_t start=0;
    do { const auto end=text.find(delimiter,start); result.push_back(text.substr(start,end-start)); if(end==std::string::npos) break; start=end+1; } while(start<=text.size());
    return result;
}
}
class TciClient::Impl {
public:
    mutable std::mutex mutex;
    std::condition_variable_any changed;
    RigReading state;
    std::string error,fragment,txError;
    int receiver=0;
    bool ready=false,online=false,audio=false,audioReady=false,txRunning=false,txDraining=false,rxLost=false;
    std::uint64_t revision=0;
    std::map<std::string,std::uint64_t> acknowledgements;
    std::deque<TciAudioBlock> rx;
    TxAudioBuffer tx;
    std::size_t chronoSamples=512;
    struct TxStats {
        std::uint64_t queued=0,packetized=0,sent=0,requested=0,silence=0,underruns=0,packetsWritten=0;
        std::size_t channels=0,txChannels=1,firstRequestFrames=0,firstWriteFrames=0;
        std::size_t maxQueue=0;
        double power=0,peak=0,maxGapMs=0,maxWriteGapMs=0,maxResponseMs=0;
        std::chrono::steady_clock::time_point lastRequest{};
        std::chrono::steady_clock::time_point lastWrite{};
        std::chrono::steady_clock::time_point firstRequest{},firstWrite{};
    } stats;
    bool noDelay=false;
    bool aetherStereoTx=false;
    std::uint64_t txEpoch=0;
    std::size_t pendingDataWrites=0;
    asio::io_context io;
    tcp::resolver resolver{io};
    websocket::stream<beast::tcp_stream> ws{io};
    beast::flat_buffer buffer;
    TciWriteQueue outgoing; // io thread only; no client-side audio timer
    std::jthread thread;
    std::atomic<bool> closing{false};
    std::string host,port,path;
    void check() const { if(!error.empty()) throw std::runtime_error(error); if(!online) throw std::runtime_error("TCI disconnected."); }
    void fail(std::string message) {
        { std::lock_guard lock(mutex); if(closing) return; error="TCI: "+message; online=false; txRunning=false; tx.clear(); ++revision; }
        changed.notify_all(); beast::error_code ignored; ws.next_layer().socket().cancel(ignored); ws.next_layer().socket().close(ignored);
    }
    void send(std::shared_ptr<TciWrite> message) {
        if(!outgoing.push(std::move(message))) { fail("outgoing queue overflow"); return; }
        { std::lock_guard lock(mutex); stats.maxQueue=std::max(stats.maxQueue,outgoing.size()); }
        writeNext();
    }
    void writeNext() {
        if(closing) return;
        // Source samples from a cancelled/previous transmission must not be
        // submitted after a restart. An already active write cannot be recalled.
        { std::lock_guard lock(mutex); outgoing.discardAudioBefore(txEpoch); }
        auto message=outgoing.begin(); if(!message) return;
        ws.binary(message->binary);
        ws.async_write(asio::buffer(message->data),[this,message](beast::error_code ec,std::size_t) {
            if(ec) { fail(ec.message()); return; }
            if(message->binary) {
                std::lock_guard lock(mutex);
                if(message->epoch==txEpoch && message->frames) {
                    const auto now=std::chrono::steady_clock::now();
                    if(!stats.firstWrite.time_since_epoch().count()){stats.firstWrite=now;stats.firstWriteFrames=message->frames;}
                    if(stats.lastWrite.time_since_epoch().count()) stats.maxWriteGapMs=std::max(stats.maxWriteGapMs,std::chrono::duration<double,std::milli>(now-stats.lastWrite).count());
                    stats.lastWrite=now;
                    stats.maxResponseMs=std::max(stats.maxResponseMs,std::chrono::duration<double,std::milli>(now-message->requestedAt).count());
                    ++stats.packetsWritten;stats.sent+=message->sourceFrames;stats.silence+=message->frames-message->sourceFrames;
                    stats.power+=message->power;stats.peak=std::max(stats.peak,message->peak);
                    if(message->sourceFrames) --pendingDataWrites;
                }
            }
            outgoing.complete(); changed.notify_all(); writeNext();
        });
    }
    void text(std::string text) { asio::post(io,[this,text=std::move(text)] {
        if(closing) return;
        auto message=std::make_shared<TciWrite>(); message->data.assign(text.begin(),text.end()); send(std::move(message));
    }); }
    void readNext() {
        ws.async_read(buffer,[this](beast::error_code ec,std::size_t) {
            if(ec) { fail(ec.message()); return; }
            try {
                if(ws.got_text()) parseText(beast::buffers_to_string(buffer.data()));
                else { std::vector<std::uint8_t> data(buffer.size()); asio::buffer_copy(asio::buffer(data),buffer.data()); parseBinary(data); }
            } catch(const std::exception& e) { fail(e.what()); return; }
            buffer.consume(buffer.size()); readNext();
        });
    }
    void parseText(std::string text) {
        std::lock_guard lock(mutex);
        fragment+=text; if(fragment.size()>65536) throw std::runtime_error("TCI text frame is too large.");
        for(auto end=fragment.find(';');end!=std::string::npos;end=fragment.find(';')) {
            auto command=fragment.substr(0,end); fragment.erase(0,end+1);
            while(!command.empty()&&std::isspace(static_cast<unsigned char>(command.front()))) command.erase(command.begin());
            const auto colon=command.find(':'); auto name=command.substr(0,colon);
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c) { return std::tolower(c); });
            auto args=colon==std::string::npos ? std::vector<std::string>{} : split(command.substr(colon+1),',');
            if(name=="device"&&!args.empty()){
                auto device=args.front();std::transform(device.begin(),device.end(),device.begin(),[](unsigned char c){return std::tolower(c);});
                aetherStereoTx=device=="aethersdr";
            }
            if(name=="ready") ready=true;
            if ((name=="vfo" || name=="modulation" || name=="trx" || name=="split_enable") && !args.empty() && number(args[0])==receiver) ++acknowledgements[name];
            if(name=="receive_only"&&!args.empty()&&args[0]=="true") throw std::runtime_error("TCI device is receive-only.");
            if(name=="vfo"&&args.size()==3&&number(args[0])==receiver) {
                const auto hz=number(args[2]); if(hz<1||hz>100000000000LL) throw std::runtime_error("Invalid TCI VFO frequency.");
                if(number(args[1])==0) { state.dialHz=hz; state.frequencyKnown=true; } else if(number(args[1])==1) state.txHz=hz;
            }
            if(name=="modulation"&&args.size()==2&&number(args[0])==receiver) state.mode=args[1];
            if(name=="trx"&&args.size()>=2&&number(args[0])==receiver) { state.ptt=args[1]=="true"; state.pttKnown=true; }
            if(name=="split_enable"&&args.size()==2&&number(args[0])==receiver) state.split=args[1]=="true";
            ++revision;
        }
        changed.notify_all();
    }
    void parseBinary(std::span<const std::uint8_t> bytes) {
        if(bytes.size()<64) throw std::runtime_error("Truncated TCI audio header.");
        const auto rxId=u32(bytes,0),rate=u32(bytes,1),format=u32(bytes,2),length=u32(bytes,5),type=u32(bytes,6),channels=u32(bytes,7);
        if(rxId!=static_cast<unsigned>(receiver)|| (type!=1&&type!=3)) return;
        if(rate!=48000||format>3||u32(bytes,3)!=0||length<1||length>4096) throw std::runtime_error("TCI audio must be uncompressed 48 kHz with a supported sample format.");
        const std::size_t width=format==0 ? 2 : format==1 ? 3 : 4;
        if(type==1) {
            if(channels!=1) throw std::runtime_error("TCI RX audio must be mono (negotiation rejected).");
            if((bytes.size()<64+length*width||bytes.size()>64+16384)) throw std::runtime_error("Invalid TCI RX sample count.");
            TciAudioBlock block; block.samples.reserve(length);
            for(std::size_t i=0;i<length;++i) {
                const auto p=64+i*width; float sample=0;
                if(format==3) { const auto bits=u32(bytes,16+i); sample=std::bit_cast<float>(bits); }
                else {
                    std::uint32_t bits=0; for(std::size_t j=0;j<width;++j) bits|=std::uint32_t(bytes[p+j])<<(8*j);
                    if(width<4&&(bits&(1U<<(width*8-1)))) bits|=(~0U)<<(width*8);
                    sample=static_cast<std::int32_t>(bits)/static_cast<double>(std::uint64_t{1}<<(width*8-1));
                }
                if(!std::isfinite(sample)) throw std::runtime_error("Non-finite TCI audio sample."); block.samples.push_back(std::clamp(sample,-1.0f,1.0f));
            }
            { std::lock_guard lock(mutex); if(!audio) return; audioReady=true; if(rx.size()>=200) { rx.pop_front(); rxLost=true; } block.discontinuity=rxLost; rxLost=false; rx.push_back(std::move(block)); }
            changed.notify_all();
        } else {
            // TCI 2.1 length is the scalar sample count. Preserve the clock's
            // duration even when the server retains a two-channel clock after
            // AUDIO_STREAM_CHANNELS:1. Generic TCI uses explicit real mono.
            // Aether's TX reader infers duplicated stereo from float pairs,
            // ignoring the channel field. Float mono silence/near-DC can be
            // misclassified and lose half its duration. Match the established
            // WSJT-X L=R layout for that server, without copying its unused tail.
            if((channels!=1&&channels!=2)||length%channels!=0||bytes.size()>64+16384)
                throw std::runtime_error("Invalid TX_CHRONO channel/sample count.");
            const auto frames=length/channels;
            const unsigned txChannels=aetherStereoTx?2:1;
            auto message=std::make_shared<TciWrite>();message->binary=true;
            message->requestedAt=std::chrono::steady_clock::now();
            auto& reply=message->data;
            // Reserved header words are not a standardized packet counter.
            // Copy them opaquely; one request produces exactly one response.
            reply.assign(bytes.begin(),bytes.begin()+64); reply.resize(64+frames*txChannels*4,0);
            put(reply,2,3);put(reply,5,frames*txChannels);put(reply,6,2);put(reply,7,txChannels);
            { std::lock_guard lock(mutex); audioReady=true; chronoSamples=frames; message->epoch=txEpoch;
                if(txRunning) {
                    const auto now=message->requestedAt;
                    if(!stats.firstRequest.time_since_epoch().count()){stats.firstRequest=now;stats.firstRequestFrames=frames;}
                    if(stats.lastRequest.time_since_epoch().count())stats.maxGapMs=std::max(stats.maxGapMs,std::chrono::duration<double,std::milli>(now-stats.lastRequest).count());
                    stats.lastRequest=now;stats.channels=channels;stats.txChannels=txChannels;stats.requested+=frames;
                    message->frames=frames;
                    try {
                        const auto samples=tx.take(frames,txDraining);
                        message->sourceFrames=samples.size();stats.packetized+=samples.size();
                        for(std::size_t i=0;i<samples.size();++i) {
                            message->power+=double(samples[i])*samples[i];message->peak=std::max(message->peak,std::abs(double(samples[i])));
                            for(unsigned ch=0;ch<txChannels;++ch)put(reply,16+i*txChannels+ch,std::bit_cast<std::uint32_t>(samples[i]));
                        }
                        if(!samples.empty()) ++pendingDataWrites;
                    } catch(const std::exception& e) {
                        ++stats.underruns;txError=e.what();txRunning=false;tx.clear();
                    }
                }
            }
            changed.notify_all();
            send(std::move(message));
        }
    }
    void launch(const std::string& endpoint,int rxId) {
        receiver=rxId;
        std::string url=endpoint.empty() ? "ws://127.0.0.1:40001" : endpoint;
        if(!url.starts_with("ws://")) throw std::runtime_error("TCI endpoint must use ws://host:port (local/LAN WebSocket).");
        url.erase(0,5); const auto slash=url.find('/'); path=slash==std::string::npos ? "/" : url.substr(slash); auto authority=url.substr(0,slash);
        if(authority.empty()||authority.find('@')!=std::string::npos) throw std::runtime_error("Invalid TCI endpoint.");
        if(authority.starts_with('[')) {
            const auto bracket=authority.find(']'); if(bracket==std::string::npos) throw std::runtime_error("Invalid TCI IPv6 endpoint.");
            host=authority.substr(1,bracket-1);
            if(bracket+1==authority.size()) port="40001";
            else { if(authority[bracket+1]!=':') throw std::runtime_error("Invalid TCI endpoint port."); port=authority.substr(bracket+2); }
        } else {
            const auto colon=authority.rfind(':'); host=authority.substr(0,colon); port=colon==std::string::npos ? "40001" : authority.substr(colon+1);
            if(host.find(':')!=std::string::npos) throw std::runtime_error("Use brackets around a TCI IPv6 address.");
        }
        if(host.empty()||number(port)<1||number(port)>65535) throw std::runtime_error("Invalid TCI host or port.");
        resolver.async_resolve(host,port,[this,authority](beast::error_code ec,tcp::resolver::results_type addresses) {
            if(ec) { fail(ec.message()); return; }
            ws.next_layer().expires_after(std::chrono::seconds(2));
            ws.next_layer().async_connect(addresses,[this,authority](beast::error_code ec,const tcp::endpoint&) {
                if(ec) { fail(ec.message()); return; }
                // Audio replies and PTT commands must not wait for Nagle/delayed
            // ACK coalescing. A 21 ms TX_CHRONO period is shorter than common
            // delayed-ACK timers, including on loopback.
            beast::error_code optionError;
            ws.next_layer().socket().set_option(tcp::no_delay(true),optionError);
            if(optionError){fail("TCP_NODELAY: "+optionError.message());return;}
            {std::lock_guard lock(mutex);noDelay=true;}
            ws.next_layer().expires_never();
                auto timeout=websocket::stream_base::timeout::suggested(beast::role_type::client); timeout.handshake_timeout=std::chrono::seconds(2); timeout.idle_timeout=std::chrono::seconds(5); timeout.keep_alive_pings=true;
                ws.set_option(timeout); ws.read_message_max(65536);
                ws.async_handshake(authority,path,[this](beast::error_code ec) {
                    if(ec) { fail(ec.message()); return; }
                    { std::lock_guard lock(mutex); online=true; } changed.notify_all(); readNext();
                });
            });
        });
        thread=std::jthread([this] { io.run(); });
    }
    void stop() noexcept {
        closing=true;
        { std::lock_guard lock(mutex); online=false; txRunning=false; tx.clear(); } changed.notify_all();
        io.stop(); if(thread.joinable()) thread.join();
        beast::error_code ignored; ws.next_layer().socket().close(ignored);
    }
    template<class F> void command(std::string value,F confirmed,bool force=false) {
        std::unique_lock lock(mutex); check();
        if(!force&&confirmed()) return;
        const auto name=value.substr(0,value.find(':'));
        const auto before=acknowledgements[name]; text(std::move(value));
        if(!changed.wait_for(lock,std::chrono::milliseconds(1800),[&] { return !error.empty()||!online||(acknowledgements[name]>before&&confirmed()); })) throw std::runtime_error("TCI command acknowledgement timed out.");
        check(); if(!confirmed()) throw std::runtime_error("TCI command was not confirmed.");
    }
};
TciClient::TciClient() : impl_(std::make_shared<Impl>()) {}
TciClient::~TciClient() { disconnect(); }
void TciClient::connect(const std::string& endpoint,int receiver) {
    disconnect(); auto impl=std::make_shared<Impl>(); std::atomic_store(&impl_,impl); impl->launch(endpoint,receiver);
    std::unique_lock lock(impl->mutex);
    if(!impl->changed.wait_for(lock,std::chrono::seconds(4),[&] { return !impl->error.empty()||(impl->ready&&impl->state.frequencyKnown&&impl->state.pttKnown); })) throw std::runtime_error("TCI initialization timed out.");
    impl->check();
}
void TciClient::disconnect() noexcept { auto impl=std::atomic_load(&impl_); if(impl) impl->stop(); }
RigReading TciClient::reading() const { auto impl=std::atomic_load(&impl_); std::lock_guard lock(impl->mutex); impl->check(); return impl->state; }
void TciClient::setDial(std::int64_t hz,bool tx) { auto impl=std::atomic_load(&impl_);
    const auto command="vfo:"+std::to_string(impl->receiver)+","+(tx ? "1," : "0,")+std::to_string(hz)+";";
    impl->command(command,[&] { return (tx ? impl->state.txHz : impl->state.dialHz)==hz; });
}
void TciClient::setMode(RigMode mode) { auto impl=std::atomic_load(&impl_);
    if(mode==RigMode::Unchanged) return; const std::string value=mode==RigMode::Usb ? "USB" : "DIGU";
    impl->command("modulation:"+std::to_string(impl->receiver)+","+value+";",[&] { return impl->state.mode==value; });
}
void TciClient::setSplit(bool on) { auto impl=std::atomic_load(&impl_); impl->command("split_enable:"+std::to_string(impl->receiver)+","+(on ? "true;" : "false;"),[&] { return impl->state.split==on; }); }
void TciClient::setPtt(bool on,bool audio) { auto impl=std::atomic_load(&impl_);
    if(on&&audio) startAudio();
    if(!on) abortTransmitAudio();
    impl->command("trx:"+std::to_string(impl->receiver)+","+(on ? (audio ? "true,tci;" : "true;") : "false;"),[&] { return impl->state.pttKnown&&impl->state.ptt==on; },true);
}
void TciClient::startAudio() {
    auto impl=std::atomic_load(&impl_); bool start=false;
    { std::lock_guard lock(impl->mutex); impl->check(); start=!impl->audio; impl->audio=true; if(start) impl->rx.clear(); }
    if(start) impl->text("audio_samplerate:48000;audio_stream_sample_type:float32;audio_stream_channels:1;audio_stream_samples:512;audio_start:"+std::to_string(impl->receiver)+";");
    std::unique_lock lock(impl->mutex);
    if(!impl->changed.wait_for(lock,std::chrono::seconds(2),[&] { return impl->audioReady||!impl->error.empty()||!impl->online; })) throw std::runtime_error("TCI audio did not start; enable the server DSP/audio stream.");
    impl->check();
}
void TciClient::stopAudio() { auto impl=std::atomic_load(&impl_); std::lock_guard lock(impl->mutex); impl->audio=false; impl->rx.clear(); } // Keep TX_CHRONO available while CAT remains connected.
TciAudioBlock TciClient::receive(std::stop_token stop) { auto impl=std::atomic_load(&impl_);
    std::unique_lock lock(impl->mutex);
    impl->changed.wait_for(lock,stop,std::chrono::milliseconds(500),[&] { return !impl->rx.empty()||!impl->error.empty()||!impl->online; });
    if(stop.stop_requested()) return {}; impl->check();
    if(impl->rx.empty()) return {}; auto result=std::move(impl->rx.front()); impl->rx.pop_front(); return result;
}
void TciClient::startTransmitAudio() {
    auto impl=std::atomic_load(&impl_);startAudio();
    std::lock_guard lock(impl->mutex);impl->check();
    ++impl->txEpoch;impl->pendingDataWrites=0;
    impl->tx.clear();impl->txError.clear();impl->stats={};impl->txDraining=false;impl->txRunning=true;
}
void TciClient::writeTransmitAudio(std::span<const float> samples) { auto impl=std::atomic_load(&impl_);
    if(samples.size()>TxAudioBuffer::capacity)throw std::length_error("TCI TX write too large.");
    std::unique_lock lock(impl->mutex); impl->check();
    if(!impl->txError.empty()) throw std::runtime_error(impl->txError);
    if(!impl->txRunning) throw std::runtime_error("TCI audio output was cancelled.");
    if(!impl->changed.wait_for(lock,std::chrono::seconds(2),[&] { return impl->tx.size()+samples.size()<=TxAudioBuffer::capacity||!impl->error.empty()||!impl->txRunning; })) throw std::runtime_error("TCI TX_CHRONO stalled.");
    impl->check(); if(!impl->txError.empty()) throw std::runtime_error(impl->txError);
    if(!impl->txRunning) throw std::runtime_error("TCI audio output was cancelled.");
    impl->tx.append(samples);impl->stats.queued+=samples.size();
}
void TciClient::drainTransmitAudio() { auto impl=std::atomic_load(&impl_);
    std::unique_lock lock(impl->mutex); if(!impl->txError.empty()) throw std::runtime_error(impl->txError); impl->txDraining=true;
    if(!impl->changed.wait_for(lock,std::chrono::seconds(2),[&] { return (impl->tx.empty()&&impl->pendingDataWrites==0)||!impl->txError.empty()||!impl->txRunning||!impl->error.empty()||!impl->online; })) throw std::runtime_error("TCI audio drain timed out.");
    impl->check(); if(!impl->txError.empty())throw std::runtime_error(impl->txError); if(!impl->txRunning)throw std::runtime_error("TCI audio output was cancelled."); impl->txRunning=false; lock.unlock(); std::this_thread::sleep_for(std::chrono::milliseconds(25));
}
std::string TciClient::transmitDiagnostics() const {
    auto impl=std::atomic_load(&impl_);std::lock_guard lock(impl->mutex);
    const auto& s=impl->stats;std::ostringstream out;out<<std::fixed<<std::setprecision(3);
    const double clockMs=s.firstRequest.time_since_epoch().count()?std::chrono::duration<double,std::milli>(s.lastRequest-s.firstRequest).count():0;
    const double writeMs=s.firstWrite.time_since_epoch().count()?std::chrono::duration<double,std::milli>(s.lastWrite-s.firstWrite).count():0;
    out<<"TCI TX queued="<<s.queued<<" sent="<<s.sent<<" requested="<<s.requested<<" silence="<<s.silence
       <<" packetized="<<s.packetized<<" pendingDataWrites="<<impl->pendingDataWrites<<" packetsWritten="<<s.packetsWritten
       <<" underruns="<<s.underruns<<" channels="<<s.channels<<" blockFrames="<<impl->chronoSamples
       <<" maxChronoGapMs="<<s.maxGapMs<<" peakDbFS="<<20*std::log10(std::max(s.peak,1e-6))
       <<" rmsDbFS="<<10*std::log10(std::max(s.sent?s.power/s.sent:0.0,1e-12))<<" tcpNoDelay="<<impl->noDelay
       <<" maxWriteGapMs="<<s.maxWriteGapMs<<" maxResponseMs="<<s.maxResponseMs<<" maxQueue="<<s.maxQueue
       <<" clockElapsedMs="<<clockMs<<" clockRateHz="<<(clockMs>0?(s.requested-s.firstRequestFrames)*1000./clockMs:0)
       <<" writeElapsedMs="<<writeMs<<" writeRateHz="<<(writeMs>0?(s.sent+s.silence-s.firstWriteFrames)*1000./writeMs:0)
       <<" txChannels="<<s.txChannels<<" clockDriven=1 delivery=local-websocket";
    if(!impl->txError.empty())out<<" error="<<impl->txError;
    if(!impl->error.empty())out<<" connection="<<impl->error;
    return out.str();
}
void TciClient::abortTransmitAudio() noexcept {
    auto impl=std::atomic_load(&impl_);
    std::uint64_t epoch;
    { std::lock_guard lock(impl->mutex); epoch=++impl->txEpoch;impl->pendingDataWrites=0;impl->txRunning=false;impl->tx.clear(); } impl->changed.notify_all();
    try { auto* connection=impl.get(); asio::post(connection->io,[connection,epoch] {
        // Drop unsent old audio, retaining the active Beast buffer and controls.
        // A later restart has a newer epoch and must not be cancelled here.
        connection->outgoing.discardAudioBefore(epoch);
        connection->writeNext();
    }); } catch(...) {}
}
}
