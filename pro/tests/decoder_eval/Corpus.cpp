// SPDX-License-Identifier: GPL-3.0-or-later
// Deterministic radio test signals; no audio device, network or radio is opened.
#include "engine/Codec.h"
#include "engine/Dsp.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <sndfile.h>
#include <filesystem>
#include <fstream>
#include <random>
#include <numbers>
#include <cmath>
#include <iostream>
using namespace js8pro;
namespace {
void addSignal(std::vector<double>& data,const WireFrame& frame,Speed speed,double frequency,double snr,double drift=0,double shift=0){
    constexpr double sigma=.08,rate=12000;const int symbol=symbolSamples(speed),start=std::lround((startDelayMs(speed)/1000.0+shift)*rate);
    const double amplitude=sigma*std::sqrt(2*2500.0/6000.0)*std::pow(10.0,snr/20);double phase=0;
    for(int i=0;i<symbol*79;++i){const int at=start+i;const double hz=frequency+frame.tones[i/symbol]*(rate/symbol)+drift*i/rate;phase+=2*std::numbers::pi*hz/rate;if(at>=0&&at<int(data.size()))data[at]+=amplitude*std::sin(phase);}
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);if(argc!=2)return 2;try{
    const std::filesystem::path directory(argv[1]);std::filesystem::create_directories(directory);QJsonArray corpus;
    for(const auto& mode:modes){const auto speed=mode.speed;const auto a=encodeMessage({"K1ABC","FN31",{},{}},"CQ CQ CQ FN31",speed).front(),b=encodeMessage({"W9XYZ","EM73",{},{}},"CQ CQ CQ EM73",speed).front();
        const auto fixture=[&](std::string category,int seed,double snr,std::string tag,double drift=0){
            std::mt19937 generator(0x4a5338u+unsigned(seed)+int(speed)*1000);std::normal_distribution<double> noise(0,.08);
            std::vector<double> samples(mode.periodSeconds*12000);if(category!="silence")for(auto& value:samples)value=noise(generator);
            QJsonArray expected;
            const auto expect=[&](const WireFrame& frame,double hz){expected.append(QJsonObject{{"data",QString::fromStdString(frame.packed)},{"bits",frame.bits},{"freq",hz}});};
            if(category!="noise"&&category!="silence"&&category!="carrier"){
                addSignal(samples,a,speed,1500,snr,drift,category=="timing"?.25:0);expect(a,1500);
                if(category=="overlap"){const double hz=1500+(tag=="close"?mode.bandwidthHz/2:mode.bandwidthHz*3);addSignal(samples,b,speed,hz,5);expect(b,hz);}
                if(category=="impulse"){const int symbol=symbolSamples(speed),start=startDelayMs(speed)*12;for(int n:{16,37,55})for(int i=0;i<symbol;++i){const int at=start+n*symbol+i;if(at<int(samples.size()))samples[at]+=.8*std::sin(2*std::numbers::pi*(1500+7*12000.0/symbol)*i/12000);}}
                if(category=="clipped")for(auto& value:samples)value=std::clamp(value*5,-.999,.999);
                if(category=="early")samples.resize(framesNeeded(speed));
            }else if(category=="carrier")for(std::size_t i=0;i<samples.size();++i)samples[i]+=.4*std::sin(2*std::numbers::pi*1500*i/12000);
            std::vector<std::int16_t> pcm;pcm.reserve(samples.size());int clipping=0;for(auto value:samples){clipping+=std::abs(value)>=1;pcm.push_back(static_cast<std::int16_t>(std::lround(std::clamp(value,-.999,.999)*32767)));}
            const auto name=std::to_string(int(speed))+"-"+category+"-"+tag+"-"+std::to_string(seed)+".wav";SF_INFO info{};info.samplerate=12000;info.channels=1;info.format=SF_FORMAT_WAV|SF_FORMAT_PCM_16;auto* file=sf_open((directory/name).c_str(),SFM_WRITE,&info);if(!file)throw std::runtime_error("Cannot create corpus WAV");const auto written=sf_writef_short(file,pcm.data(),pcm.size());const auto closed=sf_close(file);if(written!=static_cast<sf_count_t>(pcm.size())||closed)throw std::runtime_error("Incomplete corpus WAV");
            corpus.append(QJsonObject{{"file",QString::fromStdString(name)},{"mode",int(speed)},{"category",QString::fromStdString(category)},{"seed",seed},{"nominal_snr_db_2500hz",snr},{"drift_hz_per_second",drift},{"input_clipped_samples",clipping},{"expected",expected}});
        };
        for(int snr:{10,-16,-22,-26})for(int seed:{1,2})fixture("awgn",seed,snr,std::to_string(snr));
        fixture("overlap",3,-14,"close");fixture("overlap",3,-14,"separated");fixture("timing",4,-16,"late",.15);fixture("impulse",5,0,"burst");fixture("clipped",6,10,"hard");fixture("early",7,-16,"threshold");
        for(int seed:{8,9})fixture("noise",seed,0,"negative");fixture("silence",10,0,"negative");fixture("carrier",11,0,"negative");
    }
    std::ofstream output(directory/"manifest.json");output<<QJsonDocument(corpus).toJson(QJsonDocument::Indented).toStdString();if(!output)throw std::runtime_error("Cannot write corpus manifest");std::cout<<corpus.size()<<" deterministic fixtures generated\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
