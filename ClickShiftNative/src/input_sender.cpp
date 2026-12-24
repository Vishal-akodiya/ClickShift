#include "input_sender.h"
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

void SendMouseWheel(int delta, bool horizontal) {
    INPUT in = MakeMouse(horizontal ? MOUSEEVENTF_HWHEEL : MOUSEEVENTF_WHEEL, static_cast<DWORD>(delta));
    SendInput(1, &in, sizeof(INPUT));
}

} // namespace cs::InputSender
