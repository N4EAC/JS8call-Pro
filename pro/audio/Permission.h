// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <string>
namespace js8pro {
enum class InputAuthorization {NotRequired,NotDetermined,Authorized,Denied,Restricted};
InputAuthorization inputAuthorization();
std::string inputAuthorizationContext();
std::string authorizationName(InputAuthorization);
void requestInputAuthorization(std::function<void(InputAuthorization)>);
bool canOpenInput(bool networkAudio,InputAuthorization);
}
