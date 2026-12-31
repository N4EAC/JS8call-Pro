// SPDX-License-Identifier: GPL-3.0-or-later
#include "tci/TciClient.h"
#include "tci/TxAudioBuffer.h"
#include "engine/RadioEngine.h"
#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/beast/websocket.hpp>
#include <atomic>
#include <bit>
#include <cmath>
#include <deque>
#include <iostream>
#include <thread>
#include <mutex>
#include <set>
#include <map>
#include <filesystem>
using namespace js8pro;
namespace asio=boost::asio; namespace beast=boost::beast; namespace websocket=beast::websocket; using tcp=asio::ip::tcp;
namespace {
void require(bool ok,const char* message) { if(!ok) { std::cerr<<message<<'\n'; std::exit(1); } }
template<class F> void until(F condition,const char* message) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!condition()&&std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(condition(),message);
}
std::uint32_t get(const std::vector<std::uint8_t>& b,int word) { const int i=word*4; return b[i]|(std::uint32_t(b[i+1])<<8)|(std::uint32_t(b[i+2])<<16)|(std::uint32_t(b[i+3])<<24); }
void put(std::vector<std::uint8_t>& b,int word,std::uint32_t value) { for(int i=0;i<4;++i) b[word*4+i]=value>>(i*8); }
class Server {
    asio::io_context io;
    tcp::acceptor acceptor{io,{asio::ip::make_address("127.0.0.1"),0}};
    websocket::stream<tcp::socket> socket{io};
    asio::steady_timer timer{io};
    beast::flat_buffer input;
    struct Message { bool binary; std::vector<std::uint8_t> bytes; };
    std::deque<Message> output;
    std::jthread thread;
    bool audio=false,ptt=false;
    std::uint32_t count=0;
    double phase=0;
    bool requestMode=false;
    bool aetherMode=false;
    Speed requestSpeed=Speed::Turbo;
    std::vector<float> requestWave;
    std::int64_t requestCursor=0; bool requestInitialized=false;
    mutable std::mutex samplesMutex;
    std::vector<float> transmittedSamples;
    struct ClockRequest { std::chrono::steady_clock::time_point at; unsigned frames; };
    std::map<std::uint32_t,ClockRequest> pendingRequests;
    std::vector<double> responseMs;
    std::vector<std::chrono::steady_clock::time_point> packetTimes;
    std::int64_t dial=14078000,tx=14078000;
    bool split=false;
    std::string mode="USB";
    void send(bool binary,std::vector<std::uint8_t> bytes) {
        output.push_back({binary,std::move(bytes)}); if(output.size()==1) write();
    }
    void text(std::string value) { send(false,{value.begin(),value.end()}); }
    void write() {
        socket.binary(output.front().binary);
        socket.async_write(asio::buffer(output.front().bytes),[this](auto ec,std::size_t) { if(ec) return; output.pop_front(); if(!output.empty()) write(); });
    }
    void read() {
        socket.async_read(input,[this](auto ec,std::size_t) {
            if(ec) return;
            if(socket.got_text()) commands(beast::buffers_to_string(input.data()));
            else {
                std::vector<std::uint8_t> packet(input.size()); asio::buffer_copy(asio::buffer(packet),input.data());
                const unsigned channels=get(packet,7),frames=get(packet,5)/channels;
                require(channels==(aetherMode?2U:1U),"TX layout differs from negotiated generic/Aether-compatible policy");
                require(packet.size()==64+frames*channels*4&&get(packet,0)==0&&get(packet,1)==48000&&get(packet,2)==3&&get(packet,5)==frames*channels&&get(packet,6)==2&&get(packet,7)==channels,"TCI TX packet header mismatch");
                // Word 8 is reserved by TCI, used only as an opaque fixture tag.
                // Require exactly one full-duration response for each request;
                // duplicate tags/subdivision must fail rather than be tolerated.
                const auto at=zeroReserved?pendingRequests.begin():pendingRequests.find(get(packet,8));
                require(at!=pendingRequests.end(),"Unsolicited or duplicate TX_CHRONO reply");
                require(!zeroReserved||get(packet,8)==0,"Reserved header word was repurposed as a counter");
                require(frames==at->second.frames,"TX_CHRONO reply split, shortened or length misinterpreted");
                {
                    std::lock_guard lock(samplesMutex);
                    responseMs.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-at->second.at).count());
                    pendingRequests.erase(at);
                }
                ++txPackets;
                { std::lock_guard lock(samplesMutex);packetTimes.push_back(std::chrono::steady_clock::now()); }
                for(unsigned i=0;i<frames;++i) { const auto sample=std::bit_cast<float>(get(packet,16+i*channels));
                    if(channels==2)require(get(packet,16+i*channels)==get(packet,17+i*channels),"Aether-compatible L/R source samples differ");
                    require(std::isfinite(sample),"Non-finite TCI TX audio"); if(std::abs(sample)>.01f) ++nonzeroSamples;
                    { std::lock_guard lock(samplesMutex);if(requestMode||stereoChrono||captureMono)transmittedSamples.push_back(sample); } }
            }
            input.consume(input.size()); read();
        });
    }
    void commands(std::string data) {
        while(!data.empty()) {
            const auto end=data.find(';'); if(end==std::string::npos) break;
            const auto command=data.substr(0,end); data.erase(0,end+1);
            if(command.starts_with("vfo:0,0,")) { dial=std::stoll(command.substr(8)); text(command+";"); }
            else if(command.starts_with("vfo:0,1,")) { tx=std::stoll(command.substr(8)); text(command+";"); }
            else if(command.starts_with("modulation:0,")) { mode=command.substr(13); text(command+";"); }
            else if(command.starts_with("split_enable:0,")) { split=command.ends_with("true"); text(command+";"); }
            else if(command.starts_with("trx:0,")) {
                const bool requested=command.find("true")!=std::string::npos;
                if(!requested&&suppressOff) { text("vfo:0,0,"+std::to_string(dial)+";"); continue; }
                ptt=requested;
                if(ptt&&command.ends_with(",tci")) tciSource=true;
                text(ptt ? "trx:0,true;" : "trx:0,false;"); keyed=ptt;
            } else if(command=="audio_start:0") audio=true;
            else if(command=="audio_stream_channels:1") monoNegotiated=true;
            else if(command=="audio_stream_sample_type:float32") floatNegotiated=true;
        }
    }
    std::chrono::steady_clock::time_point nextPacket{};
    void clock() {
        if(nextPacket.time_since_epoch().count()==0)nextPacket=std::chrono::steady_clock::now();
        nextPacket+=std::chrono::nanoseconds(ptt&&stereoChrono ? 21333333 : 10666667)*(ptt?clockBurst.load():1);timer.expires_at(nextPacket);
        timer.async_wait([this](auto ec) {
            if(ec) return;
            for(unsigned block=0,blocks=ptt?clockBurst.load():1;block<blocks;++block) if(audio) {
                std::vector<std::uint8_t> packet(ptt ? 64 : 64+512*4,0);
                ++count;
                put(packet,0,0); put(packet,1,badRate ? 44100 : 48000); put(packet,2,3); put(packet,5,ptt&&stereoChrono ? (oddChrono ? 2047 : 2048) : 512); put(packet,6,ptt ? 3 : 1); put(packet,7,ptt&&stereoChrono ? 2 : 1); put(packet,8,zeroReserved?0:count);
                if(!ptt) {
                    if(requestMode&&!requestInitialized) {
                        const auto first=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()-11;
                        const auto period=js8pro::mode(requestSpeed).periodSeconds*1000LL;requestStartMs=(first/period+1)*period;
                        requestCursor=-((requestStartMs-first)*48);requestInitialized=true;
                    }
                    for(int i=0;i<512;++i) {
                        float sample=static_cast<float>(.3*std::sin(phase));phase+=2*3.141592653589793*1500/48000;
                        if(requestMode) { sample=requestCursor>=0&&requestCursor<static_cast<std::int64_t>(requestWave.size())?requestWave[requestCursor]:0; ++requestCursor; }
                        put(packet,16+i,std::bit_cast<std::uint32_t>(sample));
                    }
                }
                if(ptt)pendingRequests[count]={std::chrono::steady_clock::now(),stereoChrono?1024U:512U};
                send(true,std::move(packet));
            }
            clock();
        });
    }
