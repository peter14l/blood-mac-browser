#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <winhttp.h>
#include <wincodec.h>
#include <objbase.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../blood_shim.h"

#define ID_EDIT_URL 104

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
static HFONT g_ui_font = NULL;
static WNDPROC g_orig_edit_proc = NULL;
static HBRUSH g_edit_brush = NULL;
static COLORREF g_edit_bg = RGB(241, 245, 249);
static COLORREF g_edit_fg = RGB(15, 23, 42);

static HDC g_mem_dc = NULL;
static HBITMAP g_mem_bmp = NULL;
static uint32_t g_canvas_w = 0;
static uint32_t g_canvas_h = 0;
static BOOL g_should_quit = FALSE;

static void trigger_url_nav(void) {
    if (!g_edit_url) return;
    wchar_t wbuf[2048];
    GetWindowTextW(g_edit_url, wbuf, 2048);
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, g_ev.url, sizeof(g_ev.url), NULL, NULL);
    g_ev.kind = 2;
}

static LRESULT CALLBACK url_edit_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_KEYDOWN && wparam == VK_RETURN) {
        trigger_url_nav();
        SetFocus(g_hwnd);
        return 0;
    }
    if (msg == WM_CHAR && wparam == '\r') return 0;
    return CallWindowProcW(g_orig_edit_proc, hwnd, msg, wparam, lparam);
}

