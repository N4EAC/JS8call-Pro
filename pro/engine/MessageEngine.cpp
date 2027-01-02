// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/MessageEngine.h"
#include <algorithm>
#include <cmath>

namespace js8pro {
void MessageEngine::clear() { buffers_.clear(); seen_.clear();missing_.clear(); }
std::vector<Activity> MessageEngine::expire(std::int64_t now,const std::string& marker){
    auto expired=std::move(missing_);missing_.clear();
    for(auto& [key,b]:buffers_)if(!b.activity.complete&&!b.activity.missingFrame&&now-b.activity.observedMs>mode(b.activity.speed).periodSeconds*1500LL){b.activity.missingFrame=true;b.activity.sequenceValid=false;expired.push_back(b.activity);}
    for(auto& a:expired){a.missingFrame=true;a.sequenceValid=false;a.frameText=marker;}return expired;
}
std::optional<Activity> MessageEngine::accept(const JS8::Event::Decoded& decoded, std::int64_t utcMs,std::int64_t observedMs,bool replay) {
    const auto unpacked = unpackFrame(decoded);
    if (unpacked.frameType == 255) return {};
    const int offset = static_cast<int>(std::lround(decoded.frequency));
    const int tolerance = decoded.mode == 8 ? 50 : decoded.mode == 2 ? 32 : (decoded.mode == 1 ? 16 : 10);
    std::erase_if(seen_, [&](const auto& entry) { return entry.utcMs + 120000 < utcMs; });
    for (const auto& seen : seen_)
        if (seen.utcMs == utcMs && seen.mode == decoded.mode && seen.bits == decoded.type
            && seen.data == decoded.data && std::abs(seen.offset-offset) <= tolerance) return {};
    seen_.push_back({decoded.data,decoded.mode,decoded.type,offset,utcMs});
    if (seen_.size() > 4096) seen_.pop_front();
    std::erase_if(buffers_, [&](const auto& entry) { return entry.second.lastMs + 90000 < utcMs; });
    auto key = std::make_pair(decoded.mode, offset);
    int distance = tolerance + 1;
    for (const auto& [candidate, buffer] : buffers_) {
        const int delta = std::abs(candidate.second - offset);
        if (candidate.first == decoded.mode && delta <= tolerance && delta < distance) { key = candidate; distance = delta; }
    }
    // Upstream migrates an existing buffer to each newly decoded offset.
    // Keeping the original key splits a long message after cumulative drift
    // exceeds one frame's matching tolerance.
    const auto currentKey=std::make_pair(decoded.mode,offset);
    if(key!=currentKey) {
        auto node=buffers_.extract(key);node.key()=currentKey;
        buffers_.insert(std::move(node));key=currentKey;
    }
    auto& buffer = buffers_[key];
    if ((decoded.type & 1) || buffer.activity.messageId == 0 || buffer.activity.complete) {
        if(buffer.activity.messageId&&!buffer.activity.complete&&!buffer.activity.missingFrame)missing_.push_back(buffer.activity);
        buffer = {}; buffer.activity.messageId = nextId_++; buffer.activity.utcMs = utcMs;
    }
    auto& a = buffer.activity;
    a.directedLog.reset();
    a.compoundBuffered=a.compoundBuffered||(!unpacked.heartbeat&&!unpacked.compound.empty());
    if(buffer.lastMs&&utcMs-buffer.lastMs>mode(static_cast<Speed>(decoded.mode)).periodSeconds*1500LL)a.sequenceValid=false;
    a.frameText=unpacked.text;a.bits=decoded.type;a.observedMs=observedMs?observedMs:utcMs;a.replay=replay;
    a.lastUtcMs = utcMs; a.offsetHz = offset; a.snr = decoded.snr;
    a.speed = static_cast<Speed>(decoded.mode); a.driftSeconds = decoded.xdt;
    a.lowConfidence = a.lowConfidence || decoded.quality < .17f; buffer.lastMs = utcMs;
    if (!unpacked.grids.empty()) a.grid = unpacked.grids.front();
    if (unpacked.heartbeat) {
        a.from = unpacked.compound; a.to = unpacked.cq ? "@ALLCALL" : "@HB";
        a.command = unpacked.cq ? " CQ" : " HEARTBEAT"; buffer.payload = unpacked.extra;
        a.extra=unpacked.extra;
        buffer.heartbeatDisplay=unpacked.text;
        buffer.logCommand=DirectedLog{a.from,a.to,a.command,{},unpacked.cq?unpacked.text:std::string{},decoded.snr,decoded.type};
        buffer.logData.clear();buffer.logBuffered=false;buffer.logEmitted=false;
    }
    if (!unpacked.heartbeat && !unpacked.compound.empty()) {
        if(unpacked.directed.empty())buffer.compounds.push_back(unpacked.compound);
        if (unpacked.directed.empty()) {
            a.from = unpacked.compound;
            if (!unpacked.extra.empty() && a.grid.empty()) a.grid = unpacked.extra;
        }
    }
    if (unpacked.directed.size() >= 3) {
        a.from = unpacked.directed[0]; a.to = unpacked.directed[1]; a.command = unpacked.directed[2];
        a.extra=unpacked.directed.size()>3?unpacked.directed[3]:std::string{};
        if (unpacked.directed.size() > 3) buffer.payload += unpacked.directed[3];
        buffer.logCommand=DirectedLog{a.from,a.to,a.command,a.extra,{},decoded.snr,decoded.type};
        buffer.logData.clear();buffer.logBuffered=unpacked.commandBuffered;buffer.logEmitted=false;
    } else if (unpacked.frameType == 4) {
        buffer.payload += unpacked.text;
        buffer.logData += unpacked.text;
        if(!buffer.heartbeatDisplay.empty())buffer.heartbeatDisplay+=unpacked.text;
    }
    if (a.from == "<....>" && !buffer.compounds.empty()) { a.from = buffer.compounds.front(); buffer.compounds.pop_front(); }
    if (a.to == "<....>" && !buffer.compounds.empty()) { a.to = buffer.compounds.front(); buffer.compounds.pop_front(); }
    a.complete = (decoded.type & 2) != 0;
    auto payload = buffer.payload;
    if(a.from.empty()&&a.to.empty()&&a.command.empty()) {
        const auto colon=payload.find(':');
        if(colon!=std::string::npos&&validCallsign(payload.substr(0,colon))) {
            a.from=payload.substr(0,colon);buffer.payload=payload.substr(colon+1);payload=buffer.payload;
        }
    }
    if (a.complete && !a.command.empty()) a.checksumValid = validateMessagePayload(a.command, payload);
    const auto prefix = (a.from.empty() ? std::string{} : a.from + ": ") + a.to + a.command;
    const auto first = payload.find_first_not_of(" ");
    payload = first == std::string::npos ? "" : payload.substr(first);
    a.payload = payload;
    a.text = prefix + ((!a.to.empty() || !a.command.empty()) && !payload.empty() ? " " : "") + payload;
    if(!buffer.heartbeatDisplay.empty()) {
        a.text=buffer.heartbeatDisplay;
        const auto last=a.text.find_last_not_of(' ');if(last!=std::string::npos)a.text.resize(last+1);
    }
    if(buffer.logCommand&&!buffer.logEmitted&&a.from!="<....>"&&a.to!="<....>"&&(!buffer.logBuffered||a.complete)){
        auto record=*buffer.logCommand;record.from=a.from;record.to=a.to;
        if(a.complete)record.bits|=2;
        bool valid=true;
        if(buffer.logBuffered){record.text=buffer.logData;valid=validateMessagePayload(record.command,record.text);}
        if(valid){a.directedLog=std::move(record);buffer.logEmitted=true;}
    }
    return a;
}
}
