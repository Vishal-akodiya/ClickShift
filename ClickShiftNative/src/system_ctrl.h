#pragma once
#include <windows.h>
#include <string>

namespace cs::SystemCtrl {

int GetPointerSpeed();
void SetPointerSpeed(int speed);

bool GetPointerPrecision();
void SetPointerPrecision(bool enabled);

bool GetButtonsSwapped();
void SetButtonsSwapped(bool swapped);

int GetDoubleClickSpeed();
void SetDoubleClickSpeed(int ms);

int GetWheelScrollLines();
void SetWheelScrollLines(int lines);

void MinimizeForegroundWindow();
void ToggleMaximizeForegroundWindow();

bool IsRunningAsAdmin();
void RestartAsAdmin();

bool GetStartWithWindows();
void SetStartWithWindows(bool enable, bool startMinimized);
std::wstring GetForegroundProcessName(HWND hwnd);
void LaunchTarget(const std::wstring& pathOrUrl);

} // namespace cs::SystemCtrl
