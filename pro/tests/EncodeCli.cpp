// SPDX-License-Identifier: GPL-3.0-or-later
// Built twice: once against unchanged upstream sources and once against Pro.
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>
#include <QTimeZone>
#include <QLocale>
#include <QTextStream>
#include <iostream>
#ifdef JS8PRO_REFERENCE
#include "varicode.h"
#include "decodedtext.h"
#include "JS8.hpp"
#include "commons.h"
#include "JS8Submode.hpp"
#include "Radio.hpp"
struct dec_data dec_data{};
std::mutex fftw_mutex;
#else
#include "engine/Codec.h"
#include "engine/Dsp.h"
#endif
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);std::string line;
    while(std::getline(std::cin,line)) {
        const auto o=QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();QJsonArray output;
#ifdef JS8PRO_REFERENCE
        if(o["action"].toString()=="receive-log"){
            // Independent oracle: unchanged upstream DecodedText/Radio/Varicode,
            // plus the literal writeAllTxt/writeMsgTxt command-string assembly.
            QLocale::setDefault(QLocale(o["locale"].toString("C")));
            const auto date=QDateTime::fromMSecsSinceEpoch(o["now"].toInteger(),QTimeZone("UTC"));
            const auto dial=o["dial"].toInteger();QString header;QTextStream stream(&header);
            stream<<date.toString("yyyy-MM-dd hh:mm:ss")<<"  "<<qSetRealNumberPrecision(12)<<(dial/1.e6)<<" MHz  JS8"<<Qt::endl;
            JS8::Event::Decoded event{o["utc"].toInt(),o["snr"].toInt(),float(o["dt"].toDouble()),float(o["offset"].toDouble()),o["packed"].toString().toStdString(),o["bits"].toInt(),float(o["quality"].toDouble(1)),o["mode"].toInt()};
            DecodedText decoded(event);QJsonArray parts;for(const auto& part:decoded.directedMessage())parts.append(part);
            QStringList texts{QString("%1: %2%3").arg(o["from"].toString()).arg(o["to"].toString()).arg(o["command"].toString())};
            if(!o["extra"].toString().isEmpty())texts.append(o["extra"].toString());
            if(!o["text"].toString().isEmpty())texts.append(o["text"].toString());
            QString directed=texts.join(" ");if(o["last"].toBool())directed=QString("%1 %2 ").arg(Varicode::rstrip(directed)).arg(o["eot"].toString("♢"));
            directed=date.toString("yyyy-MM-dd hh:mm:ss")+"\t"+Radio::frequency_MHz_string(Radio::Frequency(dial))+"\t"+QString::number(o["selectedOffset"].toInt())+"\t"+Varicode::formatSNR(o["commandSnr"].toInt())+"\t"+directed+"\n";
            const auto previous=QDateTime::fromMSecsSinceEpoch(o["previousObserved"].toInteger(),QTimeZone("UTC"));
            const auto observed=QDateTime::fromMSecsSinceEpoch(o["observed"].toInteger(),QTimeZone("UTC"));
            const bool duplicate=previous.secsTo(observed)<.5*JS8::Submode::period(event.mode);
            const QJsonObject result{{"header",header},{"frame",date.toString("yyyy-MM-dd")+" "+decoded.string()+" "+decoded.message()+"\n"},{"message",decoded.message()},{"parts",parts},{"duplicate",duplicate},{"buffered",parts.size()>=3&&Varicode::isCommandBuffered(parts[2].toString())},{"heartbeat",decoded.isHeartbeat()},{"cq",decoded.isAlt()},{"directed",directed}};
            std::cout<<QJsonDocument(result).toJson(QJsonDocument::Compact).toStdString()<<std::endl;continue;
        }
#endif
        const int speed=o["speed"].toInt();const bool identify=o["identify"].toBool(true),data=o["data"].toBool(false);
#ifdef JS8PRO_REFERENCE
        const auto frames=Varicode::buildMessageFrames(o["call"].toString(),o["grid"].toString().left(4),o["selected"].toString(),o["text"].toString().toUpper(),identify,data,speed);
        for(const auto& f:frames) {
            std::array<int,79> tones{};const auto packed=f.first.toLatin1();JS8::encode(f.second,JS8::Costas::array(speed==0?JS8::Costas::Type::ORIGINAL:JS8::Costas::Type::MODIFIED),packed.data(),tones.data());
            const auto text=DecodedText(f.first,f.second,speed).message();QJsonArray t;for(auto tone:tones)t.append(tone);
            output.append(QJsonObject{{"packed",f.first},{"bits",f.second},{"tones",t},{"text",text}});
        }
#else
        const auto frames=js8pro::encodeMessage({o["call"].toString().toStdString(),o["grid"].toString().toStdString(),{},{}},o["text"].toString().toStdString(),static_cast<js8pro::Speed>(speed),o["selected"].toString().toStdString(),identify,data);
        for(const auto& f:frames) {
            QJsonArray t;for(auto tone:f.tones)t.append(tone);const JS8::Event::Decoded d{0,0,0,1500,f.packed,f.bits,1.0f,speed};
            output.append(QJsonObject{{"packed",QString::fromStdString(f.packed)},{"bits",f.bits},{"tones",t},{"text",QString::fromStdString(js8pro::unpackFrame(d).text)}});
        }
#endif
#ifdef JS8PRO_REFERENCE
        QJsonObject metadata{{"needed",int(JS8::Submode::framesNeeded(speed))},{"period",int(JS8::Submode::period(speed))},{"bandwidth",int(JS8::Submode::bandwidth(speed))},{"delay",int(JS8::Submode::startDelayMS(speed))}};
#else
        const auto mode=static_cast<js8pro::Speed>(speed);QJsonObject metadata{{"needed",js8pro::framesNeeded(mode)},{"period",js8pro::mode(mode).periodSeconds},{"bandwidth",js8pro::mode(mode).bandwidthHz},{"delay",js8pro::startDelayMs(mode)}};
#endif
        metadata["frames"]=output;std::cout<<QJsonDocument(metadata).toJson(QJsonDocument::Compact).toStdString()<<'\n';
    }
}
