// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Branding.h"
#import <Cocoa/Cocoa.h>
namespace js8pro {
void setApplicationIcon(const wxString& path) {
    @autoreleasepool {
        NSString* filename=[NSString stringWithUTF8String:path.utf8_str()];
        NSImage* image=[[[NSImage alloc] initWithContentsOfFile:filename] autorelease];
        if(image&&NSApp) [NSApp setApplicationIconImage:image];
    }
}
bool captureApplicationIcon(const wxString& path) {
    @autoreleasepool {
        NSImage* icon=[NSApp applicationIconImage];if(!icon)return false;
        NSBitmapImageRep* bitmap=[NSBitmapImageRep imageRepWithData:[icon TIFFRepresentation]];
        NSData* png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        return png&&[png writeToFile:[NSString stringWithUTF8String:path.utf8_str()] atomically:YES];
    }
}
}
