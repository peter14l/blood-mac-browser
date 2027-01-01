#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <CoreGraphics/CoreGraphics.h>
#include <string.h>
#include "../blood_shim.h"

#define TOOLBAR_H 42.0

typedef struct {
    int32_t kind;
    char url[2048];
    float x;
    float y;
    uint32_t w;
    uint32_t h;
} PendingEvent;

static PendingEvent g_ev = {0};
static NSWindow* g_main_window = nil;
static NSTextField* g_url_field = nil;
static BOOL g_should_quit = NO;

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
- (BOOL)isFlipped { return YES; }
- (void)mouseDown:(NSEvent*)event {
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    g_ev.kind = 7;
    g_ev.x = (float)p.x;
    g_ev.y = (float)p.y;
}
- (void)scrollWheel:(NSEvent*)event {
    g_ev.kind = 8;
    g_ev.y = (float)(-[event scrollingDeltaY]);
}
@end

@interface BloodChromeTarget : NSObject
@end

@implementation BloodChromeTarget
- (void)onBack:(id)sender { (void)sender; g_ev.kind = 3; }
- (void)onForward:(id)sender { (void)sender; g_ev.kind = 4; }
- (void)onReload:(id)sender { (void)sender; g_ev.kind = 5; }
- (void)onNewTab:(id)sender { (void)sender; g_ev.kind = 6; }
- (void)onGo:(id)sender {
    (void)sender;
    if (g_url_field) {
        const char* u = [[g_url_field stringValue] UTF8String];
        if (u) {
            strncpy(g_ev.url, u, sizeof(g_ev.url) - 1);
            g_ev.url[sizeof(g_ev.url) - 1] = '\0';
            g_ev.kind = 2;
        }
    }
}
@end

@interface BloodWindowDelegate : NSObject <NSWindowDelegate>
@end
@implementation BloodWindowDelegate
- (void)windowWillClose:(NSNotification*)notification {
    (void)notification;
    g_should_quit = YES;
}
- (void)windowDidResize:(NSNotification*)notification {
    (void)notification;
    if (g_main_window) {
        NSRect cr = [[g_main_window contentView] bounds];
        uint32_t vw = (uint32_t)(cr.size.width > 100 ? cr.size.width : 100);
        uint32_t vh = (uint32_t)(cr.size.height > TOOLBAR_H + 40 ? cr.size.height - TOOLBAR_H : 40);
        g_ev.kind = 9;
        g_ev.w = vw;
        g_ev.h = vh;
    }
}
@end

static BloodBrowserView* g_browser_view = nil;
static BloodChromeTarget* g_target = nil;
static BloodWindowDelegate* g_wdel = nil;

int32_t blood_shim_init(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        g_target = [[BloodChromeTarget alloc] init];
        g_wdel = [[BloodWindowDelegate alloc] init];
    }
    return 0;
}

BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height) {
    @autoreleasepool {
        NSRect frame = NSMakeRect(100, 100, (CGFloat)width, (CGFloat)(height + TOOLBAR_H));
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
        [g_main_window setDelegate:g_wdel];

        NSView* root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, width, height + TOOLBAR_H)];
        [g_main_window setContentView:root];

        CGFloat barY = height + 7.0;
        NSButton* btnBack = [[NSButton alloc] initWithFrame:NSMakeRect(8, barY, 32, 28)];
        [btnBack setTitle:@"<"]; [btnBack setTarget:g_target]; [btnBack setAction:@selector(onBack:)];
        [btnBack setAutoresizingMask:NSViewMinYMargin];
        [root addSubview:btnBack];

        NSButton* btnFwd = [[NSButton alloc] initWithFrame:NSMakeRect(42, barY, 32, 28)];
        [btnFwd setTitle:@">"]; [btnFwd setTarget:g_target]; [btnFwd setAction:@selector(onForward:)];
        [btnFwd setAutoresizingMask:NSViewMinYMargin];
        [root addSubview:btnFwd];

        NSButton* btnRel = [[NSButton alloc] initWithFrame:NSMakeRect(76, barY, 32, 28)];
        [btnRel setTitle:@"R"]; [btnRel setTarget:g_target]; [btnRel setAction:@selector(onReload:)];
        [btnRel setAutoresizingMask:NSViewMinYMargin];
        [root addSubview:btnRel];

        g_url_field = [[NSTextField alloc] initWithFrame:NSMakeRect(116, barY + 2, width - 210, 24)];
        [g_url_field setStringValue:@"about:home"];
        [g_url_field setTarget:g_target];
        [g_url_field setAction:@selector(onGo:)];
        [g_url_field setAutoresizingMask:NSViewWidthSizable | NSViewMinYMargin];
        [root addSubview:g_url_field];

        NSButton* btnGo = [[NSButton alloc] initWithFrame:NSMakeRect(width - 88, barY, 42, 28)];
        [btnGo setTitle:@"Go"]; [btnGo setTarget:g_target]; [btnGo setAction:@selector(onGo:)];
        [btnGo setAutoresizingMask:NSViewMinXMargin | NSViewMinYMargin];
        [root addSubview:btnGo];

        NSButton* btnTab = [[NSButton alloc] initWithFrame:NSMakeRect(width - 42, barY, 34, 28)];
        [btnTab setTitle:@"+"]; [btnTab setTarget:g_target]; [btnTab setAction:@selector(onNewTab:)];
        [btnTab setAutoresizingMask:NSViewMinXMargin | NSViewMinYMargin];
        [root addSubview:btnTab];

        g_browser_view = [[BloodBrowserView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
        [g_browser_view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        [root addSubview:g_browser_view];

        [g_main_window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        return 1;
    }
}

void blood_window_set_title(BloodWindowHandle win, const uint8_t* title_utf8, size_t len) {
    (void)win;
    @autoreleasepool {
        if (g_main_window && title_utf8 && len > 0) {
            NSString* s = [[NSString alloc] initWithBytes:title_utf8 length:len encoding:NSUTF8StringEncoding];
            if (s) [g_main_window setTitle:s];
        }
    }
}

void blood_window_set_url(BloodWindowHandle win, const uint8_t* url_utf8, size_t len) {
    (void)win;
    @autoreleasepool {
        if (g_url_field && url_utf8 && len > 0) {
            NSString* s = [[NSString alloc] initWithBytes:url_utf8 length:len encoding:NSUTF8StringEncoding];
            if (s) [g_url_field setStringValue:s];
        }
    }
}

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id) {
    (void)win; (void)tab_id;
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

int32_t blood_poll_event(
    uint8_t* out_url_buf, size_t url_cap, size_t* out_url_len,
    float* out_x, float* out_y, uint32_t* out_w, uint32_t* out_h
) {
    @autoreleasepool {
        NSEvent* ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate dateWithTimeIntervalSinceNow:0.016]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev) {
            [NSApp sendEvent:ev];
            [NSApp updateWindows];
        }
        if (g_should_quit) return 1;
        int32_t kind = g_ev.kind;
        if (kind != 0) {
            if (kind == 2 && out_url_buf && out_url_len) {
                size_t len = strlen(g_ev.url);
                if (len > url_cap) len = url_cap;
                memcpy(out_url_buf, g_ev.url, len);
                *out_url_len = len;
            }
            if (out_x) *out_x = g_ev.x;
            if (out_y) *out_y = g_ev.y;
            if (out_w) *out_w = g_ev.w;
            if (out_h) *out_h = g_ev.h;
            g_ev.kind = 0;
        }
        return kind;
    }
}

int32_t blood_http_fetch(const uint8_t* url_utf8, size_t url_len, uint8_t* out_buf, size_t out_cap, size_t* out_len) {
    if (!url_utf8 || url_len == 0 || !out_buf || !out_len) return -1;
    *out_len = 0;
    @autoreleasepool {
        NSString* urlStr = [[NSString alloc] initWithBytes:url_utf8 length:url_len encoding:NSUTF8StringEncoding];
        NSURL* url = urlStr ? [NSURL URLWithString:urlStr] : nil;
        if (!url) return -1;
        __block NSData* resultData = nil;
        __block NSError* resultErr = nil;
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        NSURLSessionDataTask* task = [[NSURLSession sharedSession] dataTaskWithURL:url
            completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
                (void)response;
                resultData = data;
                resultErr = error;
                dispatch_semaphore_signal(sem);
            }];
        [task resume];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC));
        if (resultErr || !resultData) return -1;
        size_t copy_len = (size_t)[resultData length];
        if (copy_len > out_cap) copy_len = out_cap;
        memcpy(out_buf, [resultData bytes], copy_len);
        *out_len = copy_len;
        return 0;
    }
}
