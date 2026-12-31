// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef JS8PRO_BASELINE_DECODER
#include "baseline/JS8.hpp"
#else
#include "modem/JS8.hpp"
#endif
#include <sndfile.h>
#include <iostream>
#include <iomanip>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 3 && (argc != 4 || std::string(argv[3])!="--enhanced")) return 2;
    const int mode = std::stoi(argv[1]);
    SF_INFO info{}; SNDFILE* file = sf_open(argv[2], SFM_READ, &info);
    if (!file || info.samplerate != 12000 || info.channels != 1) { if(file) sf_close(file); return 2; }
    std::vector<std::int16_t> samples(static_cast<std::size_t>(info.frames));
    const auto count = sf_readf_short(file, samples.data(), info.frames); sf_close(file);
    if (count != info.frames) return 2;
    JS8::Decoder decoder;
    JS8::DecodeRequest request{samples,mode};
#ifndef JS8PRO_BASELINE_DECODER
    request.enhanced=argc==4;
#else
    if(argc==4)return 2;
#endif
    decoder.decode(request, [](const JS8::Event::Variant& event) {
        if (const auto* d = std::get_if<JS8::Event::Decoded>(&event))
            std::cout << "{\"mode\":" << d->mode << ",\"bits\":" << d->type << ",\"snr\":" << d->snr
                << ",\"freq\":" << d->frequency << ",\"dt\":" << d->xdt << ",\"data\":" << std::quoted(d->data) << "}\n";
    });
}
