// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/Permission.h"
namespace js8pro {
std::string authorizationName(InputAuthorization state){switch(state){case InputAuthorization::NotRequired:return "Not required";case InputAuthorization::NotDetermined:return "Not requested";case InputAuthorization::Authorized:return "Allowed";case InputAuthorization::Denied:return "Denied";case InputAuthorization::Restricted:return "Restricted by system policy";}return "Unknown";}
bool canOpenInput(bool network,InputAuthorization state){return network||state==InputAuthorization::Authorized||state==InputAuthorization::NotRequired;}
#ifndef __APPLE__
std::string inputAuthorizationContext(){return "Native microphone authorization is not required on this platform.\n";}
InputAuthorization inputAuthorization(){return InputAuthorization::NotRequired;}
void requestInputAuthorization(std::function<void(InputAuthorization)> done){done(inputAuthorization());}
#endif
}
