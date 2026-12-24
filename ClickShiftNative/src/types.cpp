#include "types.h"
#include <cstdio>

namespace cs {

std::wstring VirtualKeyName(int vk) {
    if (vk >= '0' && vk <= '9') return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= 'A' && vk <= 'Z') return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) {
        wchar_t buf[8];
        swprintf_s(buf, L"F%d", vk - VK_F1 + 1);
        return buf;
    }
    switch (vk) {
        case VK_BACK: return L"Backspace";
        case VK_TAB: return L"Tab";
        case VK_RETURN: return L"Enter";
        case VK_ESCAPE: return L"Esc";
        case VK_SPACE: return L"Space";
        case VK_PRIOR: return L"PgUp";
        case VK_NEXT: return L"PgDn";
        case VK_END: return L"End";
        case VK_HOME: return L"Home";
        case VK_LEFT: return L"Left";
        case VK_UP: return L"Up";
        case VK_RIGHT: return L"Right";
        case VK_DOWN: return L"Down";
        case VK_SNAPSHOT: return L"PrtScn";
        case VK_INSERT: return L"Insert";
        case VK_DELETE: return L"Delete";
        case VK_LCONTROL: return L"LCtrl";
        case VK_RCONTROL: return L"RCtrl";
        case VK_CONTROL: return L"Ctrl";
        case VK_LMENU: return L"LAlt";
        case VK_RMENU: return L"RAlt";
        case VK_MENU: return L"Alt";
        case VK_LSHIFT: return L"LShift";
        case VK_RSHIFT: return L"RShift";
        case VK_SHIFT: return L"Shift";
        case VK_LWIN: return L"LWin";
        case VK_RWIN: return L"RWin";
        case VK_CAPITAL: return L"CapsLock";
        case VK_OEM_PERIOD: return L".";
        case VK_VOLUME_MUTE: return L"Mute";
        case VK_VOLUME_DOWN: return L"Vol-";
        case VK_VOLUME_UP: return L"Vol+";
        case VK_MEDIA_NEXT_TRACK: return L"Next";
        case VK_MEDIA_PREV_TRACK: return L"Prev";
        case VK_MEDIA_PLAY_PAUSE: return L"Play/Pause";
        default: {
            wchar_t buf[16];
            swprintf_s(buf, L"VK 0x%02X", vk);
            return buf;
        }
    }
}

std::wstring HotkeySpec::ToString() const {
    std::wstring out;
    auto append = [&](const wchar_t* s) {
        if (!out.empty()) out += L" + ";
        out += s;
    };
    if (ctrl) append(L"Ctrl");
    if (alt) append(L"Alt");
    if (shift) append(L"Shift");
    if (win) append(L"Win");
    if (vk != 0) append(VirtualKeyName(vk).c_str());
    return out.empty() ? L"None" : out;
}

