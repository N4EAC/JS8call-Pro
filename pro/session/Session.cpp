// SPDX-License-Identifier: GPL-3.0-or-later
#include "session/Session.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <stdexcept>
namespace js8pro {
namespace {
QString q(const std::string& s){return QString::fromStdString(s);}
QJsonArray encode(const std::vector<Activity>& values){QJsonArray out;for(const auto& a:values)out.append(QJsonObject{{"id",QString::number(a.messageId)},{"utc",qlonglong(a.utcMs)},{"last",qlonglong(a.lastUtcMs)},{"dial",qlonglong(a.dialHz)},{"offset",a.offsetHz},{"snr",a.snr},{"speed",int(a.speed)},{"drift",a.driftSeconds},{"from",q(a.from)},{"to",q(a.to)},{"command",q(a.command)},{"text",q(a.text)},{"payload",q(a.payload)},{"frame",q(a.frameText)},{"grid",q(a.grid)},{"extra",q(a.extra)},{"complete",a.complete},{"checksum",a.checksumValid},{"sequence",a.sequenceValid},{"missing",a.missingFrame},{"low",a.lowConfidence},{"replay",a.replay},{"ack",qlonglong(a.ackUtc)},{"cq",qlonglong(a.cqUtc)}});return out;}
std::vector<Activity> decode(const QJsonArray& values){std::vector<Activity> out;for(const auto& v:values){if(out.size()>=8192)break;const auto o=v.toObject();Activity a;a.messageId=o["id"].toString().toULongLong();a.utcMs=o["utc"].toInteger();a.lastUtcMs=o["last"].toInteger();a.dialHz=o["dial"].toInteger();a.offsetHz=o["offset"].toInt();a.snr=o["snr"].toInt();const int mode=o["speed"].toInt();a.speed=speedOrNormal(mode);a.driftSeconds=o["drift"].toDouble();a.from=o["from"].toString().toStdString();a.to=o["to"].toString().toStdString();a.command=o["command"].toString().toStdString();a.text=o["text"].toString().toStdString();a.payload=o["payload"].toString().toStdString();a.frameText=o["frame"].toString().toStdString();a.grid=o["grid"].toString().toStdString();a.extra=o["extra"].toString().toStdString();a.complete=o["complete"].toBool();a.checksumValid=o["checksum"].toBool(true);a.sequenceValid=o["sequence"].toBool(true);a.missingFrame=o["missing"].toBool();a.lowConfidence=o["low"].toBool();a.replay=o["replay"].toBool();a.ackUtc=o["ack"].toInteger();a.cqUtc=o["cq"].toInteger();if(!a.complete)a.sequenceValid=false;out.push_back(std::move(a));}return out;}
}
std::string encodeSession(const SessionData& state){return QJsonDocument(QJsonObject{{"version",1},{"band",encode(state.band)},{"calls",encode(state.calls)},{"transcript",encode(state.transcript)},{"prefix",q(state.prefix)},{"draft",q(state.draft)}}).toJson(QJsonDocument::Compact).toStdString();}
SessionData decodeSession(const std::string& text){if(text.empty())return {};QJsonParseError error;const auto doc=QJsonDocument::fromJson(QByteArray::fromStdString(text),&error);if(error.error!=QJsonParseError::NoError||!doc.isObject()||doc["version"].toInt()!=1)throw std::runtime_error("Invalid Pro session history.");const auto o=doc.object();return {decode(o["band"].toArray()),decode(o["calls"].toArray()),decode(o["transcript"].toArray()),o["prefix"].toString().toStdString(),o["draft"].toString().toStdString()};}
}
