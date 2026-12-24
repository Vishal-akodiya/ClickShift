#pragma once
#include "types.h"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

namespace cs {

class HookEngine {
public:
    HookEngine();
    ~HookEngine();

    void UpdateConfig(const AppConfig& cfg, const Profile& activeProfile);
    bool Start();
    void Stop();

    std::function<void(const ActionDef&, const std::wstring&)> onAction;
    std::function<void()> onPanicHotkey;
    std::function<void(MouseTarget, bool)> onPulse;
    std::function<void()> onRecordUpdated;
    std::function<bool()> onEscapePressed;

    void StartRecording(bool recordMouseButtons = true, bool recordMouseMove = true);
    std::vector<MacroStep> StopRecording();
    bool IsRecording() const { return _recording.load(); }
    void SetMacroPlaying(bool playing) { _macroPlaying.store(playing); }
    size_t RecordedStepCount() const;

private:
    struct Snapshot {
        bool enabled = true;
        int holdMs = 650;
        int multiClickMs = 360;
        int dragThreshSq = 64;
        int rapidFlickMs = 260;
        bool superScroll = false;
        double superMult = 1.5;
        bool reverseScroll = false;
        bool shiftHorizontal = true;
        HotkeySpec panicHotkey;

        bool hasBtnMap[9][6]{};
        ButtonMapping btnMap[9][6]{};
        std::vector<ButtonMapping> wheelMap[9];
        bool usedAsChord[9]{};
    };

    struct ButtonState {
        std::atomic<bool> down{ false };
        bool deferredDown = false;
        bool passedDown = false;
        bool chordConsumed = false;
        bool holdTriggered = false;
        POINT downPt{ 0, 0 };
        int clickCount = 0;
        ULONGLONG lastUpMs = 0;
        std::atomic<uint64_t> holdGen{ 0 };
    };

    struct WheelTracker {
        int accum = 0;
        ULONGLONG lastTickMs = 0;
        int flickCount = 0;
        ULONGLONG lastFlickMs = 0;
        ULONGLONG lastTriggerMs = 0;
    };

    static LRESULT CALLBACK MouseProc(int nCode, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam);

    bool HandleButtonDown(MouseTarget btn, const MSLLHOOKSTRUCT& info, const Snapshot& snap);
    bool HandleButtonUp(MouseTarget btn, const Snapshot& snap);
    bool HandleWheel(bool horizontal, const MSLLHOOKSTRUCT& info, const Snapshot& snap);
    void HandleMouseMove(POINT pt, const Snapshot& snap);
    void MarkChordConsumed(ScrollTriggerMode mode);
    void DispatchActionAsync(ActionDef action, std::wstring label, MouseTarget target);
    void SetDown(int idx, bool down);
    void RecordStep(MacroStepType type, int code, int y = 0);

    HHOOK _mouseHook = nullptr;
    HHOOK _kbdHook = nullptr;
    std::shared_ptr<const Snapshot> _snapshot;
    ButtonState _btnStates[5]{};
    WheelTracker _wheel[9]{};
    std::atomic<int> _downCount{ 0 };

    std::atomic<bool> _recording{ false };
    std::atomic<bool> _macroPlaying{ false };
    bool _recordMouse = true;
    bool _recordMouseMove = true;
    ULONGLONG _lastRecordMs = 0;
    ULONGLONG _lastMoveRecordMs = 0;
    bool _hasLastMovePt = false;
    POINT _lastMovePt{ 0, 0 };
    mutable std::mutex _recMutex;
    std::vector<MacroStep> _recorded;

    static HookEngine* s_instance;
};

} // namespace cs
