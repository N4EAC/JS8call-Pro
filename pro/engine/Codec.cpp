// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/Codec.h"
#include "codec/upstream/varicode.h"
#include "codec/upstream/decodedtext.h"
#include "codec/upstream/jsc.h"
#include <QSet>
#include <algorithm>
#include <mutex>
#include <stdexcept>
static_assert(QT_VERSION_MAJOR == 6, "The codec must use Qt6 headers and libraries consistently");
extern QMap<QString,int> directed_cmds;

namespace js8pro {
namespace {
std::mutex codecMutex; // upstream compression caches are mutable process globals
QString q(std::string_view s) { return QString::fromUtf8(s.data(), static_cast<int>(s.size())); }
std::string utf8(const QString& s) { return s.toUtf8().toStdString(); }
}
std::vector<WireFrame> encodeMessage(const StationSettings& station, std::string_view text,
                                    Speed speed, std::string_view selected,bool forceIdentify,bool forceData,std::string* recipient) {
    std::lock_guard lock(codecMutex);
    if(recipient)recipient->clear();
    if (!Varicode::isValidCallsign(q(station.callsign), nullptr)) throw std::invalid_argument("Invalid station callsign");
    Varicode::MessageInfo info;
    const auto frames = Varicode::buildMessageFrames(q(station.callsign), q(station.grid).left(4),
        q(selected), q(text).toUpper(), forceIdentify, forceData, static_cast<int>(speed),&info);
    if(recipient)*recipient=utf8(info.dirTo);
    std::vector<WireFrame> result;
    for (const auto& frame : frames) {
        WireFrame wire{frame.first.toLatin1().toStdString(), frame.second, {}};
        if (wire.packed.size() != 12) throw std::runtime_error("Upstream codec returned an invalid frame");
        JS8::encode(wire.bits, JS8::Costas::array(speed == Speed::Normal ? JS8::Costas::Type::ORIGINAL : JS8::Costas::Type::MODIFIED), wire.packed.data(), wire.tones.data());
        result.push_back(std::move(wire));
    }
    return result;
}
FrameText unpackFrame(const JS8::Event::Decoded& frame) {
    std::lock_guard lock(codecMutex);
    DecodedText decoded(frame);
    FrameText result;
    result.text = utf8(decoded.message()); result.compound = utf8(decoded.compoundCall());
    result.extra = utf8(decoded.extra()); result.frameType = decoded.frameType();
    result.heartbeat = decoded.isHeartbeat(); result.cq = decoded.isAlt();
    for (const auto& part : decoded.directedMessage()) result.directed.push_back(utf8(part));
    if(result.directed.size()>=3)result.commandBuffered=Varicode::isCommandBuffered(q(result.directed[2]));
    for (const auto& grid : Varicode::parseGrids(decoded.message())) result.grids.push_back(utf8(grid));
    return result;
}
std::string receiveFrameLogText(const JS8::Event::Decoded& frame){
    std::lock_guard lock(codecMutex);DecodedText decoded(frame);
    return utf8(decoded.string()+" "+decoded.message());
}
bool validCallsign(std::string_view call) {
    std::lock_guard lock(codecMutex); return Varicode::isValidCallsign(q(call), nullptr);
}
std::vector<std::string> parseCallsigns(std::string_view text){std::lock_guard lock(codecMutex);std::vector<std::string> out;for(const auto& c:Varicode::parseCallsigns(q(text)))out.push_back(utf8(c));return out;}
std::string normalizedTransmitText(std::string_view text){return utf8(q(text).toUpper());}
WordAdvice wordAdvice(std::string_view value,int maximum){std::lock_guard lock(codecMutex);const auto word=q(value).toUpper();WordAdvice out;bool found=false;const auto prefix=JSC::lookup(word,&found);out.efficient=word.size()<4||(found&&JSC::map[prefix].size==word.size())||Varicode::isValidCallsign(word,nullptr);if(out.efficient||word.size()>32)return out;QMultiMap<quint32,QString> ranked;if(found&&JSC::map[prefix].size>1)ranked.insert(prefix,QString::fromLatin1(JSC::map[prefix].str,JSC::map[prefix].size));QSet<QString> variants;const QString alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZ";for(const auto letter:alphabet){variants.insert(letter+word);variants.insert(word+letter);for(int i=0;i<word.size();++i){auto edited=word;edited[i]=letter;variants.insert(edited);}}for(int i=0;i<word.size();++i){auto deleted=word;deleted.remove(i,1);variants.insert(deleted);}for(const auto& candidate:variants){quint32 index;if(JSC::exists(candidate,&index))ranked.insert(index,candidate);}int count=0;for(const auto key:ranked.uniqueKeys()){if(count++>=maximum)break;for(const auto& candidate:ranked.values(key)){const auto text=utf8(candidate);if(std::find(out.alternatives.begin(),out.alternatives.end(),text)==out.alternatives.end())out.alternatives.push_back(text);}}return out;}
std::string formatSignalReport(int value){std::lock_guard lock(codecMutex);return utf8(Varicode::formatSNR(value));}
std::vector<CommandSpec> commandCatalog(){std::lock_guard lock(codecMutex);std::vector<CommandSpec> out;for(auto i=directed_cmds.cbegin();i!=directed_cmds.cend();++i)if(Varicode::isCommandAllowed(i.key()))out.push_back({utf8(i.key()),i.value(),Varicode::isCommandAutoreply(i.key()),Varicode::isCommandBuffered(i.key()),Varicode::isCommandChecksumed(i.key())});return out;}
bool validateMessagePayload(std::string_view command, std::string& payload) {
    std::lock_guard lock(codecMutex);
    auto message = Varicode::rstrip(q(payload));
    const int size = Varicode::isCommandChecksumed(q(command));
    if (!Varicode::isCommandBuffered(q(command)) || size == 0) { payload = utf8(message); return true; }
    const int length = size == 32 ? 6 : 3;
    message = Varicode::lstrip(message);
    if (message.size() < length + 1) return false;
    const auto checksum = message.right(length);
    message = message.left(message.size() - length - 1);
    const bool valid = size == 32 ? Varicode::checksum32Valid(checksum, message) : Varicode::checksum16Valid(checksum, message);
    if (valid) payload = utf8(message);
    return valid;
}
}
