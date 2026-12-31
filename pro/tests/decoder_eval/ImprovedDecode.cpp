// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only original Qt worker; never linked into the wxWidgets application.
#include "JS8_Mode/JS8.h"
#include "JS8_Include/commons.h"
#include <QLoggingCategory>
Q_LOGGING_CATEGORY(decoder_js8,"js8.decoder",QtWarningMsg)
#include <QCoreApplication>
#include <sndfile.h>
#include <iostream>
#include <iomanip>
static_assert(QT_VERSION_MAJOR == 6);

struct dec_data dec_data{};
std::mutex fftw_mutex;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc != 3) return 2;
    const int mode = std::stoi(argv[1]);
    SF_INFO info{}; SNDFILE* file = sf_open(argv[2], SFM_READ, &info);
    if (!file || info.samplerate != 12000 || info.channels != 1 || info.frames > 720000) { if(file)sf_close(file); return 2; }
    const auto count = sf_readf_short(file, dec_data.d2, info.frames); sf_close(file);
    if (count != info.frames) return 2;
    dec_data.params.nutc = 0; dec_data.params.nfqso = 1500;
    dec_data.params.nfa = 0; dec_data.params.nfb = 5000; dec_data.params.newdat = true;
    switch (mode) {
        case 0: dec_data.params.nsubmodes = 1; dec_data.params.kszA = count; break;
        case 1: dec_data.params.nsubmodes = 2; dec_data.params.kszB = count; break;
        case 2: dec_data.params.nsubmodes = 4; dec_data.params.kszC = count; break;
        case 4: dec_data.params.nsubmodes = 8; dec_data.params.kszE = count; break;
        default: return 2;
    }
    JS8::Decoder decoder;
    QObject::connect(&decoder, &JS8::Decoder::decodeEvent, &app, [&](const JS8::Event::Variant& event) {
        if (const auto* d = std::get_if<JS8::Event::Decoded>(&event))
            std::cout << "{\"mode\":" << d->mode << ",\"bits\":" << d->type << ",\"snr\":" << d->snr
                << ",\"freq\":" << d->frequency << ",\"dt\":" << d->xdt << ",\"data\":" << std::quoted(d->data) << "}\n";
        if (std::holds_alternative<JS8::Event::DecodeFinished>(event)) { decoder.quit(); app.quit(); }
    });
    decoder.start(QThread::NormalPriority); decoder.decode();
    return app.exec();
}
