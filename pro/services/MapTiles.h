// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QUrl>
#include <QString>
namespace js8pro {
void discardMapTile(const QUrl&,const QString& cacheDirectory);
// Size/dimension preflight only; the UI must also validate the decoded raster.
bool mapTilePng(const QByteArray&);
QByteArray fetchMapTile(const QUrl&,const QString& cacheDirectory,bool allowLoopback=false,int deadlineMs=6000);
}
