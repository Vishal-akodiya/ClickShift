#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace cs {

constexpr ULONG_PTR kSyntheticTag = 0x4D4B4559ULL; // "MKEY" loop-prevention tag

enum class MouseTarget : int {
    Left = 0,
    Right = 1,
    Middle = 2,
    XButton1 = 3,
    XButton2 = 4,
    ScrollUp = 5,
    ScrollDown = 6,
    TiltLeft = 7,
    TiltRight = 8,
    Count = 9
};

enum class ClickCadence : int {
    Single = 0,
    Double = 1,
    Triple = 2,
    Quadruple = 3,
    Quintuple = 4,
    Hold = 5,
    Count = 6
};

enum class ScrollTriggerMode : int {
    RightButtonChord = 0,
    MiddleButtonChord = 1,
    XButton1Chord = 2,
    XButton2Chord = 3,
    CtrlModifier = 4,
    AltModifier = 5,
    ShiftModifier = 6,
    RapidFlick2 = 7,
    RapidFlick3 = 8,
    PassThrough = 9,
    AlwaysReplace = 10,
    Count = 11
};

enum class ActionType : int {
    None = 0,
    Preset = 1,
    CustomHotkey = 2,
    OpenUrlOrApp = 3,
    TypeText = 4,
    Macro = 5
};

enum class MacroStepType : int {
    KeyDown = 0,
    KeyUp = 1,
    MouseDown = 2,
    MouseUp = 3,
    Delay = 4,
    MouseMove = 5
};

struct MacroStep {
    MacroStepType type = MacroStepType::Delay;
    int code = 0;     // VK code for keyboard, MouseTarget index for mouse, X for MouseMove
    int delayMs = 0;  // Duration in ms for Delay steps
    int y = 0;        // Y coordinate for MouseMove

    std::wstring ToString() const;
};

struct MacroDef {
    std::wstring name = L"New Macro";
    std::vector<MacroStep> steps;
    int repeatCount = 1;
    bool useOriginalDelays = true;
    int fixedDelayMs = 20;
};

enum class PresetId : int {
    Copy = 0,
    Paste,
    PastePlainText,
    Cut,
    Undo,
    Redo,
    SelectAll,
    Find,
    Save,
    NewTab,
    CloseTab,
    ReopenTab,
    NextTab,
    PrevTab,
    BrowserBack,
    BrowserForward,
    Refresh,
    TaskView,
    SwitchWindow,
    ShowDesktop,
    MinimizeWindow,
    MaximizeRestoreWindow,
    CloseWindow,
    SnippingTool,
    PrintScreen,
    TaskManager,
    EmojiPicker,
    OpenExplorer,
    RunDialog,
    LockComputer,
    VolumeUp,
    VolumeDown,
    VolumeMute,
    PlayPause,
    NextTrack,
    PrevTrack,
    ToggleSuperScroll,
    PauseResume,
    Count
};

struct HotkeySpec {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool win = false;
    int vk = 0;

    bool IsEmpty() const { return vk == 0 && !ctrl && !alt && !shift && !win; }
    std::wstring ToString() const;
};

struct ActionDef {
    ActionType type = ActionType::None;
    PresetId preset = PresetId::Copy;
    HotkeySpec hotkey;
    std::wstring argument;

    bool IsConfigured() const { return type != ActionType::None; }
    std::wstring Summary() const;
};

struct ButtonMapping {
    MouseTarget button = MouseTarget::ScrollUp;
    ClickCadence cadence = ClickCadence::Single;
    ScrollTriggerMode scrollMode = ScrollTriggerMode::RightButtonChord;
    ActionDef action;
    bool enabled = true;
    int cooldownMs = 320;
    bool suppressOriginal = false;

    bool IsScroll() const {
        return static_cast<int>(button) >= static_cast<int>(MouseTarget::ScrollUp);
    }
    bool BlocksNormalScroll() const {
        return IsScroll() && enabled && action.IsConfigured() && scrollMode == ScrollTriggerMode::AlwaysReplace;
    }
};

struct Profile {
    std::wstring name = L"Default (Global)";
    std::wstring processName; // e.g. L"chrome" (empty = global)
    bool isDefault = false;
    bool enabled = true;
    bool superScrollEnabled = false;
    double superScrollMultiplier = 1.5;
    bool reverseScroll = false;
    bool shiftScrollHorizontal = true;
    std::vector<ButtonMapping> mappings;
};

struct AppConfig {
    bool remappingEnabled = true;
    bool autoProfileSwitching = true;
    bool darkTheme = true;
    bool showToast = true;
    bool startWithWindows = false;
    bool startMinimized = true;
    bool minimizeToTrayOnClose = true;

    int holdDurationMs = 650;
    int multiClickWindowMs = 360;
    int dragThresholdPx = 8;
    int rapidFlickWindowMs = 260;

    // Captured first-run Windows settings (never overwritten on startup)
    bool pcBaselineCaptured = false;
    int basePointerSpeed = 10;
    bool basePrecision = true;
    bool baseSwapButtons = false;
    int baseDoubleClickMs = 500;
    int baseScrollLines = 3;

    HotkeySpec panicHotkey{ true, true, false, false, 'P' };
    int activeProfileIndex = 0;
    std::vector<Profile> profiles;
    std::vector<MacroDef> macros;
};

struct PresetInfo {
    PresetId id;
    const wchar_t* name;
    const wchar_t* category;
    const wchar_t* hint;
    HotkeySpec hotkey;
};

const std::vector<PresetInfo>& GetPresets();
const PresetInfo* FindPreset(PresetId id);

const wchar_t* TargetName(MouseTarget t);
const wchar_t* CadenceName(ClickCadence c);
const wchar_t* ScrollModeName(ScrollTriggerMode m);
std::wstring VirtualKeyName(int vk);

} // namespace cs
