// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "messaging/WeatherQuery.h"
#include <QByteArray>
#include <QJsonObject>
#include <QUrl>
#include <QString>
#include <filesystem>
#include <optional>
#include <functional>
namespace js8pro {
QByteArray webRequest(const QUrl&,const QByteArray& body={},const QByteArray& token={},qint64 limit=4*1024*1024,int deadlineMs=120000);
QJsonObject issueBody(QString name,QString email,QString title,QString detail);
struct IssueDraft {QString title,body;QUrl url;bool pasteBody=false;};
IssueDraft issueDraft(QString name,QString email,QString title,QString detail,bool publicConsent);
struct ProRelease {QString tag,url,assetUrl,digest; qint64 size=0;};
std::optional<ProRelease> newerRelease(const QByteArray&,const QString& current);
struct WeatherLocation {double latitude,longitude;QString label;};
WeatherLocation weatherLocation(QString input);
QUrl weatherUrl(const WeatherLocation&);
std::string fetchWeatherReply(const WeatherQuery&,const std::function<QByteArray(const QUrl&)>& fetch={});
QString weatherBulletin(const QByteArray&,const WeatherLocation&,int day,bool windOnly=false);
QString shellQuote(const QString&);
QString updateScript(const QString& source,const QString& target,const QString& backup,const QString& ack,qint64 pid,const QStringList& launchArgs,const QString& launcher="/usr/bin/open",int attempts=150);
void extractUpdate(const QString& zip,const QString& destination);
bool compatibleSystem(const QString& required,const QString& current);
void validateUpdateBundle(const QString& bundle,bool checkMinimumSystem=true);
}
