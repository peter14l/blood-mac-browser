#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <winhttp.h>
#include <stdlib.h>
#include <string.h>
#include "../blood_shim.h"

#define TOOLBAR_H 40
#define ID_BTN_BACK 101
#define ID_BTN_FWD  102
#define ID_BTN_REL  103
#define ID_EDIT_URL 104
#define ID_BTN_GO   105
#define ID_BTN_TAB  106

typedef struct {
    int32_t kind;
    char url[2048];
    float x;
    float y;
    uint32_t w;
    uint32_t h;
} PendingEvent;

static PendingEvent g_ev = {0};
static HWND g_hwnd = NULL;
static HWND g_edit_url = NULL;
static HWND g_btn_go = NULL;
static HWND g_btn_tab = NULL;
static uint8_t* g_fb = NULL;
static uint32_t g_fb_w = 0;
static uint32_t g_fb_h = 0;
static BOOL g_should_quit = FALSE;

static void blit_framebuffer(HDC hdc) {
    if (!g_fb || g_fb_w == 0 || g_fb_h == 0) return;
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)g_fb_w;
    bmi.bmiHeader.biHeight = -(LONG)g_fb_h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    StretchDIBits(
        hdc,
        0, TOOLBAR_H, (int)g_fb_w, (int)g_fb_h,
        0, 0, (int)g_fb_w, (int)g_fb_h,
        g_fb, &bmi, DIB_RGB_COLORS, SRCCOPY
    );
}

static LRESULT CALLBACK blood_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wparam);
            if (id == ID_BTN_BACK) { g_ev.kind = 3; return 0; }
            if (id == ID_BTN_FWD)  { g_ev.kind = 4; return 0; }
            if (id == ID_BTN_REL)  { g_ev.kind = 5; return 0; }
            if (id == ID_BTN_TAB)  { g_ev.kind = 6; return 0; }
            if (id == ID_BTN_GO) {
                wchar_t wbuf[2048];
                GetWindowTextW(g_edit_url, wbuf, 2048);
                WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, g_ev.url, sizeof(g_ev.url), NULL, NULL);
                g_ev.kind = 2;
                return 0;
            }
            break;
        }
        case WM_LBUTTONDOWN: {
            int px = GET_X_LPARAM(lparam);
            int py = GET_Y_LPARAM(lparam);
            if (py >= TOOLBAR_H) {
                g_ev.kind = 7;
                g_ev.x = (float)px;
                g_ev.y = (float)(py - TOOLBAR_H);
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wparam);
            g_ev.kind = 8;
            g_ev.y = (float)(-delta / 3);
            return 0;
        }
        case WM_SIZE: {
            uint32_t nw = LOWORD(lparam);
            uint32_t nh = HIWORD(lparam);
            if (g_edit_url && nw > 220) {
                MoveWindow(g_edit_url, 116, 8, (int)nw - 214, 24, TRUE);
                MoveWindow(g_btn_go, (int)nw - 92, 6, 42, 28, TRUE);
                MoveWindow(g_btn_tab, (int)nw - 44, 6, 36, 28, TRUE);
            }
            if (nw > 40 && nh > TOOLBAR_H + 20) {
                g_ev.kind = 9;
                g_ev.w = nw;
                g_ev.h = nh - TOOLBAR_H;
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            blit_framebuffer(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            if (g_fb) { free(g_fb); g_fb = NULL; }
            g_should_quit = TRUE;
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

int32_t blood_shim_init(void) {
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = blood_wnd_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"BloodBrowserWindow";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);
    return 0;
}

BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height) {
    wchar_t wtitle[256] = L"BloodBrowser";
    if (title_utf8) {
        MultiByteToWideChar(CP_UTF8, 0, title_utf8, -1, wtitle, 256);
    }
    HINSTANCE hInst = GetModuleHandleW(NULL);
    g_hwnd = CreateWindowExW(
        0, L"BloodBrowserWindow", wtitle,
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        (int)width, (int)(height + TOOLBAR_H + 38),
        NULL, NULL, hInst, NULL
    );
    if (g_hwnd) {
        CreateWindowW(L"BUTTON", L"<", WS_CHILD | WS_VISIBLE, 8, 6, 32, 28, g_hwnd, (HMENU)ID_BTN_BACK, hInst, NULL);
        CreateWindowW(L"BUTTON", L">", WS_CHILD | WS_VISIBLE, 42, 6, 32, 28, g_hwnd, (HMENU)ID_BTN_FWD, hInst, NULL);
        CreateWindowW(L"BUTTON", L"R", WS_CHILD | WS_VISIBLE, 76, 6, 32, 28, g_hwnd, (HMENU)ID_BTN_REL, hInst, NULL);
        g_edit_url = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"about:home",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 116, 8, (int)width - 214, 24, g_hwnd, (HMENU)ID_EDIT_URL, hInst, NULL);
        g_btn_go = CreateWindowW(L"BUTTON", L"Go", WS_CHILD | WS_VISIBLE, (int)width - 92, 6, 42, 28, g_hwnd, (HMENU)ID_BTN_GO, hInst, NULL);
        g_btn_tab = CreateWindowW(L"BUTTON", L"+", WS_CHILD | WS_VISIBLE, (int)width - 44, 6, 36, 28, g_hwnd, (HMENU)ID_BTN_TAB, hInst, NULL);
    }
    return g_hwnd ? 1 : 0;
}

