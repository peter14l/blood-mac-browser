#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#include <string.h>
#include "../blood_shim.h"

#define TOOLBAR_H 46.0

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
static CGContextRef g_ctx = NULL;
static uint32_t g_ctx_w = 0;
static uint32_t g_ctx_h = 0;

@interface BloodBrowserView : NSView
@end

@implementation BloodBrowserView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (void)mouseDown:(NSEvent*)event {
    [[self window] makeFirstResponder:self];
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    g_ev.kind = 7;
    g_ev.x = (float)p.x;
    g_ev.y = (float)p.y;
}
- (void)scrollWheel:(NSEvent*)event {
    g_ev.kind = 8;
    g_ev.y = (float)(-[event scrollingDeltaY]);
}
- (void)keyDown:(NSEvent*)event {
    NSEventModifierFlags mods = [event modifierFlags];
    NSString* chars = [event charactersIgnoringModifiers];
    if ((mods & NSEventModifierFlagCommand) && chars && [chars length] > 0) {
        unichar c = [chars characterAtIndex:0];
        if (c == 'l' || c == 'L') { [[self window] makeFirstResponder:g_url_field]; return; }
        if (c == 't' || c == 'T') { g_ev.kind = 6; return; }
        if (c == 'r' || c == 'R') { g_ev.kind = 5; return; }
    }
    if ([event keyCode] == 125) { g_ev.kind = 8; g_ev.y = 60.0f; return; }
    if ([event keyCode] == 126) { g_ev.kind = 8; g_ev.y = -60.0f; return; }
    if ([event keyCode] == 51) { g_ev.kind = 11; g_ev.w = 1; return; }
    if ([event keyCode] == 36 || [event keyCode] == 76) { g_ev.kind = 11; g_ev.w = 2; return; }
    if (chars && [chars length] > 0) {
        unichar ch = [chars characterAtIndex:0];
        if (ch >= 32 && ch < 127) {
            g_ev.kind = 10;
            g_ev.w = (uint32_t)ch;
        }
    }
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
- (void)windowWillClose:(NSNotification*)notification { (void)notification; g_should_quit = YES; }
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
        [root setWantsLayer:YES];
        [root.layer setBackgroundColor:[[NSColor colorWithRed:0.95 green:0.96 blue:0.97 alpha:1.0] CGColor]];
        [g_main_window setContentView:root];

        CGFloat barY = height + 9.0;
        NSButton* btnBack = [[NSButton alloc] initWithFrame:NSMakeRect(10, barY, 30, 28)];
        [btnBack setBezelStyle:NSBezelStyleRounded];
        [btnBack setTitle:@"<"]; [btnBack setTarget:g_target]; [btnBack setAction:@selector(onBack:)];
        [btnBack setAutoresizingMask:NSViewMinYMargin];
        [root addSubview:btnBack];

        NSButton* btnFwd = [[NSButton alloc] initWithFrame:NSMakeRect(42, barY, 30, 28)];
        [btnFwd setBezelStyle:NSBezelStyleRounded];
        [btnFwd setTitle:@">"]; [btnFwd setTarget:g_target]; [btnFwd setAction:@selector(onForward:)];
        [btnFwd setAutoresizingMask:NSViewMinYMargin];
        [root addSubview:btnFwd];

        NSButton* btnRel = [[NSButton alloc] initWithFrame:NSMakeRect(74, barY, 30, 28)];
        [btnRel setBezelStyle:NSBezelStyleRounded];
        [btnRel setTitle:@"R"]; [btnRel setTarget:g_target]; [btnRel setAction:@selector(onReload:)];
        [btnRel setAutoresizingMask:NSViewMinYMargin];
        [root addSubview:btnRel];

        g_url_field = [[NSTextField alloc] initWithFrame:NSMakeRect(112, barY + 2, width - 208, 24)];
        [g_url_field setFont:[NSFont systemFontOfSize:13]];
        [g_url_field setStringValue:@"about:home"];
        [g_url_field setTarget:g_target];
        [g_url_field setAction:@selector(onGo:)];
        [g_url_field setAutoresizingMask:NSViewWidthSizable | NSViewMinYMargin];
        [root addSubview:g_url_field];

        NSButton* btnGo = [[NSButton alloc] initWithFrame:NSMakeRect(width - 90, barY, 44, 28)];
        [btnGo setBezelStyle:NSBezelStyleRounded];
        [btnGo setTitle:@"Go"]; [btnGo setTarget:g_target]; [btnGo setAction:@selector(onGo:)];
        [btnGo setAutoresizingMask:NSViewMinXMargin | NSViewMinYMargin];
        [root addSubview:btnGo];

        NSButton* btnTab = [[NSButton alloc] initWithFrame:NSMakeRect(width - 42, barY, 32, 28)];
        [btnTab setBezelStyle:NSBezelStyleRounded];
        [btnTab setTitle:@"+"]; [btnTab setTarget:g_target]; [btnTab setAction:@selector(onNewTab:)];
        [btnTab setAutoresizingMask:NSViewMinXMargin | NSViewMinYMargin];
        [root addSubview:btnTab];

        g_browser_view = [[BloodBrowserView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
        [g_browser_view setWantsLayer:YES];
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

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id) { (void)win; (void)tab_id; return 1; }
void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale) { (void)surf; (void)width; (void)height; (void)scale; }
void blood_surface_destroy(BloodSurfaceHandle surf) { (void)surf; if (g_ctx) { CGContextRelease(g_ctx); g_ctx = NULL; } }

void blood_canvas_begin(BloodSurfaceHandle surf, uint32_t width, uint32_t height, uint8_t r, uint8_t g, uint8_t b) {
    (void)surf;
    if (width == 0 || height == 0) return;
    if (g_ctx && (g_ctx_w != width || g_ctx_h != height)) {
        CGContextRelease(g_ctx);
        g_ctx = NULL;
    }
    if (!g_ctx) {
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        g_ctx = CGBitmapContextCreate(NULL, width, height, 8, width * 4, cs, kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(cs);
        g_ctx_w = width;
        g_ctx_h = height;
    }
    if (!g_ctx) return;
    CGContextSaveGState(g_ctx);
    CGContextTranslateCTM(g_ctx, 0, (CGFloat)height);
    CGContextScaleCTM(g_ctx, 1.0, -1.0);
    CGContextSetRGBFillColor(g_ctx, r / 255.0, g / 255.0, b / 255.0, 1.0);
    CGContextFillRect(g_ctx, CGRectMake(0, 0, width, height));
}

void blood_canvas_fill_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float radius) {
    (void)surf;
    if (!g_ctx || w <= 0 || h <= 0 || a == 0) return;
    CGContextSetRGBFillColor(g_ctx, r / 255.0, g / 255.0, b / 255.0, a / 255.0);
    CGRect rect = CGRectMake(x, y, w, h);
    if (radius > 0.5f) {
        CGPathRef path = CGPathCreateWithRoundedRect(rect, radius, radius, NULL);
        CGContextAddPath(g_ctx, path);
        CGContextFillPath(g_ctx);
        CGPathRelease(path);
    } else {
        CGContextFillRect(g_ctx, rect);
    }
}

void blood_canvas_stroke_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float line_w, float radius) {
    (void)surf;
    if (!g_ctx || w <= 0 || h <= 0 || a == 0) return;
    CGContextSetRGBStrokeColor(g_ctx, r / 255.0, g / 255.0, b / 255.0, a / 255.0);
    CGContextSetLineWidth(g_ctx, line_w);
    CGRect rect = CGRectMake(x, y, w, h);
    if (radius > 0.5f) {
        CGPathRef path = CGPathCreateWithRoundedRect(rect, radius, radius, NULL);
        CGContextAddPath(g_ctx, path);
        CGContextStrokePath(g_ctx);
        CGPathRelease(path);
    } else {
        CGContextStrokeRect(g_ctx, rect);
    }
}

