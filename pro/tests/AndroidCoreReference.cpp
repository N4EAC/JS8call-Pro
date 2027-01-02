// SPDX-License-Identifier: GPL-3.0-or-later
// Optional independent reference tool: link only against Android 1.5's pinned
// JS8Core and libsndfile. Never part of Pro or its installed bundle.
#include <js8core/decoder.hpp>
#include <js8core/protocol/varicode.hpp>
#include <js8core/protocol/submode.hpp>
#include <js8core/tx/modulator.hpp>
#include <sndfile.h>
#include <iostream>
#include <iomanip>
#include <vector>
#include <variant>
#include <stdexcept>
int main(int argc,char** argv){try{
    if(argc<4)return 2;const std::string action=argv[1];const int id=std::stoi(argv[2]);const auto mode=js8core::protocol::find(id==8?js8core::protocol::SubmodeId::I:id==4?js8core::protocol::SubmodeId::E:static_cast<js8core::protocol::SubmodeId>(id));if(!mode)return 2;
    const auto& costas=js8core::protocol::costas(id==0?js8core::protocol::CostasType::Original:js8core::protocol::CostasType::Modified);
    if(action=="encode"&&argc==5){
        const auto frames=js8core::protocol::varicode::build_message_frames(argv[3],"EM73","N0CALL",argv[4],true,false,id);
        for(const auto& [packed,bits]:frames){std::array<int,79> tones;js8core::legacy_encode(bits,costas,packed.c_str(),tones.data());std::cout<<"{\"packed\":"<<std::quoted(packed)<<",\"bits\":"<<bits<<",\"tones\":[";for(unsigned i=0;i<tones.size();++i)std::cout<<(i?",":"")<<tones[i];std::cout<<"]}\n";}return 0;
    }
    if(action=="wave"&&argc==6){
        std::array<int,79> tones;js8core::legacy_encode(std::stoi(argv[4]),costas,argv[3],tones.data());
        js8core::tx::Modulator mod;mod.start(tones,mode->symbol_samples,mode->start_delay_ms,mode->tx_seconds*1000,1500,0,false,0,std::int64_t(0));
        std::vector<short> samples(mode->tx_seconds*12000);for(auto& s:samples)s=short(mod.next_sample()*12000);
        SF_INFO info{};info.samplerate=12000;info.channels=1;info.format=SF_FORMAT_WAV|SF_FORMAT_PCM_16;auto* f=sf_open(argv[5],SFM_WRITE,&info);if(!f)throw std::runtime_error("wave open failed");const auto n=sf_writef_short(f,samples.data(),samples.size());sf_close(f);if(n!=samples.size())return 2;return 0;
    }
    if(action=="decode"&&argc==4){
        SF_INFO info{};auto* f=sf_open(argv[3],SFM_READ,&info);if(!f||info.samplerate!=12000||info.channels!=1||info.frames>720000)return 2;
        js8core::DecodeState state;state.samples.resize(720000);const auto n=sf_readf_short(f,state.samples.data(),info.frames);sf_close(f);if(n!=info.frames)return 2;
        state.params.newdat=true;state.params.nfqso=1500;state.params.nfa=500;state.params.nfb=2500;
        if(id==2){state.params.nsubmodes=4;state.params.kszC=n;}else if(id==8){state.params.nsubmodes=16;state.params.kszI=n;}else return 2;
        js8core::legacy_decode(state,[](const js8core::events::Variant& e){if(const auto* d=std::get_if<js8core::events::Decoded>(&e))std::cout<<"{\"mode\":"<<d->mode<<",\"bits\":"<<d->type<<",\"packed\":"<<std::quoted(d->data)<<"}\n";});return 0;
    }
    return 2;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
