#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "../blood_shim.h"

static HWND g_hwnd = NULL;
static uint8_t* g_fb = NULL;
static uint32_t g_fb_w = 0;
static uint32_t g_fb_h = 0;

static void blit_framebuffer(HDC hdc) {
    if (!g_fb || g_fb_w == 0 || g_fb_h == 0) return;
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)g_fb_w;
    bmi.bmiHeader.biHeight = -(LONG)g_fb_h; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    StretchDIBits(
        hdc,
        0, 0, (int)g_fb_w, (int)g_fb_h,
        0, 0, (int)g_fb_w, (int)g_fb_h,
        g_fb, &bmi, DIB_RGB_COLORS, SRCCOPY
    );
}

static LRESULT CALLBACK blood_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            blit_framebuffer(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            if (g_fb) { free(g_fb); g_fb = NULL; }
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
}

int32_t blood_shim_init(void) {
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = blood_wnd_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"BloodBrowserWindow";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassExW(&wc);
    return 0;
}

BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height) {
    wchar_t wtitle[256] = L"BloodBrowser";
    if (title_utf8) {
        MultiByteToWideChar(CP_UTF8, 0, title_utf8, -1, wtitle, 256);
    }
    g_hwnd = CreateWindowExW(
        0,
        L"BloodBrowserWindow",
        wtitle,
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        (int)width, (int)height,
        NULL, NULL, GetModuleHandleW(NULL), NULL
    );
    return g_hwnd ? 1 : 0;
}

void blood_window_set_title(BloodWindowHandle win, const char* title_utf8) {
    (void)win;
    if (g_hwnd && title_utf8) {
        wchar_t wtitle[256];
        MultiByteToWideChar(CP_UTF8, 0, title_utf8, -1, wtitle, 256);
        SetWindowTextW(g_hwnd, wtitle);
    }
}

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id) {
    (void)win;
    (void)tab_id;
    return 1;
}

void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale) {
    (void)surf;
    (void)width;
    (void)height;
    (void)scale;
}

void blood_surface_present_rgba(BloodSurfaceHandle surf, const uint8_t* rgba, size_t byte_len, uint32_t width, uint32_t height) {
    (void)surf;
    if (!rgba || width == 0 || height == 0 || byte_len < (size_t)width * (size_t)height * 4) return;
    size_t sz = (size_t)width * (size_t)height * 4;
    uint8_t* bgra = (uint8_t*)malloc(sz);
    if (!bgra) return;
    // Convert RGBA -> BGRA for Windows GDI DIB
    for (size_t i = 0; i < sz; i += 4) {
        bgra[i]     = rgba[i + 2];
        bgra[i + 1] = rgba[i + 1];
        bgra[i + 2] = rgba[i];
        bgra[i + 3] = rgba[i + 3];
    }
    if (g_fb) free(g_fb);
    g_fb = bgra;
    g_fb_w = width;
    g_fb_h = height;
    if (g_hwnd) {
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

void blood_surface_destroy(BloodSurfaceHandle surf) {
    (void)surf;
}

void blood_run_event_loop(void) {
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}