const std::vector<PresetInfo>& GetPresets() {
    static const std::vector<PresetInfo> presets = {
        { PresetId::Copy, L"Copy", L"Editing", L"Ctrl+C", { true, false, false, false, 'C' } },
        { PresetId::Paste, L"Paste", L"Editing", L"Ctrl+V", { true, false, false, false, 'V' } },
        { PresetId::PastePlainText, L"Paste Plain Text", L"Editing", L"Ctrl+Shift+V", { true, false, true, false, 'V' } },
        { PresetId::Cut, L"Cut", L"Editing", L"Ctrl+X", { true, false, false, false, 'X' } },
        { PresetId::Undo, L"Undo", L"Editing", L"Ctrl+Z", { true, false, false, false, 'Z' } },
        { PresetId::Redo, L"Redo", L"Editing", L"Ctrl+Y", { true, false, false, false, 'Y' } },
        { PresetId::SelectAll, L"Select All", L"Editing", L"Ctrl+A", { true, false, false, false, 'A' } },
        { PresetId::Find, L"Find", L"Editing", L"Ctrl+F", { true, false, false, false, 'F' } },
        { PresetId::Save, L"Save", L"Editing", L"Ctrl+S", { true, false, false, false, 'S' } },

        { PresetId::NewTab, L"New Tab", L"Browser", L"Ctrl+T", { true, false, false, false, 'T' } },
        { PresetId::CloseTab, L"Close Tab", L"Browser", L"Ctrl+W", { true, false, false, false, 'W' } },
        { PresetId::ReopenTab, L"Reopen Closed Tab", L"Browser", L"Ctrl+Shift+T", { true, false, true, false, 'T' } },
        { PresetId::NextTab, L"Next Tab", L"Browser", L"Ctrl+Tab", { true, false, false, false, VK_TAB } },
        { PresetId::PrevTab, L"Previous Tab", L"Browser", L"Ctrl+Shift+Tab", { true, false, true, false, VK_TAB } },
        { PresetId::BrowserBack, L"Navigate Back", L"Browser", L"Alt+Left", { false, true, false, false, VK_LEFT } },
        { PresetId::BrowserForward, L"Navigate Forward", L"Browser", L"Alt+Right", { false, true, false, false, VK_RIGHT } },
        { PresetId::Refresh, L"Refresh", L"Browser", L"F5", { false, false, false, false, VK_F5 } },

        { PresetId::TaskView, L"Task View", L"Window", L"Win+Tab", { false, false, false, true, VK_TAB } },
        { PresetId::SwitchWindow, L"Switch Window", L"Window", L"Alt+Tab", { false, true, false, false, VK_TAB } },
        { PresetId::ShowDesktop, L"Show Desktop", L"Window", L"Win+D", { false, false, false, true, 'D' } },
        { PresetId::MinimizeWindow, L"Minimize Window", L"Window", L"Win Cmd", {} },
        { PresetId::MaximizeRestoreWindow, L"Maximize / Restore", L"Window", L"Win Cmd", {} },
        { PresetId::CloseWindow, L"Close Window", L"Window", L"Alt+F4", { false, true, false, false, VK_F4 } },
        { PresetId::SnippingTool, L"Screenshot (Snip)", L"Window", L"Win+Shift+S", { false, false, true, true, 'S' } },
        { PresetId::PrintScreen, L"Print Screen", L"Window", L"PrtScn", { false, false, false, false, VK_SNAPSHOT } },
        { PresetId::TaskManager, L"Task Manager", L"Window", L"Ctrl+Shift+Esc", { true, false, true, false, VK_ESCAPE } },
        { PresetId::EmojiPicker, L"Emoji Picker", L"Window", L"Win+.", { false, false, false, true, VK_OEM_PERIOD } },
        { PresetId::OpenExplorer, L"File Explorer", L"Window", L"Win+E", { false, false, false, true, 'E' } },
        { PresetId::RunDialog, L"Run Dialog", L"Window", L"Win+R", { false, false, false, true, 'R' } },
        { PresetId::LockComputer, L"Lock PC", L"Window", L"Win+L", {} },

        { PresetId::VolumeUp, L"Volume Up", L"Media", L"Vol+", { false, false, false, false, VK_VOLUME_UP } },
        { PresetId::VolumeDown, L"Volume Down", L"Media", L"Vol-", { false, false, false, false, VK_VOLUME_DOWN } },
        { PresetId::VolumeMute, L"Mute / Unmute", L"Media", L"Mute", { false, false, false, false, VK_VOLUME_MUTE } },
        { PresetId::PlayPause, L"Play / Pause", L"Media", L"Media", { false, false, false, false, VK_MEDIA_PLAY_PAUSE } },
        { PresetId::NextTrack, L"Next Track", L"Media", L"Next", { false, false, false, false, VK_MEDIA_NEXT_TRACK } },
        { PresetId::PrevTrack, L"Previous Track", L"Media", L"Prev", { false, false, false, false, VK_MEDIA_PREV_TRACK } },

        { PresetId::ToggleSuperScroll, L"Toggle Super Scroll", L"ClickShift", L"Boost", {} },
        { PresetId::PauseResume, L"Pause / Resume", L"ClickShift", L"Engine", {} },
    };
    return presets;
}

