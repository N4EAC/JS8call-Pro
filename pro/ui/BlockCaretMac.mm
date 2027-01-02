// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/BlockCaret.h"
#include <wx/textctrl.h>
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#include <map>
namespace js8pro {
namespace {
char blockEnabled;
struct Original{IMP draw,invalid;};std::map<Class,Original> originals;
NSTextView* textView(NSView* view){if([view isKindOfClass:[NSTextView class]])return (NSTextView*)view;for(NSView* child in [view subviews])if(auto* found=textView(child))return found;return nil;}
CGFloat width(NSTextView* view){NSFont* font=[view font];if(!font)font=[NSFont userFixedPitchFontOfSize:12];return std::max<CGFloat>(5,[@"M" sizeWithAttributes:@{NSFontAttributeName:font}].width);}
bool enabled(id self){return objc_getAssociatedObject(self,&blockEnabled)!=nil;}
void insertion(id self,SEL selector,NSRect rect,NSColor* color,BOOL on){
    if(!enabled(self)){((void(*)(id,SEL,NSRect,NSColor*,BOOL))originals.at(object_getClass(self)).draw)(self,selector,rect,color,on);return;}
    rect.size.width=width((NSTextView*)self);
    if(on){[[NSColor whiteColor] setFill];NSRectFillUsingOperation(rect,NSCompositingOperationDifference);}
    else [(NSTextView*)self setNeedsDisplayInRect:NSInsetRect(rect,-1,-1)];
}
void invalidate(id self,SEL selector,NSRect rect){if(enabled(self))rect.size.width+=width((NSTextView*)self);((void(*)(id,SEL,NSRect))originals.at(object_getClass(self)).invalid)(self,selector,rect);}
}
bool installBlockCaret(wxTextCtrl& control){
    NSTextView* view=textView((NSView*)control.GetHandle());if(!view)return false;Class cls=object_getClass(view);
    // Keep wx's native class identity: its responder dispatch depends on it.
    // Overrides live only in this Pro process; associated state selects TX only.
    if(!originals.contains(cls)){
        const SEL draw=@selector(drawInsertionPointInRect:color:turnedOn:),invalid=@selector(setNeedsDisplayInRect:);auto d=class_getInstanceMethod(cls,draw),i=class_getInstanceMethod(cls,invalid);if(!d||!i)return false;
        originals[cls]={method_getImplementation(d),method_getImplementation(i)};
        class_replaceMethod(cls,draw,(IMP)insertion,method_getTypeEncoding(d));class_replaceMethod(cls,invalid,(IMP)invalidate,method_getTypeEncoding(i));
    }
    objc_setAssociatedObject(view,&blockEnabled,@YES,OBJC_ASSOCIATION_RETAIN_NONATOMIC);return true;
}
bool hasBlockCaret(wxTextCtrl& control){NSTextView* view=textView((NSView*)control.GetHandle());return view&&enabled(view);}
}
