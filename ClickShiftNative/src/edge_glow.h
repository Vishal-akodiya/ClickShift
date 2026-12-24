#pragma once
#include <windows.h>

namespace cs::EdgeGlow {

enum class Mode : int {
    Off = 0,
    Playing = 1,   // ChatGPT-style cyan / blue / violet / magenta animated glow
    Recording = 2  // Soft red / coral / amber pulse
};

void Init(HINSTANCE hInst);
void Shutdown();
void SetMode(Mode mode);

} // namespace cs::EdgeGlow
