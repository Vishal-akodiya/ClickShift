#include "edge_glow.h"
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

using namespace Gdiplus;

namespace cs::EdgeGlow {

namespace {

constexpr UINT_PTR kTimerId = 101;
constexpr int kTickMs = 33; // ~30 fps smooth, very low CPU
constexpr float kPi = 3.14159265f;

#ifndef OCR_NORMAL
#define OCR_NORMAL 32512
#endif
#ifndef OCR_IBEAM
#define OCR_IBEAM 32513
#endif
#ifndef OCR_HAND
#define OCR_HAND 32649
#endif
#ifndef SPI_SETCURSORS
#define SPI_SETCURSORS 0x0057
#endif

HWND g_hwnd = nullptr;
Mode g_targetMode = Mode::Off;
Mode g_drawMode = Mode::Playing;
float g_opacity = 0.0f;
float g_phase = 0.0f;
int g_screenW = 0;
int g_screenH = 0;
int g_screenX = 0;
int g_screenY = 0;

HDC g_memDC = nullptr;
HBITMAP g_dib = nullptr;
HGDIOBJ g_oldBmp = nullptr;
BYTE* g_bits = nullptr;

HCURSOR g_macroCursor = nullptr;
bool g_cursorSwapped = false;

HCURSOR CreateMacroCursor() {
    const int S = 32;
    HDC sc = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(sc);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = S;
    bmi.bmiHeader.biHeight = -S; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP colorBmp = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP maskBmp = CreateBitmap(S, S, 1, 1, nullptr);
    HGDIOBJ old = SelectObject(dc, colorBmp);

    if (bits) {
        ZeroMemory(bits, S * S * 4);
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);

        // Sleek arrow points (hotspot at 2, 2)
        PointF arrow[7] = {
            PointF(2.5f, 2.5f),
            PointF(2.5f, 25.0f),
            PointF(8.5f, 19.5f),
            PointF(13.2f, 28.5f),
            PointF(16.8f, 26.8f),
            PointF(12.2f, 18.0f),
            PointF(20.5f, 17.5f),
        };

        // Outer cyan/blue soft glow halo
        for (float w = 8.0f; w >= 3.0f; w -= 2.5f) {
            BYTE a = (w > 6.0f) ? 45 : (w > 4.0f ? 85 : 135);
            Pen glowPen(Color(a, 34, 211, 238), w);
            glowPen.SetLineJoin(LineJoinRound);
            g.DrawPolygon(&glowPen, arrow, 7);
        }

        // Gradient fill (cyan → electric blue → violet) matching the screen-edge glow
        LinearGradientBrush fillBr(PointF(2, 2), PointF(20, 28),
                                   Color(255, 34, 211, 238), Color(255, 139, 92, 246));
        g.FillPolygon(&fillBr, arrow, 7);

        // Crisp white inner rim
        Pen rim(Color(240, 255, 255, 255), 1.4f);
        rim.SetLineJoin(LineJoinRound);
        g.DrawPolygon(&rim, arrow, 7);
    }

    SelectObject(dc, old);
    DeleteDC(dc);
    ReleaseDC(nullptr, sc);

    ICONINFO ii{};
    ii.fIcon = FALSE; // cursor
    ii.xHotspot = 2;
    ii.yHotspot = 2;
    ii.hbmMask = maskBmp;
    ii.hbmColor = colorBmp;
    HCURSOR cur = CreateIconIndirect(&ii);

    DeleteObject(colorBmp);
    DeleteObject(maskBmp);
    return cur;
}

void ApplyMacroCursor(bool active) {
    if (active && !g_cursorSwapped) {
        if (!g_macroCursor) g_macroCursor = CreateMacroCursor();
        if (g_macroCursor) {
            SetSystemCursor(static_cast<HCURSOR>(CopyImage(g_macroCursor, IMAGE_CURSOR, 0, 0, 0)), OCR_NORMAL);
            SetSystemCursor(static_cast<HCURSOR>(CopyImage(g_macroCursor, IMAGE_CURSOR, 0, 0, 0)), OCR_HAND);
            SetSystemCursor(static_cast<HCURSOR>(CopyImage(g_macroCursor, IMAGE_CURSOR, 0, 0, 0)), OCR_IBEAM);
            g_cursorSwapped = true;
        }
    } else if (!active && g_cursorSwapped) {
        SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0);
        g_cursorSwapped = false;
    }
}

Color LerpColor(const Color& a, const Color& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return Color(
        static_cast<BYTE>(a.GetA() + (b.GetA() - a.GetA()) * t),
        static_cast<BYTE>(a.GetR() + (b.GetR() - a.GetR()) * t),
        static_cast<BYTE>(a.GetG() + (b.GetG() - a.GetG()) * t),
        static_cast<BYTE>(a.GetB() + (b.GetB() - a.GetB()) * t)
    );
}

