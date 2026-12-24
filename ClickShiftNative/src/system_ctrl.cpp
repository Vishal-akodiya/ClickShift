#include "system_ctrl.h"
#include <shellapi.h>
#include <algorithm>

namespace cs::SystemCtrl {

int GetPointerSpeed() {
    int spd = 10;
    SystemParametersInfoW(SPI_GETMOUSESPEED, 0, &spd, 0);
    return std::clamp(spd, 1, 20);
}

void SetPointerSpeed(int speed) {
    int c = std::clamp(speed, 1, 20);
    SystemParametersInfoW(SPI_SETMOUSESPEED, 0, reinterpret_cast<PVOID>(static_cast<INT_PTR>(c)),
        SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

bool GetPointerPrecision() {
    int p[3] = { 0, 0, 0 };
    SystemParametersInfoW(SPI_GETMOUSE, 0, p, 0);
    return p[2] != 0;
}

void SetPointerPrecision(bool enabled) {
    int p[3] = { 0, 0, 0 };
    SystemParametersInfoW(SPI_GETMOUSE, 0, p, 0);
    p[0] = enabled ? 6 : 0;
    p[1] = enabled ? 10 : 0;
    p[2] = enabled ? 1 : 0;
    SystemParametersInfoW(SPI_SETMOUSE, 0, p, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

bool GetButtonsSwapped() { return GetSystemMetrics(SM_SWAPBUTTON) != 0; }

void SetButtonsSwapped(bool swapped) {
    SystemParametersInfoW(SPI_SETMOUSEBUTTONSWAP, swapped ? 1u : 0u, nullptr,
        SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

int GetDoubleClickSpeed() {
    return std::clamp(static_cast<int>(GetDoubleClickTime()), 200, 900);
}

void SetDoubleClickSpeed(int ms) {
    UINT c = static_cast<UINT>(std::clamp(ms, 200, 900));
    SystemParametersInfoW(SPI_SETDOUBLECLICKTIME, c, nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

int GetWheelScrollLines() {
    int lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    return std::clamp(lines, 1, 20);
}

void SetWheelScrollLines(int lines) {
    UINT c = static_cast<UINT>(std::clamp(lines, 1, 20));
    SystemParametersInfoW(SPI_SETWHEELSCROLLLINES, c, nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

void MinimizeForegroundWindow() {
    if (HWND hwnd = GetForegroundWindow())
        PostMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

void ToggleMaximizeForegroundWindow() {
    HWND hwnd = GetForegroundWindow();
    if (!hwnd) return;
    WPARAM cmd = IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE;
    PostMessageW(hwnd, WM_SYSCOMMAND, cmd, 0);
}

bool IsRunningAsAdmin() {
    BOOL admin = FALSE;
    SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
    PSID adminGroup = nullptr;
    if (AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
        DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
        CheckTokenMembership(nullptr, adminGroup, &admin);
        FreeSid(adminGroup);
    }
    return admin == TRUE;
}

void RestartAsAdmin() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    ShellExecuteW(nullptr, L"runas", path, nullptr, nullptr, SW_SHOWNORMAL);
}

bool GetStartWithWindows() {
    HKEY hKey = nullptr;
    const wchar_t* subKey = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS)
        return false;
    wchar_t buf[MAX_PATH * 2]{};
    DWORD sz = sizeof(buf);
    DWORD type = 0;
    bool exists = (RegQueryValueExW(hKey, L"ClickShift", nullptr, &type, reinterpret_cast<BYTE*>(buf), &sz) == ERROR_SUCCESS)
        && (type == REG_SZ || type == REG_EXPAND_SZ) && buf[0] != L'\0';
    RegCloseKey(hKey);
    return exists;
}

void SetStartWithWindows(bool enable, bool startMinimized) {
    HKEY hKey = nullptr;
    const wchar_t* subKey = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS)
        return;

    if (enable) {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring val = L"\"";
        val += path;
        val += startMinimized ? L"\" --minimized" : L"\"";
        RegSetValueExW(hKey, L"ClickShift", 0, REG_SZ,
            reinterpret_cast<const BYTE*>(val.c_str()),
            static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(hKey, L"ClickShift");
    }
    RegCloseKey(hKey);
}

std::wstring GetForegroundProcessName(HWND hwnd) {
    if (!hwnd) return L"";
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return L"";

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return L"";

    wchar_t path[MAX_PATH]{};
    DWORD sz = MAX_PATH;
    std::wstring name;
    if (QueryFullProcessImageNameW(hProc, 0, path, &sz)) {
        std::wstring full(path);
        auto slash = full.find_last_of(L"\\/");
        name = (slash != std::wstring::npos) ? full.substr(slash + 1) : full;
        auto dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos) name = name.substr(0, dot);
    }
    CloseHandle(hProc);
    return name;
}

void LaunchTarget(const std::wstring& pathOrUrl) {
    if (pathOrUrl.empty()) return;
    ShellExecuteW(nullptr, L"open", pathOrUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

} // namespace cs::SystemCtrl