const PresetInfo* FindPreset(PresetId id) {
    for (const auto& p : GetPresets()) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

std::wstring MacroStep::ToString() const {
    switch (type) {
        case MacroStepType::KeyDown: return L"Key Down: " + VirtualKeyName(code);
        case MacroStepType::KeyUp:   return L"Key Up: " + VirtualKeyName(code);
        case MacroStepType::MouseDown:
            return std::wstring(L"Mouse Down: ") + TargetName(static_cast<MouseTarget>(code));
        case MacroStepType::MouseUp:
            return std::wstring(L"Mouse Up: ") + TargetName(static_cast<MouseTarget>(code));
        case MacroStepType::Delay: {
            wchar_t buf[32];
            swprintf_s(buf, L"Wait %d ms", delayMs);
            return buf;
        }
        case MacroStepType::MouseMove: {
            wchar_t buf[48];
            swprintf_s(buf, L"Move to (%d, %d)", code, y);
            return buf;
        }
        default: return L"Step";
    }
}

std::wstring ActionDef::Summary() const {
    switch (type) {
        case ActionType::Preset: {
            if (auto* p = FindPreset(preset)) return p->name;
            return L"Preset";
        }
        case ActionType::CustomHotkey: return hotkey.ToString();
        case ActionType::OpenUrlOrApp: return argument.empty() ? L"Launch" : argument;
        case ActionType::TypeText: return argument.empty() ? L"Type Text" : argument;
        case ActionType::Macro: return argument.empty() ? L"Macro" : (L"Macro: " + argument);
        default: return L"None";
    }
}

const wchar_t* TargetName(MouseTarget t) {
    switch (t) {
        case MouseTarget::Left: return L"Left Click";
        case MouseTarget::Right: return L"Right Click";
        case MouseTarget::Middle: return L"Wheel Click";
        case MouseTarget::XButton1: return L"Back Button";
        case MouseTarget::XButton2: return L"Forward Button";
        case MouseTarget::ScrollUp: return L"Scroll Up";
        case MouseTarget::ScrollDown: return L"Scroll Down";
        case MouseTarget::TiltLeft: return L"Tilt Left";
        case MouseTarget::TiltRight: return L"Tilt Right";
        default: return L"Unknown";
    }
}

const wchar_t* CadenceName(ClickCadence c) {
    switch (c) {
        case ClickCadence::Single: return L"1 Click";
        case ClickCadence::Double: return L"2 Clicks";
        case ClickCadence::Triple: return L"3 Clicks";
        case ClickCadence::Quadruple: return L"4 Clicks";
        case ClickCadence::Quintuple: return L"5 Clicks";
        case ClickCadence::Hold: return L"Hold";
        default: return L"";
    }
}

const wchar_t* ScrollModeName(ScrollTriggerMode m) {
    switch (m) {
        case ScrollTriggerMode::RightButtonChord: return L"Right-Click + Scroll";
        case ScrollTriggerMode::MiddleButtonChord: return L"Wheel-Click + Scroll";
        case ScrollTriggerMode::XButton1Chord: return L"Back + Scroll";
        case ScrollTriggerMode::XButton2Chord: return L"Forward + Scroll";
        case ScrollTriggerMode::CtrlModifier: return L"Ctrl + Scroll";
        case ScrollTriggerMode::AltModifier: return L"Alt + Scroll";
        case ScrollTriggerMode::ShiftModifier: return L"Shift + Scroll";
        case ScrollTriggerMode::RapidFlick2: return L"Double Flick (2x)";
        case ScrollTriggerMode::RapidFlick3: return L"Triple Flick (3x)";
        case ScrollTriggerMode::PassThrough: return L"Pass-Through (Scroll + Act)";
        case ScrollTriggerMode::AlwaysReplace: return L"Always Replace (Blocks Scroll)";
        default: return L"";
    }
}

} // namespace cs