public:
    std::atomic<int> txPackets{0},nonzeroSamples{0};
    std::atomic<unsigned> clockBurst{1};
    std::atomic<bool> captureMono{false};
    std::atomic<bool> zeroReserved{false};
    std::atomic<bool> suppressOff{false},badRate{false},stereoChrono{false},oddChrono{false};
    std::atomic<bool> keyed{false},tciSource{false},monoNegotiated{false},floatNegotiated{false};
    std::atomic<std::int64_t> requestStartMs{0};
    std::string endpoint() const { return "ws://127.0.0.1:"+std::to_string(acceptor.local_endpoint().port()); }
    std::vector<float> captured() const { std::lock_guard lock(samplesMutex);return transmittedSamples; }
    std::vector<double> responseTimes() const {std::lock_guard lock(samplesMutex);return responseMs;}
    std::vector<double> packetIntervals() const {
        std::lock_guard lock(samplesMutex);std::vector<double> result;
        for(std::size_t i=1;i<packetTimes.size();++i)result.push_back(std::chrono::duration<double,std::milli>(packetTimes[i]-packetTimes[i-1]).count());
        return result;
    }
    explicit Server(bool request=false,Speed speed=Speed::Turbo,int driftMs=0,const std::string& message="N0CALL SNR?",bool aether=false) :requestMode(request),aetherMode(aether),requestSpeed(speed) {
        if(requestMode) {
            const auto frames=encodeMessage({"K1ABC","FN31",{},{}},message,speed);const auto period=js8pro::mode(speed).periodSeconds;
            requestWave.resize(frames.size()*period*48000+std::max(0,driftMs)*48,0);
            for(std::size_t i=0;i<frames.size();++i) { const auto audio=modulate(frames[i],speed,1500,-12);std::copy(audio.begin(),audio.end(),requestWave.begin()+i*period*48000+(startDelayMs(speed)+driftMs)*48); }
        }
        acceptor.async_accept(socket.next_layer(),[this](auto ec) {
            if(ec) return;
            socket.async_accept([this](auto ec) {
                if(ec) return;
                text(std::string(aetherMode?"device:AetherSDR;":"")+"protocol:JS8Pro-test,2.1;vfo:0,0,14078000;vfo:0,1,14078000;modulation:0,USB;split_enable:0,false;trx:0,false;ready;");
                read(); clock();
            });
        });
        thread=std::jthread([this] { io.run(); });
    }
    ~Server() { io.stop(); if(thread.joinable()) thread.join(); }
};
}
void soak(int seconds){
    Server rawServer;TciClient client;client.connect(rawServer.endpoint(),0);client.startAudio();
    auto server=std::make_unique<Server>();RadioEngine engine;EngineConfiguration cfg;cfg.station.settings={"N0CALL","EM73",{}, {}};cfg.station.speed=Speed::Turbo;cfg.audio.tciInput=true;cfg.rig.model=tciRigModel;cfg.rig.device=server->endpoint();cfg.rig.ptt=PttMethod::Cat;engine.configure(cfg);engine.connectRig(cfg.rig);until([&]{return engine.rigState().connected;},"Soak engine TCI did not connect");require(engine.execute({Operation::Monitor,1}).ok,"Soak RX did not start");
    const auto start=std::chrono::steady_clock::now(),end=start+std::chrono::seconds(seconds);auto lastSpectrum=start,lastReport=start;std::uint64_t blocks=0,spectra=0,pttCycles=0,restarts=0;int nextRestart=40;
    while(std::chrono::steady_clock::now()<end){const auto input=client.receive({});require(input.samples.size()==512,"Soak RX packet lost its sample block");++blocks;for(const float sample:input.samples)require(std::isfinite(sample)&&std::abs(sample)<=1,"Soak input contains corrupt samples");
        for(const auto& event:engine.poll())if(const auto* data=std::get_if<SpectrumFrame>(&event)){require(data->db.size()==2049,"Soak FFT dimensions changed");const auto peak=std::max_element(data->db.begin(),data->db.end())-data->db.begin();require(std::abs(peak*data->binHz-1500)<12,"Soak FFT lost the 1500 Hz signal");require(std::isfinite(data->rmsDbfs),"Soak RMS is not finite");++spectra;lastSpectrum=std::chrono::steady_clock::now();}
        require(std::chrono::steady_clock::now()-lastSpectrum<std::chrono::seconds(5),"Soak spectrum pipeline stalled");
        if(blocks%200==0){client.setPtt(true,true);client.startTransmitAudio();const std::vector<float> pcm(480*12,.2f);for(std::size_t at=0;at<pcm.size();at+=480)client.writeTransmitAudio(std::span(pcm).subspan(at,480));client.drainTransmitAudio();client.setPtt(false,true);require(!rawServer.keyed&&!client.reading().ptt,"Soak mock PTT failed to release");++pttCycles;}
        const auto elapsed=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now()-start).count();if(elapsed>=nextRestart){engine.stop();require(engine.disconnectRig().ok,"Soak disconnect rejected");until([&]{return !engine.rigState().connected;},"Soak rig did not disconnect");server=std::make_unique<Server>();cfg.station.speed=modes[(++restarts)%modes.size()].speed;cfg.rig.device=server->endpoint();engine.configure(cfg);require(engine.connectRig(cfg.rig).ok,"Soak reconnect rejected");until([&]{return engine.rigState().connected;},"Soak reconnect stalled");require(engine.execute({Operation::Monitor,1}).ok,"Soak RX restart failed");lastSpectrum=std::chrono::steady_clock::now();nextRestart+=40;}
        if(std::chrono::steady_clock::now()-lastReport>=std::chrono::seconds(30)){std::cout<<"audio seconds="<<elapsed<<" blocks="<<blocks<<" spectra="<<spectra<<" mock PTT cycles="<<pttCycles<<" restarts="<<restarts<<std::endl;lastReport=std::chrono::steady_clock::now();}
    }
    engine.stop();client.disconnect();require(!rawServer.keyed&&!engine.rigState().ptt,"Soak ended with PTT on");require(spectra>seconds*3&&blocks>seconds*30,"Soak audio throughput fell below the expected floor");std::cout<<"SOAK PASS: audio blocks="<<blocks<<" spectra="<<spectra<<" mock PTT cycles="<<pttCycles<<" restarts="<<restarts<<std::endl;
}
void verifyToneTransport(bool aether=false,bool stereo=true,bool digital=false,unsigned burst=1,bool zeroReserved=false) {
    Server server(false,Speed::Turbo,0,"N0CALL SNR?",aether);server.stereoChrono=stereo;server.clockBurst=burst;server.captureMono=true;server.zeroReserved=zeroReserved;
    TciClient client;client.connect(server.endpoint(),0);client.startAudio();
    if(digital)client.setMode(RigMode::DataUsb);
    client.setPtt(true,true);client.startTransmitAudio();
    std::vector<float> wave(48000*3);
    const double amplitude=std::pow(10.0,-2.0/20);
    for(std::size_t i=0;i<wave.size();++i)wave[i]=amplitude*std::cos(2*3.141592653589793*1500*i/48000);
    for(std::size_t at=0;at<wave.size();at+=480)client.writeTransmitAudio(std::span(wave).subspan(at,480));
    client.drainTransmitAudio();client.setPtt(false,true);
    auto captured=server.captured();
    captured.erase(captured.begin(),std::find_if(captured.begin(),captured.end(),[](float v){return v!=0;}));
    while(!captured.empty()&&captured.back()==0)captured.pop_back();
    require(captured==wave,"1500 Hz TCI transport changed waveform pitch, duration, phase or samples");
    double power=0;for(float v:captured)power+=double(v)*v;
    require(std::abs(10*std::log10(power/captured.size())-(-5.0103))<.001,"TCI tone level changed or clipped");
    const auto diagnostic=client.transmitDiagnostics();
    require(diagnostic.find("queued=144000 sent=144000")!=std::string::npos&&diagnostic.find("underruns=0")!=std::string::npos&&diagnostic.find("peakDbFS=-2.000")!=std::string::npos&&diagnostic.find("rmsDbFS=-5.010")!=std::string::npos,"TCI diagnostics disagree with the received waveform");
    std::cout<<diagnostic<<std::endl;
    require(diagnostic.find("clockDriven=1")!=std::string::npos&&diagnostic.find(aether?"txChannels=2":"txChannels=1")!=std::string::npos&&diagnostic.find("pendingDataWrites=0")!=std::string::npos&&diagnostic.find("packetized=144000")!=std::string::npos&&diagnostic.find("clockRateHz=")!=std::string::npos,"TCI completed-write diagnostics missing");
    auto times=server.responseTimes();require(!times.empty(),"No TCI pacing observations");std::sort(times.begin(),times.end());
    std::cout<<"TCI 1500 Hz / -2 dB, identity="<<(aether?"AetherSDR":"generic")<<" clockChannels="<<(stereo?2:1)<<" mode="<<(digital?"DIGU":"USB")<<" burst="<<burst<<": "<<captured.size()<<" exact mono samples; request-to-reply ms p50="<<times[times.size()/2]<<" p95="<<times[times.size()*95/100]<<" max="<<times.back()<<std::endl;
    client.disconnect();
}
int main(int argc,char** argv) {
    if(argc==2&&std::string(argv[1])=="--tone-transport"){verifyToneTransport();verifyToneTransport(true);verifyToneTransport(false,false,true,1,true);verifyToneTransport(true,true,true,4);return 0;}
    verifyToneTransport();
    verifyToneTransport(true);
    verifyToneTransport(false,false,true,1,true);
    verifyToneTransport(true,true,true,4);
    if(argc==3&&std::string(argv[1])=="--soak-seconds"){soak(std::stoi(argv[2]));return 0;}

    {
        Server server(false,Speed::Turbo,0,"N0CALL SNR?",true);server.stereoChrono=true;
        TciClient client;client.connect(server.endpoint(),0);client.startAudio();
        client.setPtt(true,true);client.startTransmitAudio();
        const std::vector<float> wave(TxAudioBuffer::capacity,.25f);
        client.writeTransmitAudio(wave);
        until([&]{return server.nonzeroSamples>=1024;},"Cancellation fixture did not send audio");
        client.abortTransmitAudio();client.setPtt(false,true);
        const auto stopped=server.nonzeroSamples.load();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        require(!server.keyed&&server.nonzeroSamples==stopped,"Packets leaked source audio after confirmed PTT release");
        const auto before=server.captured().size();
        client.setPtt(true,true);client.startTransmitAudio();
        const std::vector<float> restarted(5760,.375f);client.writeTransmitAudio(restarted);client.drainTransmitAudio();client.setPtt(false,true);
        auto captured=server.captured();captured.erase(captured.begin(),captured.begin()+before);
        captured.erase(captured.begin(),std::find_if(captured.begin(),captured.end(),[](float v){return v!=0;}));
        while(!captured.empty()&&captured.back()==0)captured.pop_back();
        require(captured==restarted&&!server.keyed,"Restart lost frames or replayed cancelled audio");
        client.disconnect();
    }

    {
        Server server; TciClient client; client.connect(server.endpoint(),0);
        require(client.reading().dialHz==14078000,"TCI initialization did not publish frequency");
        client.setDial(7078000); require(client.reading().dialHz==7078000,"TCI VFO acknowledgement failed");
        client.setMode(RigMode::DataUsb); require(client.reading().mode=="DIGU","TCI mode acknowledgement failed");
        client.setDial(7078500,true); client.setSplit(true); require(client.reading().split,"TCI split acknowledgement failed"); client.setSplit(false);
        client.startAudio(); const auto block=client.receive({});
        require(block.samples.size()==512&&server.monoNegotiated&&server.floatNegotiated,"TCI RX negotiation/PCM failed");
        client.setPtt(true,true); client.startTransmitAudio();
        std::vector<float> wave(480*12,.25f);
        for(std::size_t i=0;i<wave.size();i+=480) client.writeTransmitAudio(std::span(wave).subspan(i,480));
        client.drainTransmitAudio(); client.setPtt(false,true);
        require(server.tciSource&&server.txPackets>0&&server.nonzeroSamples==static_cast<int>(wave.size()),"TCI chrono-paced TX lost or duplicated PCM samples");
        require(!client.reading().ptt&&!server.keyed,"TCI PTT did not release");
        // An unrelated notification must not acknowledge a failed PTT release.
        client.setPtt(true,true); server.suppressOff=true; bool rejected=false;
        try { client.setPtt(false,true); } catch(const std::exception&) { rejected=true; }
        require(rejected&&client.reading().ptt,"TCI falsely acknowledged PTT OFF");
        server.suppressOff=false; client.setPtt(false,true);
        // TX underrun leaves CAT available so cleanup can still release the radio.
        client.setPtt(true,true); client.startTransmitAudio();
        const std::vector<float> onePacket(TxAudioBuffer::prefill,.2f); client.writeTransmitAudio(onePacket);
        std::this_thread::sleep_for(std::chrono::milliseconds(500)); rejected=false;
        try { client.writeTransmitAudio(onePacket); } catch(const std::exception&) { rejected=true; }
        require(rejected,"TCI underrun did not inhibit PCM output");
        client.abortTransmitAudio(); client.setPtt(false,true); require(!server.keyed,"TCI underrun prevented PTT release");
        client.disconnect();
    }
    {
        // AetherSDR asks for 2048 interleaved stereo samples (1024 mono frames).
        Server server; server.stereoChrono=true; TciClient client; client.connect(server.endpoint(),0); client.startAudio();
        require(client.receive({}).samples.size()==512,"Stereo TX changed negotiated mono RX");
        client.setPtt(true,true); client.startTransmitAudio();
        std::vector<float> wave(480*12);
        for(std::size_t i=0;i<wave.size();++i) wave[i]=i>0&&i%31==0?0.0f:.1f+static_cast<float>(i)*.00001f;
        for(std::size_t i=0;i<wave.size();i+=480) client.writeTransmitAudio(std::span(wave).subspan(i,480));
        client.drainTransmitAudio(); client.setPtt(false,true);
        auto captured=server.captured();
        const auto first=std::find_if(captured.begin(),captured.end(),[](float v){return v!=0;});
        captured.erase(captured.begin(),first);
        while(!captured.empty()&&captured.back()==0)captured.pop_back();
        require(captured==wave&&server.nonzeroSamples==std::count_if(wave.begin(),wave.end(),[](float v){return v!=0;}),"Stereo TX consumed, reordered or duplicated mono frames");
        require(!client.reading().ptt&&!server.keyed,"Stereo TX did not stay connected and release PTT");
        require(client.receive({}).samples.size()==512,"Mono RX did not resume after stereo TX");
        client.disconnect();
    }
    {
        Server server;server.stereoChrono=true;server.oddChrono=true;TciClient client;client.connect(server.endpoint(),0);client.startAudio();client.receive({});client.setPtt(true,true);
        until([&]{try { client.reading();return false; } catch(const std::exception&) { return true; }},"Odd stereo TX sample count was accepted");
    }
    {
        Server server; server.badRate=true; TciClient client; client.connect(server.endpoint(),0);
        bool rejected=false; try { client.setPtt(true,true); } catch(const std::exception&) { rejected=true; }
        require(rejected&&!server.keyed,"TCI keyed the radio after audio negotiation failed");
    }
    {
        Server server; RadioEngine engine; EngineConfiguration cfg;
        cfg.station.settings={"N0CALL","EM73",{}, {}};
        cfg.rig.model=tciRigModel; cfg.rig.device=server.endpoint(); cfg.rig.ptt=PttMethod::Cat; cfg.rig.tciAudio=true;
        cfg.audio.tciInput=cfg.audio.tciOutput=true; engine.configure(cfg);
        require(engine.connectRig(cfg.rig).ok,"Engine rejected TCI rig");
        until([&] { return engine.rigState().connected; },"Engine TCI connection did not complete");
        require(engine.execute({Operation::Monitor,1}).ok,"Engine TCI RX did not start");
        bool spectrum=false;
        until([&] {
            for(auto& event:engine.poll()) if(const auto* data=std::get_if<SpectrumFrame>(&event)) {
                require(data->db.size()==2049,"TCI did not reach the real FFT pipeline");
                const auto peak=std::max_element(data->db.begin(),data->db.end())-data->db.begin();
                require(std::abs(peak*data->binHz-1500)<12,"TCI audio sample rate/channel conversion is incorrect"); spectrum=true;
            }
            return spectrum;
        },"TCI RX never produced a spectrum");
        require(engine.execute({Operation::EnableTransmitter,1}).ok,"TX ENABLE rejected a connected RX session");
        require(engine.status().armed&&!engine.rigState().transmitActive&&!server.keyed&&server.txPackets==0,
            "TX ENABLE keyed the radio or stopped RX instead of arming");
        engine.stop();
    }
    {
        // Exercise the full live path: TCI PCM -> modem -> command policy -> modem TX -> TCI PCM.
        Server server(true);server.stereoChrono=true;RadioEngine engine;EngineConfiguration cfg;
        const auto recorded=std::filesystem::temp_directory_path()/("pro-live-wav-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));cfg.audio.saveAudio=1;cfg.audio.recordingDirectory=recorded.string();cfg.enhancedDecoder=true;
        cfg.station.settings={"N0CALL","EM73AA","TEST","READY"};cfg.station.speed=Speed::Turbo;
        cfg.rig.model=tciRigModel;cfg.rig.device=server.endpoint();cfg.rig.ptt=PttMethod::Cat;cfg.rig.tciAudio=true;
        cfg.audio.tciInput=cfg.audio.tciOutput=true;engine.configure(cfg);require(engine.connectRig(cfg.rig).ok,"AUTO pipeline rig setup failed");
        until([&]{return engine.rigState().connected;},"AUTO pipeline TCI did not connect");
        MessagingSettings prefs;prefs.autoReply=true;prefs.confirmation=true;prefs.watchdogMinutes=0;engine.configureMessaging(prefs);
        require(engine.execute({Operation::EnableTransmitter,1}).ok&&engine.execute({Operation::Monitor,1}).ok,"AUTO pipeline did not enable RX/TX");
        bool decoded=false,sent=false,approvalRequested=false,approvalConfirmed=false;int starts=0,ends=0;std::int64_t decodedAt=0;std::set<std::uint64_t> ids;std::string outgoing;std::vector<std::string> printed;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(45);
        while(!sent&&std::chrono::steady_clock::now()<deadline) {
            for(const auto& event:engine.poll()) {
                if(const auto* confirmation=std::get_if<ApprovalEvent>(&event)){
                    if(confirmation->resolution==ApprovalResolution::Request){require(!server.keyed&&!engine.rigState().ptt,"Automatic TCI reply keyed before approval");approvalRequested=true;require(engine.approveMessage(confirmation->request.id,true,true,true),"Remote TCI confirmation was not accepted");require(!engine.approveMessage(confirmation->request.id,true,true,true),"Remote TCI confirmation was replayed");}
                    approvalConfirmed|=confirmation->resolution==ApprovalResolution::Confirmed&&confirmation->accepted;
                }
                if(const auto* boundary=std::get_if<TransmitLifecycleEvent>(&event)){if(boundary->start)++starts;else ++ends;}
                if(const auto* a=std::get_if<Activity>(&event))if(a->from=="K1ABC"&&a->command==" SNR?"&&a->complete){decoded=true;decodedAt=a->lastUtcMs;}
                if(const auto* tx=std::get_if<TransmitEvent>(&event)){ids.insert(tx->id);outgoing=tx->text;sent|=tx->state=="Sent";if(tx->state=="Transmitting")printed.push_back(tx->displayText);if(tx->state=="Queued")require(tx->displayText.empty(),"Queued text appeared before its first transmitted frame");if(tx->state=="Failed")std::cerr<<engine.status().message<<'\n';}
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if(!decoded||!sent)std::cerr<<"AUTO status: "<<engine.status().message<<"; policy: "<<engine.messagingStatus().message<<"; pending="<<engine.messagingStatus().pending.size()<<"; outgoing="<<outgoing<<'\n';
        require(decoded&&sent&&approvalRequested&&approvalConfirmed&&starts==1&&ends==1&&ids.size()==1&&outgoing.starts_with("K1ABC SNR "),"Live TCI AUTO reply did not finish as one logical message");
        std::cout<<"AUTO complete decode after "<<(decodedAt-server.requestStartMs)<<" ms from first slot\n";
        require(decodedAt>server.requestStartMs&&decodedAt<server.requestStartMs+12000-500,"RX waited until the end of the slot instead of upstream framesNeeded");
        require(printed.size()>1&&printed.back().starts_with(printed.front())&&printed.back().size()>printed.front().size(),"TX transcript did not advance with the actual wire frames");
        require(server.tciSource&&!server.keyed,"AUTO reply did not use TCI audio / release PTT");
        const auto audio=server.captured();require(std::count_if(audio.begin(),audio.end(),[](float v){return std::abs(v)>.01f;})>48000,"AUTO reply produced no modem PCM");
        engine.stop();require(std::filesystem::exists(recorded)&&!std::filesystem::is_empty(recorded),"Live decoded-window recording did not produce WAV files");std::filesystem::remove_all(recorded);std::cout<<"Full live TCI/modem/AUTO/PTT/audio path: PASS\n";
    }
    {
        Server server(true,Speed::Normal,2000,"CQ FN31");RadioEngine engine;EngineConfiguration cfg;cfg.station.settings={"N0CALL","EM73",{}, {}};cfg.station.speed=Speed::Normal;cfg.autoSync=cfg.decodeAttempts=true;
        cfg.rig.model=tciRigModel;cfg.rig.device=server.endpoint();cfg.rig.ptt=PttMethod::Cat;cfg.audio.tciInput=true;engine.configure(cfg);engine.connectRig(cfg.rig);until([&]{return engine.rigState().connected;},"Drift test TCI did not connect");require(engine.execute({Operation::Monitor,1}).ok,"Drift test input did not start");
        bool decoded=false,marks=false;std::optional<int> correction;const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(45);
        while(!correction&&std::chrono::steady_clock::now()<end){for(const auto& event:engine.poll()){
            if(const auto* a=std::get_if<Activity>(&event))decoded|=a->from=="K1ABC"&&a->command==" CQ";
            if(const auto* t=std::get_if<DecodeTelemetry>(&event)){marks|=!t->marks.empty();if(!t->driftCorrections.empty())correction=t->driftCorrections.front();}
        }std::this_thread::sleep_for(std::chrono::milliseconds(20));}
        require(decoded&&marks&&correction&&std::abs(*correction+2000)<150,"Rolling synchronization did not recover a signal with +2 seconds of drift");require(!server.keyed&&server.txPackets==0&&!engine.status().armed,"Receive-only drift synchronization keyed the radio");engine.stop();std::cout<<"Live rolling synchronization / decoder telemetry (+2 s clock error): PASS\n";
    }
    std::cout<<"TCI WebSocket CAT/PTT, mono RX / stereo TX PCM, TX_CHRONO and native RX DSP: PASS\n";
}
