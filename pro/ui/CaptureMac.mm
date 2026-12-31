// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Capture.h"
#include <wx/window.h>
#import <Cocoa/Cocoa.h>

namespace js8pro {
bool captureWindow(wxWindow& window, const wxString& filename) {
    @autoreleasepool {
        window.Refresh(); window.Update();
        NSView* view = (NSView*)window.GetHandle();
        if (!view) return false;
        [view layoutSubtreeIfNeeded];
        [view displayIfNeeded];
        NSBitmapImageRep* bitmap = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
        if (!bitmap) return false;
        [view cacheDisplayInRect:view.bounds toBitmapImageRep:bitmap];
        NSData* data = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        NSString* path = [NSString stringWithUTF8String:filename.utf8_str()];
        return data && [data writeToFile:path atomically:YES];
    }
}
}
