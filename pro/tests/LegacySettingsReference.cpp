// SPDX-License-Identifier: GPL-3.0-or-later
// Fixture writer uses original upstream classes, stream operators and Qt enum metadata.
#include "TransceiverFactory.hpp"
#include "StationList.hpp"
#include "FrequencyList.hpp"
#include "Modes.hpp"
#include "IARURegions.hpp"
#include <QCoreApplication>
#include <QSettings>
#include <QTimeZone>
TransceiverFactory::TransceiverFactory()=default;
TransceiverFactory::~TransceiverFactory()=default;
ENUM_QDATASTREAM_OPS_IMPL(TransceiverFactory,DataBits)
ENUM_QDATASTREAM_OPS_IMPL(TransceiverFactory,StopBits)
ENUM_QDATASTREAM_OPS_IMPL(TransceiverFactory,Handshake)
ENUM_QDATASTREAM_OPS_IMPL(TransceiverFactory,PTTMethod)
ENUM_QDATASTREAM_OPS_IMPL(TransceiverFactory,TXAudioSource)
ENUM_QDATASTREAM_OPS_IMPL(TransceiverFactory,SplitMode)
int main(int argc,char** argv){QCoreApplication app(argc,argv);if(argc!=2)return 2;Radio::register_types();qRegisterMetaType<StationList::Stations>("Stations");qRegisterMetaType<FrequencyList_v2::FrequencyItems>("FrequencyItems_v2");qRegisterMetaType<TransceiverFactory::PTTMethod>("TransceiverFactory::PTTMethod");qRegisterMetaType<TransceiverFactory::DataBits>("TransceiverFactory::DataBits");QSettings file(QString::fromLocal8Bit(argv[1]),QSettings::IniFormat);file.setValue("Common/SubModeMultiDecode",true);file.setValue("Common/SubModeHBAck",false);file.setValue("Configuration/AutoGrid",true);file.setValue("Configuration/RelayOFF",true);file.setValue("Configuration/AudioOutputChannel","Both");file.setValue("Configuration/AudioInputChannel","Right");file.setValue("Configuration/MyCall","W1AW/P");file.setValue("Configuration/MyGrid","FN31PR");file.setValue("Configuration/PTTMethod",QVariant::fromValue(TransceiverFactory::PTT_method_RTS));file.setValue("Configuration/CATDataBits",QVariant::fromValue(TransceiverFactory::seven_data_bits));const auto start=QDateTime(QDate(2000,1,1),QTime(21,30),QTimeZone("UTC")),end=QDateTime(QDate(2000,1,1),QTime(6,15),QTimeZone("UTC"));file.setValue("Configuration/stations",QVariant::fromValue(StationList::Stations{{"40m",7078000,start,end,"ORIGINAL STREAM"}}));file.setValue("Configuration/FrequenciesForRegionModes_01",QVariant::fromValue(FrequencyList_v2::FrequencyItems{{7078000,Modes::JS8,IARURegions::R2}}));file.sync();return file.status()==QSettings::NoError?0:1;}
