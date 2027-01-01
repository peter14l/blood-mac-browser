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
// 5 = Reload, 6 = NewTab, 7 = Click, 8 = Scroll, 9 = Resize
int32_t blood_shim_init(void);
BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height);
void blood_window_set_title(BloodWindowHandle win, const uint8_t* title_utf8, size_t len);
void blood_window_set_url(BloodWindowHandle win, const uint8_t* url_utf8, size_t len);

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id);
void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale);
void blood_surface_present_rgba(BloodSurfaceHandle surf, const uint8_t* rgba, size_t byte_len, uint32_t width, uint32_t height);
void blood_surface_destroy(BloodSurfaceHandle surf);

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
