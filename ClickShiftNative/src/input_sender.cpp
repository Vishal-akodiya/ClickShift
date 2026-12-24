#include "input_sender.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace cs::InputSender {

static bool IsExtended(int vk) {
    switch (vk) {
        case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
        case VK_INSERT: case VK_DELETE:
        case VK_LWIN: case VK_RWIN: case VK_APPS:
        case VK_RCONTROL: case VK_RMENU: case VK_DIVIDE: case VK_SNAPSHOT:
            return true;
        default: return false;
    }
}

static INPUT MakeKey(WORD vk, bool keyUp) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = (keyUp ? KEYEVENTF_KEYUP : 0) | (IsExtended(vk) ? KEYEVENTF_EXTENDEDKEY : 0);
    in.ki.dwExtraInfo = kSyntheticTag;
    return in;
}

static INPUT MakeUnicode(wchar_t ch, bool keyUp) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(ch);
    in.ki.dwFlags = KEYEVENTF_UNICODE | (keyUp ? KEYEVENTF_KEYUP : 0);
    in.ki.dwExtraInfo = kSyntheticTag;
    return in;
}

static INPUT MakeMouse(DWORD flags, DWORD mouseData = 0) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.mouseData = mouseData;
    in.mi.dwFlags = flags;
    in.mi.dwExtraInfo = kSyntheticTag;
    return in;
}

bool IsKeyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
bool IsCtrlDown() { return IsKeyDown(VK_LCONTROL) || IsKeyDown(VK_RCONTROL) || IsKeyDown(VK_CONTROL); }
bool IsAltDown() { return IsKeyDown(VK_LMENU) || IsKeyDown(VK_RMENU) || IsKeyDown(VK_MENU); }
bool IsShiftDown() { return IsKeyDown(VK_LSHIFT) || IsKeyDown(VK_RSHIFT) || IsKeyDown(VK_SHIFT); }
bool IsWinDown() { return IsKeyDown(VK_LWIN) || IsKeyDown(VK_RWIN); }

