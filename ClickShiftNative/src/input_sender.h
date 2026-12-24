#pragma once
#include "types.h"

namespace cs {

namespace InputSender {
    bool IsKeyDown(int vk);
    bool IsCtrlDown();
    bool IsAltDown();
    bool IsShiftDown();
    bool IsWinDown();

    void SendHotkey(const HotkeySpec& spec);
    void SendKeyTap(int vk);
    void SendText(const std::wstring& text);
    void SendMouseDown(MouseTarget btn);
    void SendMouseUp(MouseTarget btn);
    void SendMouseClick(MouseTarget btn);
    void SendMouseWheel(int delta, bool horizontal = false);
}

} // namespace cs
