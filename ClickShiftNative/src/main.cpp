#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "resource.h"
#include "types.h"
#include "config.h"
#include "input_sender.h"
#include "hook_engine.h"
#include "system_ctrl.h"
#include "edge_glow.h"

#ifdef _MSC_VER
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

using namespace cs;
using namespace Gdiplus;

namespace {

// ──────────────────────────────────────────────────────────────────────────
//  Exact Dark Obsidian Palette (matches Themes/DarkTheme.xaml)
// ──────────────────────────────────────────────────────────────────────────
inline Color Hex(BYTE r, BYTE g, BYTE b, BYTE a = 255) { return Color(a, r, g, b); }
const Color kBgBase          = Hex(0x0B, 0x0F, 0x17);
const Color kBgSidebar       = Hex(0x10, 0x15, 0x20);
const Color kBgSurface       = Hex(0x15, 0x1C, 0x2B);
const Color kBgSurfaceHover  = Hex(0x1B, 0x24, 0x36);
const Color kBgElevated      = Hex(0x1F, 0x2A, 0x40);
const Color kBgInput         = Hex(0x0E, 0x13, 0x1D);
const Color kBorderSubtle    = Hex(0x22, 0x2D, 0x42);
const Color kBorderStrong    = Hex(0x33, 0x41, 0x55);
const Color kTextPrimary     = Hex(0xF1, 0xF5, 0xF9);
const Color kTextSecondary   = Hex(0x94, 0xA3, 0xB8);
const Color kTextMuted       = Hex(0x64, 0x74, 0x8B);
const Color kAccent          = Hex(0x3B, 0x82, 0xF6);
const Color kAccentHover     = Hex(0x60, 0xA5, 0xFA);
const Color kAccentSoft      = Hex(0x1D, 0x35, 0x57);
const Color kSuccess         = Hex(0x10, 0xB9, 0x81);
const Color kSuccessSoft     = Hex(0x0E, 0x33, 0x28);
const Color kWarning         = Hex(0xF5, 0x9E, 0x0B);
const Color kWarningSoft     = Hex(0x3A, 0x29, 0x0B);
const Color kDanger          = Hex(0xEF, 0x44, 0x44);
const Color kDangerSoft      = Hex(0x3B, 0x17, 0x1B);
const Color kMouseBody       = Hex(0x18, 0x21, 0x33);
const Color kMouseZone       = Hex(0x1E, 0x29, 0x3B);
const Color kMouseZoneHover  = Hex(0x29, 0x39, 0x54);
const Color kMouseOutline    = Hex(0x3B, 0x4D, 0x6B);
const Color kScrollWheelBg   = Hex(0x2A, 0x38, 0x52);

const COLORREF kRefBgInput   = RGB(0x0E, 0x13, 0x1D);
const COLORREF kRefTextPrim  = RGB(0xF1, 0xF5, 0xF9);

// ──────────────────────────────────────────────────────────────────────────
//  Constants & Messages
// ──────────────────────────────────────────────────────────────────────────
constexpr int kSidebarW = 220;
constexpr int kTitleBarH = 38;
constexpr int kMinW = 940;
constexpr int kMinH = 620;

constexpr UINT WM_TRAYICON       = WM_APP + 1;
constexpr UINT WM_SHOW_EXISTING  = WM_APP + 2;
constexpr UINT WM_TOAST_SHOW     = WM_APP + 3;
constexpr UINT WM_PULSE_ZONE     = WM_APP + 4;
constexpr UINT WM_TOGGLE_ENGINE  = WM_APP + 5;
constexpr UINT WM_PROFILE_SWITCH = WM_APP + 6;
constexpr UINT WM_MACRO_REC_UPD  = WM_APP + 7;
constexpr UINT WM_MACRO_ESC_STOP = WM_APP + 8;
constexpr UINT WM_EDGE_GLOW      = WM_APP + 9;
constexpr UINT_PTR kToastTimerId = 1;
constexpr UINT_PTR kPulseTimerId = 2;

enum class NavPage { Buttons = 0, ScrollSpeed = 1, Macros = 2, Profiles = 3, Settings = 4 };

enum EditId {
    ID_EDIT_SANDBOX1 = 3001,
    ID_EDIT_SANDBOX2 = 3002,
    ID_EDIT_PROF_NAME = 3003,
    ID_EDIT_PROF_PROC = 3004,
    ID_EDIT_MACRO_NAME = 3005,
};

enum TrayId {
    ID_TRAY_OPEN = 4001,
    ID_TRAY_TOGGLE = 4002,
    ID_TRAY_EXIT = 4003,
};

enum HitKind {
    HK_NONE = 0,
    HK_TITLE_MIN,
    HK_TITLE_MAX,
    HK_TITLE_CLOSE,
    HK_NAV,
    HK_MASTER_TOGGLE,
    HK_SCROLL_BADGE,
    // Buttons page
    HK_MOUSE_ZONE,
    HK_CHIP,
    HK_ADD_SCROLL,
    HK_SHOW_MORE_CLICKS,
    HK_BTN_ROW_ACTION,
    HK_BTN_ROW_CLEAR,
    HK_SCR_ROW_MODE,
    HK_SCR_ROW_ACTION,
    HK_SCR_ROW_DEL,
    // Scroll & Speed page
    HK_FIX_BLOCKERS,
    HK_QUICK_PRESET,
    HK_SLIDER,
    HK_TOGGLE_SUPER,
    HK_TOGGLE_REVERSE,
    HK_TOGGLE_SHIFTH,
    HK_TOGGLE_PRECISION,
    HK_TOGGLE_SWAP,
    HK_RESTORE_PC,
    // Profiles page
    HK_PROF_AUTOSWITCH,
    HK_PROF_NEW,
    HK_PROF_DUP,
    HK_PROF_DEL,
    HK_PROF_ITEM,
    HK_PROF_ACTIVATE,
    HK_PROF_ENABLE,
    HK_PROF_SAVE,
    // Macros page
    HK_MAC_NEW,
    HK_MAC_DUP,
    HK_MAC_DEL,
    HK_MAC_ITEM,
    HK_MAC_SAVE_NAME,
    HK_MAC_RECORD,
    HK_MAC_PLAY,
    HK_MAC_CLEAR,
    HK_MAC_TOGGLE_DELAYS,
    HK_MAC_TOGGLE_MOUSE,
    HK_MAC_TOGGLE_MOVE,
    HK_MAC_REPEAT_DEC,
    HK_MAC_REPEAT_INC,
    HK_MAC_ADD_DELAY_100,
    HK_MAC_ADD_DELAY_500,
    HK_MAC_STEP_DEL,
    // Settings page
    HK_SET_DEF_MODE,
    HK_SET_STARTWIN,
    HK_SET_STARTMIN,
    HK_SET_CLOSETRAY,
    HK_SET_TOAST,
    HK_SET_CONFIG_DIR,
    HK_SET_ADMIN,
    HK_SET_RESET,
};

struct HitRect {
    RectF r;
    HitKind kind = HK_NONE;
    int param = 0;
};

struct SliderDef {
    int id = 0;
    RectF track;
    float minVal = 0.0f;
    float maxVal = 1.0f;
    float step = 1.0f;
    float value = 0.0f;
};

enum SliderId {
    SL_SCROLL_LINES = 1,
    SL_SUPER_MULT = 2,
    SL_POINTER_SPEED = 3,
    SL_DBL_CLICK = 4,
    SL_HOLD_DELAY = 5,
};

// ──────────────────────────────────────────────────────────────────────────
//  Globals
// ──────────────────────────────────────────────────────────────────────────
HINSTANCE g_hInst = nullptr;
HWND g_mainWnd = nullptr;
HWND g_toastWnd = nullptr;
HICON g_appIcon = nullptr;
HFONT g_editFont = nullptr;
HBRUSH g_brInput = nullptr;
float g_dpiScale = 1.0f;
inline int Dp(float v) { return static_cast<int>(std::lround(v * g_dpiScale)); }
NOTIFYICONDATAW g_nid{};
HWINEVENTHOOK g_winEventHook = nullptr;
ULONG_PTR g_gdiplusToken = 0;

// Native dark edit boxes (only for actual text typing)
HWND g_editSandbox1 = nullptr;
HWND g_editSandbox2 = nullptr;
HWND g_editProfName = nullptr;
HWND g_editProfProc = nullptr;
HWND g_editMacroName = nullptr;

AppConfig g_cfg;
HookEngine g_engine;

NavPage g_page = NavPage::Buttons;
MouseTarget g_selectedTarget = MouseTarget::ScrollUp;
MouseTarget g_pulsedTarget = MouseTarget::ScrollUp;
bool g_pulseActive = false;
bool g_pulseTriggered = false;
bool g_showMoreClicks = false;
int g_editProfIdx = 0;
int g_editMacroIdx = 0;
bool g_recordMouseButtons = true;
bool g_recordMouseMove = true;
float g_macroStepsScrollY = 0.0f;
float g_macroStepsMaxScroll = 0.0f;
std::atomic<bool> g_macroStop{ false };
std::atomic<bool> g_macroPlaying{ false };
ScrollTriggerMode g_defaultScrollMode = ScrollTriggerMode::RightButtonChord;

// Live Windows mouse state (read-only on startup!)
int g_liveSpeed = 10;
int g_liveScrollLines = 3;
int g_liveDblClick = 500;
bool g_livePrecision = true;
bool g_liveSwap = false;

bool g_allowClose = false;
bool g_loading = true;
std::wstring g_toastMsg;
std::wstring g_lastFgProc;

// Interactive hit state
std::vector<HitRect> g_hits;
std::vector<SliderDef> g_sliders;
int g_hoverHitIdx = -1;
int g_activeSlider = 0;
float g_scrollSpeedScrollY = 0.0f; // optional scroll offset for Scroll & Speed if window is short
float g_scrollSpeedMaxScroll = 0.0f;
float g_settingsScrollY = 0.0f;
float g_settingsMaxScroll = 0.0f;

// ──────────────────────────────────────────────────────────────────────────
//  Helpers
// ──────────────────────────────────────────────────────────────────────────
Profile& ActiveProfile() {
    if (g_cfg.profiles.empty()) {
        Profile p;
        p.isDefault = true;
        g_cfg.profiles.push_back(p);
    }
    int idx = std::clamp(g_cfg.activeProfileIndex, 0, static_cast<int>(g_cfg.profiles.size()) - 1);
    g_cfg.activeProfileIndex = idx;
    return g_cfg.profiles[idx];
}

int CountScrollBlockers(const Profile& p) {
    int n = 0;
    for (const auto& m : p.mappings)
        if (m.BlocksNormalScroll()) ++n;
    return n;
}

int CountTargetMappings(const Profile& p, MouseTarget t) {
    int n = 0;
    for (const auto& m : p.mappings)
        if (m.button == t && m.enabled && m.action.IsConfigured()) ++n;
    return n;
}

void ReadLiveWindowsMouse() {
    g_liveSpeed = SystemCtrl::GetPointerSpeed();
    g_liveScrollLines = SystemCtrl::GetWheelScrollLines();
    g_liveDblClick = SystemCtrl::GetDoubleClickSpeed();
    g_livePrecision = SystemCtrl::GetPointerPrecision();
    g_liveSwap = SystemCtrl::GetButtonsSwapped();
}

void SyncEngineAndTray() {
    g_engine.UpdateConfig(g_cfg, ActiveProfile());
    std::wstring tip = L"ClickShift — ";
    tip += g_cfg.remappingEnabled ? L"Active" : L"Paused";
    tip += L" (";
    tip += ActiveProfile().name;
    tip += L")";
    wcsncpy_s(g_nid.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

void SaveAll() {
    ConfigStore::Save(g_cfg);
    SyncEngineAndTray();
}

void InvalidateMain() {
    if (g_mainWnd) InvalidateRect(g_mainWnd, nullptr, FALSE);
}

void AddHit(const RectF& r, HitKind k, int param = 0) {
    g_hits.push_back({ r, k, param });
}

bool IsHovered(HitKind k, int param = 0) {
    if (g_hoverHitIdx < 0 || g_hoverHitIdx >= static_cast<int>(g_hits.size())) return false;
    return g_hits[g_hoverHitIdx].kind == k && g_hits[g_hoverHitIdx].param == param;
}

// ──────────────────────────────────────────────────────────────────────────
//  GDI+ Drawing Primitives
// ──────────────────────────────────────────────────────────────────────────
void BuildRoundPath(GraphicsPath& path, const RectF& r, float rad) {
    float maxR = (std::min)(r.Width, r.Height) * 0.5f;
    float d = (std::min)(rad, maxR) * 2.0f;
    if (d <= 0.5f) {
        path.AddRectangle(r);
        return;
    }
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void BuildCustomRoundPath(GraphicsPath& path, const RectF& r, float tl, float tr, float br, float bl) {
    float half = (std::min)(r.Width, r.Height) * 0.5f;
    auto cl = [&](float v) { return (std::min)(v, half) * 2.0f; };
    float dTL = cl(tl), dTR = cl(tr), dBR = cl(br), dBL = cl(bl);
    if (dTL > 0.5f) path.AddArc(r.X, r.Y, dTL, dTL, 180.0f, 90.0f);
    else path.AddLine(r.X, r.Y, r.X, r.Y);
    if (dTR > 0.5f) path.AddArc(r.X + r.Width - dTR, r.Y, dTR, dTR, 270.0f, 90.0f);
    else path.AddLine(r.X + r.Width, r.Y, r.X + r.Width, r.Y);
    if (dBR > 0.5f) path.AddArc(r.X + r.Width - dBR, r.Y + r.Height - dBR, dBR, dBR, 0.0f, 90.0f);
    else path.AddLine(r.X + r.Width, r.Y + r.Height, r.X + r.Width, r.Y + r.Height);
    if (dBL > 0.5f) path.AddArc(r.X, r.Y + r.Height - dBL, dBL, dBL, 90.0f, 90.0f);
    else path.AddLine(r.X, r.Y + r.Height, r.X, r.Y + r.Height);
    path.CloseFigure();
}

void FillRoundRect(Graphics& g, const RectF& r, float rad, const Color& fill) {
    GraphicsPath p; BuildRoundPath(p, r, rad);
    SolidBrush br(fill);
    g.FillPath(&br, &p);
}

void DrawRoundBox(Graphics& g, const RectF& r, float rad, const Color& fill, const Color& stroke, float w = 1.0f) {
    GraphicsPath p; BuildRoundPath(p, r, rad);
    SolidBrush br(fill);
    g.FillPath(&br, &p);
    if (w > 0.0f && stroke.GetA() > 0) {
        Pen pen(stroke, w);
        g.DrawPath(&pen, &p);
    }
}

void DrawCustomRoundBox(Graphics& g, const RectF& r, float tl, float tr, float br_, float bl,
                        const Color& fill, const Color& stroke, float w = 1.0f) {
    GraphicsPath p; BuildCustomRoundPath(p, r, tl, tr, br_, bl);
    SolidBrush br(fill);
    g.FillPath(&br, &p);
    if (w > 0.0f && stroke.GetA() > 0) {
        Pen pen(stroke, w);
        g.DrawPath(&pen, &p);
    }
}

void DrawStr(Graphics& g, const std::wstring& s, const RectF& r, float px, int style,
             const Color& col, StringAlignment hAlign = StringAlignmentNear,
             StringAlignment vAlign = StringAlignmentCenter, bool wrap = false) {
    FontFamily ff(L"Segoe UI");
    Font font(&ff, px, style, UnitPixel);
    SolidBrush br(col);
    StringFormat fmt;
    fmt.SetAlignment(hAlign);
    fmt.SetLineAlignment(vAlign);
    if (!wrap) fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(s.c_str(), static_cast<int>(s.size()), &font, r, &fmt, &br);
}

void DrawToggle(Graphics& g, float x, float y, bool on, bool hovered, HitKind kind, int param = 0) {
    RectF pill(x, y, 42.0f, 22.0f);
    Color bg = on ? (hovered ? kAccentHover : kAccent) : (hovered ? kBgElevated : Hex(0x28, 0x34, 0x4A));
    Color border = on ? bg : kBorderStrong;
    DrawRoundBox(g, pill, 11.0f, bg, border, 1.0f);
    float knobX = on ? (x + 22.0f) : (x + 3.0f);
    SolidBrush kb(Color(255, 255, 255));
    g.FillEllipse(&kb, knobX, y + 3.0f, 16.0f, 16.0f);
    AddHit(RectF(x - 2, y - 2, 46.0f, 26.0f), kind, param);
}

void DrawToggleRow(Graphics& g, float x, float y, float w, const std::wstring& label,
                   bool on, HitKind kind, int param = 0) {
    bool hov = IsHovered(kind, param);
    DrawToggle(g, x, y, on, hov, kind, param);
    DrawStr(g, label, RectF(x + 52.0f, y - 1.0f, w - 52.0f, 24.0f), 12.5f, FontStyleRegular, kTextPrimary);
    AddHit(RectF(x, y - 2.0f, w, 26.0f), kind, param);
}

void DrawSlider(Graphics& g, int id, float x, float y, float w, float minVal, float maxVal, float step, float val) {
    RectF track(x, y + 7.0f, w, 4.0f);
    float t = (maxVal > minVal) ? std::clamp((val - minVal) / (maxVal - minVal), 0.0f, 1.0f) : 0.0f;
    FillRoundRect(g, track, 2.0f, Hex(0x28, 0x34, 0x4A));
    if (t > 0.01f) {
        RectF active(track.X, track.Y, w * t, 4.0f);
        FillRoundRect(g, active, 2.0f, kAccent);
    }
    float thumbX = x + w * t;
    float thumbY = y + 9.0f;
    bool hov = IsHovered(HK_SLIDER, id) || g_activeSlider == id;
    float rad = hov ? 8.5f : 7.0f;
    SolidBrush outer(kAccentHover);
    SolidBrush inner(Color(255, 255, 255));
    g.FillEllipse(&outer, thumbX - rad, thumbY - rad, rad * 2.0f, rad * 2.0f);
    g.FillEllipse(&inner, thumbX - (rad - 2.5f), thumbY - (rad - 2.5f), (rad - 2.5f) * 2.0f, (rad - 2.5f) * 2.0f);

    RectF hit(x - 6.0f, y - 3.0f, w + 12.0f, 24.0f);
    AddHit(hit, HK_SLIDER, id);
    g_sliders.push_back({ id, track, minVal, maxVal, step, val });
}

void DrawButton(Graphics& g, const RectF& r, const std::wstring& text, HitKind kind, int param,
                bool primary = false, bool dangerGhost = false, float fontPx = 12.5f) {
    bool hov = IsHovered(kind, param);
    if (primary) {
        DrawRoundBox(g, r, 8.0f, hov ? kAccentHover : kAccent, Color(0, 0, 0, 0), 0.0f);
        DrawStr(g, text, r, fontPx, FontStyleBold, Color(255, 255, 255), StringAlignmentCenter);
    } else if (dangerGhost) {
        DrawRoundBox(g, r, 7.0f, hov ? kDangerSoft : Color(0, 0, 0, 0),
                     hov ? kDanger : Color(0, 0, 0, 0), 1.0f);
        DrawStr(g, text, r, fontPx, FontStyleRegular, hov ? kDanger : kTextMuted, StringAlignmentCenter);
    } else {
        DrawRoundBox(g, r, 8.0f, hov ? kBgElevated : kBgSurfaceHover,
                     hov ? kBorderStrong : kBorderSubtle, 1.0f);
        DrawStr(g, text, r, fontPx, FontStyleRegular, kTextPrimary, StringAlignmentCenter);
    }
    AddHit(r, kind, param);
}

// ──────────────────────────────────────────────────────────────────────────
//  Toast HUD
// ──────────────────────────────────────────────────────────────────────────
void ShowToast(const std::wstring& msg) {
    if (!g_cfg.showToast || !g_toastWnd) return;
    g_toastMsg = msg;
    HDC hdc = GetDC(g_toastWnd);
    Graphics g(hdc);
    FontFamily ff(L"Segoe UI");
    Font font(&ff, 13.0f, FontStyleBold, UnitPixel);
    RectF bound;
    g.MeasureString(msg.c_str(), static_cast<int>(msg.size()), &font, PointF(0, 0), &bound);
    ReleaseDC(g_toastWnd, hdc);

    int w = static_cast<int>(bound.Width) + 46;
    int h = 40;
    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    SetWindowPos(g_toastWnd, HWND_TOPMOST, wa.left + (wa.right - wa.left - w) / 2,
        wa.bottom - h - 46, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_toastWnd, nullptr, TRUE);
    SetTimer(g_toastWnd, kToastTimerId, 1300, nullptr);
}

LRESULT CALLBACK ToastProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        Graphics g(mem);
        g.SetPageUnit(UnitPixel);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(Color(255, 11, 15, 23));
        RectF rf(1, 1, static_cast<float>(rc.right - 2), static_cast<float>(rc.bottom - 2));
        DrawRoundBox(g, rf, 12.0f, Hex(0x15, 0x1C, 0x2B), kAccent, 1.5f);
        DrawStr(g, g_toastMsg, rf, 13.0f, FontStyleBold, kTextPrimary, StringAlignmentCenter);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_TIMER && wp == kToastTimerId) {
        KillTimer(hwnd, kToastTimerId);
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ──────────────────────────────────────────────────────────────────────────
//  Popup Pickers (Preset & Scroll Trigger Mode)
// ──────────────────────────────────────────────────────────────────────────
bool PickActionMenu(ActionDef& outAction) {
    HMENU root = CreatePopupMenu();
    const auto& presets = GetPresets();
    std::vector<std::wstring> cats;
    std::vector<HMENU> subMenus;
    for (size_t i = 0; i < presets.size(); ++i) {
        int cIdx = -1;
        for (size_t c = 0; c < cats.size(); ++c) {
            if (cats[c] == presets[i].category) { cIdx = static_cast<int>(c); break; }
        }
        if (cIdx < 0) {
            cats.push_back(presets[i].category);
            subMenus.push_back(CreatePopupMenu());
            cIdx = static_cast<int>(cats.size()) - 1;
        }
        std::wstring itemText = presets[i].name;
        if (presets[i].hint && presets[i].hint[0]) {
            itemText += L"\t";
            itemText += presets[i].hint;
        }
        AppendMenuW(subMenus[cIdx], MF_STRING, 100 + static_cast<UINT>(i), itemText.c_str());
    }
    for (size_t c = 0; c < cats.size(); ++c)
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(subMenus[c]), cats[c].c_str());

    if (!g_cfg.macros.empty()) {
        AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
        HMENU macMenu = CreatePopupMenu();
        for (size_t i = 0; i < g_cfg.macros.size(); ++i) {
            AppendMenuW(macMenu, MF_STRING, 1000 + static_cast<UINT>(i), g_cfg.macros[i].name.c_str());
        }
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(macMenu), L"Macros");
    }

    POINT pt{}; GetCursorPos(&pt);
    UINT cmd = TrackPopupMenu(root, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTBUTTON, pt.x, pt.y, 0, g_mainWnd, nullptr);
    DestroyMenu(root);
    if (cmd >= 100 && cmd < 100 + presets.size()) {
        outAction.type = ActionType::Preset;
        outAction.preset = presets[cmd - 100].id;
        outAction.argument.clear();
        return true;
    }
    if (cmd >= 1000 && cmd < 1000 + g_cfg.macros.size()) {
        outAction.type = ActionType::Macro;
        outAction.argument = g_cfg.macros[cmd - 1000].name;
        return true;
    }
    return false;
}

bool PickScrollModeMenu(ScrollTriggerMode& outMode) {
    HMENU menu = CreatePopupMenu();
    for (int i = 0; i < static_cast<int>(ScrollTriggerMode::Count); ++i) {
        auto m = static_cast<ScrollTriggerMode>(i);
        std::wstring label = ScrollModeName(m);
        if (m == ScrollTriggerMode::AlwaysReplace)
            label = L"⚠ " + label;
        AppendMenuW(menu, MF_STRING, 200 + i, label.c_str());
    }
    POINT pt{}; GetCursorPos(&pt);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTBUTTON, pt.x, pt.y, 0, g_mainWnd, nullptr);
    DestroyMenu(menu);
    if (cmd >= 200 && cmd < 200 + static_cast<int>(ScrollTriggerMode::Count)) {
        outMode = static_cast<ScrollTriggerMode>(cmd - 200);
        return true;
    }
    return false;
}

// ──────────────────────────────────────────────────────────────────────────
//  Sidebar & Title Bar Rendering
// ──────────────────────────────────────────────────────────────────────────
void DrawBrandLogo(Graphics& g, float x, float y) {
    DrawRoundBox(g, RectF(x, y, 34, 34), 9.0f, kAccent, Color(0, 0, 0, 0), 0.0f);
    // White vector mouse outline inside 34x34 badge
    Pen pen(Color(255, 255, 255), 2.0f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    GraphicsPath mp;
    BuildRoundPath(mp, RectF(x + 10.0f, y + 7.5f, 14.0f, 19.0f), 7.0f);
    g.DrawPath(&pen, &mp);
    g.DrawLine(&pen, x + 17.0f, y + 11.5f, x + 17.0f, y + 16.0f);
}

void DrawNavIcon(Graphics& g, NavPage page, float cx, float cy, const Color& col) {
    Pen pen(col, 1.5f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    switch (page) {
        case NavPage::Buttons: {
            GraphicsPath p;
            BuildRoundPath(p, RectF(cx - 5.5f, cy - 7.5f, 11.0f, 15.0f), 5.5f);
            g.DrawPath(&pen, &p);
            g.DrawLine(&pen, cx, cy - 4.5f, cx, cy - 1.5f);
            break;
        }
        case NavPage::ScrollSpeed: {
            g.DrawLine(&pen, cx - 3.5f, cy - 6.0f, cx - 3.5f, cy + 5.0f);
            g.DrawLine(&pen, cx - 6.0f, cy - 3.5f, cx - 3.5f, cy - 6.0f);
            g.DrawLine(&pen, cx - 1.0f, cy - 3.5f, cx - 3.5f, cy - 6.0f);
            g.DrawLine(&pen, cx + 3.5f, cy - 5.0f, cx + 3.5f, cy + 6.0f);
            g.DrawLine(&pen, cx + 1.0f, cy + 3.5f, cx + 3.5f, cy + 6.0f);
            g.DrawLine(&pen, cx + 6.0f, cy + 3.5f, cx + 3.5f, cy + 6.0f);
            break;
        }
        case NavPage::Macros: {
            PointF pts[4] = {
                PointF(cx + 1.5f, cy - 7.0f),
                PointF(cx - 4.5f, cy + 0.5f),
                PointF(cx + 0.5f, cy + 0.5f),
                PointF(cx - 1.5f, cy + 7.0f),
            };
            g.DrawLines(&pen, pts, 4);
            break;
        }
        case NavPage::Profiles: {
            GraphicsPath p;
            BuildRoundPath(p, RectF(cx - 7.0f, cy - 4.5f, 14.0f, 10.5f), 2.0f);
            g.DrawPath(&pen, &p);
            g.DrawLine(&pen, cx - 7.0f, cy - 2.0f, cx - 2.0f, cy - 2.0f);
            break;
        }
        case NavPage::Settings: {
            g.DrawEllipse(&pen, cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
            g.DrawEllipse(&pen, cx - 2.0f, cy - 2.0f, 4.0f, 4.0f);
            break;
        }
    }
}

void DrawSidebar(Graphics& g, float winH) {
    // Sidebar background + right divider
    SolidBrush sb(kBgSidebar);
    g.FillRectangle(&sb, 0.0f, 0.0f, static_cast<float>(kSidebarW), winH);
    Pen div(kBorderSubtle, 1.0f);
    g.DrawLine(&div, static_cast<float>(kSidebarW), 0.0f, static_cast<float>(kSidebarW), winH);

    // Brand header
    DrawBrandLogo(g, 18.0f, 18.0f);
    DrawStr(g, L"ClickShift", RectF(63, 16, 140, 20), 15.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Mouse Utility", RectF(63, 35, 140, 15), 10.5f, FontStyleRegular, kTextMuted);

    // 5-item Navigation
    const struct { NavPage p; const wchar_t* label; } items[] = {
        { NavPage::Buttons, L"Buttons" },
        { NavPage::ScrollSpeed, L"Scroll & Speed" },
        { NavPage::Macros, L"Macros" },
        { NavPage::Profiles, L"App Profiles" },
        { NavPage::Settings, L"Settings" },
    };

    float ny = 82.0f;
    for (const auto& it : items) {
        int id = static_cast<int>(it.p);
        RectF r(12.0f, ny, kSidebarW - 24.0f, 40.0f);
        bool active = (g_page == it.p);
        bool hov = IsHovered(HK_NAV, id);
        if (active) {
            DrawRoundBox(g, r, 9.0f, kAccentSoft, Color(60, 59, 130, 246), 1.0f);
            FillRoundRect(g, RectF(r.X + 1.0f, r.Y + 9.0f, 3.0f, 22.0f), 1.5f, kAccent);
        } else if (hov) {
            FillRoundRect(g, r, 9.0f, kBgSurfaceHover);
        }
        Color ic = active ? kAccentHover : kTextSecondary;
        DrawNavIcon(g, it.p, r.X + 20.0f, r.Y + 20.0f, ic);
        DrawStr(g, it.label, RectF(r.X + 40.0f, r.Y, r.Width - 48.0f, r.Height),
                13.0f, active ? FontStyleBold : FontStyleRegular,
                active ? kTextPrimary : kTextSecondary);
        AddHit(r, HK_NAV, id);
        ny += 45.0f;
    }

    // Bottom Status Card
    int blockers = CountScrollBlockers(ActiveProfile());
    float cardH = blockers > 0 ? 122.0f : 92.0f;
    RectF card(12.0f, winH - cardH - 14.0f, kSidebarW - 24.0f, cardH);
    DrawRoundBox(g, card, 11.0f, kBgSurface, kBorderSubtle, 1.0f);

    DrawStr(g, L"ClickShift", RectF(card.X + 13, card.Y + 12, 110, 16), 11.5f, FontStyleBold, kTextPrimary);
    DrawStr(g, g_cfg.remappingEnabled ? L"Active" : L"Paused",
            RectF(card.X + 13, card.Y + 29, 110, 15), 10.5f, FontStyleRegular,
            g_cfg.remappingEnabled ? kSuccess : kWarning);
    DrawToggle(g, card.X + card.Width - 55.0f, card.Y + 18.0f, g_cfg.remappingEnabled,
               IsHovered(HK_MASTER_TOGGLE), HK_MASTER_TOGGLE);

    if (blockers > 0) {
        RectF badge(card.X + 12, card.Y + 52, card.Width - 24, 24);
        bool bhov = IsHovered(HK_SCROLL_BADGE);
        DrawRoundBox(g, badge, 7.0f, bhov ? Hex(0x4C, 0x35, 0x0E) : kWarningSoft, kWarning, 1.0f);
        DrawStr(g, L"⚠ Scroll Blocked", badge, 10.5f, FontStyleBold, kWarning, StringAlignmentCenter);
        AddHit(badge, HK_SCROLL_BADGE);
    }

    std::wstring hint = L"Pause: " + g_cfg.panicHotkey.ToString();
    DrawStr(g, hint, RectF(card.X, card.Y + card.Height - 24, card.Width, 16),
            10.0f, FontStyleRegular, kTextMuted, StringAlignmentCenter);
}

void DrawTitleBar(Graphics& g, float winW) {
    std::wstring top = L"Profile: " + ActiveProfile().name;
    DrawStr(g, top, RectF(kSidebarW + 22.0f, 0.0f, 400.0f, static_cast<float>(kTitleBarH)),
            11.5f, FontStyleRegular, kTextMuted);

    float bx = winW - 46.0f * 3.0f;
    // Minimize
    RectF rMin(bx, 0, 46, static_cast<float>(kTitleBarH));
    if (IsHovered(HK_TITLE_MIN)) FillRoundRect(g, rMin, 0, kBgSurfaceHover);
    DrawStr(g, L"─", rMin, 12.0f, FontStyleRegular, kTextSecondary, StringAlignmentCenter);
    AddHit(rMin, HK_TITLE_MIN);

    // Maximize
    RectF rMax(bx + 46, 0, 46, static_cast<float>(kTitleBarH));
    if (IsHovered(HK_TITLE_MAX)) FillRoundRect(g, rMax, 0, kBgSurfaceHover);
    DrawStr(g, IsZoomed(g_mainWnd) ? L"❐" : L"☐", rMax, 12.0f, FontStyleRegular, kTextSecondary, StringAlignmentCenter);
    AddHit(rMax, HK_TITLE_MAX);

    // Close
    RectF rCls(bx + 92, 0, 46, static_cast<float>(kTitleBarH));
    if (IsHovered(HK_TITLE_CLOSE)) FillRoundRect(g, rCls, 0, kDanger);
    DrawStr(g, L"✕", rCls, 12.0f, FontStyleRegular, IsHovered(HK_TITLE_CLOSE) ? Color(255, 255, 255) : kTextSecondary, StringAlignmentCenter);
    AddHit(rCls, HK_TITLE_CLOSE);
}

// ──────────────────────────────────────────────────────────────────────────
//  Interactive Vector Mouse Diagram (matches MouseDiagramControl.xaml)
// ──────────────────────────────────────────────────────────────────────────
void DrawMouseDiagram(Graphics& g, float ox, float oy) {
    // Subtle radial blue glow behind mouse
    GraphicsPath glowPath;
    glowPath.AddEllipse(ox + 30.0f, oy + 46.0f, 260.0f, 320.0f);
    PathGradientBrush pgb(&glowPath);
    pgb.SetCenterColor(Hex(0x3B, 0x82, 0xF6, 46));
    Color surround[] = { Hex(0x3B, 0x82, 0xF6, 0) };
    int cnt = 1;
    pgb.SetSurroundColors(surround, &cnt);
    g.FillEllipse(&pgb, ox + 30.0f, oy + 46.0f, 260.0f, 320.0f);

    // Mouse cable
    Pen cablePen(kMouseOutline, 3.0f);
    cablePen.SetStartCap(LineCapRound);
    g.DrawBezier(&cablePen, ox + 160, oy + 20, ox + 160, oy + 8, ox + 154, oy + 4, ox + 146, oy + 2);

    auto zoneColors = [&](MouseTarget t, bool isWheel = false) -> std::pair<Color, Color> {
        bool sel = (g_selectedTarget == t);
        bool hov = IsHovered(HK_MOUSE_ZONE, static_cast<int>(t));
        bool pul = (g_pulseActive && g_pulsedTarget == t);
        if (pul) return { g_pulseTriggered ? kSuccessSoft : kAccentSoft, g_pulseTriggered ? kSuccess : kAccentHover };
        if (sel) return { kAccentSoft, kAccent };
        if (hov) return { kMouseZoneHover, kAccentHover };
        return { isWheel ? kScrollWheelBg : kMouseZone, kMouseOutline };
    };

    // Side Buttons X2 & X1
    {
        RectF r(ox + 54, oy + 122, 18, 56);
        auto [fl, st] = zoneColors(MouseTarget::XButton2);
        DrawCustomRoundBox(g, r, 7, 3, 3, 7, fl, st, 1.5f);
        DrawStr(g, L"X2", r, 8.5f, FontStyleBold, kTextSecondary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::XButton2));
    }
    {
        RectF r(ox + 54, oy + 186, 18, 60);
        auto [fl, st] = zoneColors(MouseTarget::XButton1);
        DrawCustomRoundBox(g, r, 7, 3, 3, 7, fl, st, 1.5f);
        DrawStr(g, L"X1", r, 8.5f, FontStyleBold, kTextSecondary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::XButton1));
    }

    // Main Mouse Body shell
    DrawCustomRoundBox(g, RectF(ox + 70, oy + 36, 180, 356), 86, 86, 90, 90, kMouseBody, kMouseOutline, 2.0f);

    // Palm Accent logo
    Pen logoPen(Hex(0x3B, 0x82, 0xF6, 90), 1.8f);
    g.DrawEllipse(&logoPen, ox + 146, oy + 286, 28.0f, 28.0f);
    SolidBrush logoDot(Hex(0x3B, 0x82, 0xF6, 115));
    g.FillEllipse(&logoDot, ox + 156, oy + 296, 8.0f, 8.0f);

    const auto& ap = ActiveProfile();

    // Left Click Zone (LMB)
    {
        RectF r(ox + 74, oy + 40, 82, 154);
        auto [fl, st] = zoneColors(MouseTarget::Left);
        DrawCustomRoundBox(g, r, 80, 14, 6, 8, fl, st, 1.5f);
        DrawStr(g, L"LMB", RectF(r.X, r.Y + r.Height - 44, r.Width, 18), 12.0f, FontStyleBold, kTextPrimary, StringAlignmentCenter);
        int c = CountTargetMappings(ap, MouseTarget::Left);
        if (c > 0) DrawStr(g, std::to_wstring(c) + L" set", RectF(r.X, r.Y + r.Height - 26, r.Width, 14), 10.0f, FontStyleRegular, kAccentHover, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::Left));
    }

    // Right Click Zone (RMB)
    {
        RectF r(ox + 164, oy + 40, 82, 154);
        auto [fl, st] = zoneColors(MouseTarget::Right);
        DrawCustomRoundBox(g, r, 14, 80, 8, 6, fl, st, 1.5f);
        DrawStr(g, L"RMB", RectF(r.X, r.Y + r.Height - 44, r.Width, 18), 12.0f, FontStyleBold, kTextPrimary, StringAlignmentCenter);
        int c = CountTargetMappings(ap, MouseTarget::Right);
        if (c > 0) DrawStr(g, std::to_wstring(c) + L" set", RectF(r.X, r.Y + r.Height - 26, r.Width, 14), 10.0f, FontStyleRegular, kAccentHover, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::Right));
    }

    // Scroll Wheel Housing
    DrawRoundBox(g, RectF(ox + 140, oy + 58, 40, 124), 20.0f, kBgBase, kMouseOutline, 1.5f);

    // Scroll Up
    {
        RectF r(ox + 144, oy + 62, 32, 34);
        auto [fl, st] = zoneColors(MouseTarget::ScrollUp, true);
        DrawCustomRoundBox(g, r, 15, 15, 4, 4, fl, st, 1.2f);
        DrawStr(g, L"▲", r, 11.0f, FontStyleRegular, kTextPrimary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::ScrollUp));
    }
    // Middle Click
    {
        RectF r(ox + 144, oy + 100, 32, 40);
        auto [fl, st] = zoneColors(MouseTarget::Middle, true);
        DrawRoundBox(g, r, 4.0f, fl, st, 1.2f);
        DrawStr(g, L"MMB", r, 8.5f, FontStyleBold, kTextPrimary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::Middle));
    }
    // Scroll Down
    {
        RectF r(ox + 144, oy + 144, 32, 34);
        auto [fl, st] = zoneColors(MouseTarget::ScrollDown, true);
        DrawCustomRoundBox(g, r, 4, 4, 15, 15, fl, st, 1.2f);
        DrawStr(g, L"▼", r, 11.0f, FontStyleRegular, kTextPrimary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::ScrollDown));
    }

    // Tilt Left & Right
    {
        RectF r(ox + 114, oy + 108, 22, 24);
        auto [fl, st] = zoneColors(MouseTarget::TiltLeft);
        DrawRoundBox(g, r, 6.0f, fl, st, 1.0f);
        DrawStr(g, L"◀", r, 9.0f, FontStyleRegular, kTextSecondary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::TiltLeft));
    }
    {
        RectF r(ox + 184, oy + 108, 22, 24);
        auto [fl, st] = zoneColors(MouseTarget::TiltRight);
        DrawRoundBox(g, r, 6.0f, fl, st, 1.0f);
        DrawStr(g, L"▶", r, 9.0f, FontStyleRegular, kTextSecondary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(MouseTarget::TiltRight));
    }

    // Callout badges
    auto drawBadge = [&](float bx, float by, float bw, const std::wstring& txt, MouseTarget t, bool accent) {
        RectF r(ox + bx, oy + by, bw, 22);
        bool sel = (g_selectedTarget == t);
        Color bg = (accent || sel) ? kAccentSoft : kBgSurface;
        Color bd = (accent || sel) ? kAccent : kBorderStrong;
        DrawRoundBox(g, r, 6.0f, bg, bd, 1.0f);
        DrawStr(g, txt, r, 10.0f, FontStyleBold, (accent || sel) ? kTextPrimary : kTextSecondary, StringAlignmentCenter);
        AddHit(r, HK_MOUSE_ZONE, static_cast<int>(t));
    };

    drawBadge(190, 4, 58, L"Scroll ↑", MouseTarget::ScrollUp, true);
    drawBadge(2, 138, 42, L"X2", MouseTarget::XButton2, CountTargetMappings(ap, MouseTarget::XButton2) > 0);
    drawBadge(2, 204, 42, L"X1", MouseTarget::XButton1, CountTargetMappings(ap, MouseTarget::XButton1) > 0);
    drawBadge(256, 152, 58, L"Scroll ↓", MouseTarget::ScrollDown, true);
    drawBadge(256, 107, 48, L"MMB", MouseTarget::Middle, CountTargetMappings(ap, MouseTarget::Middle) > 0);

    DrawStr(g, L"Click any button or wheel zone to configure",
            RectF(ox, oy + 398, 320, 18), 11.0f, FontStyleRegular, kTextMuted, StringAlignmentCenter);
}

