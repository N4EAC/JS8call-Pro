// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Playback.h"
#include <memory>
#include <string>

namespace aether_test {
struct Snapshot {
    Playback playback;
    std::string error;
    std::uint64_t requests=0,replies=0;
    bool keyed=false;
};
// Always binds 127.0.0.1:0. No hardware, audio devices, radio-facing sockets,
// forwarding, installed-app libraries or remote-server connection capability.
class Server {
    class Impl;std::unique_ptr<Impl> impl_;
public:
    Server();~Server();
    std::string endpoint() const;
    Snapshot snapshot() const;
};
}
