// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/Codec.h"
#include <map>
#include <optional>
#include <deque>

namespace js8pro {
struct DirectedLog {
    std::string from,to,command,extra,text;
    int snr=0,bits=0;
};
struct Activity {
    std::uint64_t messageId = 0;
    std::int64_t utcMs = 0, lastUtcMs = 0;
    std::string text, from, to, command, grid, payload;
    int offsetHz = 0, snr = 0;
    Speed speed = Speed::Normal;
    float driftSeconds = 0;
    bool complete = false, checksumValid = true, lowConfidence = false, replay = false, transmitted = false;
    std::string transmitState;
    std::string frameText,extra;
    std::int64_t dialHz=0;
    int bits=0;
    bool sequenceValid=true;
    std::int64_t ackUtc=0,cqUtc=0;
    std::int64_t observedMs=0;
    bool missingFrame=false;
    bool compoundBuffered=false; // Transient receive assembly; not a profile setting.
    std::optional<DirectedLog> directedLog; // Transient command record; not UI/session text.
};
class MessageEngine {
public:
    std::optional<Activity> accept(const JS8::Event::Decoded&, std::int64_t utcMs,std::int64_t observedMs=0,bool replay=false);
    std::vector<Activity> expire(std::int64_t nowMs,const std::string& marker);
    void clear();
private:
    struct Buffer {
        Activity activity;
        std::string payload,heartbeatDisplay;
        std::deque<std::string> compounds;
        std::optional<DirectedLog> logCommand;
        std::string logData;
        bool logBuffered=false,logEmitted=false;
        std::int64_t lastMs = 0;
    };
    std::map<std::pair<int,int>, Buffer> buffers_;
    struct Seen { std::string data; int mode, bits, offset; std::int64_t utcMs; };
    std::deque<Seen> seen_;
    std::uint64_t nextId_ = 1;
    std::vector<Activity> missing_;
};
}