// ──────────────────────────────────────────────────────────────────────────
//  View 1: Buttons (MouseMapView.xaml)
// ──────────────────────────────────────────────────────────────────────────
void DrawButtonsView(Graphics& g, float x, float y, float w, float h) {
    float padX = 26.0f;
    float cx = x + padX;
    float cw = w - padX * 2.0f;
    float cy = y + 14.0f;

    // Header
    DrawStr(g, L"Buttons", RectF(cx, cy, 300, 30), 22.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Click any part of the mouse to choose what it does.",
            RectF(cx, cy + 31, 460, 18), 12.5f, FontStyleRegular, kTextSecondary);

    // Top-right Profile Badge
    std::wstring profName = ActiveProfile().name;
    float badgeW = (std::max)(150.0f, 70.0f + profName.size() * 6.8f);
    RectF pBadge(cx + cw - badgeW, cy + 8, badgeW, 32);
    DrawRoundBox(g, pBadge, 10.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Profile:  " + profName, pBadge, 12.0f, FontStyleBold, kAccentHover, StringAlignmentCenter);

    float colY = cy + 68.0f;
    float leftW = 352.0f;
    float gap = 20.0f;
    float rightX = cx + leftW + gap;
    float rightW = cw - leftW - gap;

    // Left Card: Interactive Mouse + 3x3 chips
    float leftCardH = 548.0f;
    DrawRoundBox(g, RectF(cx, colY, leftW, leftCardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawMouseDiagram(g, cx + (leftW - 320.0f) * 0.5f, colY + 10.0f);

    const struct { MouseTarget t; const wchar_t* lbl; } chips[9] = {
        { MouseTarget::Left, L"Left" },
        { MouseTarget::Middle, L"Wheel" },
        { MouseTarget::Right, L"Right" },
        { MouseTarget::ScrollUp, L"Scroll ↑" },
        { MouseTarget::ScrollDown, L"Scroll ↓" },
        { MouseTarget::XButton1, L"Back" },
        { MouseTarget::XButton2, L"Forward" },
        { MouseTarget::TiltLeft, L"Tilt ←" },
        { MouseTarget::TiltRight, L"Tilt →" },
    };

    float chipAreaY = colY + 436.0f;
    float chipW = (leftW - 28.0f - 12.0f) / 3.0f;
    for (int i = 0; i < 9; ++i) {
        int col = i % 3, row = i / 3;
        RectF cr(cx + 14.0f + col * (chipW + 6.0f), chipAreaY + row * 34.0f, chipW, 28.0f);
        bool sel = (g_selectedTarget == chips[i].t);
        bool hov = IsHovered(HK_CHIP, static_cast<int>(chips[i].t));
        DrawRoundBox(g, cr, 7.0f,
                     sel ? kAccentSoft : (hov ? kBgElevated : kBgSurfaceHover),
                     sel ? kAccent : (hov ? kBorderStrong : kBorderSubtle), 1.0f);
        DrawStr(g, chips[i].lbl, cr, 11.5f, sel ? FontStyleBold : FontStyleRegular,
                sel ? kTextPrimary : kTextSecondary, StringAlignmentCenter);
        AddHit(cr, HK_CHIP, static_cast<int>(chips[i].t));
    }

    // Right Card: Selected Zone Actions
    bool isScroll = static_cast<int>(g_selectedTarget) >= static_cast<int>(MouseTarget::ScrollUp);
    auto& ap = ActiveProfile();

    // Pre-calc height
    int scrollCount = 0;
    bool hasBlocker = false;
    for (const auto& m : ap.mappings) {
        if (m.button == g_selectedTarget) {
            ++scrollCount;
            if (m.BlocksNormalScroll()) hasBlocker = true;
        }
    }

    float rightCardH = isScroll
        ? (std::max)(220.0f, 110.0f + (hasBlocker ? 54.0f : 0.0f) + (std::max)(1, scrollCount) * 58.0f)
        : (g_showMoreClicks ? 450.0f : 360.0f);
    rightCardH = (std::min)(rightCardH, h - (colY - y) - 20.0f);

    DrawRoundBox(g, RectF(rightX, colY, rightW, rightCardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);

    DrawStr(g, TargetName(g_selectedTarget), RectF(rightX + 20, colY + 18, rightW - 160, 26),
            19.0f, FontStyleBold, kTextPrimary);
    std::wstring desc = isScroll
        ? L"Add shortcuts triggered while using this wheel direction."
        : L"Choose what happens for single, multi-click, or hold.";
    DrawStr(g, desc, RectF(rightX + 20, colY + 46, rightW - 160, 18), 12.0f, FontStyleRegular, kTextSecondary);

    float ry = colY + 78.0f;

    if (isScroll) {
        DrawButton(g, RectF(rightX + rightW - 134, colY + 22, 114, 32), L"+ Add Action", HK_ADD_SCROLL, 0, true, false, 12.0f);

        if (hasBlocker) {
            RectF warn(rightX + 20, ry, rightW - 40, 44);
            DrawRoundBox(g, warn, 9.0f, kWarningSoft, kWarning, 1.0f);
            DrawStr(g, L"⚠ 'Always Replace' stops normal scrolling. Pick 'Right-Click + Scroll' or 'Alt + Scroll' to keep scrolling.",
                    RectF(warn.X + 12, warn.Y + 4, warn.Width - 24, warn.Height - 8),
                    11.5f, FontStyleRegular, kWarning, StringAlignmentNear, StringAlignmentCenter, true);
            ry += 56.0f;
        }

        int shown = 0;
        for (size_t i = 0; i < ap.mappings.size(); ++i) {
            const auto& m = ap.mappings[i];
            if (m.button != g_selectedTarget) continue;
            if (ry + 50 > colY + rightCardH - 12) break;

            RectF row(rightX + 20, ry, rightW - 40, 48);
            DrawRoundBox(g, row, 10.0f, kBgInput, m.BlocksNormalScroll() ? kWarning : kBorderSubtle, 1.0f);

            // Trigger mode dropdown pill
            RectF modeR(row.X + 10, row.Y + 9, (std::min)(195.0f, row.Width * 0.42f), 30);
            bool mHov = IsHovered(HK_SCR_ROW_MODE, static_cast<int>(i));
            DrawRoundBox(g, modeR, 7.0f, mHov ? kBgElevated : kBgSurfaceHover,
                         m.BlocksNormalScroll() ? kWarning : (mHov ? kAccent : kBorderSubtle), 1.0f);
            DrawStr(g, std::wstring(ScrollModeName(m.scrollMode)) + L" ▾",
                    RectF(modeR.X + 8, modeR.Y, modeR.Width - 16, modeR.Height),
                    11.5f, FontStyleBold, m.BlocksNormalScroll() ? kWarning : kTextPrimary);
            AddHit(modeR, HK_SCR_ROW_MODE, static_cast<int>(i));

            DrawStr(g, L"→", RectF(modeR.X + modeR.Width + 4, row.Y, 22, row.Height),
                    13.0f, FontStyleRegular, kTextMuted, StringAlignmentCenter);

            // Action picker pill
            float actX = modeR.X + modeR.Width + 28;
            float actW = row.X + row.Width - actX - 46;
            RectF actR(actX, row.Y + 9, actW, 30);
            bool aHov = IsHovered(HK_SCR_ROW_ACTION, static_cast<int>(i));
            DrawRoundBox(g, actR, 7.0f, aHov ? kAccentSoft : kBgSurface,
                         aHov ? kAccent : kBorderSubtle, 1.0f);
            DrawStr(g, m.action.Summary(), RectF(actR.X + 10, actR.Y, actR.Width - 20, actR.Height),
                    12.0f, FontStyleBold, kAccentHover);
            AddHit(actR, HK_SCR_ROW_ACTION, static_cast<int>(i));

            // Delete
            DrawButton(g, RectF(row.X + row.Width - 38, row.Y + 10, 28, 28),
                       L"✕", HK_SCR_ROW_DEL, static_cast<int>(i), false, true, 11.5f);

            ry += 56.0f;
            ++shown;
        }
        if (shown == 0) {
            RectF empty(rightX + 20, ry + 8, rightW - 40, 74);
            DrawRoundBox(g, empty, 10.0f, kBgInput, kBorderSubtle, 1.0f);
            DrawStr(g, L"No shortcuts mapped to this wheel action yet.\nClick '+ Add Action' to add one without blocking normal scrolling.",
                    empty, 12.0f, FontStyleRegular, kTextMuted, StringAlignmentCenter, StringAlignmentCenter, true);
        }
    } else {
        const ClickCadence listFull[] = {
            ClickCadence::Single, ClickCadence::Double, ClickCadence::Triple,
            ClickCadence::Hold, ClickCadence::Quadruple, ClickCadence::Quintuple
        };
        int count = g_showMoreClicks ? 6 : 4;
        for (int i = 0; i < count; ++i) {
            ClickCadence cad = listFull[i];
            int cId = static_cast<int>(cad);
            const ButtonMapping* found = nullptr;
            for (const auto& m : ap.mappings)
                if (m.button == g_selectedTarget && m.cadence == cad) { found = &m; break; }

            RectF row(rightX + 20, ry, rightW - 40, 48);
            DrawRoundBox(g, row, 10.0f, kBgInput, kBorderSubtle, 1.0f);

            RectF pill(row.X + 10, row.Y + 10, 96, 28);
            DrawRoundBox(g, pill, 7.0f, found ? kAccentSoft : kBgSurface,
                         found ? kAccent : kBorderSubtle, 1.0f);
            DrawStr(g, CadenceName(cad), pill, 11.5f, FontStyleBold,
                    found ? kAccentHover : kTextSecondary, StringAlignmentCenter);

            float actX = row.X + 120;
            float actW = row.Width - 170;
            RectF actR(actX, row.Y + 9, actW, 30);
            bool aHov = IsHovered(HK_BTN_ROW_ACTION, cId);
            DrawRoundBox(g, actR, 7.0f, aHov ? kBgElevated : kBgSurface,
                         aHov ? kAccent : kBorderSubtle, 1.0f);
            std::wstring label = found ? found->action.Summary() : L"Default (Unchanged)  —  Click to assign";
            DrawStr(g, label, RectF(actR.X + 12, actR.Y, actR.Width - 20, actR.Height),
                    12.0f, found ? FontStyleBold : FontStyleRegular,
                    found ? kTextPrimary : kTextMuted);
            AddHit(actR, HK_BTN_ROW_ACTION, cId);

            if (found) {
                DrawButton(g, RectF(row.X + row.Width - 38, row.Y + 10, 28, 28),
                           L"✕", HK_BTN_ROW_CLEAR, cId, false, true, 11.5f);
            }
            ry += 56.0f;
        }
        DrawButton(g, RectF(rightX + 20, ry + 4, 168, 30),
                   g_showMoreClicks ? L"Hide 4× and 5× clicks" : L"Show 4× and 5× clicks",
                   HK_SHOW_MORE_CLICKS, 0, false, false, 11.5f);
    }
}

// ──────────────────────────────────────────────────────────────────────────
//  View 2: Scroll & Speed (ScrollStudioView.xaml)
// ──────────────────────────────────────────────────────────────────────────
void DrawScrollSpeedView(Graphics& g, float x, float y, float w, float h) {
    float padX = 26.0f;
    float cx = x + padX;
    float cw = w - padX * 2.0f;
    float cy = y + 14.0f - g_scrollSpeedScrollY;

    // Clip content area below title bar
    Region oldClip;
    g.GetClip(&oldClip);
    g.SetClip(RectF(x, y, w, h));

    DrawStr(g, L"Scroll & Speed", RectF(cx, cy, 400, 30), 22.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Set quick wheel shortcuts, scroll feel, and mouse speed.",
            RectF(cx, cy + 31, 500, 18), 12.5f, FontStyleRegular, kTextSecondary);
    cy += 60.0f;

    auto& ap = ActiveProfile();
    if (CountScrollBlockers(ap) > 0) {
        RectF ban(cx, cy, cw, 46);
        DrawRoundBox(g, ban, 10.0f, kWarningSoft, kWarning, 1.0f);
        DrawStr(g, L"⚠ A scroll mapping is blocking normal scrolling.",
                RectF(ban.X + 14, ban.Y, ban.Width - 230, ban.Height), 12.5f, FontStyleBold, kWarning);
        DrawButton(g, RectF(ban.X + ban.Width - 210, ban.Y + 8, 198, 30),
                   L"Switch to Right-Click + Scroll", HK_FIX_BLOCKERS, 0, true, false, 11.5f);
        cy += 58.0f;
    }

    // Quick Wheel Shortcuts Card
    DrawRoundBox(g, RectF(cx, cy, cw, 182), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Quick Wheel Shortcuts", RectF(cx + 20, cy + 16, cw - 40, 22), 15.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"One click sets Scroll Up & Scroll Down without affecting normal scrolling.",
            RectF(cx + 20, cy + 38, cw - 40, 16), 12.0f, FontStyleRegular, kTextSecondary);

    const struct { const wchar_t* title; const wchar_t* sub; } qItems[6] = {
        { L"Copy / Paste", L"Right-Click + Wheel" },
        { L"Copy / Paste", L"Alt + Wheel" },
        { L"Copy / Paste", L"Ctrl + Wheel" },
        { L"Copy / Paste (No Key)", L"Quick Double Flick" },
        { L"Volume Up / Down", L"Alt + Wheel" },
        { L"Switch Tabs", L"Right-Click + Wheel" },
    };

    float qGap = 10.0f;
    float qw = (cw - 40.0f - qGap * 2.0f) / 3.0f;
    for (int i = 0; i < 6; ++i) {
        int col = i % 3, row = i / 3;
        RectF qr(cx + 20 + col * (qw + qGap), cy + 66 + row * 54, qw, 46);
        bool hov = IsHovered(HK_QUICK_PRESET, i);
        DrawRoundBox(g, qr, 8.0f, hov ? kBgElevated : kBgSurfaceHover,
                     hov ? kAccent : kBorderSubtle, 1.0f);
        DrawStr(g, qItems[i].title, RectF(qr.X + 12, qr.Y + 6, qr.Width - 20, 17), 12.5f, FontStyleBold, kTextPrimary);
        DrawStr(g, qItems[i].sub, RectF(qr.X + 12, qr.Y + 24, qr.Width - 20, 15), 11.0f, FontStyleRegular, kTextMuted);
        AddHit(qr, HK_QUICK_PRESET, i);
    }
    cy += 198.0f;

    // Side-by-side Scroll Feel & Mouse Speed
    float halfW = (cw - 16.0f) * 0.5f;
    float cardH = 264.0f;

    // Left Card: Scroll Feel
    DrawRoundBox(g, RectF(cx, cy, halfW, cardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Scroll Feel", RectF(cx + 20, cy + 16, halfW - 40, 22), 15.0f, FontStyleBold, kTextPrimary);

    DrawStr(g, L"Lines per Scroll Notch", RectF(cx + 20, cy + 48, halfW - 100, 16), 12.5f, FontStyleRegular, kTextSecondary);
    DrawStr(g, std::to_wstring(g_liveScrollLines) + L" lines",
            RectF(cx + halfW - 90, cy + 48, 70, 16), 12.5f, FontStyleBold, kAccentHover, StringAlignmentFar);
    DrawSlider(g, SL_SCROLL_LINES, cx + 20, cy + 68, halfW - 40, 1, 15, 1, static_cast<float>(g_liveScrollLines));

    DrawToggleRow(g, cx + 20, cy + 104, halfW - 40, L"Faster Scrolling (Super Scroll)", ap.superScrollEnabled, HK_TOGGLE_SUPER);

    wchar_t mbuf[32];
    swprintf(mbuf, 32, L"%.1f×", ap.superScrollMultiplier);
    DrawStr(g, L"Scroll Boost", RectF(cx + 20, cy + 138, halfW - 100, 16), 12.0f, FontStyleRegular, kTextSecondary);
    DrawStr(g, mbuf, RectF(cx + halfW - 90, cy + 138, 70, 16), 12.0f, FontStyleBold, kTextPrimary, StringAlignmentFar);
    DrawSlider(g, SL_SUPER_MULT, cx + 20, cy + 157, halfW - 40, 1.0f, 5.0f, 0.2f, static_cast<float>(ap.superScrollMultiplier));

    DrawToggleRow(g, cx + 20, cy + 192, halfW - 40, L"Reverse Scroll Direction", ap.reverseScroll, HK_TOGGLE_REVERSE);
    DrawToggleRow(g, cx + 20, cy + 226, halfW - 40, L"Shift + Scroll moves sideways", ap.shiftScrollHorizontal, HK_TOGGLE_SHIFTH);

    // Right Card: Mouse Speed
    float rx = cx + halfW + 16.0f;
    DrawRoundBox(g, RectF(rx, cy, halfW, cardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Mouse Speed", RectF(rx + 20, cy + 16, halfW - 40, 22), 15.0f, FontStyleBold, kTextPrimary);

    DrawStr(g, L"Pointer Speed", RectF(rx + 20, cy + 48, halfW - 100, 16), 12.5f, FontStyleRegular, kTextSecondary);
    DrawStr(g, std::to_wstring(g_liveSpeed) + L" / 20",
            RectF(rx + halfW - 90, cy + 48, 70, 16), 12.5f, FontStyleBold, kAccentHover, StringAlignmentFar);
    DrawSlider(g, SL_POINTER_SPEED, rx + 20, cy + 68, halfW - 40, 1, 20, 1, static_cast<float>(g_liveSpeed));

    DrawStr(g, L"Double-Click Speed", RectF(rx + 20, cy + 100, halfW - 100, 16), 12.5f, FontStyleRegular, kTextSecondary);
    DrawStr(g, std::to_wstring(g_liveDblClick) + L" ms",
            RectF(rx + halfW - 90, cy + 100, 70, 16), 12.5f, FontStyleBold, kTextPrimary, StringAlignmentFar);
    DrawSlider(g, SL_DBL_CLICK, rx + 20, cy + 119, halfW - 40, 200, 900, 50, static_cast<float>(g_liveDblClick));

    DrawStr(g, L"Hold Delay", RectF(rx + 20, cy + 149, halfW - 100, 16), 12.5f, FontStyleRegular, kTextSecondary);
    DrawStr(g, std::to_wstring(g_cfg.holdDurationMs) + L" ms",
            RectF(rx + halfW - 90, cy + 149, 70, 16), 12.5f, FontStyleBold, kTextPrimary, StringAlignmentFar);
    DrawSlider(g, SL_HOLD_DELAY, rx + 20, cy + 168, halfW - 40, 250, 2500, 50, static_cast<float>(g_cfg.holdDurationMs));

    DrawToggleRow(g, rx + 20, cy + 196, (halfW - 40) * 0.5f, L"Enhance Precision", g_livePrecision, HK_TOGGLE_PRECISION);
    DrawToggleRow(g, rx + 20 + (halfW - 40) * 0.5f, cy + 196, (halfW - 40) * 0.5f, L"Swap L/R Buttons", g_liveSwap, HK_TOGGLE_SWAP);
    DrawButton(g, RectF(rx + 20, cy + 226, 192, 28), L"Restore Original PC Settings", HK_RESTORE_PC, 0, false, false, 11.5f);

    cy += cardH + 16.0f;

    // Compact Live Test Area ("Try It Here")
    DrawRoundBox(g, RectF(cx, cy, cw, 136), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Try It Here", RectF(cx + 20, cy + 14, halfW - 20, 20), 14.5f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Select text below, hold Right-Click + Scroll Up to copy, then paste below.",
            RectF(cx + 20, cy + 36, halfW - 20, 16), 11.5f, FontStyleRegular, kTextSecondary);

    // Borders around native dark EDIT boxes
    DrawRoundBox(g, RectF(cx + 20, cy + 58, halfW - 20, 30), 7.0f, kBgInput, kBorderSubtle, 1.0f);
    DrawRoundBox(g, RectF(cx + 20, cy + 94, halfW - 20, 30), 7.0f, kBgInput, kBorderSubtle, 1.0f);
    SetWindowPos(g_editSandbox1, nullptr, Dp(cx + 28), Dp(cy + 63),
                 Dp(halfW - 36), Dp(20), SWP_NOZORDER);
    SetWindowPos(g_editSandbox2, nullptr, Dp(cx + 28), Dp(cy + 99),
                 Dp(halfW - 36), Dp(20), SWP_NOZORDER);

    // Right preview box
    RectF sbBox(rx, cy + 14, halfW, 108);
    DrawRoundBox(g, sbBox, 9.0f, kBgInput, kBorderSubtle, 1.0f);
    const wchar_t* lines[5] = {
        L"• Normal scrolling stays 100% smooth.",
        L"• Hold Right-Click + Scroll Up to copy.",
        L"• Hold Right-Click + Scroll Down to paste.",
        L"• Hold Wheel Click for Screenshot (Snip).",
        L"• Triple-click Wheel for Task View.",
    };
    for (int i = 0; i < 5; ++i)
        DrawStr(g, lines[i], RectF(sbBox.X + 12, sbBox.Y + 10 + i * 18, sbBox.Width - 24, 18),
                11.5f, FontStyleRegular, i == 0 ? kSuccess : kTextSecondary);

    float totalH = (cy + 158.0f) - (y + 14.0f - g_scrollSpeedScrollY);
    g_scrollSpeedMaxScroll = (std::max)(0.0f, totalH - h);
    g.SetClip(&oldClip);
}

// ──────────────────────────────────────────────────────────────────────────
//  View 3: Macros (MacrosView.xaml)
// ──────────────────────────────────────────────────────────────────────────
void SyncMacroEditBox() {
    if (g_cfg.macros.empty()) {
        g_loading = true;
        if (g_editMacroName) SetWindowTextW(g_editMacroName, L"");
        g_loading = false;
        return;
    }
    g_editMacroIdx = std::clamp(g_editMacroIdx, 0, static_cast<int>(g_cfg.macros.size()) - 1);
    g_loading = true;
    if (g_editMacroName) SetWindowTextW(g_editMacroName, g_cfg.macros[g_editMacroIdx].name.c_str());
    g_loading = false;
}

void DrawMacrosView(Graphics& g, float x, float y, float w, float h) {
    float cx = x + 26.0f, cw = w - 52.0f, cy = y + 14.0f;
    DrawStr(g, L"Macro Recorder & Editor", RectF(cx, cy, 480, 30), 22.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Record keyboard & mouse sequences and bind them to any mouse button or scroll chord.",
            RectF(cx, cy + 31, cw - 120, 18), 12.5f, FontStyleRegular, kTextSecondary);

    float tbY = cy + 62.0f;
    DrawButton(g, RectF(cx, tbY, 114, 32), L"+ New Macro", HK_MAC_NEW, 0, true, false, 12.0f);
    DrawButton(g, RectF(cx + 122, tbY, 90, 32), L"Duplicate", HK_MAC_DUP, 0, false, false, 12.0f);
    DrawButton(g, RectF(cx + 220, tbY, 76, 32), L"Delete", HK_MAC_DEL, 0, false, true, 12.0f);

    float colY = tbY + 46.0f;
    float cardH = (std::min)(520.0f, h - (colY - y) - 24.0f);
    float leftW = 268.0f;

    // Left Card: Saved Macros
    DrawRoundBox(g, RectF(cx, colY, leftW, cardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Saved Macros", RectF(cx + 16, colY + 14, 200, 22), 14.5f, FontStyleBold, kTextPrimary);

    if (g_cfg.macros.empty()) {
        RectF emptyList(cx + 14, colY + 46, leftW - 28, cardH - 64);
        DrawRoundBox(g, emptyList, 9.0f, kBgInput, kBorderSubtle, 1.0f);
        DrawStr(g, L"No saved macros yet.\n\nClick '+ New Macro' to\nrecord your first sequence.",
                emptyList, 12.0f, FontStyleRegular, kTextMuted, StringAlignmentCenter, StringAlignmentCenter, true);
    } else {
        float my = colY + 44.0f;
        for (size_t i = 0; i < g_cfg.macros.size(); ++i) {
            if (my + 52.0f > colY + cardH - 10.0f) break;
            const auto& mac = g_cfg.macros[i];
            RectF item(cx + 12, my, leftW - 24, 52);
            bool sel = (static_cast<int>(i) == g_editMacroIdx);
            bool hov = IsHovered(HK_MAC_ITEM, static_cast<int>(i));
            DrawRoundBox(g, item, 9.0f,
                         sel ? kAccentSoft : (hov ? kBgSurfaceHover : kBgInput),
                         sel ? kAccent : kBorderSubtle, 1.0f);
            DrawStr(g, mac.name, RectF(item.X + 12, item.Y + 8, item.Width - 78, 19), 12.5f, FontStyleBold, kTextPrimary);
            std::wstring sub = std::to_wstring(mac.repeatCount) + L"× repeat";
            DrawStr(g, sub, RectF(item.X + 12, item.Y + 28, item.Width - 78, 16), 10.5f, FontStyleRegular, kTextMuted);

            RectF cnt(item.X + item.Width - 62, item.Y + 15, 50, 22);
            DrawRoundBox(g, cnt, 6.0f, kBgElevated, Color(0, 0, 0, 0), 0.0f);
            DrawStr(g, std::to_wstring(mac.steps.size()) + L" stp", cnt, 10.5f, FontStyleBold, kAccentHover, StringAlignmentCenter);
            AddHit(item, HK_MAC_ITEM, static_cast<int>(i));
            my += 58.0f;
        }
    }

    // Right Card: Macro Editor
    float rx = cx + leftW + 18.0f;
    float rw = cw - leftW - 18.0f;
    DrawRoundBox(g, RectF(rx, colY, rw, cardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);

    if (g_cfg.macros.empty()) {
        DrawStr(g, L"Select or create a macro", RectF(rx + 24, colY + 34, rw - 48, 24), 16.0f, FontStyleBold, kTextPrimary);
        DrawStr(g, L"Once you record a macro, you can assign it to any mouse button click, hold, or scroll chord from the Buttons tab under the 'Macros' submenu.\n\n"
                   L"Tip: Press Ctrl + Alt + P at any time to stop a running macro.",
                RectF(rx + 24, colY + 70, rw - 48, 110), 12.5f, FontStyleRegular, kTextSecondary, StringAlignmentNear, StringAlignmentNear, true);
        DrawButton(g, RectF(rx + 24, colY + 178, 148, 34), L"+ Create Macro", HK_MAC_NEW, 0, true);
        return;
    }

    g_editMacroIdx = std::clamp(g_editMacroIdx, 0, static_cast<int>(g_cfg.macros.size()) - 1);
    auto& mac = g_cfg.macros[g_editMacroIdx];
    bool recording = g_engine.IsRecording();

    // Name edit box row
    DrawStr(g, L"Macro Name", RectF(rx + 20, colY + 14, 180, 16), 11.5f, FontStyleRegular, kTextSecondary);
    float nameW = (std::max)(160.0f, rw - 160.0f);
    DrawRoundBox(g, RectF(rx + 20, colY + 34, nameW, 32), 8.0f, kBgInput, kBorderSubtle, 1.0f);
    SetWindowPos(g_editMacroName, nullptr, Dp(rx + 30), Dp(colY + 40), Dp(nameW - 20), Dp(20), SWP_NOZORDER);
    DrawButton(g, RectF(rx + 28 + nameW, colY + 34, 112, 32), L"Save Name", HK_MAC_SAVE_NAME, 0, false, false, 12.0f);

    // Transport bar: Record / Stop, Play, Clear
    float actY = colY + 78.0f;
    RectF recBtn(rx + 20, actY, 152, 34);
    bool recHov = IsHovered(HK_MAC_RECORD);
    if (recording) {
        DrawRoundBox(g, recBtn, 8.0f, recHov ? Hex(0xF8, 0x71, 0x71) : kDanger, Color(0, 0, 0, 0), 0.0f);
        DrawStr(g, L"■ Stop (" + std::to_wstring(g_engine.RecordedStepCount()) + L")", recBtn, 12.0f, FontStyleBold, Color(255, 255, 255), StringAlignmentCenter);
        AddHit(recBtn, HK_MAC_RECORD);
    } else {
        DrawRoundBox(g, recBtn, 8.0f, recHov ? kDangerSoft : kBgSurfaceHover, kDanger, 1.0f);
        DrawStr(g, L"● Record Macro", recBtn, 12.0f, FontStyleBold, kDanger, StringAlignmentCenter);
        AddHit(recBtn, HK_MAC_RECORD);
    }
    DrawButton(g, RectF(rx + 182, actY, 108, 34), L"▶ Test Play", HK_MAC_PLAY, 0, true, false, 12.0f);
    DrawButton(g, RectF(rx + 300, actY, 102, 34), L"Clear Steps", HK_MAC_CLEAR, 0, false, true, 12.0f);

    // Options row (clean, non-overlapping layout at all window widths)
    float optY = actY + 46.0f;
    DrawToggleRow(g, rx + 20, optY, 152, L"Recorded delays", mac.useOriginalDelays, HK_MAC_TOGGLE_DELAYS);
    DrawToggleRow(g, rx + 182, optY, 134, L"Mouse clicks", g_recordMouseButtons, HK_MAC_TOGGLE_MOUSE);
    DrawToggleRow(g, rx + 326, optY, 138, L"Cursor moves", g_recordMouseMove, HK_MAC_TOGGLE_MOVE);

    // Steps header + Repeat control + quick-add delays
    float listHeaderY = optY + 38.0f;
    DrawStr(g, L"Steps (" + std::to_wstring(mac.steps.size()) + L")",
            RectF(rx + 20, listHeaderY, 108, 24), 13.5f, FontStyleBold, kTextPrimary);

    float repX = rx + 182.0f;
    DrawStr(g, L"Repeat:", RectF(repX - 50, listHeaderY, 48, 24), 11.5f, FontStyleRegular, kTextSecondary, StringAlignmentFar);
    DrawButton(g, RectF(repX, listHeaderY, 26, 24), L"−", HK_MAC_REPEAT_DEC, 0, false, false, 13.0f);
    DrawStr(g, std::to_wstring(mac.repeatCount) + L"×", RectF(repX + 28, listHeaderY, 34, 24), 12.0f, FontStyleBold, kTextPrimary, StringAlignmentCenter);
    DrawButton(g, RectF(repX + 64, listHeaderY, 26, 24), L"+", HK_MAC_REPEAT_INC, 0, false, false, 13.0f);

    DrawButton(g, RectF(rx + rw - 236, listHeaderY, 104, 24), L"+ Wait 100ms", HK_MAC_ADD_DELAY_100, 0, false, false, 11.0f);
    DrawButton(g, RectF(rx + rw - 124, listHeaderY, 104, 24), L"+ Wait 500ms", HK_MAC_ADD_DELAY_500, 0, false, false, 11.0f);

    // Scrollable steps list
    float listY = listHeaderY + 28.0f;
    float listH = (colY + cardH) - listY - 16.0f;
    RectF listBox(rx + 20, listY, rw - 40, listH);
    DrawRoundBox(g, listBox, 10.0f, kBgInput, kBorderSubtle, 1.0f);

    if (recording) {
        DrawStr(g, L"Recording in progress...\nPress keys, move or click your mouse.\nPress Esc (or click Stop) to finish.",
                listBox, 12.5f, FontStyleBold, kDanger, StringAlignmentCenter, StringAlignmentCenter, true);
        g_macroStepsMaxScroll = 0.0f;
    } else if (mac.steps.empty()) {
        DrawStr(g, L"No steps recorded yet.\nClick '● Record Macro' above to capture keystrokes and clicks.",
                listBox, 12.0f, FontStyleRegular, kTextMuted, StringAlignmentCenter, StringAlignmentCenter, true);
        g_macroStepsMaxScroll = 0.0f;
    } else {
        Region oldClip;
        g.GetClip(&oldClip);
        g.SetClip(RectF(listBox.X + 2, listBox.Y + 2, listBox.Width - 4, listBox.Height - 4));

        float rowH = 34.0f;
        float totalH = mac.steps.size() * rowH + 10.0f;
        g_macroStepsMaxScroll = (std::max)(0.0f, totalH - listBox.Height);
        g_macroStepsScrollY = std::clamp(g_macroStepsScrollY, 0.0f, g_macroStepsMaxScroll);

        float sy = listBox.Y + 6.0f - g_macroStepsScrollY;
        for (size_t i = 0; i < mac.steps.size(); ++i) {
            if (sy + rowH >= listBox.Y && sy <= listBox.Y + listBox.Height) {
                const auto& st = mac.steps[i];
                RectF sr(listBox.X + 8, sy, listBox.Width - 16, rowH - 4);
                DrawRoundBox(g, sr, 6.0f, kBgSurface, kBorderSubtle, 0.8f);

                DrawStr(g, std::to_wstring(i + 1), RectF(sr.X + 8, sr.Y, 26, sr.Height), 11.0f, FontStyleRegular, kTextMuted);

                const wchar_t* tag = L"STEP";
                Color tagBg = kBgElevated;
                Color tagFg = kTextSecondary;
                switch (st.type) {
                    case MacroStepType::KeyDown:   tag = L"KEY ↓"; tagBg = kAccentSoft;  tagFg = kAccentHover; break;
                    case MacroStepType::KeyUp:     tag = L"KEY ↑"; tagBg = kBgElevated;  tagFg = kTextSecondary; break;
                    case MacroStepType::MouseDown: tag = L"BTN ↓"; tagBg = kSuccessSoft; tagFg = kSuccess; break;
                    case MacroStepType::MouseUp:   tag = L"BTN ↑"; tagBg = kBgElevated;  tagFg = kTextSecondary; break;
                    case MacroStepType::Delay:     tag = L"WAIT";  tagBg = kWarningSoft; tagFg = kWarning; break;
                    case MacroStepType::MouseMove: tag = L"MOVE";  tagBg = Hex(0x16, 0x33, 0x3B); tagFg = Hex(0x22, 0xD3, 0xEE); break;
                }
                RectF badge(sr.X + 36, sr.Y + 4, 58, sr.Height - 8);
                DrawRoundBox(g, badge, 5.0f, tagBg, Color(0, 0, 0, 0), 0.0f);
                DrawStr(g, tag, badge, 10.0f, FontStyleBold, tagFg, StringAlignmentCenter);

                DrawStr(g, st.ToString(), RectF(sr.X + 104, sr.Y, sr.Width - 144, sr.Height), 12.0f, FontStyleRegular, kTextPrimary);
                DrawButton(g, RectF(sr.X + sr.Width - 30, sr.Y + 3, 24, sr.Height - 6), L"✕", HK_MAC_STEP_DEL, static_cast<int>(i), false, true, 10.5f);
            }
            sy += rowH;
        }
        g.SetClip(&oldClip);
    }
}

// ──────────────────────────────────────────────────────────────────────────
//  View 4: App Profiles (ProfilesView.xaml)
// ──────────────────────────────────────────────────────────────────────────
void SyncProfileEditBoxes() {
    if (g_cfg.profiles.empty()) return;
    g_editProfIdx = std::clamp(g_editProfIdx, 0, static_cast<int>(g_cfg.profiles.size()) - 1);
    const auto& p = g_cfg.profiles[g_editProfIdx];
    g_loading = true;
    SetWindowTextW(g_editProfName, p.name.c_str());
    SetWindowTextW(g_editProfProc, p.processName.c_str());
    g_loading = false;
}

void DrawProfilesView(Graphics& g, float x, float y, float w, float h) {
    float cx = x + 26.0f, cw = w - 52.0f, cy = y + 14.0f;
    DrawStr(g, L"App Profiles & Auto-Switching", RectF(cx, cy, 480, 30), 22.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Automatically switch your mouse mappings whenever you focus a specific app like Chrome, VS Code, or Photoshop.",
            RectF(cx, cy + 31, cw - 200, 18), 12.5f, FontStyleRegular, kTextSecondary);

    DrawToggleRow(g, cx + cw - 172, cy + 16, 172, L"Auto-Switch Active", g_cfg.autoProfileSwitching, HK_PROF_AUTOSWITCH);

    float tbY = cy + 62.0f;
    DrawButton(g, RectF(cx, tbY, 118, 32), L"+ New Profile", HK_PROF_NEW, 0, true, false, 12.0f);
    DrawButton(g, RectF(cx + 126, tbY, 92, 32), L"Duplicate", HK_PROF_DUP, 0, false, false, 12.0f);
    DrawButton(g, RectF(cx + 226, tbY, 82, 32), L"Delete", HK_PROF_DEL, 0, false, true, 12.0f);

    float colY = tbY + 46.0f;
    float cardH = (std::min)(480.0f, h - (colY - y) - 24.0f);
    float leftW = 300.0f;

    // Profile List Card
    DrawRoundBox(g, RectF(cx, colY, leftW, cardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    float py = colY + 14.0f;
    for (size_t i = 0; i < g_cfg.profiles.size(); ++i) {
        const auto& p = g_cfg.profiles[i];
        RectF item(cx + 12, py, leftW - 24, 58);
        bool sel = (static_cast<int>(i) == g_editProfIdx);
        bool hov = IsHovered(HK_PROF_ITEM, static_cast<int>(i));
        DrawRoundBox(g, item, 9.0f,
                     sel ? kAccentSoft : (hov ? kBgSurfaceHover : kBgInput),
                     sel ? kAccent : kBorderSubtle, 1.0f);
        DrawStr(g, p.name, RectF(item.X + 12, item.Y + 9, item.Width - 82, 20), 13.0f, FontStyleBold, kTextPrimary);
        std::wstring sub = p.isDefault ? L"Global fallback" : (p.processName.empty() ? L"No process set" : p.processName + L".exe");
        DrawStr(g, sub, RectF(item.X + 12, item.Y + 30, item.Width - 82, 16), 11.0f, FontStyleRegular, kTextMuted);

        RectF cnt(item.X + item.Width - 62, item.Y + 18, 50, 22);
        DrawRoundBox(g, cnt, 6.0f, kBgElevated, Color(0, 0, 0, 0), 0.0f);
        DrawStr(g, std::to_wstring(p.mappings.size()) + L" map", cnt, 10.5f, FontStyleBold, kAccentHover, StringAlignmentCenter);
        AddHit(item, HK_PROF_ITEM, static_cast<int>(i));
        py += 65.0f;
    }

    // Profile Editor Card
    float rx = cx + leftW + 18.0f;
    float rw = cw - leftW - 18.0f;
    DrawRoundBox(g, RectF(rx, colY, rw, cardH), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Profile Details", RectF(rx + 22, colY + 18, 220, 24), 17.0f, FontStyleBold, kTextPrimary);
    DrawButton(g, RectF(rx + rw - 152, colY + 16, 130, 32), L"Set Active Now", HK_PROF_ACTIVATE, 0, true, false, 12.0f);

    DrawStr(g, L"Profile Name", RectF(rx + 22, colY + 66, rw - 44, 18), 12.0f, FontStyleRegular, kTextSecondary);
    DrawRoundBox(g, RectF(rx + 22, colY + 88, rw - 44, 34), 8.0f, kBgInput, kBorderSubtle, 1.0f);
    SetWindowPos(g_editProfName, nullptr, Dp(rx + 32), Dp(colY + 95),
                 Dp(rw - 64), Dp(20), SWP_NOZORDER);

    DrawStr(g, L"Target Application Process (without .exe, e.g. chrome, code)",
            RectF(rx + 22, colY + 138, rw - 44, 18), 12.0f, FontStyleRegular, kTextSecondary);
    DrawRoundBox(g, RectF(rx + 22, colY + 160, rw - 44, 34), 8.0f, kBgInput, kBorderSubtle, 1.0f);
    SetWindowPos(g_editProfProc, nullptr, Dp(rx + 32), Dp(colY + 167),
                 Dp(rw - 64), Dp(20), SWP_NOZORDER);

    bool profEnabled = (!g_cfg.profiles.empty() && g_cfg.profiles[g_editProfIdx].enabled);
    DrawToggleRow(g, rx + 22, colY + 218, rw - 44, L"Enable this profile for automatic switching", profEnabled, HK_PROF_ENABLE);
    DrawButton(g, RectF(rx + 22, colY + 260, 140, 34), L"Save Changes", HK_PROF_SAVE, 0, true, false, 12.5f);
}

// ──────────────────────────────────────────────────────────────────────────
//  View 5: Settings (SettingsView.xaml)
// ──────────────────────────────────────────────────────────────────────────
void DrawSettingsView(Graphics& g, float x, float y, float w, float h) {
    Region oldClip;
    g.GetClip(&oldClip);
    g.SetClip(RectF(x, y, w, h));

    float cx = x + 26.0f;
    float cw = (std::min)(760.0f, w - 52.0f);
    float cy = y + 14.0f - g_settingsScrollY;

    DrawStr(g, L"Settings", RectF(cx, cy, 400, 30), 22.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Customize appearance, startup behavior, global pause hotkey, and notifications.",
            RectF(cx, cy + 31, cw, 18), 12.5f, FontStyleRegular, kTextSecondary);
    cy += 64.0f;

    // Appearance card
    DrawRoundBox(g, RectF(cx, cy, cw, 74), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Appearance", RectF(cx + 20, cy + 14, 200, 20), 15.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Application Theme", RectF(cx + 20, cy + 40, 260, 20), 12.5f, FontStyleRegular, kTextSecondary);
    RectF themePill(cx + cw - 190, cy + 28, 170, 30);
    DrawRoundBox(g, themePill, 8.0f, kBgInput, kBorderSubtle, 1.0f);
    DrawStr(g, L"Dark Obsidian", themePill, 12.0f, FontStyleBold, kTextPrimary, StringAlignmentCenter);
    cy += 90.0f;

    // Default Scroll Trigger Mode card
    DrawRoundBox(g, RectF(cx, cy, cw, 108), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Default Scroll Trigger Mode", RectF(cx + 20, cy + 14, cw - 40, 20), 15.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Applied automatically whenever you add a new action to Scroll Up, Scroll Down, or Wheel Tilt.",
            RectF(cx + 20, cy + 36, cw - 40, 16), 12.0f, FontStyleRegular, kTextSecondary);
    RectF modeSel(cx + 20, cy + 62, cw - 40, 32);
    bool mHov = IsHovered(HK_SET_DEF_MODE);
    DrawRoundBox(g, modeSel, 8.0f, mHov ? kBgElevated : kBgInput, mHov ? kAccent : kBorderSubtle, 1.0f);
    DrawStr(g, std::wstring(ScrollModeName(g_defaultScrollMode)) + L"  ▾",
            RectF(modeSel.X + 12, modeSel.Y, modeSel.Width - 24, modeSel.Height),
            12.5f, FontStyleBold, kTextPrimary);
    AddHit(modeSel, HK_SET_DEF_MODE);
    cy += 124.0f;

    // Startup & System Tray card
    DrawRoundBox(g, RectF(cx, cy, cw, 184), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Startup & System Tray", RectF(cx + 20, cy + 14, cw - 40, 20), 15.0f, FontStyleBold, kTextPrimary);
    DrawToggleRow(g, cx + 20, cy + 48, cw - 40, L"Start automatically with Windows", g_cfg.startWithWindows, HK_SET_STARTWIN);
    DrawToggleRow(g, cx + 20, cy + 82, cw - 40, L"Start minimized to system tray", g_cfg.startMinimized, HK_SET_STARTMIN);
    DrawToggleRow(g, cx + 20, cy + 116, cw - 40, L"Close button minimizes to system tray (keeps engine running)", g_cfg.minimizeToTrayOnClose, HK_SET_CLOSETRAY);
    DrawToggleRow(g, cx + 20, cy + 150, cw - 40, L"Show subtle floating HUD toast when actions trigger", g_cfg.showToast, HK_SET_TOAST);
    cy += 200.0f;

    // Global Pause / Resume Hotkey card
    DrawRoundBox(g, RectF(cx, cy, cw, 102), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Global Pause / Resume Hotkey", RectF(cx + 20, cy + 14, cw - 40, 20), 15.0f, FontStyleBold, kTextPrimary);
    DrawStr(g, L"Press this shortcut anywhere in Windows to immediately pause or resume all mouse remapping.",
            RectF(cx + 20, cy + 36, cw - 40, 16), 12.0f, FontStyleRegular, kTextSecondary);
    RectF hkBox(cx + 20, cy + 60, 220, 30);
    DrawRoundBox(g, hkBox, 8.0f, kBgInput, kAccent, 1.0f);
    DrawStr(g, g_cfg.panicHotkey.ToString(), hkBox, 12.5f, FontStyleBold, kAccentHover, StringAlignmentCenter);
    cy += 118.0f;

    // Data & Recovery card
    bool isAdmin = SystemCtrl::IsRunningAsAdmin();
    DrawRoundBox(g, RectF(cx, cy, cw, 118), 14.0f, kBgSurface, kBorderSubtle, 1.0f);
    DrawStr(g, L"Data & Recovery", RectF(cx + 20, cy + 14, cw - 40, 20), 15.0f, FontStyleBold, kTextPrimary);
    DrawButton(g, RectF(cx + 20, cy + 48, 152, 32), L"Open Config Folder", HK_SET_CONFIG_DIR, 0, false, false, 12.0f);
    DrawButton(g, RectF(cx + 182, cy + 48, 152, 32), isAdmin ? L"Running as Admin" : L"Restart as Admin",
               HK_SET_ADMIN, 0, false, false, 12.0f);
    DrawButton(g, RectF(cx + 344, cy + 48, 162, 32), L"Reset All to Defaults", HK_SET_RESET, 0, false, true, 12.0f);
    DrawStr(g, L"Run as Administrator only if you need mouse shortcuts inside Task Manager or elevated apps.",
            RectF(cx + 20, cy + 88, cw - 40, 16), 11.0f, FontStyleRegular, kTextMuted);

    float totalH = (cy + 138.0f) - (y + 14.0f - g_settingsScrollY);
    g_settingsMaxScroll = (std::max)(0.0f, totalH - h);
    g.SetClip(&oldClip);
}

void UpdateNativeEditVisibility() {
    bool showSandbox = (g_page == NavPage::ScrollSpeed);
    bool showProf = (g_page == NavPage::Profiles);
    bool showMacro = (g_page == NavPage::Macros && !g_cfg.macros.empty());
    ShowWindow(g_editSandbox1, showSandbox ? SW_SHOW : SW_HIDE);
    ShowWindow(g_editSandbox2, showSandbox ? SW_SHOW : SW_HIDE);
    ShowWindow(g_editProfName, showProf ? SW_SHOW : SW_HIDE);
    ShowWindow(g_editProfProc, showProf ? SW_SHOW : SW_HIDE);
    ShowWindow(g_editMacroName, showMacro ? SW_SHOW : SW_HIDE);
}

void PaintMainWindow(HWND hwnd, HDC hdc) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    if (W <= 0 || H <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ old = SelectObject(mem, bmp);

    Graphics g(mem);
    g.SetPageUnit(UnitPixel);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.ScaleTransform(g_dpiScale, g_dpiScale);
    g.Clear(kBgBase);

    g_hits.clear();
    g_sliders.clear();

    float LW = static_cast<float>(W) / g_dpiScale;
    float LH = static_cast<float>(H) / g_dpiScale;

    DrawSidebar(g, LH);
    DrawTitleBar(g, LW);

    float cx = static_cast<float>(kSidebarW);
    float cy = static_cast<float>(kTitleBarH);
    float cw = LW - kSidebarW;
    float ch = LH - kTitleBarH;

    switch (g_page) {
        case NavPage::Buttons:     DrawButtonsView(g, cx, cy, cw, ch); break;
        case NavPage::ScrollSpeed: DrawScrollSpeedView(g, cx, cy, cw, ch); break;
        case NavPage::Macros:      DrawMacrosView(g, cx, cy, cw, ch); break;
        case NavPage::Profiles:    DrawProfilesView(g, cx, cy, cw, ch); break;
        case NavPage::Settings:    DrawSettingsView(g, cx, cy, cw, ch); break;
    }

    // Crisp outer window border
    Pen outer(kBorderStrong, 1.0f);
    g.DrawRectangle(&outer, 0.5f, 0.5f, LW - 1.0f, LH - 1.0f);

    BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

// ──────────────────────────────────────────────────────────────────────────
//  Slider & Hit Handling
// ──────────────────────────────────────────────────────────────────────────
void UpdateSliderValueFromX(int sliderId, float mouseX) {
    for (const auto& s : g_sliders) {
        if (s.id != sliderId) continue;
        float t = std::clamp((mouseX - s.track.X) / s.track.Width, 0.0f, 1.0f);
        float raw = s.minVal + t * (s.maxVal - s.minVal);
        float snapped = s.minVal + std::round((raw - s.minVal) / s.step) * s.step;
        snapped = std::clamp(snapped, s.minVal, s.maxVal);

        switch (sliderId) {
            case SL_SCROLL_LINES: {
                int v = static_cast<int>(std::round(snapped));
                if (v != g_liveScrollLines) { g_liveScrollLines = v; SystemCtrl::SetWheelScrollLines(v); }
                break;
            }
            case SL_SUPER_MULT: {
                double v = std::round(snapped * 10.0) / 10.0;
                if (std::fabs(v - ActiveProfile().superScrollMultiplier) > 0.01) {
                    ActiveProfile().superScrollMultiplier = v;
                    SaveAll();
                }
                break;
            }
            case SL_POINTER_SPEED: {
                int v = static_cast<int>(std::round(snapped));
                if (v != g_liveSpeed) { g_liveSpeed = v; SystemCtrl::SetPointerSpeed(v); }
                break;
            }
            case SL_DBL_CLICK: {
                int v = static_cast<int>(std::round(snapped));
                if (v != g_liveDblClick) { g_liveDblClick = v; SystemCtrl::SetDoubleClickSpeed(v); }
                break;
            }
            case SL_HOLD_DELAY: {
                int v = static_cast<int>(std::round(snapped));
                if (v != g_cfg.holdDurationMs) { g_cfg.holdDurationMs = v; SaveAll(); }
                break;
            }
        }
        InvalidateMain();
        return;
    }
}

void ApplyQuickWheelPair(ScrollTriggerMode mode, PresetId upId, PresetId downId) {
    auto& p = ActiveProfile();
    p.mappings.erase(std::remove_if(p.mappings.begin(), p.mappings.end(),
        [mode](const ButtonMapping& m) {
            return (m.button == MouseTarget::ScrollUp || m.button == MouseTarget::ScrollDown)
                && (m.scrollMode == mode || m.scrollMode == ScrollTriggerMode::AlwaysReplace);
        }), p.mappings.end());
    p.mappings.push_back({ MouseTarget::ScrollUp, ClickCadence::Single, mode, { ActionType::Preset, upId }, true });
    p.mappings.push_back({ MouseTarget::ScrollDown, ClickCadence::Single, mode, { ActionType::Preset, downId }, true });
    SaveAll();
    ShowToast(std::wstring(ScrollModeName(mode)) + L" updated");
    InvalidateMain();
}

void HandleHitClick(const HitRect& h, float mx) {
    auto& ap = ActiveProfile();
    switch (h.kind) {
        case HK_TITLE_MIN: ShowWindow(g_mainWnd, SW_MINIMIZE); break;
        case HK_TITLE_MAX: ShowWindow(g_mainWnd, IsZoomed(g_mainWnd) ? SW_RESTORE : SW_MAXIMIZE); break;
        case HK_TITLE_CLOSE: PostMessageW(g_mainWnd, WM_CLOSE, 0, 0); break;
        case HK_NAV:
            g_page = static_cast<NavPage>(h.param);
            if (g_page == NavPage::ScrollSpeed) ReadLiveWindowsMouse();
            if (g_page == NavPage::Profiles) SyncProfileEditBoxes();
            if (g_page == NavPage::Macros) SyncMacroEditBox();
            UpdateNativeEditVisibility();
            InvalidateMain();
            break;
        case HK_MASTER_TOGGLE:
            g_cfg.remappingEnabled = !g_cfg.remappingEnabled;
            SaveAll();
            ShowToast(g_cfg.remappingEnabled ? L"ClickShift Active" : L"ClickShift Paused");
            InvalidateMain();
            break;
        case HK_SCROLL_BADGE:
            g_page = NavPage::ScrollSpeed;
            ReadLiveWindowsMouse();
            UpdateNativeEditVisibility();
            InvalidateMain();
            break;
        case HK_MOUSE_ZONE:
        case HK_CHIP:
            g_selectedTarget = static_cast<MouseTarget>(h.param);
            InvalidateMain();
            break;
        case HK_SHOW_MORE_CLICKS:
            g_showMoreClicks = !g_showMoreClicks;
            InvalidateMain();
            break;
        case HK_ADD_SCROLL: {
            ActionDef picked;
            if (PickActionMenu(picked)) {
                ButtonMapping m;
                m.button = g_selectedTarget;
                m.cadence = ClickCadence::Single;
                m.scrollMode = g_defaultScrollMode;
                m.action = picked;
                m.enabled = true;
                ap.mappings.push_back(m);
                SaveAll();
                InvalidateMain();
            }
            break;
        }
        case HK_SCR_ROW_MODE:
            if (h.param >= 0 && h.param < static_cast<int>(ap.mappings.size())) {
                ScrollTriggerMode mode;
                if (PickScrollModeMenu(mode)) {
                    ap.mappings[h.param].scrollMode = mode;
                    SaveAll();
                    InvalidateMain();
                }
            }
            break;
        case HK_SCR_ROW_ACTION:
            if (h.param >= 0 && h.param < static_cast<int>(ap.mappings.size())) {
                ActionDef picked;
                if (PickActionMenu(picked)) {
                    ap.mappings[h.param].action = picked;
                    SaveAll();
                    InvalidateMain();
                }
            }
            break;
        case HK_SCR_ROW_DEL:
            if (h.param >= 0 && h.param < static_cast<int>(ap.mappings.size())) {
                ap.mappings.erase(ap.mappings.begin() + h.param);
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_BTN_ROW_ACTION: {
            ActionDef picked;
            if (PickActionMenu(picked)) {
                auto cad = static_cast<ClickCadence>(h.param);
                bool updated = false;
                for (auto& m : ap.mappings) {
                    if (m.button == g_selectedTarget && m.cadence == cad) {
                        m.action = picked;
                        m.enabled = true;
                        updated = true;
                        break;
                    }
                }
                if (!updated) {
                    ButtonMapping m;
                    m.button = g_selectedTarget;
                    m.cadence = cad;
                    m.action = picked;
                    m.enabled = true;
                    ap.mappings.push_back(m);
                }
                SaveAll();
                InvalidateMain();
            }
            break;
        }
        case HK_BTN_ROW_CLEAR: {
            auto cad = static_cast<ClickCadence>(h.param);
            ap.mappings.erase(std::remove_if(ap.mappings.begin(), ap.mappings.end(),
                [cad](const ButtonMapping& m) { return m.button == g_selectedTarget && m.cadence == cad; }),
                ap.mappings.end());
            SaveAll();
            InvalidateMain();
            break;
        }
        case HK_FIX_BLOCKERS:
            for (auto& m : ap.mappings)
                if (m.BlocksNormalScroll()) m.scrollMode = ScrollTriggerMode::RightButtonChord;
            SaveAll();
            ShowToast(L"Switched blocking shortcuts to Right-Click + Scroll");
            InvalidateMain();
            break;
        case HK_QUICK_PRESET:
            switch (h.param) {
                case 0: ApplyQuickWheelPair(ScrollTriggerMode::RightButtonChord, PresetId::Copy, PresetId::Paste); break;
                case 1: ApplyQuickWheelPair(ScrollTriggerMode::AltModifier, PresetId::Copy, PresetId::Paste); break;
                case 2: ApplyQuickWheelPair(ScrollTriggerMode::CtrlModifier, PresetId::Copy, PresetId::Paste); break;
                case 3: ApplyQuickWheelPair(ScrollTriggerMode::RapidFlick2, PresetId::Copy, PresetId::Paste); break;
                case 4: ApplyQuickWheelPair(ScrollTriggerMode::AltModifier, PresetId::VolumeUp, PresetId::VolumeDown); break;
                case 5: ApplyQuickWheelPair(ScrollTriggerMode::RightButtonChord, PresetId::PrevTab, PresetId::NextTab); break;
            }
            break;
        case HK_SLIDER:
            g_activeSlider = h.param;
            SetCapture(g_mainWnd);
            UpdateSliderValueFromX(h.param, mx);
            break;
        case HK_TOGGLE_SUPER: ap.superScrollEnabled = !ap.superScrollEnabled; SaveAll(); InvalidateMain(); break;
        case HK_TOGGLE_REVERSE: ap.reverseScroll = !ap.reverseScroll; SaveAll(); InvalidateMain(); break;
        case HK_TOGGLE_SHIFTH: ap.shiftScrollHorizontal = !ap.shiftScrollHorizontal; SaveAll(); InvalidateMain(); break;
        case HK_TOGGLE_PRECISION: g_livePrecision = !g_livePrecision; SystemCtrl::SetPointerPrecision(g_livePrecision); InvalidateMain(); break;
        case HK_TOGGLE_SWAP: g_liveSwap = !g_liveSwap; SystemCtrl::SetButtonsSwapped(g_liveSwap); InvalidateMain(); break;
        case HK_RESTORE_PC:
            SystemCtrl::SetPointerSpeed(g_cfg.basePointerSpeed);
            SystemCtrl::SetPointerPrecision(g_cfg.basePrecision);
            SystemCtrl::SetButtonsSwapped(g_cfg.baseSwapButtons);
            SystemCtrl::SetDoubleClickSpeed(g_cfg.baseDoubleClickMs);
            SystemCtrl::SetWheelScrollLines(g_cfg.baseScrollLines);
            ReadLiveWindowsMouse();
            ShowToast(L"Original PC settings restored");
            InvalidateMain();
            break;
        case HK_PROF_AUTOSWITCH: g_cfg.autoProfileSwitching = !g_cfg.autoProfileSwitching; SaveAll(); InvalidateMain(); break;
        case HK_PROF_ITEM:
            g_editProfIdx = h.param;
            SyncProfileEditBoxes();
            InvalidateMain();
            break;
        case HK_PROF_NEW: {
            Profile p;
            p.name = L"New App Profile";
            p.processName = L"notepad";
            g_cfg.profiles.push_back(p);
            g_editProfIdx = static_cast<int>(g_cfg.profiles.size()) - 1;
            SaveAll();
            SyncProfileEditBoxes();
            InvalidateMain();
            break;
        }
        case HK_PROF_DUP:
            if (!g_cfg.profiles.empty()) {
                Profile copy = g_cfg.profiles[g_editProfIdx];
                copy.isDefault = false;
                copy.name += L" (Copy)";
                g_cfg.profiles.push_back(copy);
                g_editProfIdx = static_cast<int>(g_cfg.profiles.size()) - 1;
                SaveAll();
                SyncProfileEditBoxes();
                InvalidateMain();
            }
            break;
        case HK_PROF_DEL:
            if (g_cfg.profiles.size() > 1 && !g_cfg.profiles[g_editProfIdx].isDefault) {
                g_cfg.profiles.erase(g_cfg.profiles.begin() + g_editProfIdx);
                g_editProfIdx = 0;
                g_cfg.activeProfileIndex = 0;
                SaveAll();
                SyncProfileEditBoxes();
                InvalidateMain();
            } else {
                ShowToast(L"Cannot delete the Default profile");
            }
            break;
        case HK_PROF_ACTIVATE:
            g_cfg.activeProfileIndex = g_editProfIdx;
            SaveAll();
            ShowToast(L"Profile: " + ActiveProfile().name);
            InvalidateMain();
            break;
        case HK_PROF_ENABLE:
            if (!g_cfg.profiles.empty()) {
                g_cfg.profiles[g_editProfIdx].enabled = !g_cfg.profiles[g_editProfIdx].enabled;
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_PROF_SAVE:
            if (!g_cfg.profiles.empty()) {
                wchar_t buf[256]{};
                GetWindowTextW(g_editProfName, buf, 256);
                if (buf[0]) g_cfg.profiles[g_editProfIdx].name = buf;
                GetWindowTextW(g_editProfProc, buf, 256);
                g_cfg.profiles[g_editProfIdx].processName = buf;
                SaveAll();
                ShowToast(L"Profile saved");
                InvalidateMain();
            }
            break;
        case HK_MAC_NEW: {
            MacroDef m;
            m.name = L"Macro " + std::to_wstring(g_cfg.macros.size() + 1);
            g_cfg.macros.push_back(m);
            g_editMacroIdx = static_cast<int>(g_cfg.macros.size()) - 1;
            g_macroStepsScrollY = 0.0f;
            SaveAll();
            SyncMacroEditBox();
            UpdateNativeEditVisibility();
            InvalidateMain();
            break;
        }
        case HK_MAC_DUP:
            if (!g_cfg.macros.empty()) {
                MacroDef copy = g_cfg.macros[g_editMacroIdx];
                copy.name += L" (Copy)";
                g_cfg.macros.push_back(copy);
                g_editMacroIdx = static_cast<int>(g_cfg.macros.size()) - 1;
                SaveAll();
                SyncMacroEditBox();
                InvalidateMain();
            }
            break;
        case HK_MAC_DEL:
            if (!g_cfg.macros.empty()) {
                if (g_engine.IsRecording()) {
                    g_engine.StopRecording();
                    EdgeGlow::SetMode(EdgeGlow::Mode::Off);
                }
                g_cfg.macros.erase(g_cfg.macros.begin() + g_editMacroIdx);
                g_editMacroIdx = g_cfg.macros.empty() ? 0 : std::clamp(g_editMacroIdx, 0, static_cast<int>(g_cfg.macros.size()) - 1);
                g_macroStepsScrollY = 0.0f;
                SaveAll();
                SyncMacroEditBox();
                UpdateNativeEditVisibility();
                InvalidateMain();
            }
            break;
        case HK_MAC_ITEM:
            g_editMacroIdx = h.param;
            g_macroStepsScrollY = 0.0f;
            SyncMacroEditBox();
            InvalidateMain();
            break;
        case HK_MAC_SAVE_NAME:
            if (!g_cfg.macros.empty()) {
                wchar_t buf[256]{};
                GetWindowTextW(g_editMacroName, buf, 256);
                std::wstring oldName = g_cfg.macros[g_editMacroIdx].name;
                std::wstring newName = buf[0] ? buf : oldName;
                for (auto& ch : newName)
                    if (ch == L'|' || ch == L';') ch = L' ';
                g_cfg.macros[g_editMacroIdx].name = newName;
                // Keep existing profile bindings in sync on rename
                for (auto& p : g_cfg.profiles)
                    for (auto& map : p.mappings)
                        if (map.action.type == ActionType::Macro && map.action.argument == oldName)
                            map.action.argument = newName;
                SaveAll();
                ShowToast(L"Macro renamed");
                InvalidateMain();
            }
            break;
        case HK_MAC_RECORD:
            if (!g_cfg.macros.empty()) {
                if (!g_engine.IsRecording()) {
                    g_engine.StartRecording(g_recordMouseButtons, g_recordMouseMove);
                    EdgeGlow::SetMode(EdgeGlow::Mode::Recording);
                    ShowToast(L"Recording macro... Press Esc to stop");
                } else {
                    auto steps = g_engine.StopRecording();
                    EdgeGlow::SetMode(EdgeGlow::Mode::Off);
                    // Strip trailing Left MouseDown (plus its preceding MouseMove/Delay) from clicking the Stop button
                    if (!steps.empty() && steps.back().type == MacroStepType::MouseDown
                        && steps.back().code == static_cast<int>(MouseTarget::Left)) {
                        steps.pop_back();
                        if (!steps.empty() && steps.back().type == MacroStepType::MouseMove)
                            steps.pop_back();
                        if (!steps.empty() && steps.back().type == MacroStepType::Delay)
                            steps.pop_back();
                    }
                    g_cfg.macros[g_editMacroIdx].steps = std::move(steps);
                    g_macroStepsScrollY = 0.0f;
                    SaveAll();
                    ShowToast(L"Recorded " + std::to_wstring(g_cfg.macros[g_editMacroIdx].steps.size()) + L" steps");
                }
                InvalidateMain();
            }
            break;
        case HK_MAC_PLAY:
            if (!g_cfg.macros.empty()) {
                if (g_cfg.macros[g_editMacroIdx].steps.empty()) {
                    ShowToast(L"No steps recorded — click Record Macro first");
                    break;
                }
                MacroDef copy = g_cfg.macros[g_editMacroIdx];
                g_macroStop.store(false);
                std::thread([copy]() {
                    Sleep(200);
                    g_macroPlaying.store(true);
                    g_engine.SetMacroPlaying(true);
                    PostMessageW(g_mainWnd, WM_EDGE_GLOW, static_cast<WPARAM>(EdgeGlow::Mode::Playing), 0);
                    InputSender::PlayMacro(copy, &g_macroStop);
                    g_engine.SetMacroPlaying(false);
                    g_macroPlaying.store(false);
                    PostMessageW(g_mainWnd, WM_EDGE_GLOW, static_cast<WPARAM>(EdgeGlow::Mode::Off), 0);
                }).detach();
                ShowToast(L"Playing: " + copy.name + L" (Esc to stop)");
            }
            break;
        case HK_MAC_CLEAR:
            if (!g_cfg.macros.empty()) {
                g_cfg.macros[g_editMacroIdx].steps.clear();
                g_macroStepsScrollY = 0.0f;
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_MAC_TOGGLE_DELAYS:
            if (!g_cfg.macros.empty()) {
                g_cfg.macros[g_editMacroIdx].useOriginalDelays = !g_cfg.macros[g_editMacroIdx].useOriginalDelays;
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_MAC_TOGGLE_MOUSE:
            g_recordMouseButtons = !g_recordMouseButtons;
            InvalidateMain();
            break;
        case HK_MAC_TOGGLE_MOVE:
            g_recordMouseMove = !g_recordMouseMove;
            InvalidateMain();
            break;
        case HK_MAC_REPEAT_DEC:
            if (!g_cfg.macros.empty() && g_cfg.macros[g_editMacroIdx].repeatCount > 1) {
                --g_cfg.macros[g_editMacroIdx].repeatCount;
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_MAC_REPEAT_INC:
            if (!g_cfg.macros.empty() && g_cfg.macros[g_editMacroIdx].repeatCount < 20) {
                ++g_cfg.macros[g_editMacroIdx].repeatCount;
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_MAC_ADD_DELAY_100:
            if (!g_cfg.macros.empty()) {
                g_cfg.macros[g_editMacroIdx].steps.push_back({ MacroStepType::Delay, 0, 100 });
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_MAC_ADD_DELAY_500:
            if (!g_cfg.macros.empty()) {
                g_cfg.macros[g_editMacroIdx].steps.push_back({ MacroStepType::Delay, 0, 500 });
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_MAC_STEP_DEL:
            if (!g_cfg.macros.empty() && h.param >= 0 && h.param < static_cast<int>(g_cfg.macros[g_editMacroIdx].steps.size())) {
                g_cfg.macros[g_editMacroIdx].steps.erase(g_cfg.macros[g_editMacroIdx].steps.begin() + h.param);
                SaveAll();
                InvalidateMain();
            }
            break;
        case HK_SET_DEF_MODE: {
            ScrollTriggerMode m;
            if (PickScrollModeMenu(m)) {
                g_defaultScrollMode = m;
                InvalidateMain();
            }
            break;
        }
        case HK_SET_STARTWIN:
            g_cfg.startWithWindows = !g_cfg.startWithWindows;
            SystemCtrl::SetStartWithWindows(g_cfg.startWithWindows, g_cfg.startMinimized);
            SaveAll();
            InvalidateMain();
            break;
        case HK_SET_STARTMIN:
            g_cfg.startMinimized = !g_cfg.startMinimized;
            if (g_cfg.startWithWindows) SystemCtrl::SetStartWithWindows(true, g_cfg.startMinimized);
            SaveAll();
            InvalidateMain();
            break;
        case HK_SET_CLOSETRAY:
            g_cfg.minimizeToTrayOnClose = !g_cfg.minimizeToTrayOnClose;
            SaveAll();
            InvalidateMain();
            break;
        case HK_SET_TOAST:
            g_cfg.showToast = !g_cfg.showToast;
            SaveAll();
            InvalidateMain();
            break;
        case HK_SET_CONFIG_DIR:
            SystemCtrl::LaunchTarget(ConfigStore::GetConfigDir());
            break;
        case HK_SET_ADMIN:
            if (!SystemCtrl::IsRunningAsAdmin()) {
                SystemCtrl::RestartAsAdmin();
                g_allowClose = true;
                DestroyWindow(g_mainWnd);
            }
            break;
        case HK_SET_RESET:
            if (MessageBoxW(g_mainWnd, L"Reset all ClickShift profiles and settings to defaults?",
                            L"Reset ClickShift", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                DeleteFileW(ConfigStore::GetConfigPath().c_str());
                g_cfg = ConfigStore::Load();
                g_editProfIdx = 0;
                SyncEngineAndTray();
                ReadLiveWindowsMouse();
                ShowToast(L"Defaults restored");
                InvalidateMain();
            }
            break;
        default: break;
    }
}

// ──────────────────────────────────────────────────────────────────────────
//  Action Execution & Active Window Monitor
// ──────────────────────────────────────────────────────────────────────────
void ExecuteAction(const ActionDef& action, const std::wstring& label) {
    if (action.type == ActionType::Preset) {
        switch (action.preset) {
            case PresetId::LockComputer: LockWorkStation(); break;
            case PresetId::MinimizeWindow: SystemCtrl::MinimizeForegroundWindow(); break;
            case PresetId::MaximizeRestoreWindow: SystemCtrl::ToggleMaximizeForegroundWindow(); break;
            case PresetId::ToggleSuperScroll: {
                auto& p = ActiveProfile();
                p.superScrollEnabled = !p.superScrollEnabled;
                SaveAll();
                InvalidateMain();
                break;
            }
            case PresetId::PauseResume:
                PostMessageW(g_mainWnd, WM_TOGGLE_ENGINE, 0, 0);
                return;
            default:
                if (auto* pi = FindPreset(action.preset))
                    InputSender::SendHotkey(pi->hotkey);
                break;
        }
    } else if (action.type == ActionType::CustomHotkey) {
        InputSender::SendHotkey(action.hotkey);
    } else if (action.type == ActionType::OpenUrlOrApp) {
        SystemCtrl::LaunchTarget(action.argument);
    } else if (action.type == ActionType::TypeText) {
        InputSender::SendText(action.argument);
    } else if (action.type == ActionType::Macro) {
        for (const auto& mac : g_cfg.macros) {
            if (mac.name == action.argument) {
                g_macroStop.store(false);
                g_macroPlaying.store(true);
                g_engine.SetMacroPlaying(true);
                PostMessageW(g_mainWnd, WM_EDGE_GLOW, static_cast<WPARAM>(EdgeGlow::Mode::Playing), 0);
                InputSender::PlayMacro(mac, &g_macroStop);
                g_engine.SetMacroPlaying(false);
                g_macroPlaying.store(false);
                PostMessageW(g_mainWnd, WM_EDGE_GLOW, static_cast<WPARAM>(EdgeGlow::Mode::Off), 0);
                break;
            }
        }
    }
    auto* msgCopy = new std::wstring(label);
    PostMessageW(g_mainWnd, WM_TOAST_SHOW, 0, reinterpret_cast<LPARAM>(msgCopy));
}

void CALLBACK OnWinEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    if (event != EVENT_SYSTEM_FOREGROUND || !hwnd || !g_cfg.autoProfileSwitching) return;
    std::wstring proc = SystemCtrl::GetForegroundProcessName(hwnd);
    if (proc.empty() || _wcsicmp(proc.c_str(), L"ClickShift") == 0) return;
    if (_wcsicmp(proc.c_str(), g_lastFgProc.c_str()) == 0) return;
    g_lastFgProc = proc;

    int matchIdx = 0;
    for (size_t i = 0; i < g_cfg.profiles.size(); ++i) {
        const auto& p = g_cfg.profiles[i];
        if (!p.isDefault && p.enabled && !p.processName.empty() && _wcsicmp(p.processName.c_str(), proc.c_str()) == 0) {
            matchIdx = static_cast<int>(i);
            break;
        }
    }
    if (matchIdx != g_cfg.activeProfileIndex)
        PostMessageW(g_mainWnd, WM_PROFILE_SWITCH, matchIdx, 0);
}

void ShowTrayMenu(HWND hwnd) {
    POINT pt{}; GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN, L"Open ClickShift");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_TOGGLE, g_cfg.remappingEnabled ? L"Pause Remapping" : L"Resume Remapping");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit");
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);
}

// ──────────────────────────────────────────────────────────────────────────
//  Main Window Procedure
// ──────────────────────────────────────────────────────────────────────────
LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            BOOL dark = TRUE;
            DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
            int corner = 2; /*DWMWCP_ROUND*/
            DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));

            g_editFont = CreateFontW(-Dp(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_brInput = CreateSolidBrush(kRefBgInput);

            auto makeEdit = [&](const wchar_t* text, int id) -> HWND {
                HWND e = CreateWindowExW(0, L"EDIT", text, WS_CHILD | ES_AUTOHSCROLL,
                    0, 0, 100, 20, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_hInst, nullptr);
                SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(g_editFont), TRUE);
                return e;
            };
            g_editSandbox1 = makeEdit(L"Select me & copy with your mouse!", ID_EDIT_SANDBOX1);
            g_editSandbox2 = makeEdit(L"Paste here with Right-Click + Scroll Down", ID_EDIT_SANDBOX2);
            g_editProfName = makeEdit(L"", ID_EDIT_PROF_NAME);
            g_editProfProc = makeEdit(L"", ID_EDIT_PROF_PROC);
            g_editMacroName = makeEdit(L"", ID_EDIT_MACRO_NAME);
            ReadLiveWindowsMouse();
            g_loading = false;
            return 0;
        }
        case WM_NCCALCSIZE:
            if (wp) return 0; // Borderless frame with native DWM rounded corners & shadow
            break;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            mmi->ptMinTrackSize.x = Dp(kMinW);
            mmi->ptMinTrackSize.y = Dp(kMinH);
            return 0;
        }
        case WM_NCHITTEST: {
            POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            ScreenToClient(hwnd, &pt);
            RECT rc{}; GetClientRect(hwnd, &rc);
            const int b = Dp(6);
            if (!IsZoomed(hwnd)) {
                if (pt.x < b && pt.y < b) return HTTOPLEFT;
                if (pt.x > rc.right - b && pt.y < b) return HTTOPRIGHT;
                if (pt.x < b && pt.y > rc.bottom - b) return HTBOTTOMLEFT;
                if (pt.x > rc.right - b && pt.y > rc.bottom - b) return HTBOTTOMRIGHT;
                if (pt.x < b) return HTLEFT;
                if (pt.x > rc.right - b) return HTRIGHT;
                if (pt.y < b) return HTTOP;
                if (pt.y > rc.bottom - b) return HTBOTTOM;
            }
            // Drag area: top bar (left of caption buttons) or sidebar brand header
            if ((pt.y < Dp(kTitleBarH) && pt.x < rc.right - Dp(138)) || (pt.x < Dp(kSidebarW) && pt.y < Dp(68)))
                return HTCAPTION;
            return HTCLIENT;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, kRefTextPrim);
            SetBkColor(hdc, kRefBgInput);
            return reinterpret_cast<LRESULT>(g_brInput);
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintMainWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            InvalidateMain();
            return 0;
        case WM_MOUSEMOVE: {
            float mx = static_cast<float>(GET_X_LPARAM(lp)) / g_dpiScale;
            float my = static_cast<float>(GET_Y_LPARAM(lp)) / g_dpiScale;
            if (g_activeSlider != 0) {
                UpdateSliderValueFromX(g_activeSlider, mx);
                return 0;
            }
            int found = -1;
            for (int i = static_cast<int>(g_hits.size()) - 1; i >= 0; --i) {
                if (g_hits[i].r.Contains(mx, my)) { found = i; break; }
            }
            if (found != g_hoverHitIdx) {
                g_hoverHitIdx = found;
                InvalidateMain();
            }
            SetCursor(LoadCursorW(nullptr, found >= 0 ? IDC_HAND : IDC_ARROW));
            return 0;
        }
        case WM_LBUTTONDOWN: {
            float mx = static_cast<float>(GET_X_LPARAM(lp)) / g_dpiScale;
            float my = static_cast<float>(GET_Y_LPARAM(lp)) / g_dpiScale;
            for (int i = static_cast<int>(g_hits.size()) - 1; i >= 0; --i) {
                if (g_hits[i].r.Contains(mx, my)) {
                    HitRect copy = g_hits[i];
                    HandleHitClick(copy, mx);
                    return 0;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (g_activeSlider != 0) {
                g_activeSlider = 0;
                ReleaseCapture();
                InvalidateMain();
            }
            return 0;
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (g_page == NavPage::ScrollSpeed && g_scrollSpeedMaxScroll > 0.0f) {
                g_scrollSpeedScrollY = std::clamp(g_scrollSpeedScrollY - (delta > 0 ? 40.0f : -40.0f), 0.0f, g_scrollSpeedMaxScroll);
                InvalidateMain();
            } else if (g_page == NavPage::Settings && g_settingsMaxScroll > 0.0f) {
                g_settingsScrollY = std::clamp(g_settingsScrollY - (delta > 0 ? 40.0f : -40.0f), 0.0f, g_settingsMaxScroll);
                InvalidateMain();
            } else if (g_page == NavPage::Macros && g_macroStepsMaxScroll > 0.0f) {
                g_macroStepsScrollY = std::clamp(g_macroStepsScrollY - (delta > 0 ? 34.0f : -34.0f), 0.0f, g_macroStepsMaxScroll);
                InvalidateMain();
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_TRAY_OPEN) { ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd); }
            else if (id == ID_TRAY_TOGGLE) PostMessageW(hwnd, WM_TOGGLE_ENGINE, 0, 0);
            else if (id == ID_TRAY_EXIT) { g_allowClose = true; DestroyWindow(hwnd); }
            return 0;
        }
        case WM_TOAST_SHOW: {
            auto* s = reinterpret_cast<std::wstring*>(lp);
            if (s) { ShowToast(*s); delete s; }
            return 0;
        }
        case WM_PULSE_ZONE:
            g_pulsedTarget = static_cast<MouseTarget>(wp);
            g_pulseTriggered = (lp != 0);
            g_pulseActive = true;
            if (g_page == NavPage::Buttons) InvalidateMain();
            SetTimer(hwnd, kPulseTimerId, 260, nullptr);
            return 0;
        case WM_TIMER:
            if (wp == kPulseTimerId) {
                KillTimer(hwnd, kPulseTimerId);
                g_pulseActive = false;
                if (g_page == NavPage::Buttons) InvalidateMain();
            }
            return 0;
        case WM_TOGGLE_ENGINE:
            g_macroStop.store(true);
            g_cfg.remappingEnabled = !g_cfg.remappingEnabled;
            SaveAll();
            ShowToast(g_cfg.remappingEnabled ? L"ClickShift Active" : L"ClickShift Paused");
            InvalidateMain();
            return 0;
        case WM_MACRO_REC_UPD:
            if (g_page == NavPage::Macros) InvalidateMain();
            return 0;
        case WM_MACRO_ESC_STOP:
            if (wp == 1 && !g_cfg.macros.empty()) {
                // Recording stopped via Esc
                auto steps = g_engine.StopRecording();
                EdgeGlow::SetMode(EdgeGlow::Mode::Off);
                g_cfg.macros[g_editMacroIdx].steps = std::move(steps);
                g_macroStepsScrollY = 0.0f;
                SaveAll();
                ShowToast(L"Recording stopped (Esc) — " + std::to_wstring(g_cfg.macros[g_editMacroIdx].steps.size()) + L" steps");
                InvalidateMain();
            } else if (wp == 2) {
                g_macroStop.store(true);
                g_engine.SetMacroPlaying(false);
                EdgeGlow::SetMode(EdgeGlow::Mode::Off);
                ShowToast(L"Macro stopped (Esc)");
            }
            return 0;
        case WM_EDGE_GLOW:
            EdgeGlow::SetMode(static_cast<EdgeGlow::Mode>(wp));
            return 0;
        case WM_PROFILE_SWITCH:
            g_cfg.activeProfileIndex = static_cast<int>(wp);
            SyncEngineAndTray();
            ShowToast(L"Profile: " + ActiveProfile().name);
            InvalidateMain();
            return 0;
        case WM_SHOW_EXISTING:
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
            return 0;
        case WM_TRAYICON:
            if (lp == WM_LBUTTONDBLCLK) { ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd); }
            else if (lp == WM_RBUTTONUP) ShowTrayMenu(hwnd);
            return 0;
        case WM_CLOSE:
            if (!g_allowClose && g_cfg.minimizeToTrayOnClose) {
                ShowWindow(hwnd, SW_HIDE);
                ShowToast(L"ClickShift is running in the tray");
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            Shell_NotifyIconW(NIM_DELETE, &g_nid);
            if (g_editFont) DeleteObject(g_editFont);
            if (g_brInput) DeleteObject(g_brInput);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR lpCmdLine, int) {
    g_hInst = hInst;
    SetProcessDPIAware();
    {
        HDC sc = GetDC(nullptr);
        int dpiX = GetDeviceCaps(sc, LOGPIXELSX);
        ReleaseDC(nullptr, sc);
        g_dpiScale = (dpiX > 0) ? (static_cast<float>(dpiX) / 96.0f) : 1.0f;
    }

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"ClickShift_Native_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(L"ClickShiftMainWnd", nullptr))
            PostMessageW(existing, WM_SHOW_EXISTING, 0, 0);
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    GdiplusStartupInput gsi;
    GdiplusStartup(&g_gdiplusToken, &gsi, nullptr);

    g_appIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
    g_cfg = ConfigStore::Load();

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = MainProc;
    wc.hInstance = hInst;
    wc.hIcon = g_appIcon;
    wc.hIconSm = g_appIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ClickShiftMainWnd";
    RegisterClassExW(&wc);

    WNDCLASSEXW twc{ sizeof(twc) };
    twc.lpfnWndProc = ToastProc;
    twc.hInstance = hInst;
    twc.lpszClassName = L"ClickShiftToastWnd";
    RegisterClassExW(&twc);

    int winW = Dp(1120);
    int winH = Dp(740);
    int sx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;
    g_mainWnd = CreateWindowExW(0, L"ClickShiftMainWnd", L"ClickShift",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
        sx, sy, winW, winH,
        nullptr, nullptr, hInst, nullptr);

    g_toastWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"ClickShiftToastWnd", L"", WS_POPUP, 0, 0, 220, 40,
        nullptr, nullptr, hInst, nullptr);

    EdgeGlow::Init(hInst);

    // Tray icon
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_mainWnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = g_appIcon;
    wcsncpy_s(g_nid.szTip, L"ClickShift — Active", _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    // Start hooks & monitor
    g_engine.onAction = ExecuteAction;
    g_engine.onPanicHotkey = []() { PostMessageW(g_mainWnd, WM_TOGGLE_ENGINE, 0, 0); };
    g_engine.onPulse = [](MouseTarget t, bool triggered) {
        if (g_mainWnd && IsWindowVisible(g_mainWnd))
            PostMessageW(g_mainWnd, WM_PULSE_ZONE, static_cast<WPARAM>(t), triggered ? 1 : 0);
    };
    g_engine.onRecordUpdated = []() {
        if (g_mainWnd && IsWindowVisible(g_mainWnd))
            PostMessageW(g_mainWnd, WM_MACRO_REC_UPD, 0, 0);
    };
    g_engine.onEscapePressed = []() -> bool {
        if (g_engine.IsRecording()) {
            PostMessageW(g_mainWnd, WM_MACRO_ESC_STOP, 1, 0);
            return true;
        }
        if (g_macroPlaying.load()) {
            g_macroStop.store(true);
            PostMessageW(g_mainWnd, WM_MACRO_ESC_STOP, 2, 0);
            return true;
        }
        return false;
    };
    g_engine.UpdateConfig(g_cfg, ActiveProfile());
    g_engine.Start();

    g_winEventHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    bool startMin = (lpCmdLine && wcsstr(lpCmdLine, L"--minimized") != nullptr);
    if (!startMin)
        ShowWindow(g_mainWnd, SW_SHOW);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_winEventHook) UnhookWinEvent(g_winEventHook);
    g_engine.Stop();
    EdgeGlow::Shutdown();
    ConfigStore::Save(g_cfg);

    GdiplusShutdown(g_gdiplusToken);
    if (hMutex) CloseHandle(hMutex);
    return 0;
}