void SendHotkey(const HotkeySpec& spec) {
    if (spec.IsEmpty()) return;

    bool physCtrl = IsCtrlDown();
    bool physAlt = IsAltDown();
    bool physShift = IsShiftDown();
    bool physWin = IsWinDown();

    std::vector<INPUT> inputs;
    inputs.reserve(16);
    std::vector<WORD> tempReleased;
    std::vector<WORD> pressed;

    if (physAlt && !spec.alt) {
        inputs.push_back(MakeKey(VK_NONAME, false));
        inputs.push_back(MakeKey(VK_NONAME, true));
        if (IsKeyDown(VK_LMENU)) { inputs.push_back(MakeKey(VK_LMENU, true)); tempReleased.push_back(VK_LMENU); }
        if (IsKeyDown(VK_RMENU)) { inputs.push_back(MakeKey(VK_RMENU, true)); tempReleased.push_back(VK_RMENU); }
    }
    if (physShift && !spec.shift) {
        if (IsKeyDown(VK_LSHIFT)) { inputs.push_back(MakeKey(VK_LSHIFT, true)); tempReleased.push_back(VK_LSHIFT); }
        if (IsKeyDown(VK_RSHIFT)) { inputs.push_back(MakeKey(VK_RSHIFT, true)); tempReleased.push_back(VK_RSHIFT); }
    }
    if (physCtrl && !spec.ctrl) {
        if (IsKeyDown(VK_LCONTROL)) { inputs.push_back(MakeKey(VK_LCONTROL, true)); tempReleased.push_back(VK_LCONTROL); }
        if (IsKeyDown(VK_RCONTROL)) { inputs.push_back(MakeKey(VK_RCONTROL, true)); tempReleased.push_back(VK_RCONTROL); }
    }
    if (physWin && !spec.win) {
        inputs.push_back(MakeKey(VK_NONAME, false));
        inputs.push_back(MakeKey(VK_NONAME, true));
        if (IsKeyDown(VK_LWIN)) { inputs.push_back(MakeKey(VK_LWIN, true)); tempReleased.push_back(VK_LWIN); }
        if (IsKeyDown(VK_RWIN)) { inputs.push_back(MakeKey(VK_RWIN, true)); tempReleased.push_back(VK_RWIN); }
    }

    if (spec.ctrl && !physCtrl) { inputs.push_back(MakeKey(VK_LCONTROL, false)); pressed.push_back(VK_LCONTROL); }
    if (spec.alt && !physAlt) { inputs.push_back(MakeKey(VK_LMENU, false)); pressed.push_back(VK_LMENU); }
    if (spec.shift && !physShift) { inputs.push_back(MakeKey(VK_LSHIFT, false)); pressed.push_back(VK_LSHIFT); }
    if (spec.win && !physWin) { inputs.push_back(MakeKey(VK_LWIN, false)); pressed.push_back(VK_LWIN); }

    if (spec.vk != 0) {
        inputs.push_back(MakeKey(static_cast<WORD>(spec.vk), false));
        inputs.push_back(MakeKey(static_cast<WORD>(spec.vk), true));
    }

    for (auto it = pressed.rbegin(); it != pressed.rend(); ++it) {
        if (*it == VK_LMENU && spec.vk == 0) {
            inputs.push_back(MakeKey(VK_NONAME, false));
            inputs.push_back(MakeKey(VK_NONAME, true));
        }
        inputs.push_back(MakeKey(*it, true));
    }

    for (WORD vk : tempReleased)
        inputs.push_back(MakeKey(vk, false));

    if (!inputs.empty())
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

void SendKeyDown(int vk) {
    INPUT in = MakeKey(static_cast<WORD>(vk), false);
    SendInput(1, &in, sizeof(INPUT));
}

void SendKeyUp(int vk) {
    INPUT in = MakeKey(static_cast<WORD>(vk), true);
    SendInput(1, &in, sizeof(INPUT));
}

void SendKeyTap(int vk) {
    INPUT in[2] = { MakeKey(static_cast<WORD>(vk), false), MakeKey(static_cast<WORD>(vk), true) };
    SendInput(2, in, sizeof(INPUT));
}

void SendText(const std::wstring& text) {
    if (text.empty()) return;
    std::vector<INPUT> inputs;
    inputs.reserve(text.size() * 2);
    for (wchar_t ch : text) {
        if (ch == L'\r') continue;
        if (ch == L'\n') {
            inputs.push_back(MakeKey(VK_RETURN, false));
            inputs.push_back(MakeKey(VK_RETURN, true));
        } else {
            inputs.push_back(MakeUnicode(ch, false));
            inputs.push_back(MakeUnicode(ch, true));
        }
    }
    if (!inputs.empty())
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

void SendMouseDown(MouseTarget btn) {
    INPUT in{};
    switch (btn) {
        case MouseTarget::Left: in = MakeMouse(MOUSEEVENTF_LEFTDOWN); break;
        case MouseTarget::Right: in = MakeMouse(MOUSEEVENTF_RIGHTDOWN); break;
        case MouseTarget::Middle: in = MakeMouse(MOUSEEVENTF_MIDDLEDOWN); break;
        case MouseTarget::XButton1: in = MakeMouse(MOUSEEVENTF_XDOWN, XBUTTON1); break;
        case MouseTarget::XButton2: in = MakeMouse(MOUSEEVENTF_XDOWN, XBUTTON2); break;
        default: return;
    }
    SendInput(1, &in, sizeof(INPUT));
}

void SendMouseUp(MouseTarget btn) {
    INPUT in{};
    switch (btn) {
        case MouseTarget::Left: in = MakeMouse(MOUSEEVENTF_LEFTUP); break;
        case MouseTarget::Right: in = MakeMouse(MOUSEEVENTF_RIGHTUP); break;
        case MouseTarget::Middle: in = MakeMouse(MOUSEEVENTF_MIDDLEUP); break;
        case MouseTarget::XButton1: in = MakeMouse(MOUSEEVENTF_XUP, XBUTTON1); break;
        case MouseTarget::XButton2: in = MakeMouse(MOUSEEVENTF_XUP, XBUTTON2); break;
        default: return;
    }
    SendInput(1, &in, sizeof(INPUT));
}

void SendMouseClick(MouseTarget btn) {
    SendMouseDown(btn);
    SendMouseUp(btn);
}

void SendMouseMoveAbs(int x, int y) {
    // 1. Set exact pixel coordinates first (immune to DPI / virtual-screen rounding issues)
    SetCursorPos(x, y);

    // 2. Also emit a tagged synthetic move so apps listening to raw/hook mouse events update hover state
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 1) vw = GetSystemMetrics(SM_CXSCREEN);
    if (vh <= 1) vh = GetSystemMetrics(SM_CYSCREEN);
    if (vw <= 1 || vh <= 1) return;

    long nx = static_cast<long>(std::llround(static_cast<double>(x - vx) * 65535.0 / static_cast<double>(vw - 1)));
    long ny = static_cast<long>(std::llround(static_cast<double>(y - vy) * 65535.0 / static_cast<double>(vh - 1)));

    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = nx;
    in.mi.dy = ny;
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    in.mi.dwExtraInfo = kSyntheticTag;
    SendInput(1, &in, sizeof(INPUT));
}

void SendMouseMoveSmooth(int targetX, int targetY, int durationMs, std::atomic<bool>* stopFlag) {
    POINT start{};
    if (!GetCursorPos(&start)) {
        SendMouseMoveAbs(targetX, targetY);
        return;
    }

    double dx = static_cast<double>(targetX - start.x);
    double dy = static_cast<double>(targetY - start.y);
    double dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 2.0) {
        SendMouseMoveAbs(targetX, targetY);
        return;
    }

    // Clamp duration so even short hops look smooth and long jumps feel crisp
    int dur = durationMs;
    if (dur <= 0) {
        dur = static_cast<int>(std::clamp(dist * 0.25, 24.0, 140.0));
    } else {
        dur = std::clamp(dur, 18, 220);
    }

    int steps = (std::max)(2, dur / 8); // ~125 Hz smooth glide
    ULONGLONG t0 = GetTickCount64();
    for (int i = 1; i <= steps; ++i) {
        if (stopFlag && stopFlag->load()) return;
        double u = static_cast<double>(i) / static_cast<double>(steps);
        // Smoothstep ease-out curve for natural glide
        double ease = u * u * (3.0 - 2.0 * u);
        int ix = start.x + static_cast<int>(std::llround(dx * ease));
        int iy = start.y + static_cast<int>(std::llround(dy * ease));
        SetCursorPos(ix, iy);

        ULONGLONG targetTick = t0 + static_cast<ULONGLONG>(std::llround(dur * u));
        ULONGLONG now = GetTickCount64();
        if (targetTick > now) Sleep(static_cast<DWORD>(targetTick - now));
    }

    SendMouseMoveAbs(targetX, targetY);
}

