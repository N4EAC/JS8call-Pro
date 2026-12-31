// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/Permission.h"
#import <AVFoundation/AVFoundation.h>
namespace js8pro {
std::string inputAuthorizationContext(){auto* bundle=[NSBundle mainBundle];return std::string("Bundle identifier: ")+([[bundle bundleIdentifier] UTF8String]?:"(unbundled)")+"\nBundle path: "+([[bundle bundlePath] UTF8String]?:"(unbundled)")+"\n";}
InputAuthorization inputAuthorization(){switch([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio]){case AVAuthorizationStatusNotDetermined:return InputAuthorization::NotDetermined;case AVAuthorizationStatusAuthorized:return InputAuthorization::Authorized;case AVAuthorizationStatusDenied:return InputAuthorization::Denied;case AVAuthorizationStatusRestricted:return InputAuthorization::Restricted;}return InputAuthorization::Restricted;}
void requestInputAuthorization(std::function<void(InputAuthorization)> done){
    const auto state=inputAuthorization();if(state!=InputAuthorization::NotDetermined){done(state);return;}
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL){dispatch_async(dispatch_get_main_queue(),^{done(inputAuthorization());});}];
}
}