void blood_canvas_measure_text(const uint8_t* utf8, size_t len, float font_size, bool bold, float max_w, float* out_w, float* out_h) {
    if (!utf8 || len == 0) { if (out_w) *out_w = 0; if (out_h) *out_h = font_size * 1.3f; return; }
    @autoreleasepool {
        NSString* str = [[NSString alloc] initWithBytes:utf8 length:len encoding:NSUTF8StringEncoding];
        if (!str) { if (out_w) *out_w = 0; if (out_h) *out_h = font_size * 1.3f; return; }
        NSFont* font = bold ? [NSFont boldSystemFontOfSize:font_size] : [NSFont systemFontOfSize:font_size];
        NSDictionary* attrs = @{ NSFontAttributeName: font };
        CGRect bounds = [str boundingRectWithSize:CGSizeMake(max_w > 10 ? max_w : 10000, 10000)
                                          options:NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading
                                       attributes:attrs];
        if (out_w) *out_w = (float)ceil(bounds.size.width);
        if (out_h) *out_h = (float)ceil(bounds.size.height > font_size * 1.3f ? bounds.size.height : font_size * 1.3f);
    }
}

void blood_canvas_draw_text(BloodSurfaceHandle surf, float x, float y, float w, float h, const uint8_t* utf8, size_t len, float font_size, bool bold, bool underline, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    (void)surf;
    if (!g_ctx || !utf8 || len == 0) return;
    @autoreleasepool {
        NSString* str = [[NSString alloc] initWithBytes:utf8 length:len encoding:NSUTF8StringEncoding];
        if (!str) return;
        NSFont* font = bold ? [NSFont boldSystemFontOfSize:font_size] : [NSFont systemFontOfSize:font_size];
        NSColor* color = [NSColor colorWithRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:a/255.0];
        NSMutableDictionary* attrs = [NSMutableDictionary dictionaryWithDictionary:@{
            NSFontAttributeName: font,
            NSForegroundColorAttributeName: color
        }];
        if (underline) {
            attrs[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
        }
        NSGraphicsContext* prev = [NSGraphicsContext currentContext];
        NSGraphicsContext* nsgc = [NSGraphicsContext graphicsContextWithCGContext:g_ctx flipped:YES];
        [NSGraphicsContext setCurrentContext:nsgc];
        [str drawInRect:NSMakeRect(x, y, w > 10 ? w : 10000, h > 10 ? h : 10000) withAttributes:attrs];
        [NSGraphicsContext setCurrentContext:prev];
    }
}

void blood_canvas_draw_image(BloodSurfaceHandle surf, float x, float y, float w, float h, const uint8_t* img_bytes, size_t img_len) {
    (void)surf;
    if (!g_ctx || !img_bytes || img_len == 0) return;
    @autoreleasepool {
        NSData* data = [NSData dataWithBytesNoCopy:(void*)img_bytes length:img_len freeWhenDone:NO];
        CGImageSourceRef src = CGImageSourceCreateWithData((__bridge CFDataRef)data, NULL);
        if (!src) return;
        CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
        CFRelease(src);
        if (!img) return;
        CGContextSaveGState(g_ctx);
        CGContextTranslateCTM(g_ctx, x, y + h);
        CGContextScaleCTM(g_ctx, 1.0, -1.0);
        CGContextDrawImage(g_ctx, CGRectMake(0, 0, w, h), img);
        CGContextRestoreGState(g_ctx);
        CGImageRelease(img);
    }
}

void blood_canvas_end(BloodSurfaceHandle surf) {
    (void)surf;
    if (!g_ctx || !g_browser_view || !g_browser_view.layer) return;
    CGContextRestoreGState(g_ctx);
    CGImageRef img = CGBitmapContextCreateImage(g_ctx);
    if (img) {
        g_browser_view.layer.contents = (__bridge id)img;
        CGImageRelease(img);
    }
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
