#pragma once
#include "types.h"
#include <atomic>

namespace cs {

namespace InputSender {
    bool IsKeyDown(int vk);
    bool IsCtrlDown();
    bool IsAltDown();
    bool IsShiftDown();
    bool IsWinDown();

    void SendHotkey(const HotkeySpec& spec);
    void SendKeyDown(int vk);
    void SendKeyUp(int vk);
    void SendKeyTap(int vk);
    void SendText(const std::wstring& text);
    void SendMouseDown(MouseTarget btn);
    void SendMouseUp(MouseTarget btn);
    void SendMouseClick(MouseTarget btn);
    void SendMouseMoveAbs(int x, int y);
    void SendMouseMoveSmooth(int targetX, int targetY, int durationMs, std::atomic<bool>* stopFlag = nullptr);
    void SendMouseWheel(int delta, bool horizontal = false);
    void PlayMacro(const MacroDef& macro, std::atomic<bool>* stopFlag = nullptr);
}

} // namespace cs
