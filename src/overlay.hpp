#pragma once
#include "common.hpp"

// ------------------------------------------------------------
//  click-through topmost GDI overlay (color-key black)
//
//  Das Fenster deckt den gesamten virtuellen Desktop ab, nicht nur den
//  primaeren Monitor. Alle Zeichenkoordinaten sind overlay-relativ;
//  getViewport() rechnet Bildschirm- in Overlay-Koordinaten um.
// ------------------------------------------------------------
inline HWND    g_hwnd = nullptr;
inline int     g_ox = 0, g_oy = 0;      // Overlay-Origin auf dem Desktop
inline int     g_ow = 0, g_oh = 0;      // Overlay-Groesse
inline HDC     g_memDC = nullptr;
inline HBITMAP g_bmp = nullptr;
inline HGDIOBJ g_oldBmp = nullptr;
inline HBRUSH  g_blackBrush = nullptr;
inline HFONT   g_font = nullptr;
inline HFONT   g_fontSmall = nullptr;

inline void enableDpiAwareness() {
    // Per-Monitor V2, damit SM_CXSCREEN die echten Pixel liefert und das
    // Overlay nicht von der Windows-Skalierung zusammengedrueckt wird.
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        typedef BOOL (WINAPI* SetCtxFn)(HANDLE);
        auto fn = (SetCtxFn)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (fn && fn((HANDLE)-4)) return;   // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
    }
    SetProcessDPIAware();
}

inline void desktopBounds(int& x, int& y, int& w, int& h) {
    x = GetSystemMetrics(SM_XVIRTUALSCREEN);
    y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    w = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (w <= 0 || h <= 0) {
        x = 0; y = 0;
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
    }
}

struct Viewport { int x = 0, y = 0, w = 0, h = 0; };

inline BOOL CALLBACK enumProc(HWND hwnd, LPARAM lp);
inline Viewport gameWindowRect();

inline void releaseOverlaySurface() {
    if (g_memDC && g_oldBmp) { SelectObject(g_memDC, g_oldBmp); g_oldBmp = nullptr; }
    if (g_bmp)    { DeleteObject(g_bmp);    g_bmp = nullptr; }
    if (g_memDC)  { DeleteDC(g_memDC);      g_memDC = nullptr; }
}

inline void allocOverlaySurface() {
    HDC screen = GetDC(g_hwnd);
    g_memDC = CreateCompatibleDC(screen);
    g_bmp = CreateCompatibleBitmap(screen, g_ow, g_oh);
    g_oldBmp = SelectObject(g_memDC, g_bmp);
    ReleaseDC(g_hwnd, screen);
}

inline LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}

inline int g_uiScale = 1;

inline void createFonts() {
    int ui = (int)(g_oh / 1080.0f + 0.5f);
    if (ui < 1) ui = 1;
    if (ui > 3) ui = 3;
    g_uiScale = ui;

    if (g_font)      DeleteObject(g_font);
    if (g_fontSmall) DeleteObject(g_fontSmall);

    g_font = CreateFontA(26 * ui, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, "Consolas");
    g_fontSmall = CreateFontA(20 * ui, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, "Consolas");
}

inline void initOverlay(HINSTANCE hInst) {
    enableDpiAwareness();
    desktopBounds(g_ox, g_oy, g_ow, g_oh);

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc   = wndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = L"rivalsExtOverlay";
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"rivalsExtOverlay", L"", WS_POPUP,
        g_ox, g_oy, g_ow, g_oh, nullptr, nullptr, hInst, nullptr);

    SetLayeredWindowAttributes(g_hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(g_hwnd, SW_SHOW);
    SetWindowPos(g_hwnd, HWND_TOPMOST, g_ox, g_oy, g_ow, g_oh, SWP_NOACTIVATE);

    allocOverlaySurface();

    g_blackBrush = CreateSolidBrush(RGB(0, 0, 0));
    g_uiScale = 0;
    createFonts();
}

// Aufloesung / Monitorlayout kann sich waehrend der Laufzeit aendern.
// Wird einmal pro Frame aufgerufen und ist billig (nur GetSystemMetrics).
inline void updateOverlayBounds() {
    int x, y, w, h;
    desktopBounds(x, y, w, h);

    // Spiel-Fenster mit einschliessen: liegt es auf einem zweiten Monitor
    // oder ist groesser als der virtuelle Desktop, deckt das Overlay es
    // trotzdem vollstaendig ab.
    Viewport gv = gameWindowRect();
    if (gv.w > 0 && gv.h > 0) {
        int left   = (std::min)(x, gv.x);
        int top    = (std::min)(y, gv.y);
        int right  = (std::max)(x + w, gv.x + gv.w);
        int bottom = (std::max)(y + h, gv.y + gv.h);
        x = left; y = top; w = right - left; h = bottom - top;
    }

    if (x == g_ox && y == g_oy && w == g_ow && h == g_oh) return;

    g_ox = x; g_oy = y; g_ow = w; g_oh = h;
    releaseOverlaySurface();
    SetWindowPos(g_hwnd, HWND_TOPMOST, g_ox, g_oy, g_ow, g_oh, SWP_NOACTIVATE);
    allocOverlaySurface();

    int ui = (int)(g_oh / 1080.0f + 0.5f);
    if (ui < 1) ui = 1;
    if (ui > 3) ui = 3;
    if (ui != g_uiScale) createFonts();
}