Color PaletteAt(float t, Mode mode) {
    // Wrap t in [0, 1)
    t = t - std::floor(t);
    if (mode == Mode::Recording) {
        const Color stops[3] = {
            Color(255, 239, 68, 68),   // Red
            Color(255, 249, 115, 22),  // Orange
            Color(255, 244, 63, 94),   // Rose
        };
        float scaled = t * 3.0f;
        int i = static_cast<int>(scaled) % 3;
        return LerpColor(stops[i], stops[(i + 1) % 3], scaled - std::floor(scaled));
    }
    // Playing: ChatGPT / AI agent cyan → electric blue → violet → magenta
    const Color stops[4] = {
        Color(255, 34, 211, 238),  // Cyan
        Color(255, 59, 130, 246),  // Electric Blue
        Color(255, 139, 92, 246),  // Violet
        Color(255, 236, 72, 153),  // Magenta/Pink
    };
    float scaled = t * 4.0f;
    int i = static_cast<int>(scaled) % 4;
    return LerpColor(stops[i], stops[(i + 1) % 4], scaled - std::floor(scaled));
}

void EnsureSurface() {
    int sx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int sy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int sw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int sh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (sw <= 0 || sh <= 0) {
        sx = 0; sy = 0;
        sw = GetSystemMetrics(SM_CXSCREEN);
        sh = GetSystemMetrics(SM_CYSCREEN);
    }

    if (g_dib && sw == g_screenW && sh == g_screenH && sx == g_screenX && sy == g_screenY)
        return;

    if (g_memDC && g_oldBmp) { SelectObject(g_memDC, g_oldBmp); g_oldBmp = nullptr; }
    if (g_dib) { DeleteObject(g_dib); g_dib = nullptr; }
    if (g_memDC) { DeleteDC(g_memDC); g_memDC = nullptr; }
    g_bits = nullptr;

    g_screenX = sx; g_screenY = sy;
    g_screenW = sw; g_screenH = sh;

    HDC screenDC = GetDC(nullptr);
    g_memDC = CreateCompatibleDC(screenDC);
    ReleaseDC(nullptr, screenDC);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = g_screenW;
    bmi.bmiHeader.biHeight = -g_screenH; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    g_dib = CreateDIBSection(g_memDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&g_bits), nullptr, 0);
    if (g_dib) g_oldBmp = SelectObject(g_memDC, g_dib);
}

void DrawEdgeStrip(Graphics& g, const RectF& rect, bool horizontal, bool inwardFromTopOrLeft,
                   const Color& c1, const Color& c2, float alphaScale) {
    // Draw a few layered strips for a super silky soft bloom without expensive per-pixel loops
    int w = static_cast<int>(rect.Width);
    int h = static_cast<int>(rect.Height);
    if (w <= 0 || h <= 0) return;

    BYTE maxA = static_cast<BYTE>(std::clamp(135.0f * alphaScale, 0.0f, 255.0f));
    Color near1(maxA, c1.GetR(), c1.GetG(), c1.GetB());
    Color far1(0, c1.GetR(), c1.GetG(), c1.GetB());

    PointF pStart, pEnd;
    if (horizontal) {
        pStart = PointF(rect.X, inwardFromTopOrLeft ? rect.Y : rect.Y + rect.Height);
        pEnd   = PointF(rect.X, inwardFromTopOrLeft ? rect.Y + rect.Height : rect.Y);
    } else {
        pStart = PointF(inwardFromTopOrLeft ? rect.X : rect.X + rect.Width, rect.Y);
        pEnd   = PointF(inwardFromTopOrLeft ? rect.X + rect.Width : rect.X, rect.Y);
    }

    LinearGradientBrush br(pStart, pEnd, near1, far1);
    Color mid(static_cast<BYTE>(maxA * 0.42f), c2.GetR(), c2.GetG(), c2.GetB());
    Color cols[3] = { near1, mid, far1 };
    REAL pos[3] = { 0.0f, 0.35f, 1.0f };
    br.SetInterpolationColors(cols, pos, 3);
    g.FillRectangle(&br, rect);
}

