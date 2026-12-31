// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "JS8.hpp"
namespace JS8 {
class EnhancedDecoder {
    class Impl;std::unique_ptr<Impl> impl_;
public:
    EnhancedDecoder();~EnhancedDecoder();
    void decode(const DecodeRequest&,Event::Emitter);
};
}