void SendMouseWheel(int delta, bool horizontal) {
    INPUT in = MakeMouse(horizontal ? MOUSEEVENTF_HWHEEL : MOUSEEVENTF_WHEEL, static_cast<DWORD>(delta));
    SendInput(1, &in, sizeof(INPUT));
}

static void InterruptibleSleep(int ms, std::atomic<bool>* stopFlag) {
    if (ms <= 0) return;
    int remaining = ms;
    while (remaining > 0) {
        if (stopFlag && stopFlag->load()) return;
        int chunk = (remaining > 15) ? 15 : remaining;
        Sleep(static_cast<DWORD>(chunk));
        remaining -= chunk;
    }
}

void PlayMacro(const MacroDef& macro, std::atomic<bool>* stopFlag) {
    if (macro.steps.empty()) return;
    int repeats = (std::max)(1, (std::min)(macro.repeatCount, 20));
    std::vector<int> heldKeys;
    std::vector<MouseTarget> heldButtons;

    for (int r = 0; r < repeats; ++r) {
        int pendingMoveDelay = 0;
        bool hasPrevMove = false;
        for (size_t idx = 0; idx < macro.steps.size(); ++idx) {
            if (stopFlag && stopFlag->load()) goto cleanup;
            const auto& st = macro.steps[idx];
            switch (st.type) {
                case MacroStepType::Delay:
                    if (macro.useOriginalDelays) {
                        // If the very next step is a MouseMove, fold this delay into the move timing
                        if (idx + 1 < macro.steps.size() && macro.steps[idx + 1].type == MacroStepType::MouseMove) {
                            pendingMoveDelay = (std::min)(st.delayMs, 5000);
                        } else {
                            InterruptibleSleep((std::min)(st.delayMs, 5000), stopFlag);
                        }
                    }
                    break;
                case MacroStepType::KeyDown:
                    SendKeyDown(st.code);
                    if (std::find(heldKeys.begin(), heldKeys.end(), st.code) == heldKeys.end())
                        heldKeys.push_back(st.code);
                    if (!macro.useOriginalDelays && macro.fixedDelayMs > 0)
                        InterruptibleSleep(macro.fixedDelayMs, stopFlag);
                    break;
                case MacroStepType::KeyUp:
                    SendKeyUp(st.code);
                    heldKeys.erase(std::remove(heldKeys.begin(), heldKeys.end(), st.code), heldKeys.end());
                    if (!macro.useOriginalDelays && macro.fixedDelayMs > 0)
                        InterruptibleSleep(macro.fixedDelayMs, stopFlag);
                    break;
                case MacroStepType::MouseDown: {
                    auto btn = static_cast<MouseTarget>(st.code);
                    // Small settle so DWM titlebar buttons (Minimize/Maximize/Close) register hover before click
                    InterruptibleSleep(12, stopFlag);
                    if (stopFlag && stopFlag->load()) goto cleanup;
                    SendMouseDown(btn);
                    if (std::find(heldButtons.begin(), heldButtons.end(), btn) == heldButtons.end())
                        heldButtons.push_back(btn);
                    if (!macro.useOriginalDelays && macro.fixedDelayMs > 0)
                        InterruptibleSleep(macro.fixedDelayMs, stopFlag);
                    break;
                }
                case MacroStepType::MouseUp: {
                    auto btn = static_cast<MouseTarget>(st.code);
                    SendMouseUp(btn);
                    heldButtons.erase(std::remove(heldButtons.begin(), heldButtons.end(), btn), heldButtons.end());
                    if (!macro.useOriginalDelays && macro.fixedDelayMs > 0)
                        InterruptibleSleep(macro.fixedDelayMs, stopFlag);
                    break;
                }
                case MacroStepType::MouseMove: {
                    int glideMs = macro.useOriginalDelays ? pendingMoveDelay : macro.fixedDelayMs;
                    pendingMoveDelay = 0;
                    if (!hasPrevMove) {
                        // Smoothly travel from current cursor position to the first recorded point
                        SendMouseMoveSmooth(st.code, st.y, glideMs > 0 ? glideMs : 120, stopFlag);
                        hasPrevMove = true;
                    } else if (glideMs > 28) {
                        // Interpolate long gaps smoothly between recorded points
                        SendMouseMoveSmooth(st.code, st.y, glideMs, stopFlag);
                    } else {
                        // Dense path points: step directly to the exact recorded coord
                        if (glideMs > 0) InterruptibleSleep(glideMs, stopFlag);
                        SendMouseMoveAbs(st.code, st.y);
                    }
                    break;
                }
            }
        }
    }

cleanup:
    for (int vk : heldKeys) SendKeyUp(vk);
    for (auto btn : heldButtons) SendMouseUp(btn);
}

} // namespace cs::InputSender