void RenderFrame() {
    if (!g_hwnd) return;
    EnsureSurface();
    if (!g_memDC || !g_bits) return;

    // Fast clear to transparent
    ZeroMemory(g_bits, static_cast<size_t>(g_screenW) * static_cast<size_t>(g_screenH) * 4);

    if (g_opacity > 0.01f) {
        Graphics g(g_memDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetCompositingMode(CompositingModeSourceOver);

        float breathe = 0.85f + 0.15f * std::sin(g_phase * 2.2f);
        float alpha = std::clamp(g_opacity * breathe, 0.0f, 1.0f);
        float glowThick = (g_drawMode == Mode::Recording) ? 46.0f : 62.0f;

        float fw = static_cast<float>(g_screenW);
        float fh = static_cast<float>(g_screenH);

        // Animate 4 rotating colors around the screen perimeter
        Color cTop    = PaletteAt(g_phase * 0.18f + 0.00f, g_drawMode);
        Color cRight  = PaletteAt(g_phase * 0.18f + 0.25f, g_drawMode);
        Color cBottom = PaletteAt(g_phase * 0.18f + 0.50f, g_drawMode);
        Color cLeft   = PaletteAt(g_phase * 0.18f + 0.75f, g_drawMode);

        // Soft diffused edge glow
        DrawEdgeStrip(g, RectF(0, 0, fw, glowThick), true, true, cTop, cRight, alpha);
        DrawEdgeStrip(g, RectF(0, fh - glowThick, fw, glowThick), true, false, cBottom, cLeft, alpha);
        DrawEdgeStrip(g, RectF(0, 0, glowThick, fh), false, true, cLeft, cTop, alpha);
        DrawEdgeStrip(g, RectF(fw - glowThick, 0, glowThick, fh), false, false, cRight, cBottom, alpha);

        // Crisp bright inner rim line (2.5 px)
        BYTE rimA = static_cast<BYTE>(std::clamp(220.0f * alpha, 0.0f, 255.0f));
        Color rimC(rimA, cTop.GetR(), cTop.GetG(), cTop.GetB());
        Color rimC2(rimA, cBottom.GetR(), cBottom.GetG(), cBottom.GetB());
        LinearGradientBrush rimBr(PointF(0, 0), PointF(fw, fh), rimC, rimC2);
        Pen rimPen(&rimBr, 3.0f);
        g.DrawRectangle(&rimPen, 1.5f, 1.5f, fw - 3.0f, fh - 3.0f);
    }

    POINT ptDst{ g_screenX, g_screenY };
    SIZE sz{ g_screenW, g_screenH };
    POINT ptSrc{ 0, 0 };
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;

    UpdateLayeredWindow(g_hwnd, nullptr, &ptDst, &sz, g_memDC, &ptSrc, 0, &bf, ULW_ALPHA);
}

LRESULT CALLBACK GlowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_TIMER && wp == kTimerId) {
        g_phase += 0.055f;
        if (g_phase > 1000.0f) g_phase -= 1000.0f;

        float targetOp = (g_targetMode == Mode::Off) ? 0.0f : 1.0f;
        float speed = (targetOp > g_opacity) ? 0.22f : 0.14f;
        g_opacity += (targetOp - g_opacity) * speed;
        if (std::fabs(g_opacity - targetOp) < 0.02f) g_opacity = targetOp;

        RenderFrame();

        if (g_targetMode == Mode::Off && g_opacity <= 0.01f) {
            KillTimer(hwnd, kTimerId);
            ShowWindow(hwnd, SW_HIDE);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void Init(HINSTANCE hInst) {
    if (g_hwnd) return;
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = GlowProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"ClickShiftEdgeGlowWnd";
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"ClickShiftEdgeGlowWnd", L"", WS_POPUP,
        0, 0, 100, 100,
        nullptr, nullptr, hInst, nullptr);
}

void Shutdown() {
    ApplyMacroCursor(false);
    if (g_macroCursor) {
        DestroyCursor(g_macroCursor);
        g_macroCursor = nullptr;
    }
    if (g_hwnd) {
        KillTimer(g_hwnd, kTimerId);
        DestroyWindow(g_hwnd);
        g_hwnd = nullptr;
    }
    if (g_memDC && g_oldBmp) { SelectObject(g_memDC, g_oldBmp); g_oldBmp = nullptr; }
    if (g_dib) { DeleteObject(g_dib); g_dib = nullptr; }
    if (g_memDC) { DeleteDC(g_memDC); g_memDC = nullptr; }
    g_bits = nullptr;
}

void SetMode(Mode mode) {
    if (!g_hwnd) return;
    g_targetMode = mode;
    ApplyMacroCursor(mode == Mode::Playing);
    if (mode != Mode::Off) {
        g_drawMode = mode;
        EnsureSurface();
        SetWindowPos(g_hwnd, HWND_TOPMOST, g_screenX, g_screenY, g_screenW, g_screenH,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        RenderFrame();
        SetTimer(g_hwnd, kTimerId, kTickMs, nullptr);
    } else if (IsWindowVisible(g_hwnd)) {
        SetTimer(g_hwnd, kTimerId, kTickMs, nullptr);
    }
}

} // namespace cs::EdgeGlow
