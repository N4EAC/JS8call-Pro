// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QUrl>
#include <QString>
namespace js8pro {
bool mapTilePng(const QByteArray&);
QByteArray fetchMapTile(const QUrl&,const QString& cacheDirectory,bool allowLoopback=false,int deadlineMs=6000);
}
