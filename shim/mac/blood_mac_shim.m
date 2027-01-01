#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <CoreGraphics/CoreGraphics.h>
#include "../blood_shim.h"

@interface BloodBrowserView : NSView
@property (nonatomic, strong) CAMetalLayer* metalLayer;
@end

@implementation BloodBrowserView
- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        _metalLayer = [CAMetalLayer layer];
        _metalLayer.device = MTLCreateSystemDefaultDevice();
        _metalLayer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        _metalLayer.framebufferOnly = NO;
        self.layer = _metalLayer;
    }
    return self;
}
@end

static NSWindow* g_main_window = nil;
static BloodBrowserView* g_browser_view = nil;

int32_t blood_shim_init(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    }
    return 0;
}

BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height) {
    @autoreleasepool {
        NSRect frame = NSMakeRect(100, 100, (CGFloat)width, (CGFloat)height);
        NSWindowStyleMask style = NSWindowStyleMaskTitled |
                                  NSWindowStyleMaskClosable |
                                  NSWindowStyleMaskMiniaturizable |
                                  NSWindowStyleMaskResizable;
        g_main_window = [[NSWindow alloc] initWithContentRect:frame
                                                    styleMask:style
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        NSString* title = title_utf8 ? [NSString stringWithUTF8String:title_utf8] : @"BloodBrowser";
        [g_main_window setTitle:title];

        g_browser_view = [[BloodBrowserView alloc] initWithFrame:frame];
        [g_main_window setContentView:g_browser_view];
        [g_main_window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        return 1;
    }
}

void blood_window_set_title(BloodWindowHandle win, const char* title_utf8) {
    (void)win;
    @autoreleasepool {
        if (g_main_window && title_utf8) {
            [g_main_window setTitle:[NSString stringWithUTF8String:title_utf8]];
        }
    }
}

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id) {
    (void)win;
    (void)tab_id;
    return 1;
}

void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale) {
    (void)surf;
    @autoreleasepool {
        if (g_browser_view && g_browser_view.metalLayer) {
            g_browser_view.metalLayer.contentsScale = (CGFloat)scale;
            g_browser_view.metalLayer.drawableSize = CGSizeMake(width * scale, height * scale);
        }
    }
}

void blood_surface_present_rgba(BloodSurfaceHandle surf, const uint8_t* rgba, size_t byte_len, uint32_t width, uint32_t height) {
    (void)surf;
    if (!rgba || width == 0 || height == 0 || byte_len < (size_t)width * (size_t)height * 4) return;
    @autoreleasepool {
        if (!g_browser_view || !g_browser_view.layer) return;
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, rgba, byte_len, NULL);
        CGImageRef img = CGImageCreate(
            width, height, 8, 32, (size_t)width * 4, cs,
            kCGBitmapByteOrderDefault | kCGImageAlphaLast,
            provider, NULL, false, kCGRenderingIntentDefault
        );
        g_browser_view.layer.contents = (__bridge id)img;
        CGImageRelease(img);
        CGDataProviderRelease(provider);
        CGColorSpaceRelease(cs);
    }
}

void blood_surface_destroy(BloodSurfaceHandle surf) {
    (void)surf;
}

void blood_run_event_loop(void) {
    @autoreleasepool {
        [NSApp run];
    }
}