static LRESULT CALLBACK blood_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wparam;
            SetTextColor(hdc, g_edit_fg);
            SetBkColor(hdc, g_edit_bg);
            return (LRESULT)g_edit_brush;
        }
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            g_ev.kind = 7;
            g_ev.x = (float)GET_X_LPARAM(lparam);
            g_ev.y = (float)GET_Y_LPARAM(lparam);
            return 0;
        }
        case WM_RBUTTONDOWN: {
            g_ev.kind = 12;
            g_ev.x = (float)GET_X_LPARAM(lparam);
            g_ev.y = (float)GET_Y_LPARAM(lparam);
            return 0;
        }
        case WM_KEYDOWN: {
            BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (ctrl && (wparam == 'L' || wparam == 'l') && g_edit_url) {
                SetFocus(g_edit_url);
                SendMessageW(g_edit_url, EM_SETSEL, 0, -1);
                return 0;
            }
            if (ctrl && (wparam == 'T' || wparam == 't')) { g_ev.kind = 6; return 0; }
            if (wparam == VK_F5 || (ctrl && (wparam == 'R' || wparam == 'r'))) { g_ev.kind = 5; return 0; }
            if (wparam == VK_DOWN) { g_ev.kind = 8; g_ev.y = 60.0f; return 0; }
            if (wparam == VK_UP)   { g_ev.kind = 8; g_ev.y = -60.0f; return 0; }
            if (wparam == VK_NEXT) { g_ev.kind = 8; g_ev.y = 320.0f; return 0; }
            if (wparam == VK_PRIOR){ g_ev.kind = 8; g_ev.y = -320.0f; return 0; }
            break;
        }
        case WM_CHAR: {
            if (GetFocus() == hwnd) {
                uint32_t ch = (uint32_t)wparam;
                if (ch == '\b') { g_ev.kind = 11; g_ev.w = 1; return 0; }
                if (ch == '\r') { g_ev.kind = 11; g_ev.w = 2; return 0; }
                if (ch >= 32 && ch < 127) { g_ev.kind = 10; g_ev.w = ch; return 0; }
            }
            break;
        }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wparam);
            g_ev.kind = 8;
            g_ev.y = (float)(-delta / 2);
            return 0;
        }
        case WM_SIZE: {
            uint32_t nw = LOWORD(lparam);
            uint32_t nh = HIWORD(lparam);
            if (nw > 100 && nh > 100) {
                g_ev.kind = 9;
                g_ev.w = nw;
                g_ev.h = nh;
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (g_mem_dc && g_canvas_w > 0 && g_canvas_h > 0) {
                BitBlt(hdc, 0, 0, (int)g_canvas_w, (int)g_canvas_h, g_mem_dc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            if (g_mem_bmp) { DeleteObject(g_mem_bmp); g_mem_bmp = NULL; }
            if (g_mem_dc)  { DeleteDC(g_mem_dc); g_mem_dc = NULL; }
            if (g_ui_font) { DeleteObject(g_ui_font); g_ui_font = NULL; }
            if (g_edit_brush) { DeleteObject(g_edit_brush); g_edit_brush = NULL; }
            g_should_quit = TRUE;
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

int32_t blood_shim_init(void) {
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    g_edit_brush = CreateSolidBrush(g_edit_bg);
    g_ui_font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = blood_wnd_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"BloodBrowserWindow";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    RegisterClassExW(&wc);
    return 0;
}

BloodWindowHandle blood_window_create(const char* title_utf8, uint32_t width, uint32_t height) {
    wchar_t wtitle[256] = L"BloodBrowser";
    if (title_utf8) MultiByteToWideChar(CP_UTF8, 0, title_utf8, -1, wtitle, 256);
    HINSTANCE hInst = GetModuleHandleW(NULL);
    g_hwnd = CreateWindowExW(
        0, L"BloodBrowserWindow", wtitle,
        WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT,
        (int)width + 16, (int)height + 39,
        NULL, NULL, hInst, NULL
    );
    if (g_hwnd) {
        g_edit_url = CreateWindowExW(0, L"EDIT", L"about:home",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            190, 46, (int)width - 310, 22, g_hwnd, (HMENU)ID_EDIT_URL, hInst, NULL);
        if (g_ui_font) SendMessageW(g_edit_url, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        g_orig_edit_proc = (WNDPROC)SetWindowLongPtrW(g_edit_url, GWLP_WNDPROC, (LONG_PTR)url_edit_proc);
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

void blood_omnibox_set_rect(BloodWindowHandle win, int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)win;
    if (g_edit_url && w > 20 && h > 10) {
        MoveWindow(g_edit_url, x, y, w, h, TRUE);
    }
}

void blood_omnibox_set_theme(BloodWindowHandle win, bool dark) {
    (void)win;
    g_edit_bg = dark ? RGB(30, 41, 59) : RGB(241, 245, 249);
    g_edit_fg = dark ? RGB(241, 245, 249) : RGB(15, 23, 42);
    if (g_edit_brush) DeleteObject(g_edit_brush);
    g_edit_brush = CreateSolidBrush(g_edit_bg);
    if (g_edit_url) InvalidateRect(g_edit_url, NULL, TRUE);
}

void blood_omnibox_focus(BloodWindowHandle win) {
    (void)win;
    if (g_edit_url) {
        SetFocus(g_edit_url);
        SendMessageW(g_edit_url, EM_SETSEL, 0, -1);
    }
}

void blood_copy_to_clipboard(const uint8_t* utf8, size_t len) {
    if (!utf8 || len == 0 || !OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    int wlen = MultiByteToWideChar(CP_UTF8, 0, (const char*)utf8, (int)len, NULL, 0);
    if (wlen > 0) {
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (size_t)(wlen + 1) * sizeof(wchar_t));
        if (hMem) {
            wchar_t* dst = (wchar_t*)GlobalLock(hMem);
            MultiByteToWideChar(CP_UTF8, 0, (const char*)utf8, (int)len, dst, wlen);
            dst[wlen] = L'\0';
            GlobalUnlock(hMem);
            SetClipboardData(CF_UNICODETEXT, hMem);
        }
    }
    CloseClipboard();
}

int32_t blood_show_context_menu(BloodWindowHandle win, float x, float y, bool has_link, bool can_back, bool can_fwd) {
    (void)win;
    if (!g_hwnd) return 0;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, can_back ? MF_STRING : MF_STRING | MF_GRAYED, 1, L"Back");
    AppendMenuW(menu, can_fwd ? MF_STRING : MF_STRING | MF_GRAYED, 2, L"Forward");
    AppendMenuW(menu, MF_STRING, 3, L"Reload");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    if (has_link) {
        AppendMenuW(menu, MF_STRING, 4, L"Open Link in New Tab");
        AppendMenuW(menu, MF_STRING, 5, L"Copy Link Address");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    }
    AppendMenuW(menu, MF_STRING, 6, L"View Page Source");
    AppendMenuW(menu, MF_STRING, 7, L"Settings");

    POINT pt = { (LONG)x, (LONG)y };
    ClientToScreen(g_hwnd, &pt);
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(menu);
    return (int32_t)cmd;
}

BloodSurfaceHandle blood_surface_create(BloodWindowHandle win, uint64_t tab_id) { (void)win; (void)tab_id; return 1; }
void blood_surface_resize(BloodSurfaceHandle surf, uint32_t width, uint32_t height, float scale) { (void)surf; (void)width; (void)height; (void)scale; }
void blood_surface_destroy(BloodSurfaceHandle surf) { (void)surf; }

void blood_canvas_begin(BloodSurfaceHandle surf, uint32_t width, uint32_t height, uint8_t r, uint8_t g, uint8_t b) {
    (void)surf;
    if (width == 0 || height == 0 || !g_hwnd) return;
    if (!g_mem_dc || g_canvas_w != width || g_canvas_h != height) {
        if (g_mem_bmp) DeleteObject(g_mem_bmp);
        if (g_mem_dc) DeleteDC(g_mem_dc);
        HDC screen = GetDC(g_hwnd);
        g_mem_dc = CreateCompatibleDC(screen);
        g_mem_bmp = CreateCompatibleBitmap(screen, (int)width, (int)height);
        SelectObject(g_mem_dc, g_mem_bmp);
        ReleaseDC(g_hwnd, screen);
        g_canvas_w = width;
        g_canvas_h = height;
    }
    HBRUSH br = CreateSolidBrush(RGB(r, g, b));
    RECT full = { 0, 0, (LONG)width, (LONG)height };
    FillRect(g_mem_dc, &full, br);
    DeleteObject(br);
}

void blood_canvas_fill_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float radius) {
    (void)surf;
    if (!g_mem_dc || w <= 0 || h <= 0 || a == 0) return;
    HBRUSH br = CreateSolidBrush(RGB(r, g, b));
    HPEN pen = CreatePen(PS_NULL, 0, 0);
    HGDIOBJ ob = SelectObject(g_mem_dc, br);
    HGDIOBJ op = SelectObject(g_mem_dc, pen);
    if (radius > 0.5f) {
        RoundRect(g_mem_dc, (int)x, (int)y, (int)(x + w), (int)(y + h), (int)(radius * 2), (int)(radius * 2));
    } else {
        RECT rc = { (LONG)x, (LONG)y, (LONG)(x + w), (LONG)(y + h) };
        FillRect(g_mem_dc, &rc, br);
    }
    SelectObject(g_mem_dc, ob);
    SelectObject(g_mem_dc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

void blood_canvas_stroke_rect(BloodSurfaceHandle surf, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float line_w, float radius) {
    (void)surf;
    if (!g_mem_dc || w <= 0 || h <= 0 || a == 0) return;
    HPEN pen = CreatePen(PS_SOLID, (int)(line_w > 1 ? line_w : 1), RGB(r, g, b));
    HGDIOBJ ob = SelectObject(g_mem_dc, GetStockObject(NULL_BRUSH));
    HGDIOBJ op = SelectObject(g_mem_dc, pen);
    if (radius > 0.5f) {
        RoundRect(g_mem_dc, (int)x, (int)y, (int)(x + w), (int)(y + h), (int)(radius * 2), (int)(radius * 2));
    } else {
        Rectangle(g_mem_dc, (int)x, (int)y, (int)(x + w), (int)(y + h));
    }
    SelectObject(g_mem_dc, ob);
    SelectObject(g_mem_dc, op);
    DeleteObject(pen);
}

void blood_canvas_draw_icon(BloodSurfaceHandle surf, int32_t kind, float x, float y, float size, uint8_t r, uint8_t g, uint8_t b) {
    (void)surf;
    if (!g_mem_dc) return;
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(r, g, b));
    HGDIOBJ op = SelectObject(g_mem_dc, pen);
    HGDIOBJ ob = SelectObject(g_mem_dc, GetStockObject(NULL_BRUSH));
    int cx = (int)(x + size * 0.5f);
    int cy = (int)(y + size * 0.5f);
    int rad = (int)(size * 0.35f);

    if (kind == 0) { // Back arrow
        POINT pts[3] = { {cx + rad/2, cy - rad}, {cx - rad/2, cy}, {cx + rad/2, cy + rad} };
        Polyline(g_mem_dc, pts, 3);
        MoveToEx(g_mem_dc, cx - rad/2, cy, NULL);
        LineTo(g_mem_dc, cx + rad, cy);
    } else if (kind == 1) { // Forward arrow
        POINT pts[3] = { {cx - rad/2, cy - rad}, {cx + rad/2, cy}, {cx - rad/2, cy + rad} };
        Polyline(g_mem_dc, pts, 3);
        MoveToEx(g_mem_dc, cx + rad/2, cy, NULL);
        LineTo(g_mem_dc, cx - rad, cy);
    } else if (kind == 2) { // Reload circular arrow
        Arc(g_mem_dc, cx - rad, cy - rad, cx + rad, cy + rad, cx + rad, cy - 2, cx, cy - rad);
        POINT tip[3] = { {cx + rad - 4, cy - 4}, {cx + rad, cy - 1}, {cx + rad + 2, cy - 5} };
        Polyline(g_mem_dc, tip, 3);
    } else if (kind == 3) { // Home
        POINT roof[3] = { {cx - rad, cy}, {cx, cy - rad}, {cx + rad, cy} };
        Polyline(g_mem_dc, roof, 3);
        POINT box[4] = { {cx - rad + 2, cy}, {cx - rad + 2, cy + rad}, {cx + rad - 2, cy + rad}, {cx + rad - 2, cy} };
        Polyline(g_mem_dc, box, 4);
    } else if (kind == 4) { // Lock
        Rectangle(g_mem_dc, cx - rad + 1, cy - 1, cx + rad - 1, cy + rad);
        Arc(g_mem_dc, cx - rad/2 - 1, cy - rad, cx + rad/2 + 1, cy, cx + rad/2 + 1, cy - 1, cx - rad/2 - 1, cy - 1);
    } else if (kind == 5 || kind == 6) { // Star (5=outline, 6=filled)
        POINT st[5] = { {cx, cy - rad}, {cx + rad - 2, cy + rad - 1}, {cx - rad, cy - 1}, {cx + rad, cy - 1}, {cx - rad + 2, cy + rad - 1} };
        if (kind == 6) {
            HBRUSH sb = CreateSolidBrush(RGB(r, g, b));
            SelectObject(g_mem_dc, sb);
            Polygon(g_mem_dc, st, 5);
            SelectObject(g_mem_dc, GetStockObject(NULL_BRUSH));
            DeleteObject(sb);
        } else {
            Polygon(g_mem_dc, st, 5);
        }
    } else if (kind == 7) { // Settings Gear
        Ellipse(g_mem_dc, cx - rad + 2, cy - rad + 2, cx + rad - 2, cy + rad - 2);
        Ellipse(g_mem_dc, cx - 2, cy - 2, cx + 3, cy + 3);
        MoveToEx(g_mem_dc, cx, cy - rad - 1, NULL); LineTo(g_mem_dc, cx, cy - rad + 2);
        MoveToEx(g_mem_dc, cx, cy + rad - 2, NULL); LineTo(g_mem_dc, cx, cy + rad + 2);
        MoveToEx(g_mem_dc, cx - rad - 1, cy, NULL); LineTo(g_mem_dc, cx - rad + 2, cy);
        MoveToEx(g_mem_dc, cx + rad - 2, cy, NULL); LineTo(g_mem_dc, cx + rad + 2, cy);
    } else if (kind == 8) { // Plus
        MoveToEx(g_mem_dc, cx - rad, cy, NULL); LineTo(g_mem_dc, cx + rad + 1, cy);
        MoveToEx(g_mem_dc, cx, cy - rad, NULL); LineTo(g_mem_dc, cx, cy + rad + 1);
    } else if (kind == 9) { // Close X
        int d = rad - 1;
        MoveToEx(g_mem_dc, cx - d, cy - d, NULL); LineTo(g_mem_dc, cx + d + 1, cy + d + 1);
        MoveToEx(g_mem_dc, cx + d, cy - d, NULL); LineTo(g_mem_dc, cx - d - 1, cy + d + 1);
    }

    SelectObject(g_mem_dc, ob);
    SelectObject(g_mem_dc, op);
    DeleteObject(pen);
}

static HFONT make_gdi_font(float font_size, bool bold, bool underline) {
    int h = -(int)(font_size > 8.0f ? font_size : 14.0f);
    return CreateFontW(h, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, underline ? TRUE : FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

void blood_canvas_measure_text(const uint8_t* utf8, size_t len, float font_size, bool bold, float max_w, float* out_w, float* out_h) {
    if (!utf8 || len == 0) { if (out_w) *out_w = 0; if (out_h) *out_h = font_size * 1.4f; return; }
    int wlen = MultiByteToWideChar(CP_UTF8, 0, (const char*)utf8, (int)len, NULL, 0);
    if (wlen <= 0) { if (out_w) *out_w = 0; if (out_h) *out_h = font_size * 1.4f; return; }
    wchar_t* wbuf = (wchar_t*)malloc((size_t)(wlen + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, (const char*)utf8, (int)len, wbuf, wlen);
    wbuf[wlen] = L'\0';

    HDC dc = g_mem_dc ? g_mem_dc : GetDC(NULL);
    HFONT f = make_gdi_font(font_size, bold, false);
    HGDIOBJ of = SelectObject(dc, f);
    RECT rc = { 0, 0, (LONG)(max_w > 10.0f ? max_w : 10000.0f), 0 };
    DrawTextW(dc, wbuf, wlen, &rc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, of);
    DeleteObject(f);
    if (!g_mem_dc) ReleaseDC(NULL, dc);
    free(wbuf);
    if (out_w) *out_w = (float)(rc.right - rc.left);
    if (out_h) *out_h = (float)(rc.bottom - rc.top > (LONG)(font_size * 1.3f) ? (rc.bottom - rc.top) : (LONG)(font_size * 1.3f));
}

void blood_canvas_draw_text(BloodSurfaceHandle surf, float x, float y, float w, float h, const uint8_t* utf8, size_t len, float font_size, bool bold, bool underline, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    (void)surf; (void)a;
    if (!g_mem_dc || !utf8 || len == 0) return;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, (const char*)utf8, (int)len, NULL, 0);
    if (wlen <= 0) return;
    wchar_t* wbuf = (wchar_t*)malloc((size_t)(wlen + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, (const char*)utf8, (int)len, wbuf, wlen);
    wbuf[wlen] = L'\0';

    HFONT f = make_gdi_font(font_size, bold, underline);
    HGDIOBJ of = SelectObject(g_mem_dc, f);
    SetBkMode(g_mem_dc, TRANSPARENT);
    SetTextColor(g_mem_dc, RGB(r, g, b));
    RECT rc = { (LONG)x, (LONG)y, (LONG)(x + (w > 10 ? w : 2000)), (LONG)(y + (h > 10 ? h : 2000)) };
    DrawTextW(g_mem_dc, wbuf, wlen, &rc, DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(g_mem_dc, of);
    DeleteObject(f);
    free(wbuf);
}

void blood_canvas_draw_image(BloodSurfaceHandle surf, float x, float y, float w, float h, const uint8_t* img_bytes, size_t img_len) {
    (void)surf;
    if (!g_mem_dc || !img_bytes || img_len == 0 || w <= 0 || h <= 0) return;
    IWICImagingFactory* factory = NULL;
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void**)&factory))) return;
    IWICStream* stream = NULL;
    if (SUCCEEDED(factory->lpVtbl->CreateStream(factory, &stream))) {
        if (SUCCEEDED(stream->lpVtbl->InitializeFromMemory(stream, (BYTE*)img_bytes, (DWORD)img_len))) {
            IWICBitmapDecoder* dec = NULL;
            if (SUCCEEDED(factory->lpVtbl->CreateDecoderFromStream(factory, (IStream*)stream, NULL, WICDecodeMetadataCacheOnLoad, &dec))) {
                IWICBitmapFrameDecode* frame = NULL;
                if (SUCCEEDED(dec->lpVtbl->GetFrame(dec, 0, &frame))) {
                    IWICFormatConverter* conv = NULL;
                    if (SUCCEEDED(factory->lpVtbl->CreateFormatConverter(factory, &conv))) {
                        if (SUCCEEDED(conv->lpVtbl->Initialize(conv, (IWICBitmapSource*)frame, &GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) {
                            UINT iw = 0, ih = 0;
                            conv->lpVtbl->GetSize(conv, &iw, &ih);
                            if (iw > 0 && ih > 0) {
                                uint8_t* px = (uint8_t*)malloc((size_t)iw * ih * 4);
                                if (px && SUCCEEDED(conv->lpVtbl->CopyPixels(conv, NULL, iw * 4, iw * ih * 4, px))) {
                                    BITMAPINFO bmi = {0};
                                    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                                    bmi.bmiHeader.biWidth = (LONG)iw;
                                    bmi.bmiHeader.biHeight = -(LONG)ih;
                                    bmi.bmiHeader.biPlanes = 1;
                                    bmi.bmiHeader.biBitCount = 32;
                                    bmi.bmiHeader.biCompression = BI_RGB;
                                    SetStretchBltMode(g_mem_dc, HALFTONE);
                                    StretchDIBits(g_mem_dc, (int)x, (int)y, (int)w, (int)h, 0, 0, (int)iw, (int)ih, px, &bmi, DIB_RGB_COLORS, SRCCOPY);
                                }
                                if (px) free(px);
                            }
                        }
                        conv->lpVtbl->Release(conv);
                    }
                    frame->lpVtbl->Release(frame);
                }
                dec->lpVtbl->Release(dec);
            }
        }
        stream->lpVtbl->Release(stream);
    }
    factory->lpVtbl->Release(factory);
}

void blood_canvas_end(BloodSurfaceHandle surf) {
    (void)surf;
    if (g_hwnd) {
        InvalidateRect(g_hwnd, NULL, FALSE);
        UpdateWindow(g_hwnd);
    }
}

int32_t blood_poll_event(
    uint8_t* out_url_buf, size_t url_cap, size_t* out_url_len,
    float* out_x, float* out_y, uint32_t* out_w, uint32_t* out_h
) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) { g_should_quit = TRUE; return 1; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_should_quit) return 1;
    if (g_ev.kind == 0) { Sleep(16); return 0; }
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
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return -1;

    HINTERNET hSess = WinHttpOpen(L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) BloodBrowser/0.4",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSess) return -1;
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSess, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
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
