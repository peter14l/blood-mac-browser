#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t BloodWindowHandle;
typedef uint64_t BloodSurfaceHandle;

int32_t blood_shim_init(void);
BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height);
void blood_window_set_title(BloodWindowHandle win, const char* title_utf8);
BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id);
void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale);
void blood_surface_present_rgba(BloodSurfaceHandle surf, const uint8_t* rgba, size_t byte_len, uint32_t width, uint32_t height);
void blood_surface_destroy(BloodSurfaceHandle surf);
void blood_run_event_loop(void);

#ifdef __cplusplus
}
#endif