inline void clearFrame() {
    RECT r{ 0, 0, g_ow, g_oh };
    FillRect(g_memDC, &r, g_blackBrush);
}

inline void present() {
    HDC screen = GetDC(g_hwnd);
    BitBlt(screen, 0, 0, g_ow, g_oh, g_memDC, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, screen);
}

inline void drawText(int x, int y, COLORREF c, const char* s, HFONT f) {
    SelectObject(g_memDC, f);
    SetBkMode(g_memDC, TRANSPARENT);
    SetTextColor(g_memDC, c);
    TextOutA(g_memDC, x, y, s, (int)strlen(s));
}

inline void drawRectHollow(int x, int y, int w, int h, COLORREF c, int thickness = 1) {
    HPEN pen = CreatePen(PS_SOLID, thickness, c);
    HGDIOBJ op = SelectObject(g_memDC, pen);
    HGDIOBJ ob = SelectObject(g_memDC, GetStockObject(NULL_BRUSH));
    Rectangle(g_memDC, x, y, x + w, y + h);
    SelectObject(g_memDC, ob);
    SelectObject(g_memDC, op);
    DeleteObject(pen);
}

inline void drawRectFilled(int x, int y, int w, int h, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    RECT r{ x, y, x + w, y + h };
    FillRect(g_memDC, &r, br);
    DeleteObject(br);
}

inline void drawLine(int x1, int y1, int x2, int y2, COLORREF c) {
    HPEN pen = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ op = SelectObject(g_memDC, pen);
    MoveToEx(g_memDC, x1, y1, nullptr);
    LineTo(g_memDC, x2, y2);
    SelectObject(g_memDC, op);
    DeleteObject(pen);
}

inline HWND g_gameHwnd = nullptr;

inline BOOL CALLBACK enumProc(HWND hwnd, LPARAM lp) {
    DWORD wpid = 0;
    GetWindowThreadProcessId(hwnd, &wpid);
    if (wpid != mem::pid) return TRUE;
    if (!IsWindowVisible(hwnd)) return TRUE;
    RECT cr{};
    GetClientRect(hwnd, &cr);
    int w = cr.right - cr.left, h = cr.bottom - cr.top;
    if (w < 200 || h < 200) return TRUE;
    POINT tl{ 0, 0 };
    ClientToScreen(hwnd, &tl);
    Viewport* vp = (Viewport*)lp;
    if (w * h > vp->w * vp->h) {
        vp->x = tl.x; vp->y = tl.y; vp->w = w; vp->h = h;
        g_gameHwnd = hwnd;
    }
    return TRUE;
}

// Spiel-Fenster in absoluten Desktop-Koordinaten.
inline Viewport gameWindowRect() {
    Viewport vp{};
    EnumWindows(enumProc, (LPARAM)&vp);
    return vp;
}

// Liefert den Spiel-Viewport in Overlay-Koordinaten.
inline Viewport getViewport() {
    Viewport vp = gameWindowRect();
    if (vp.w <= 0 || vp.h <= 0) vp = Viewport{ g_ox, g_oy, g_ow, g_oh };
    vp.x -= g_ox;
    vp.y -= g_oy;
    return vp;
}

// Overlay-Inhalt als 24-bit BMP sichern (Diagnose: --panel).
inline bool saveSurfaceBmp(const char* path) {
    if (!g_bmp || g_ow <= 0 || g_oh <= 0) return false;

    BITMAPINFOHEADER bih{};
    bih.biSize = sizeof(bih);
    bih.biWidth = g_ow;
    bih.biHeight = -g_oh;          // negativ = von oben nach unten
    bih.biPlanes = 1;
    bih.biBitCount = 24;
    bih.biCompression = BI_RGB;

    int stride = ((g_ow * 3 + 3) / 4) * 4;
    DWORD bytes = (DWORD)stride * (DWORD)g_oh;
    std::vector<uint8_t> buf(bytes, 0);

    HDC screen = GetDC(g_hwnd);
    int lines = GetDIBits(screen, g_bmp, 0, (UINT)g_oh, buf.data(),
                          (BITMAPINFO*)&bih, DIB_RGB_COLORS);
    ReleaseDC(g_hwnd, screen);
    if (!lines) return false;

    BITMAPFILEHEADER fh{};
    fh.bfType = 0x4D42;            // "BM"
    fh.bfOffBits = sizeof(fh) + sizeof(bih);
    fh.bfSize = fh.bfOffBits + bytes;

    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fwrite(&fh, 1, sizeof(fh), f);
    fwrite(&bih, 1, sizeof(bih), f);
    fwrite(buf.data(), 1, bytes, f);
    fclose(f);
    return true;
}
