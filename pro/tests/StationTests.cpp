// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Station.h"
#include "core/Frequency.h"
#include "core/Profiles.h"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <cstdlib>
#include <iostream>

using namespace js8pro;
namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
class RecordingEngine final : public Engine {
public:
    bool online = false;
    int requests = 0;
    int halts = 0;
    std::string transmitted;
    bool available() const noexcept override { return online; }
    Result execute(const Command& command) override { ++requests; transmitted = command.text; return {true, {}}; }
    void halt() noexcept override { ++halts; }
};
}
int main() {
    require(formatDial(14078000) == "14.078 000 MHz", "Grouped MHz display changed");
    for (const auto hz : {1LL, 1842000LL, 14078000LL, 144178000LL, 100000000000LL}) {
        require(parseDial(formatDial(hz)) == hz, "MHz display lost frequency precision");
    }
    require(parseDial("14.078000") == 14078000, "Decimal MHz entry rejected");
    require(parseDial("14078000 Hz") == 14078000, "Whole Hz entry rejected");
    require(parseDial("14 MHz") == 14000000, "Whole MHz entry rejected");
    for (const auto* invalid : {"", "junk", "-14MHz", "14.0780001MHz", "14.1 Hz", "0", "100001MHz", "999999999999999999999"})
        require(!parseDial(invalid), "Invalid or fractional-Hz frequency accepted");
    const auto directory=std::filesystem::temp_directory_path()/("pro-profiles-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(directory);Profiles profiles(directory.string());std::ofstream(profiles.path())<<"callsign=N0CALL\n";
    require(!validProfileName("../escape")&&!validProfileName("Default"),"Unsafe configuration name accepted");profiles.clone("","Portable");require(profiles.names().size()==2,"Configuration clone/list failed");
    bool rejected=false;try{profiles.clone("","Portable");}catch(...){rejected=true;}require(rejected,"Configuration overwritten");
    rejected=false;try{profiles.erase("Portable","Portable");}catch(...){rejected=true;}require(rejected,"Active configuration deleted");
    profiles.clone("Portable","Target");std::ofstream(profiles.path("Target"))<<"ORIGINAL TARGET";profiles.replace("Portable","Target","");require(std::filesystem::file_size(profiles.path("Target"))>0,"Clone Into lost settings");profiles.restore("Target","");{std::ifstream in(profiles.path("Target"));std::string text;std::getline(in,text);require(text=="ORIGINAL TARGET","Clone Into backup was not recoverable");}profiles.reset("Target","");require(std::filesystem::file_size(profiles.path("Target"))==0,"Reset did not clear settings");profiles.restore("Target","");require(std::filesystem::file_size(profiles.path("Target"))>0,"Reset backup was not restored");bool protectedActive=false;try{profiles.reset("Target","Target");}catch(...){protectedActive=true;}require(protectedActive,"Reset modified the running configuration");profiles.erase("Target","");profiles.rename("Portable","Field","");require(std::filesystem::exists(profiles.path("Field")),"Configuration rename failed");profiles.erase("Field","");require(profiles.names().size()==1,"Configuration deletion failed");std::filesystem::remove_all(directory);
    RecordingEngine engine;
    Station station(engine);
    require(station.configure({" n0call ", "em73", {}, {}}).ok, "Station normalization failed");
    require(station.state().settings.callsign == "N0CALL" && station.state().settings.grid == "EM73", "Identity normalization mismatch");
    require(!station.configure({"N0CALL", "ZZ99", {}, {}}).ok, "Invalid grid was accepted");
    require(station.state().settings.grid == "EM73", "Invalid settings changed the current profile");
    require(station.configure({"N0CALL/P", "EM73AB12", {}, {}}).ok, "Extended locator rejected");
    require(!station.dispatch({Operation::SetSpeed, 3}).ok, "Invalid dense speed ID accepted");
    require(station.dispatch({Operation::SetSpeed, 8}).ok&&station.state().speed==Speed::Ultra, "Ultra sparse mode ID rejected");
    require(!station.dispatch({Operation::SetSpeed, 16}).ok, "RX mask mistaken for persisted speed ID");
    require(station.dispatch({Operation::SetSpeed, 4}).ok && station.state().speed == Speed::Slow, "Sparse Slow ID changed");
    require(!mode(Speed::Turbo).heartbeat && mode(Speed::Slow).heartbeat, "Heartbeat mode policy changed");
    station.dispatch({Operation::SetOffset, 1500});
    require(!station.dispatch({Operation::SetOffset, -1}).ok && station.state().offsetHz == 1500, "Invalid offset mutated state");
    require(!station.dispatch({Operation::SetDial, 0}).ok, "Invalid dial accepted");
    require(station.dispatch({Operation::SetDial, 144178000}).ok, "VHF dial rejected");
    require(!station.dispatch({Operation::SetDrift, 30001}).ok, "Invalid time drift accepted");
    require(!station.dispatch({Operation::SetFilterWidth, 0}).ok, "Invalid filter width accepted");
    require(!station.dispatch({Operation::Send}).ok, "Empty message reached the engine");
    station.dispatch({Operation::SetDraft, 0, "K1ABC SNR -12"});
    for (const auto operation : {Operation::Send, Operation::Monitor, Operation::EnableTransmitter, Operation::Tune,
        Operation::Spot, Operation::AutoReply, Operation::Heartbeat, Operation::HeartbeatAck, Operation::MultiDecode})
        require(!station.dispatch({operation, 1}).ok, "An unavailable radio operation was accepted");
    require(engine.requests == 0, "An unavailable engine received a radio command");
    require(station.dispatch({Operation::Halt}).ok && engine.halts == 1, "Offline halt did not reach adapter");
    require(station.state().draft == "K1ABC SNR -12", "Halt destroyed the unsent draft");
    engine.online = true;
    require(station.dispatch({Operation::Send}).ok && engine.requests == 1, "Available adapter did not receive valid send");
    require(engine.transmitted == station.state().draft, "Transmit adapter did not receive the authoritative draft");
    station.configure({});
    require(!station.dispatch({Operation::Send}).ok && engine.requests == 1, "Unconfigured station reached transmit adapter");
    std::cout << "Station command contracts: PASS\n";
}
