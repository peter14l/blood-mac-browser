#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../blood_shim.h"

static HWND g_hwnd = NULL;

static LRESULT CALLBACK blood_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
        case WM_DESTROY:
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
