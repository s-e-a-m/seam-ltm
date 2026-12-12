// seam-host shot. See shot.h.
//
// The editor is attached to an NSView in a borderless window placed far
// off-screen, told its size, and given a quarter of a second of run loop
// so views that draw on a timer draw once. Then VSTGUI's own layer is made
// to draw the whole frame at 2x and the layer tree is rendered into a
// bitmap (see capture() below for why AppKit's cacheDisplayInRect cannot
// be used). What is captured is the plugin's own window, VSTGUI frame and
// custom views included, with no host chrome around it.
#include "shot.h"

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <cstdio>

using namespace Steinberg;

namespace seamhost {

namespace {
constexpr int kOk = 0, kEditor = 3;
constexpr double kScale = 2.0;
constexpr double kSettleSeconds = 0.25;
// VSTGUI draws into a CALayer of its own, through the layer delegate
// (vstgui/lib/platform/mac/cocoa/nsviewframe.mm: NSViewFrame::initWithParent,
// drawLayer:inContext:), not in drawRect:, so AppKit's cacheDisplayInRect
// sees an empty view. And that layer redraws only the rectangles VSTGUI has
// recorded as invalid (useInvalidRects): a bare -[CALayer setNeedsDisplay]
// draws nothing. So the whole frame is invalidated through VSTGUI's NSView
// (its setNeedsDisplayInRect: records the rectangle), VSTGUI's layer (the
// sublayer whose delegate is that view) is made to display synchronously at
// kScale, and the layer tree is rendered into a bitmap context kScale times
// the size in points, flipped when the view's layers are (VSTGUI's NSView
// is a flipped view: unflipped, the window comes out upside down).
NSBitmapImageRep* capture(NSView* host, NSSize size) {
    NSView* frameView = host.subviews.firstObject;
    CALayer* backing = frameView.layer;
    CALayer* drawing = nil;
    for (CALayer* sub in backing.sublayers)
        if (sub.delegate == (id)frameView)
            drawing = sub;
    if (!backing || !drawing)
        return nil;
    backing.contentsScale = kScale;
    drawing.contentsScale = kScale;
    drawing.drawsAsynchronously = NO;  // contents must be ready when rendered below
    [frameView setNeedsDisplayInRect:frameView.bounds];
    [drawing setNeedsDisplay];
    [drawing displayIfNeeded];

    const size_t w = (size_t)(size.width * kScale), h = (size_t)(size.height * kScale);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(nullptr, w, h, 8, 0, space,
                                             kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    if (!ctx)
        return nil;
    if ([backing contentsAreFlipped]) {
        CGContextTranslateCTM(ctx, 0, (CGFloat)h);
        CGContextScaleCTM(ctx, kScale, -kScale);
    } else {
        CGContextScaleCTM(ctx, kScale, kScale);
    }
    [backing renderInContext:ctx];
    CGImageRef image = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    if (!image)
        return nil;
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:image];
    CGImageRelease(image);
    return rep;
}

} // namespace

int shot(HostedPlugin& plugin, const std::string& pngPath, std::string& error) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];

        IPtr<IPlugView> view = owned(plugin.controller()->createView(Vst::ViewType::kEditor));
        if (!view) {
            error = plugin.name() + " has no editor";
            return kEditor;
        }
        if (view->isPlatformTypeSupported(kPlatformTypeNSView) != kResultTrue) {
            error = plugin.name() + " editor does not support NSView";
            return kEditor;
        }
        ViewRect r;
        if (view->getSize(&r) != kResultTrue || r.getWidth() <= 0 || r.getHeight() <= 0) {
            error = plugin.name() + " editor reports no size";
            return kEditor;
        }
        const NSRect frame = NSMakeRect(0, 0, r.getWidth(), r.getHeight());

        NSWindow* window = [[NSWindow alloc] initWithContentRect:frame
                                                       styleMask:NSWindowStyleMaskBorderless
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
        window.releasedWhenClosed = NO;
        [window setFrameOrigin:NSMakePoint(-20000, -20000)];
        NSView* host = [[NSView alloc] initWithFrame:frame];
        window.contentView = host;

        if (view->attached((__bridge void*)host, kPlatformTypeNSView) != kResultTrue) {
            [window close];
            error = plugin.name() + " editor refused to attach";
            return kEditor;
        }
        // A host tells the view its size once attached (editorhost's
        // WindowController::onResize); VSTGUI sizes its NSView from it.
        view->onSize(&r);
        [window orderBack:nil];
        [[NSRunLoop currentRunLoop]
            runUntilDate:[NSDate dateWithTimeIntervalSinceNow:kSettleSeconds]];

        NSBitmapImageRep* rep = capture(host, frame.size);

        view->removed();
        view = nullptr;
        [window orderOut:nil];
        [window close];

        if (!rep) {
            error = plugin.name() + " editor drew nothing to capture";
            return kEditor;
        }
        NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        const std::string tmp = pngPath + ".tmp";
        if (!png || ![png writeToFile:[NSString stringWithUTF8String:tmp.c_str()] atomically:NO]) {
            std::remove(tmp.c_str());
            error = "cannot write " + pngPath;
            return kEditor;
        }
        if (std::rename(tmp.c_str(), pngPath.c_str()) != 0) {
            std::remove(tmp.c_str());
            error = "cannot write " + pngPath;
            return kEditor;
        }
        return kOk;
    }
}

} // namespace seamhost
