// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QDir>
// Minimal non-GUI adapter for the configuration fields used by upstream PSKReporter.
class Configuration {
public:
    bool tcp=false;QString host="report.pskreporter.info";quint16 port=4739;
    bool psk_reporter_tcpip() const {return tcp;}
    QDir data;
    QDir data_dir() const {return data;}
};
