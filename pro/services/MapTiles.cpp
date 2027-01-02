// SPDX-License-Identifier: GPL-3.0-or-later
#include "services/MapTiles.h"
#include "core/Version.h"
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QEventLoop>
#include <QTimer>
#include <stdexcept>
namespace js8pro {
void discardMapTile(const QUrl& url,const QString& directory){if(url.isEmpty()||directory.isEmpty())return;QNetworkDiskCache cache;cache.setCacheDirectory(directory);cache.remove(url);}
bool mapTilePng(const QByteArray& b){return b.size()>=33&&b.size()<=512*1024&&b.startsWith(QByteArray::fromHex("89504e470d0a1a0a"))&&b.mid(8,8)==QByteArray::fromHex("0000000d49484452")&&b.mid(16,8)==QByteArray::fromHex("0000010000000100");}
QByteArray fetchMapTile(const QUrl& url,const QString& directory,bool allowLocal,int deadlineMs){
    const bool local=url.host()=="127.0.0.1"||url.host()=="localhost";if(!url.isValid()||(!url.userInfo().isEmpty())||url.hasFragment()||(url.scheme()!="https"&&!(allowLocal&&local&&url.scheme()=="http")))throw std::runtime_error("Street tile URL must use HTTPS.");
    QNetworkAccessManager manager;auto* cache=new QNetworkDiskCache(&manager);cache->setCacheDirectory(directory);cache->setMaximumCacheSize(64*1024*1024);manager.setCache(cache);QNetworkRequest request(url);request.setRawHeader("User-Agent","JS8call-Pro/" JS8PRO_VERSION " (+https://github.com/N4EAC/JS8call-Pro)");request.setRawHeader("Accept","image/png");request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,QNetworkRequest::PreferCache);request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);request.setTransferTimeout(deadlineMs);
    auto* reply=manager.get(request);QByteArray data;QEventLoop loop;QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,&loop,[&]{reply->abort();});QObject::connect(reply,&QIODevice::readyRead,&loop,[&]{data+=reply->readAll();if(data.size()>512*1024)reply->abort();});QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);timeout.start(deadlineMs);loop.exec();data+=reply->readAll();const bool ok=reply->error()==QNetworkReply::NoError&&reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200&&mapTilePng(data);delete reply;if(!ok){cache->remove(url);throw std::runtime_error("Street detail unavailable; showing the offline map.");}return data;
}
}
