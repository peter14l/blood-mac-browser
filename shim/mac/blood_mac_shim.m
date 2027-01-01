#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#include <string.h>
#include "../blood_shim.h"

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
- (void)rightMouseDown:(NSEvent*)event {
    NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
    g_ev.kind = 12;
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
    NSString* rawChars = [event characters];
    if (rawChars && [rawChars length] > 0) {
        unichar ch = [rawChars characterAtIndex:0];
        if (ch >= 32 && ch < 127) { g_ev.kind = 10; g_ev.w = (uint32_t)ch; }
    }
}
@end

@interface BloodChromeTarget : NSObject
@end
@implementation BloodChromeTarget
- (void)onUrlSubmit:(id)sender {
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

@interface BloodMenuHelper : NSObject
@property (nonatomic, assign) int32_t chosen;
@end
@implementation BloodMenuHelper
- (void)pick:(NSMenuItem*)item { _chosen = (int32_t)[item tag]; }
@end

@interface BloodWindowDelegate : NSObject <NSWindowDelegate>
@end
@implementation BloodWindowDelegate
- (void)windowWillClose:(NSNotification*)notification { (void)notification; g_should_quit = YES; }
- (void)windowDidResize:(NSNotification*)notification {
    (void)notification;
    if (g_main_window) {
        NSRect cr = [[g_main_window contentView] bounds];
        g_ev.kind = 9;
        g_ev.w = (uint32_t)(cr.size.width > 100 ? cr.size.width : 100);
        g_ev.h = (uint32_t)(cr.size.height > 100 ? cr.size.height : 100);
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
        [g_main_window setDelegate:g_wdel];

        g_browser_view = [[BloodBrowserView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
        [g_browser_view setWantsLayer:YES];
        [g_browser_view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        [g_main_window setContentView:g_browser_view];

        g_url_field = [[NSTextField alloc] initWithFrame:NSMakeRect(190, 46, width - 310, 22)];
        [g_url_field setBordered:NO];
        [g_url_field setDrawsBackground:YES];
        [g_url_field setBackgroundColor:[NSColor colorWithRed:0.945 green:0.961 blue:0.976 alpha:1.0]];
        [g_url_field setFocusRingType:NSFocusRingTypeNone];
        [g_url_field setFont:[NSFont systemFontOfSize:13]];
        [g_url_field setStringValue:@"about:home"];
        [g_url_field setTarget:g_target];
        [g_url_field setAction:@selector(onUrlSubmit:)];
        [g_browser_view addSubview:g_url_field];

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

void blood_omnibox_set_rect(BloodWindowHandle win, int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)win;
    @autoreleasepool {
        if (g_url_field && w > 20 && h > 10) {
            [g_url_field setFrame:NSMakeRect(x, y, w, h)];
        }
    }
}

void blood_omnibox_set_theme(BloodWindowHandle win, bool dark) {
    (void)win;
    @autoreleasepool {
        if (!g_url_field) return;
        if (dark) {
            [g_url_field setBackgroundColor:[NSColor colorWithRed:0.118 green:0.161 blue:0.231 alpha:1.0]];
            [g_url_field setTextColor:[NSColor colorWithRed:0.945 green:0.961 blue:0.976 alpha:1.0]];
        } else {
            [g_url_field setBackgroundColor:[NSColor colorWithRed:0.945 green:0.961 blue:0.976 alpha:1.0]];
            [g_url_field setTextColor:[NSColor colorWithRed:0.059 green:0.090 blue:0.165 alpha:1.0]];
        }
    }
}

void blood_omnibox_focus(BloodWindowHandle win) {
    (void)win;
    @autoreleasepool {
        if (g_main_window && g_url_field) {
            [g_main_window makeFirstResponder:g_url_field];
        }
    }
}

void blood_copy_to_clipboard(const uint8_t* utf8, size_t len) {
    if (!utf8 || len == 0) return;
    @autoreleasepool {
        NSString* s = [[NSString alloc] initWithBytes:utf8 length:len encoding:NSUTF8StringEncoding];
        if (s) {
            NSPasteboard* pb = [NSPasteboard generalPasteboard];
            [pb clearContents];
            [pb setString:s forType:NSPasteboardTypeString];
        }
    }
}

int32_t blood_show_context_menu(BloodWindowHandle win, float x, float y, bool has_link, bool can_back, bool can_fwd) {
    (void)win;
    if (!g_browser_view) return 0;
    @autoreleasepool {
        BloodMenuHelper* helper = [[BloodMenuHelper alloc] init];
        helper.chosen = 0;
        NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Context"];
        [menu setAutoenablesItems:NO];

        NSMenuItem* mBack = [[NSMenuItem alloc] initWithTitle:@"Back" action:@selector(pick:) keyEquivalent:@""];
        [mBack setTag:1]; [mBack setTarget:helper]; [mBack setEnabled:can_back]; [menu addItem:mBack];

        NSMenuItem* mFwd = [[NSMenuItem alloc] initWithTitle:@"Forward" action:@selector(pick:) keyEquivalent:@""];
        [mFwd setTag:2]; [mFwd setTarget:helper]; [mFwd setEnabled:can_fwd]; [menu addItem:mFwd];

        NSMenuItem* mRel = [[NSMenuItem alloc] initWithTitle:@"Reload" action:@selector(pick:) keyEquivalent:@""];
        [mRel setTag:3]; [mRel setTarget:helper]; [menu addItem:mRel];
        [menu addItem:[NSMenuItem separatorItem]];

        if (has_link) {
            NSMenuItem* mTab = [[NSMenuItem alloc] initWithTitle:@"Open Link in New Tab" action:@selector(pick:) keyEquivalent:@""];
            [mTab setTag:4]; [mTab setTarget:helper]; [menu addItem:mTab];

            NSMenuItem* mCopy = [[NSMenuItem alloc] initWithTitle:@"Copy Link Address" action:@selector(pick:) keyEquivalent:@""];
            [mCopy setTag:5]; [mCopy setTarget:helper]; [menu addItem:mCopy];
            [menu addItem:[NSMenuItem separatorItem]];
        }
        NSMenuItem* mSrc = [[NSMenuItem alloc] initWithTitle:@"View Page Source" action:@selector(pick:) keyEquivalent:@""];
        [mSrc setTag:6]; [mSrc setTarget:helper]; [menu addItem:mSrc];

        NSMenuItem* mSet = [[NSMenuItem alloc] initWithTitle:@"Settings" action:@selector(pick:) keyEquivalent:@""];
        [mSet setTag:7]; [mSet setTarget:helper]; [menu addItem:mSet];

        [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(x, y) inView:g_browser_view];
        return helper.chosen;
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

void blood_canvas_draw_icon(BloodSurfaceHandle surf, int32_t kind, float x, float y, float size, uint8_t r, uint8_t g, uint8_t b) {
    (void)surf;
    if (!g_ctx) return;
    CGContextSetRGBStrokeColor(g_ctx, r / 255.0, g / 255.0, b / 255.0, 1.0);
    CGContextSetRGBFillColor(g_ctx, r / 255.0, g / 255.0, b / 255.0, 1.0);
    CGContextSetLineWidth(g_ctx, 1.8);
    CGContextSetLineCap(g_ctx, kCGLineCapRound);
    CGContextSetLineJoin(g_ctx, kCGLineJoinRound);
    CGFloat cx = x + size * 0.5;
    CGFloat cy = y + size * 0.5;
    CGFloat rad = size * 0.32;

    if (kind == 0) {
        CGContextMoveToPoint(g_ctx, cx + rad * 0.4, cy - rad);
        CGContextAddLineToPoint(g_ctx, cx - rad * 0.6, cy);
        CGContextAddLineToPoint(g_ctx, cx + rad * 0.4, cy + rad);
        CGContextMoveToPoint(g_ctx, cx - rad * 0.6, cy);
        CGContextAddLineToPoint(g_ctx, cx + rad, cy);
        CGContextStrokePath(g_ctx);
    } else if (kind == 1) {
        CGContextMoveToPoint(g_ctx, cx - rad * 0.4, cy - rad);
        CGContextAddLineToPoint(g_ctx, cx + rad * 0.6, cy);
        CGContextAddLineToPoint(g_ctx, cx - rad * 0.4, cy + rad);
        CGContextMoveToPoint(g_ctx, cx + rad * 0.6, cy);
        CGContextAddLineToPoint(g_ctx, cx - rad, cy);
        CGContextStrokePath(g_ctx);
    } else if (kind == 2) {
        CGContextAddArc(g_ctx, cx, cy, rad, 0.3, 5.4, 0);
        CGContextStrokePath(g_ctx);
    } else if (kind == 3) {
        CGContextMoveToPoint(g_ctx, cx - rad, cy);
        CGContextAddLineToPoint(g_ctx, cx, cy - rad);
        CGContextAddLineToPoint(g_ctx, cx + rad, cy);
        CGContextStrokePath(g_ctx);
        CGContextStrokeRect(g_ctx, CGRectMake(cx - rad * 0.65, cy, rad * 1.3, rad * 0.9));
    } else if (kind == 4) {
        CGContextStrokeRect(g_ctx, CGRectMake(cx - rad * 0.7, cy - 1, rad * 1.4, rad));
        CGContextAddArc(g_ctx, cx, cy - 1, rad * 0.45, M_PI, 0, 0);
        CGContextStrokePath(g_ctx);
    } else if (kind == 5 || kind == 6) {
        CGContextMoveToPoint(g_ctx, cx, cy - rad);
        CGContextAddLineToPoint(g_ctx, cx + rad * 0.7, cy + rad);
        CGContextAddLineToPoint(g_ctx, cx - rad, cy - rad * 0.2);
        CGContextAddLineToPoint(g_ctx, cx + rad, cy - rad * 0.2);
        CGContextAddLineToPoint(g_ctx, cx - rad * 0.7, cy + rad);
        CGContextClosePath(g_ctx);
        if (kind == 6) CGContextFillPath(g_ctx); else CGContextStrokePath(g_ctx);
    } else if (kind == 7) {
        CGContextStrokeEllipseInRect(g_ctx, CGRectMake(cx - rad * 0.75, cy - rad * 0.75, rad * 1.5, rad * 1.5));
        CGContextStrokeEllipseInRect(g_ctx, CGRectMake(cx - 2, cy - 2, 4, 4));
    } else if (kind == 8) {
        CGContextMoveToPoint(g_ctx, cx - rad, cy); CGContextAddLineToPoint(g_ctx, cx + rad, cy);
        CGContextMoveToPoint(g_ctx, cx, cy - rad); CGContextAddLineToPoint(g_ctx, cx, cy + rad);
        CGContextStrokePath(g_ctx);
    } else if (kind == 9) {
        CGContextMoveToPoint(g_ctx, cx - rad * 0.7, cy - rad * 0.7); CGContextAddLineToPoint(g_ctx, cx + rad * 0.7, cy + rad * 0.7);
        CGContextMoveToPoint(g_ctx, cx + rad * 0.7, cy - rad * 0.7); CGContextAddLineToPoint(g_ctx, cx - rad * 0.7, cy + rad * 0.7);
        CGContextStrokePath(g_ctx);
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
        if (underline) attrs[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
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
