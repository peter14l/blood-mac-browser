# 03 — Thin FFI Shim Design (macOS & Windows)

BloodBrowser keeps **100% of the browser engine** (HTML5, CSS, DOM, Layout, Display List, HTTP/1.1+2, JS VM, Wasm, Tab Coordinator) in pure Blood. Platform-specific OS integration lives behind a tiny C ABI boundary (`shim/mac/` and `shim/win/`), bound in Blood via `package.blood` `ffi` blocks and `extern service`.

---

## 1. Platform Boundary Comparison

| Subsystem | macOS (`shim/mac/blood_mac_shim.m`) | Windows (`shim/win/blood_win_shim.c`) |
| :--- | :--- | :--- |
| **Window & Chrome** | `AppKit` (`NSWindow`, `NSToolbar`, `NSTextField`) | `Win32` (`CreateWindowExW`, `EDIT` URL bar, tabs) |
| **GPU Compositor** | `Metal` (`CAMetalLayer`, `MTLDevice`) | `Direct3D 11` / `DXGI` (`IDXGISwapChain1`) |
| **Text Shaping** | `CoreText` (`CTFontRef`, `CTLineRef`) | `DirectWrite` (`IDWriteFactory`, `IDWriteTextLayout`) |
| **Image Decoding** | `ImageIO` (`CGImageSourceCreateWithData`) | `WIC` (`IWICImagingFactory`) |
| **TLS 1.3 / Sockets** | `Network.framework` (`nw_connection_t`) | `Schannel` / `WinSock2` (or `WinHTTP` stream) |

> **Why this keeps storage `< 100 MB`:** Neither macOS nor Windows needs bundled ICU, Skia, OpenSSL, HarfBuzz, libpng/libjpeg/libwebp, or ANGLE. All of those are provided by the host OS.

---

## 2. Shared C ABI Contract (`shim/blood_shim.h`)

Both `shim/mac/blood_mac_shim.m` and `shim/win/blood_win_shim.c` implement the exact same C ABI header so Blood's `src/platform/ffi.blood` is platform-agnostic:

```c
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef uint64_t BloodWindowHandle;
typedef uint64_t BloodSurfaceHandle;
typedef uint64_t BloodFontHandle;
typedef uint64_t BloodImageHandle;
typedef uint64_t BloodNetStreamHandle;

typedef void (*BloodNavCallback)(uint64_t tab_id, const char* url_utf8, size_t len);
typedef void (*BloodResizeCallback)(uint64_t tab_id, uint32_t w, uint32_t h, float scale);

// Lifecycle & Chrome
int32_t blood_shim_init(BloodNavCallback on_nav, BloodResizeCallback on_resize);
BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t w, uint32_t h);
void blood_run_event_loop(void);
void blood_window_set_title(BloodWindowHandle win, const char* title_utf8);

// GPU Surface & Display List Submission
BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id);
void blood_surface_resize(BloodSurfaceHandle surf, uint32_t w, uint32_t h, float scale);
void blood_surface_present_rgba(BloodSurfaceHandle surf, const uint8_t* rgba, uint32_t w, uint32_t h);
void blood_surface_destroy(BloodSurfaceHandle surf);

// Fonts & Images
BloodFontHandle blood_font_resolve(const char* family_utf8, uint16_t weight, bool italic, float size_px);
void blood_font_measure(BloodFontHandle font, const char* utf8, size_t len, float* out_w, float* out_h);
BloodImageHandle blood_image_decode(const uint8_t* bytes, size_t len, uint32_t* out_w, uint32_t* out_h);
void blood_image_release(BloodImageHandle img);

// TLS / Network Stream
BloodNetStreamHandle blood_net_open(const char* host_utf8, uint16_t port, bool use_tls);
int32_t blood_net_write(BloodNetStreamHandle s, const uint8_t* data, size_t len);
int32_t blood_net_read(BloodNetStreamHandle s, uint8_t* buf, size_t cap);
void blood_net_close(BloodNetStreamHandle s);
```

---

## 3. Memory Ownership Across the FFI Boundary

1. **Blood -> C:** Strings (`Str`) and byte slices (`Slice<u8>`) are passed as `(ptr, len)` pairs or null-terminated stack/arena buffers. The C shim **never** retains pointers past the return of a synchronous call.
2. **C -> Blood:** Callbacks (`on_nav`, `on_resize`) copy/intern UTF-8 strings into Blood's coordinator queue immediately on invocation.
3. **Opaque Handles:** OS objects (`NSWindow*`, `HWND`, `CTFontRef`, `nw_connection_t`) live inside a generational handle table in the shim so Blood only ever holds `u64` IDs—preventing dangling pointer bugs.
