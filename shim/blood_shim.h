#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t BloodWindowHandle;
typedef uint64_t BloodSurfaceHandle;

// Event kinds returned by blood_poll_event:
// 0 = None, 1 = Quit, 2 = Navigate, 3 = Back, 4 = Forward,
// 5 = Reload, 6 = NewTab, 7 = Click(x,y), 8 = Scroll(y), 9 = Resize(w,h),
// 10 = KeyChar(u32 codepoint in w), 11 = KeySpecial(1=Backspace, 2=Enter),
// 12 = RightClick(x,y)
int32_t blood_shim_init(void);
BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height);
void blood_window_set_title(BloodWindowHandle win, const uint8_t* title_utf8, size_t len);
void blood_window_set_url(BloodWindowHandle win, const uint8_t* url_utf8, size_t len);
void blood_omnibox_set_rect(BloodWindowHandle win, int32_t x, int32_t y, int32_t w, int32_t h);
void blood_omnibox_set_theme(BloodWindowHandle win, bool dark);
void blood_omnibox_focus(BloodWindowHandle win);
void blood_copy_to_clipboard(const uint8_t* utf8, size_t len);

// Context menu actions: 0=Cancel, 1=Back, 2=Forward, 3=Reload, 4=OpenLinkNewTab, 5=CopyLink, 6=ViewSource, 7=Settings
int32_t blood_show_context_menu(BloodWindowHandle win, float x, float y, bool has_link, bool can_back, bool can_fwd);

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id);
void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale);
void blood_surface_destroy(BloodSurfaceHandle surf);

void blood_canvas_begin(BloodSurfaceHandle surf, uint32_t width, uint32_t height, uint8_t r, uint8_t g, uint8_t b);
void blood_canvas_fill_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float radius);
void blood_canvas_stroke_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float line_w, float radius);
// Icon kinds: 0=Back, 1=Forward, 2=Reload, 3=Home, 4=Lock, 5=Star, 6=StarFilled, 7=Gear, 8=Plus, 9=Close
void blood_canvas_draw_icon(BloodSurfaceHandle surf, int32_t kind, float x, float y, float size, uint8_t r, uint8_t g, uint8_t b);
void blood_canvas_measure_text(const uint8_t* utf8, size_t len, float font_size, bool bold, float max_w, float* out_w, float* out_h);
void blood_canvas_draw_text(BloodSurfaceHandle surf, float x, float y, float w, float h, const uint8_t* utf8, size_t len, float font_size, bool bold, bool underline, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void blood_canvas_draw_image(BloodSurfaceHandle surf, float x, float y, float w, float h, const uint8_t* img_bytes, size_t img_len);
void blood_canvas_end(BloodSurfaceHandle surf);

int32_t blood_poll_event(
    uint8_t* out_url_buf, size_t url_cap, size_t* out_url_len,
    float* out_x, float* out_y, uint32_t* out_w, uint32_t* out_h
);

int32_t blood_http_fetch(
    const uint8_t* url_utf8, size_t url_len,
    uint8_t* out_buf, size_t out_cap, size_t* out_len,
    uint8_t* out_final_url, size_t final_url_cap, size_t* out_final_url_len
);

// W3C WebDriver HTTP server
int32_t blood_wd_start(uint16_t port);
int32_t blood_wd_poll(uint8_t* out_buf, size_t cap, size_t* out_len);
void blood_wd_reply(int32_t status, const uint8_t* json_utf8, size_t len);

#ifdef __cplusplus
}
#endif
