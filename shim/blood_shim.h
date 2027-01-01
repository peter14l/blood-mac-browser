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
// 10 = KeyChar(u32 codepoint in w), 11 = KeySpecial(1=Backspace, 2=Enter)
int32_t blood_shim_init(void);
BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height);
void blood_window_set_title(BloodWindowHandle win, const uint8_t* title_utf8, size_t len);
void blood_window_set_url(BloodWindowHandle win, const uint8_t* url_utf8, size_t len);

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id);
void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale);
void blood_surface_destroy(BloodSurfaceHandle surf);

// Native OS 2D Canvas Primitives (ClearType/CoreText + WIC/ImageIO)
void blood_canvas_begin(BloodSurfaceHandle surf, uint32_t width, uint32_t height, uint8_t r, uint8_t g, uint8_t b);
void blood_canvas_fill_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float radius);
void blood_canvas_stroke_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float line_w, float radius);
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
    uint8_t* out_buf, size_t out_cap, size_t* out_len
);

#ifdef __cplusplus
}
#endif
