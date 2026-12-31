// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <memory>
#include <vector>
namespace js8pro {
struct NotificationPcm {int rate=0,channels=0;std::vector<float> samples;};
NotificationPcm notificationPcm(const std::string& path,int channels,int selected);
class NotificationPlayer {
public:
    NotificationPlayer();~NotificationPlayer();
    void play(std::string path,std::string device,int channel);
    std::string error();
private: class Impl;std::unique_ptr<Impl> impl_;
};
}