void blood_window_set_title(BloodWindowHandle win, const uint8_t* title_utf8, size_t len) {
    (void)win;
    if (g_hwnd && title_utf8 && len > 0) {
        wchar_t wtitle[256];
        int n = MultiByteToWideChar(CP_UTF8, 0, (const char*)title_utf8, (int)len, wtitle, 255);
        wtitle[n > 0 ? n : 0] = L'\0';
        SetWindowTextW(g_hwnd, wtitle);
    }
}

void blood_window_set_url(BloodWindowHandle win, const uint8_t* url_utf8, size_t len) {
    (void)win;
    if (g_edit_url && url_utf8 && len > 0) {
        wchar_t wurl[2048];
        int n = MultiByteToWideChar(CP_UTF8, 0, (const char*)url_utf8, (int)len, wurl, 2047);
        wurl[n > 0 ? n : 0] = L'\0';
        SetWindowTextW(g_edit_url, wurl);
    }
}

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id) {
    (void)win; (void)tab_id;
    return 1;
}

void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale) {
    (void)surf; (void)width; (void)height; (void)scale;
}

void blood_surface_present_rgba(BloodSurfaceHandle surf, const uint8_t* rgba, size_t byte_len, uint32_t width, uint32_t height) {
    (void)surf;
    if (!rgba || width == 0 || height == 0 || byte_len < (size_t)width * (size_t)height * 4) return;
    size_t sz = (size_t)width * (size_t)height * 4;
    uint8_t* bgra = (uint8_t*)malloc(sz);
    if (!bgra) return;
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
        RECT r = { 0, TOOLBAR_H, (LONG)width, (LONG)(height + TOOLBAR_H) };
        InvalidateRect(g_hwnd, &r, FALSE);
        UpdateWindow(g_hwnd);
    }
}

void blood_surface_destroy(BloodSurfaceHandle surf) {
    (void)surf;
}

int32_t blood_poll_event(
    uint8_t* out_url_buf, size_t url_cap, size_t* out_url_len,
    float* out_x, float* out_y, uint32_t* out_w, uint32_t* out_h
) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_should_quit = TRUE;
            return 1;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_should_quit) return 1;
    if (g_ev.kind == 0) {
        Sleep(16);
        return 0;
    }
    int32_t kind = g_ev.kind;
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
    return kind;
}

int32_t blood_http_fetch(const uint8_t* url_utf8, size_t url_len, uint8_t* out_buf, size_t out_cap, size_t* out_len) {
    if (!url_utf8 || url_len == 0 || !out_buf || !out_len) return -1;
    *out_len = 0;
    wchar_t wurl[2048];
    int wn = MultiByteToWideChar(CP_UTF8, 0, (const char*)url_utf8, (int)url_len, wurl, 2047);
    wurl[wn > 0 ? wn : 0] = L'\0';

    URL_COMPONENTSW uc;
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {0};
    wchar_t path[1024] = {0};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return -1;

    HINTERNET hSess = WinHttpOpen(L"BloodBrowser/0.1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSess) return -1;
    HINTERNET hConn = WinHttpConnect(hSess, host, uc.nPort, 0);
    if (!hConn) { WinHttpCloseHandle(hSess); return -1; }
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path[0] ? path : L"/", NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) { WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSess); return -1; }

    BOOL ok = WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              WinHttpReceiveResponse(hReq, NULL);
    if (!ok) {
        WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); WinHttpCloseHandle(hSess);
        return -1;
    }

    size_t total = 0;
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0 && total < out_cap) {
        DWORD want = (DWORD)((out_cap - total < avail) ? (out_cap - total) : avail);
        DWORD got = 0;
        if (!WinHttpReadData(hReq, out_buf + total, want, &got) || got == 0) break;
        total += got;
    }
    *out_len = total;
    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);
    WinHttpCloseHandle(hSess);
    return 0;
}
