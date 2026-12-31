// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Private, non-GUI readers for upstream QSettings stream layouts.
#include <QDataStream>
#include <QDateTime>
#include <QMetaType>
#include <QVariant>
#include <vector>
namespace js8pro::legacy {
template<int Tag> struct Enum {qint32 value=0;};
template<int Tag> inline const std::vector<std::pair<int,const char*>>& names(){static const std::vector<std::pair<int,const char*>> values=[](){
    if constexpr(Tag==0)return std::vector<std::pair<int,const char*>>{{7,"seven_data_bits"},{8,"eight_data_bits"},{9,"default_data_bits"}};
    else if constexpr(Tag==1)return std::vector<std::pair<int,const char*>>{{1,"one_stop_bit"},{2,"two_stop_bits"},{3,"default_stop_bits"}};
    else if constexpr(Tag==2)return std::vector<std::pair<int,const char*>>{{0,"handshake_default"},{1,"handshake_none"},{2,"handshake_XonXoff"},{3,"handshake_hardware"}};
    else if constexpr(Tag==3)return std::vector<std::pair<int,const char*>>{{0,"PTT_method_VOX"},{1,"PTT_method_CAT"},{2,"PTT_method_DTR"},{3,"PTT_method_RTS"}};
    else if constexpr(Tag==4)return std::vector<std::pair<int,const char*>>{{0,"TX_audio_source_front"},{1,"TX_audio_source_rear"}};
    else if constexpr(Tag==5)return std::vector<std::pair<int,const char*>>{{0,"split_mode_none"},{1,"split_mode_rig"},{2,"split_mode_emulate"}};
    else if constexpr(Tag==6)return std::vector<std::pair<int,const char*>>{{0,"data_mode_none"},{1,"data_mode_USB"},{2,"data_mode_data"}};
    else if constexpr(Tag==7)return std::vector<std::pair<int,const char*>>{{0,"Mono"},{1,"Left"},{2,"Right"},{3,"Both"}};
    else return std::vector<std::pair<int,const char*>>{{0,"ALL"},{1,"R1"},{2,"R2"},{3,"R3"}};
}();return values;}
template<int Tag> QDataStream& operator<<(QDataStream& out,const Enum<Tag>& v){for(const auto& [value,name]:names<Tag>())if(value==v.value)return out<<name;return out<<names<Tag>().front().second;}
template<int Tag> QDataStream& operator>>(QDataStream& in,Enum<Tag>& v){char* text=nullptr;in>>text;const QByteArray key(text?text:"");delete[] text;for(const auto& [value,name]:names<Tag>())if(key==name){v.value=value;return in;}in.setStatus(QDataStream::ReadCorruptData);return in;}
struct Station {QString band;quint64 frequency=0;QDateTime start,end;QString description;};
inline QDataStream& operator<<(QDataStream& out,const Station& v){return out<<v.band<<v.frequency<<v.start<<v.end<<v.description;}
inline QDataStream& operator>>(QDataStream& in,Station& v){return in>>v.band>>v.frequency>>v.start>>v.end>>v.description;}
struct Frequency {quint64 frequency=0;qint32 mode=0,region=0;};
inline QDataStream& operator<<(QDataStream& out,const Frequency& v){out<<v.frequency<<(v.mode==1?"JS8":"ALL");return out<<Enum<8>{v.region};}
inline QDataStream& operator>>(QDataStream& in,Frequency& v){char* mode=nullptr;Enum<8> region;in>>v.frequency>>mode>>region;v.mode=QByteArray(mode?mode:"")=="JS8"?1:0;v.region=region.value;delete[] mode;return in;}
template<int Tag> void enumeration(const char* name){qRegisterMetaType<Enum<Tag>>(name);QMetaType::registerConverter<Enum<Tag>,int>([](const Enum<Tag>& e){return int(e.value);});}
inline void registerTypes(){static const bool once=[](){enumeration<0>("TransceiverFactory::DataBits");enumeration<1>("TransceiverFactory::StopBits");enumeration<2>("TransceiverFactory::Handshake");enumeration<3>("TransceiverFactory::PTTMethod");enumeration<4>("TransceiverFactory::TXAudioSource");enumeration<5>("TransceiverFactory::SplitMode");enumeration<6>("Configuration::DataMode");enumeration<7>("AudioDevice::Channel");enumeration<8>("IARURegions::Region");
    for(const char* name:{"Station","StationList::Station"})qRegisterMetaType<Station>(name);
    for(const char* name:{"Stations","StationList::Stations","QList<StationList::Station>"})qRegisterMetaType<QList<Station>>(name);
    for(const char* name:{"Item_v2","FrequencyList_v2::Item"})qRegisterMetaType<Frequency>(name);
    for(const char* name:{"FrequencyItems_v2","FrequencyList_v2::FrequencyItems","QList<FrequencyList_v2::Item>"})qRegisterMetaType<QList<Frequency>>(name);
    qRegisterMetaType<quint64>("Frequency");return true;}();(void)once;}
}
