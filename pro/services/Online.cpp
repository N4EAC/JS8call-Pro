// SPDX-License-Identifier: GPL-3.0-or-later
#include "services/Online.h"
#include "core/Version.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslSocket>
#include <QEventLoop>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QRegularExpression>
#include <QProcess>
#include <QFile>
#include <QDir>
#include <QDate>
#include <QVersionNumber>
#include <QSysInfo>
#include <cmath>
#include <algorithm>
#include <stdexcept>
namespace js8pro {
namespace {void fail(const char* text){throw std::runtime_error(text);}QJsonDocument json(const QByteArray& data){QJsonParseError error;auto out=QJsonDocument::fromJson(data,&error);if(error.error!=QJsonParseError::NoError)fail("Invalid service response.");return out;}
QVector<int> version(const QString& tag){const auto m=QRegularExpression("^v?(\\d+)\\.(\\d+)\\.(\\d+)(?:-beta\\.(\\d+)(?:\\.(\\d+))?)?$").match(tag);if(!m.hasMatch())return {};return {m.captured(1).toInt(),m.captured(2).toInt(),m.captured(3).toInt(),m.captured(4).isEmpty()?1000000:m.captured(4).toInt(),m.captured(5).toInt()};}
void process(const QString& exe,const QStringList& args){QProcess p;p.start(exe,args);if(!p.waitForStarted(5000)||!p.waitForFinished(120000)||p.exitStatus()!=QProcess::NormalExit||p.exitCode()!=0)fail("Update archive or app validation failed.");}
}
QByteArray webRequest(const QUrl& url,const QByteArray& body,const QByteArray& token,qint64 limit,int deadlineMs){
    const bool local=url.scheme()=="http"&&(url.host()=="127.0.0.1"||url.host()=="::1");
    if(!local&&(url.scheme()!="https"||!url.userInfo().isEmpty()))fail("HTTPS is required.");
    if(url.scheme()=="https"&&!QSslSocket::supportsSsl())fail("HTTPS is unavailable: Pro's TLS backend could not load. Reinstall the complete Pro application bundle.");
    QNetworkAccessManager manager;QNetworkRequest request(url);request.setTransferTimeout(std::clamp(deadlineMs,1000,30000));request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);request.setRawHeader("User-Agent","JS8call-Pro/" JS8PRO_VERSION);request.setRawHeader("Accept","application/vnd.github+json");request.setRawHeader("X-GitHub-Api-Version","2026-03-10");
    if(!token.isEmpty()){if(url.host()!="api.github.com"&&!local)fail("Credentials may only be sent to GitHub.");request.setRawHeader("Authorization","Bearer "+token);request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);}
    request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto* reply=body.isEmpty()?manager.get(request):manager.post(request,body);QEventLoop loop;QTimer timeout;timeout.setSingleShot(true);QByteArray output;bool tooLarge=false;
    QObject::connect(reply,&QIODevice::readyRead,&loop,[&]{output+=reply->readAll();if(output.size()>limit){tooLarge=true;reply->abort();}});QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);QObject::connect(&timeout,&QTimer::timeout,&loop,[&]{reply->abort();});timeout.start(std::clamp(deadlineMs,1000,120000));loop.exec();if(reply->isOpen())output+=reply->readAll();const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();const bool ok=reply->error()==QNetworkReply::NoError&&status>=200&&status<300;const auto networkError=reply->errorString();const auto remaining=reply->rawHeader("X-RateLimit-Remaining");delete reply;
    if(tooLarge||output.size()>limit)fail("Service response exceeds the size limit.");
    if(!ok){
        if((status==403&&remaining=="0")||status==429)fail("Service request limit reached. Try again later.");
        const auto message=status?QString("%1 returned HTTP %2: %3").arg(url.host()).arg(status).arg(networkError):QString("Cannot reach %1: %2").arg(url.host(),networkError);
        throw std::runtime_error(message.toStdString());
    }return output;
}
QJsonObject issueBody(QString name,QString email,QString title,QString detail){
    name=name.trimmed();email=email.trimmed();title=title.trimmed();detail=detail.trimmed();if(name.isEmpty()||name.size()>120||!QRegularExpression("^[^\\s@]+@[^\\s@]+\\.[^\\s@]+$").match(email).hasMatch()||email.size()>254||title.isEmpty()||title.size()>180||detail.isEmpty()||detail.size()>40000)fail("Enter your name, a valid email, a title and issue details.");
    return {{"title",title},{"body",QString("Reporter: %1\nEmail: %2\nBuild: " JS8PRO_TITLE "\n\n%3").arg(name,email,detail)}};
}
IssueDraft issueDraft(QString name,QString email,QString title,QString detail,bool publicConsent){
    if(!publicConsent)fail("Accept the public name, email and report disclosure before opening GitHub.");
    const auto payload=issueBody(name,email,title,detail);
    IssueDraft draft{payload.value("title").toString(),payload.value("body").toString(),QUrl("https://github.com/N4EAC/JS8call-Pro/issues/new")};
    const auto base=draft.url.toEncoded()+"?title="+QUrl::toPercentEncoding(draft.title);
    draft.url=QUrl::fromEncoded(base+"&body="+QUrl::toPercentEncoding(draft.body));
    // Keep URLs conservative across browsers and sign-in redirects. Long reports
    // are pasted in full by the user, never silently shortened.
    if(draft.url.toEncoded().size()>6000){draft.pasteBody=true;draft.url=QUrl::fromEncoded(base);}
    return draft;
}
std::optional<ProRelease> newerRelease(const QByteArray& bytes,const QString& current){
    const auto currentVersion=version(current);if(currentVersion.empty())fail("Invalid current build identity.");std::optional<ProRelease> best;QVector<int> bestVersion=currentVersion;
    for(const auto& value:json(bytes).array()){const auto r=value.toObject();const auto tag=r.value("tag_name").toString();auto v=version(tag);if(v.empty()||v<=bestVersion||r.value("draft").toBool())continue;
        const auto releaseUrl=r.value("html_url").toString();if(!releaseUrl.startsWith("https://github.com/N4EAC/JS8call-Pro/releases/tag/"))continue;
        for(const auto& av:r.value("assets").toArray()){const auto a=av.toObject();const auto name=a.value("name").toString();if(!name.endsWith(".zip")||!name.contains("arm64")||!name.contains("macOS"))continue;const auto u=a.value("browser_download_url").toString(),d=a.value("digest").toString();const auto size=a.value("size").toInteger();if(!u.startsWith("https://github.com/N4EAC/JS8call-Pro/releases/download/"+tag+"/")||!QRegularExpression("^sha256:[a-f0-9]{64}$").match(d).hasMatch()||size<=0||size>1024LL*1024*1024)continue;best=ProRelease{tag,releaseUrl,u,d,size};bestVersion=v;break;}
    }return best;
}
WeatherLocation weatherLocation(QString input){
    input=input.trimmed().toUpper();const auto grid=QRegularExpression("^[A-R]{2}[0-9]{2}(?:[A-X]{2}(?:[0-9]{2})?)?$").match(input);
    if(grid.hasMatch()){double lon=(input[0].unicode()-'A')*20-180+(input[2].unicode()-'0')*2,lat=(input[1].unicode()-'A')*10-90+input[3].unicode()-'0';double w=2,h=1;if(input.size()>=6){w/=24;h/=24;lon+=(input[4].unicode()-'A')*w;lat+=(input[5].unicode()-'A')*h;}if(input.size()==8){w/=10;h/=10;lon+=(input[6].unicode()-'0')*w;lat+=(input[7].unicode()-'0')*h;}return {lat+h/2,lon+w/2,input};}
    const auto parts=input.split(',');bool a=false,b=false;const double lat=parts.value(0).toDouble(&a),lon=parts.value(1).toDouble(&b);if(parts.size()!=2||!a||!b||!std::isfinite(lat)||!std::isfinite(lon)||lat< -90||lat>90||lon< -180||lon>180)fail("Enter a Maidenhead grid (4, 6 or 8 characters) or latitude,longitude.");return {lat,lon,input};
}
std::optional<WeatherQuery> parseWeatherQuery(const std::string& text,const std::string& defaultGrid){
    const auto tokens=QString::fromStdString(text).trimmed().toUpper().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);
    if(tokens.empty()||(tokens[0]!="WX?"&&tokens[0]!="WIND?")||tokens.size()>3)return {};
    WeatherQuery query;query.windOnly=tokens[0]=="WIND?";QString location=QString::fromStdString(defaultGrid);QString day;
    if(tokens.size()>1){if(tokens.size()==2&&QRegularExpression("^[0-5]$").match(tokens[1]).hasMatch())day=tokens[1];else location=tokens[1];}if(tokens.size()==3)day=tokens[2];
    if(!day.isEmpty()){if(!QRegularExpression("^[0-5]$").match(day).hasMatch())return {};query.day=day.toInt();}
    try{query.location=weatherLocation(location).label.toStdString();}catch(...){return {};}return query;
}
std::string fetchWeatherReply(const WeatherQuery& query,const std::function<QByteArray(const QUrl&)>& fetch){
    const auto location=weatherLocation(QString::fromStdString(query.location));return weatherBulletin(fetch?fetch(weatherUrl(location)):webRequest(weatherUrl(location),{},{},1024*1024,15000),location,query.day,query.windOnly).toStdString();
}
QUrl weatherUrl(const WeatherLocation& l){return QUrl(QString("https://api.open-meteo.com/v1/forecast?latitude=%1&longitude=%2&daily=temperature_2m_max,temperature_2m_min,precipitation_sum,wind_speed_10m_max,wind_direction_10m_dominant,weather_code&timezone=UTC&forecast_days=6&wind_speed_unit=kmh").arg(l.latitude,0,'f',6).arg(l.longitude,0,'f',6));}
QString weatherBulletin(const QByteArray& bytes,const WeatherLocation& location,int day,bool windOnly){
    if(day<0||day>5)fail("Forecast day must be 0–5.");const auto doc=json(bytes).object();const auto daily=doc.value("daily").toObject();const auto units=doc.value("daily_units").toObject();const auto dates=daily.value("time").toArray();if(day>=dates.size()||!QDate::fromString(dates[day].toString(),Qt::ISODate).isValid())fail("Forecast date is missing.");
    const auto number=[&](const char* key){const auto values=daily.value(key).toArray();if(day>=values.size()||!values[day].isDouble()||!std::isfinite(values[day].toDouble()))fail("Forecast values are incomplete.");return values[day].toDouble();};
    if(units.value("wind_speed_10m_max").toString()!="km/h"||(!windOnly&&(units.value("temperature_2m_max").toString()!=QString::fromUtf8("°C")||units.value("precipitation_sum").toString()!="mm")))fail("Unexpected forecast units.");
    QString text=QString("%1 %2 %3 UTC ").arg(windOnly?"WIND":"WX",location.label,dates[day].toString());if(!windOnly)text+=QString("HI %1C LO %2C RAIN %3MM ").arg(number("temperature_2m_max"),0,'f',0).arg(number("temperature_2m_min"),0,'f',0).arg(number("precipitation_sum"),0,'f',1);
    text+=QString("WIND %1KM/H FROM %2DEG SRC OPEN-METEO").arg(number("wind_speed_10m_max"),0,'f',0).arg(number("wind_direction_10m_dominant"),0,'f',0);return text.toUpper();
}
QString shellQuote(const QString& s){auto copy=s;copy.replace("'","'\\''");return "'"+copy+"'";}
QString updateScript(const QString& source,const QString& target,const QString& backup,const QString& ack,qint64 pid,const QStringList& args,const QString& launcher,int attempts){
    QString cmd=shellQuote(launcher)+" "+shellQuote(target)+" --args --safe-start --update-ack "+shellQuote(ack);for(const auto& a:args)cmd+=' '+shellQuote(a);
    return "#!/bin/sh\nset -eu\nsource="+shellQuote(source)+"\ntarget="+shellQuote(target)+"\nbackup="+shellQuote(backup)+"\nack="+shellQuote(ack)+"\nfor i in $(/usr/bin/seq 1 300); do if ! /bin/kill -0 "+QString::number(pid)+" 2>/dev/null; then break; fi; /bin/sleep 0.2; done\nif /bin/kill -0 "+QString::number(pid)+" 2>/dev/null; then exit 1; fi\n/bin/mv \"$target\" \"$backup\"\nif ! /bin/mv \"$source\" \"$target\"; then /bin/mv \"$backup\" \"$target\"; exit 1; fi\n"+cmd+" || true\nfor i in $(/usr/bin/seq 1 "+QString::number(attempts)+"); do if [ -f \"$ack\" ]; then /bin/rm -rf \"$backup\"; exit 0; fi; /bin/sleep 0.2; done\n/bin/mv \"$target\" \"$source\"\n/bin/mv \"$backup\" \"$target\"\n"+shellQuote(launcher)+" "+shellQuote(target)+" --args --safe-start\nexit 1\n";
}
void extractUpdate(const QString& zip,const QString& destination){
    if(QFileInfo::exists(destination))fail("Update staging directory already exists.");if(!QDir().mkpath(destination))fail("Cannot create update staging directory.");
    QProcess listing;listing.start("/usr/bin/tar",{"-tf",zip});if(!listing.waitForFinished(30000)||listing.exitCode()!=0)fail("Cannot inspect update archive.");const auto names=QString::fromUtf8(listing.readAllStandardOutput()).split('\n',Qt::SkipEmptyParts);if(names.empty()||names.size()>50000)fail("Invalid update archive.");for(const auto& name:names){if(name.startsWith('/')||name.contains('\\')||name.split('/').contains("..")||(!name.startsWith("JS8call Pro.app/")&&name!="JS8call Pro.app"&&!name.startsWith("__MACOSX/")))fail("Unsafe update archive path.");}
    process("/usr/bin/tar",{"-xf",zip,"-C",destination});const auto root=std::filesystem::canonical(destination.toStdString());for(const auto& e:std::filesystem::recursive_directory_iterator(root)){if(e.is_symlink()){const auto link=std::filesystem::read_symlink(e.path());const auto lexical=(e.path().parent_path()/link).lexically_normal().lexically_relative(root);if(link.is_absolute()||lexical.empty()||*lexical.begin()=="..")fail("Update symlink leaves its bundle directory.");const auto resolved=std::filesystem::weakly_canonical(e.path());const auto rel=resolved.lexically_relative(root);if(rel.empty()||*rel.begin()=="..")fail("Update symlink leaves its bundle directory.");}else if(!e.is_directory()&&!e.is_regular_file())fail("Unsupported update archive entry.");}
}
bool compatibleSystem(const QString& required,const QString& current){const auto a=QVersionNumber::fromString(required),b=QVersionNumber::fromString(current);return !a.isNull()&&!b.isNull()&&QVersionNumber::compare(a,b)<=0;}
void validateUpdateBundle(const QString& bundle,bool checkMinimumSystem){
    process("/usr/bin/codesign",{"--verify","--deep","--strict",bundle});QProcess p;p.start("/usr/libexec/PlistBuddy",{"-c","Print :CFBundleIdentifier",bundle+"/Contents/Info.plist"});if(!p.waitForFinished(10000)||p.exitCode()!=0||p.readAllStandardOutput().trimmed()!="org.js8callpro.desktop")fail("Unexpected app bundle identity.");process("/usr/bin/lipo",{"-verify_arch","arm64",bundle+"/Contents/MacOS/js8call-pro"});if(checkMinimumSystem){QProcess os;os.start("/usr/libexec/PlistBuddy",{"-c","Print :LSMinimumSystemVersion",bundle+"/Contents/Info.plist"});if(!os.waitForFinished(10000)||os.exitCode()!=0||!compatibleSystem(QString::fromUtf8(os.readAllStandardOutput()).trimmed(),QSysInfo::productVersion()))fail("The update requires a newer macOS version or is missing minimum-system metadata.");}
}
}
