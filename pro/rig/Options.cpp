// SPDX-License-Identifier: GPL-3.0-or-later
#include "rig/Options.h"
#include <cmath>
#include <stdexcept>
namespace js8pro {
std::int64_t calibratedFrequency(std::int64_t hz,const RigConfiguration& c,bool inverse){const double scale=1+c.calibrationPpm/1e6;const double value=inverse?(hz-c.calibrationHz)/scale:c.calibrationHz+scale*hz;if(!std::isfinite(value)||value<1||value>100000000000.0)throw std::runtime_error("Calibrated frequency is outside the supported range.");return std::llround(value);}
namespace {
class ConfiguredBackend final:public RigBackend {
    std::unique_ptr<RigBackend> inner_;RigConfiguration cfg_;
public:
    explicit ConfiguredBackend(std::unique_ptr<RigBackend> inner):inner_(std::move(inner)){}
    void open(const RigConfiguration& c)override{cfg_=c;inner_->open(c);}
    void close()noexcept override{inner_->close();}
    RigReading read()override{auto r=inner_->read();if(r.frequencyKnown)r.dialHz=calibratedFrequency(r.dialHz,cfg_,true);if(r.txHz)r.txHz=calibratedFrequency(r.txHz,cfg_,true);return r;}
    void setDial(std::int64_t hz)override{inner_->setDial(calibratedFrequency(hz,cfg_));}
    void setMode(RigMode mode)override{inner_->setMode(mode);}
    void setSplit(bool on,std::int64_t hz)override{inner_->setSplit(on,hz?calibratedFrequency(hz,cfg_):0);}
    void setPtt(bool on)override{inner_->setPtt(on);std::string error;if(!launchPttCommand(cfg_.pttCommand,on,error))throw std::runtime_error("PTT command: "+error);}
};
}
std::unique_ptr<RigBackend> configuredBackend(std::unique_ptr<RigBackend> inner){return std::make_unique<ConfiguredBackend>(std::move(inner));}
}
