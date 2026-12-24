#include "config.h"
#include "system_ctrl.h"
#include <shlobj.h>
#include <fstream>
#include <sstream>

namespace cs::ConfigStore {

std::wstring GetConfigDir() {
    wchar_t appData[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData)))
        return std::wstring(appData) + L"\\ClickShift";
    return L".";
}

std::wstring GetConfigPath() {
    return GetConfigDir() + L"\\native.ini";
}

void CapturePcBaseline(AppConfig& cfg) {
    cfg.basePointerSpeed = SystemCtrl::GetPointerSpeed();
    cfg.basePrecision = SystemCtrl::GetPointerPrecision();
    cfg.baseSwapButtons = SystemCtrl::GetButtonsSwapped();
    cfg.baseDoubleClickMs = SystemCtrl::GetDoubleClickSpeed();
    cfg.baseScrollLines = SystemCtrl::GetWheelScrollLines();
    cfg.multiClickWindowMs = (cfg.baseDoubleClickMs < 200) ? 200 : (cfg.baseDoubleClickMs > 650 ? 650 : cfg.baseDoubleClickMs);
    cfg.pcBaselineCaptured = true;
}

static AppConfig CreateDefaults() {
    AppConfig cfg;
    CapturePcBaseline(cfg);

    Profile def;
    def.name = L"Default (Global)";
    def.isDefault = true;
    def.enabled = true;
    def.superScrollEnabled = false;
    def.superScrollMultiplier = 1.5;
    def.reverseScroll = false;
    def.shiftScrollHorizontal = true;
    def.mappings = {
        { MouseTarget::ScrollUp, ClickCadence::Single, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::Copy }, true },
        { MouseTarget::ScrollDown, ClickCadence::Single, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::Paste }, true },
        { MouseTarget::Middle, ClickCadence::Hold, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::SnippingTool }, true },
        { MouseTarget::Middle, ClickCadence::Triple, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::TaskView }, true },
        { MouseTarget::XButton1, ClickCadence::Hold, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::CloseTab }, true },
        { MouseTarget::XButton2, ClickCadence::Hold, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::NewTab }, true },
    };

    Profile browser;
    browser.name = L"Chrome";
    browser.processName = L"chrome";
    browser.isDefault = false;
    browser.enabled = true;
    browser.mappings = {
        { MouseTarget::ScrollUp, ClickCadence::Single, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::Copy }, true },
        { MouseTarget::ScrollDown, ClickCadence::Single, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::Paste }, true },
        { MouseTarget::ScrollUp, ClickCadence::Single, ScrollTriggerMode::AltModifier, { ActionType::Preset, PresetId::PrevTab }, true },
        { MouseTarget::ScrollDown, ClickCadence::Single, ScrollTriggerMode::AltModifier, { ActionType::Preset, PresetId::NextTab }, true },
        { MouseTarget::XButton1, ClickCadence::Hold, ScrollTriggerMode::RightButtonChord, { ActionType::Preset, PresetId::ReopenTab }, true },
    };

    cfg.profiles.push_back(def);
    cfg.profiles.push_back(browser);
    cfg.activeProfileIndex = 0;
    return cfg;
}

static int ReadInt(const wchar_t* sec, const wchar_t* key, int def, const wchar_t* path) {
    return GetPrivateProfileIntW(sec, key, def, path);
}

static std::wstring ReadStr(const wchar_t* sec, const wchar_t* key, const wchar_t* def, const wchar_t* path) {
    wchar_t buf[512]{};
    GetPrivateProfileStringW(sec, key, def, buf, 512, path);
    return buf;
}

static std::wstring ReadStrLarge(const wchar_t* sec, const wchar_t* key, const wchar_t* def, const wchar_t* path) {
    std::vector<wchar_t> buf(65536, L'\0');
    GetPrivateProfileStringW(sec, key, def, buf.data(), static_cast<DWORD>(buf.size()), path);
    return buf.data();
}

static std::wstring SanitizeMacroName(const std::wstring& name) {
    std::wstring out = name;
    for (auto& ch : out) {
        if (ch == L'|' || ch == L';' || ch == L'\r' || ch == L'\n') ch = L' ';
    }
    return out.empty() ? L"Macro" : out;
}

static void WriteInt(const wchar_t* sec, const wchar_t* key, int val, const wchar_t* path) {
    WritePrivateProfileStringW(sec, key, std::to_wstring(val).c_str(), path);
}

AppConfig Load() {
    auto path = GetConfigPath();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        auto cfg = CreateDefaults();
        Save(cfg);
        return cfg;
    }

    AppConfig cfg;
    cfg.remappingEnabled = ReadInt(L"General", L"RemappingEnabled", 1, path.c_str()) != 0;
    cfg.autoProfileSwitching = ReadInt(L"General", L"AutoProfileSwitching", 1, path.c_str()) != 0;
    cfg.showToast = ReadInt(L"General", L"ShowToast", 1, path.c_str()) != 0;
    cfg.startWithWindows = SystemCtrl::GetStartWithWindows();
    cfg.startMinimized = ReadInt(L"General", L"StartMinimized", 1, path.c_str()) != 0;
    cfg.minimizeToTrayOnClose = ReadInt(L"General", L"MinimizeToTrayOnClose", 1, path.c_str()) != 0;

    cfg.holdDurationMs = ReadInt(L"Timing", L"HoldMs", 650, path.c_str());
    cfg.multiClickWindowMs = ReadInt(L"Timing", L"MultiClickMs", 360, path.c_str());
    cfg.dragThresholdPx = ReadInt(L"Timing", L"DragPx", 8, path.c_str());
    cfg.rapidFlickWindowMs = ReadInt(L"Timing", L"RapidFlickMs", 260, path.c_str());

    cfg.pcBaselineCaptured = ReadInt(L"Baseline", L"Captured", 0, path.c_str()) != 0;
    cfg.basePointerSpeed = ReadInt(L"Baseline", L"Speed", 10, path.c_str());
    cfg.basePrecision = ReadInt(L"Baseline", L"Precision", 1, path.c_str()) != 0;
    cfg.baseSwapButtons = ReadInt(L"Baseline", L"Swap", 0, path.c_str()) != 0;
    cfg.baseDoubleClickMs = ReadInt(L"Baseline", L"DblClick", 500, path.c_str());
    cfg.baseScrollLines = ReadInt(L"Baseline", L"ScrollLines", 3, path.c_str());

    if (!cfg.pcBaselineCaptured) CapturePcBaseline(cfg);

    int profileCount = ReadInt(L"General", L"ProfileCount", 0, path.c_str());
    if (profileCount <= 0) {
        auto d = CreateDefaults();
        Save(d);
        return d;
    }

    for (int i = 0; i < profileCount; ++i) {
        std::wstring sec = L"Profile" + std::to_wstring(i);
        Profile p;
        p.name = ReadStr(sec.c_str(), L"Name", L"Profile", path.c_str());
        p.processName = ReadStr(sec.c_str(), L"Process", L"", path.c_str());
        p.isDefault = ReadInt(sec.c_str(), L"IsDefault", i == 0 ? 1 : 0, path.c_str()) != 0;
        p.enabled = ReadInt(sec.c_str(), L"Enabled", 1, path.c_str()) != 0;
        p.superScrollEnabled = ReadInt(sec.c_str(), L"SuperScroll", 0, path.c_str()) != 0;
        p.superScrollMultiplier = ReadInt(sec.c_str(), L"SuperMultX10", 15, path.c_str()) / 10.0;
        p.reverseScroll = ReadInt(sec.c_str(), L"ReverseScroll", 0, path.c_str()) != 0;
        p.shiftScrollHorizontal = ReadInt(sec.c_str(), L"ShiftHorizontal", 1, path.c_str()) != 0;

        int mapCount = ReadInt(sec.c_str(), L"MapCount", 0, path.c_str());
        for (int j = 0; j < mapCount; ++j) {
            std::wstring mkey = L"Map" + std::to_wstring(j);
            std::wstring raw = ReadStr(sec.c_str(), mkey.c_str(), L"", path.c_str());
            if (raw.empty()) continue;
            std::wstringstream ss(raw);
            std::wstring part;
            std::vector<std::wstring> parts;
            while (std::getline(ss, part, L'|')) parts.push_back(part);
            if (parts.size() < 6) continue;

            ButtonMapping m;
            m.button = static_cast<MouseTarget>(_wtoi(parts[0].c_str()));
            m.cadence = static_cast<ClickCadence>(_wtoi(parts[1].c_str()));
            m.scrollMode = static_cast<ScrollTriggerMode>(_wtoi(parts[2].c_str()));
            m.action.type = static_cast<ActionType>(_wtoi(parts[3].c_str()));
            m.action.preset = static_cast<PresetId>(_wtoi(parts[4].c_str()));
            m.enabled = _wtoi(parts[5].c_str()) != 0;
            if (parts.size() > 6) m.action.argument = parts[6];
            p.mappings.push_back(m);
        }
        cfg.profiles.push_back(p);
    }

    int macroCount = ReadInt(L"Macros", L"Count", 0, path.c_str());
    for (int i = 0; i < macroCount; ++i) {
        std::wstring pfx = L"Macro" + std::to_wstring(i);
        MacroDef mac;
        mac.name = ReadStr(L"Macros", (pfx + L"Name").c_str(), L"Macro", path.c_str());
        mac.repeatCount = ReadInt(L"Macros", (pfx + L"Repeat").c_str(), 1, path.c_str());
        if (mac.repeatCount < 1) mac.repeatCount = 1;
        if (mac.repeatCount > 20) mac.repeatCount = 20;
        mac.useOriginalDelays = ReadInt(L"Macros", (pfx + L"UseDelays").c_str(), 1, path.c_str()) != 0;
        mac.fixedDelayMs = ReadInt(L"Macros", (pfx + L"FixedDelay").c_str(), 20, path.c_str());
        if (mac.fixedDelayMs < 0) mac.fixedDelayMs = 0;
        if (mac.fixedDelayMs > 5000) mac.fixedDelayMs = 5000;

        std::wstring rawSteps = ReadStrLarge(L"Macros", (pfx + L"Steps").c_str(), L"", path.c_str());
        std::wstringstream ss(rawSteps);
        std::wstring tok;
        while (std::getline(ss, tok, L';')) {
            if (tok.empty()) continue;
            std::wstringstream ps(tok);
            std::wstring p0, p1, p2, p3;
            if (!std::getline(ps, p0, L',')) continue;
            if (!std::getline(ps, p1, L',')) continue;
            if (!std::getline(ps, p2, L',')) continue;
            std::getline(ps, p3, L',');
            MacroStep st;
            st.type = static_cast<MacroStepType>(_wtoi(p0.c_str()));
            st.code = _wtoi(p1.c_str());
            st.delayMs = _wtoi(p2.c_str());
            st.y = p3.empty() ? 0 : _wtoi(p3.c_str());
            mac.steps.push_back(st);
        }
        cfg.macros.push_back(mac);
    }

    cfg.activeProfileIndex = 0;
    return cfg;
}

void Save(const AppConfig& cfg) {
    CreateDirectoryW(GetConfigDir().c_str(), nullptr);
    auto path = GetConfigPath();

    WriteInt(L"General", L"RemappingEnabled", cfg.remappingEnabled ? 1 : 0, path.c_str());
    WriteInt(L"General", L"AutoProfileSwitching", cfg.autoProfileSwitching ? 1 : 0, path.c_str());
    WriteInt(L"General", L"ShowToast", cfg.showToast ? 1 : 0, path.c_str());
    WriteInt(L"General", L"StartWithWindows", cfg.startWithWindows ? 1 : 0, path.c_str());
    WriteInt(L"General", L"StartMinimized", cfg.startMinimized ? 1 : 0, path.c_str());
    WriteInt(L"General", L"MinimizeToTrayOnClose", cfg.minimizeToTrayOnClose ? 1 : 0, path.c_str());
    WriteInt(L"General", L"ProfileCount", static_cast<int>(cfg.profiles.size()), path.c_str());

    WriteInt(L"Timing", L"HoldMs", cfg.holdDurationMs, path.c_str());
    WriteInt(L"Timing", L"MultiClickMs", cfg.multiClickWindowMs, path.c_str());
    WriteInt(L"Timing", L"DragPx", cfg.dragThresholdPx, path.c_str());
    WriteInt(L"Timing", L"RapidFlickMs", cfg.rapidFlickWindowMs, path.c_str());

    WriteInt(L"Baseline", L"Captured", cfg.pcBaselineCaptured ? 1 : 0, path.c_str());
    WriteInt(L"Baseline", L"Speed", cfg.basePointerSpeed, path.c_str());
    WriteInt(L"Baseline", L"Precision", cfg.basePrecision ? 1 : 0, path.c_str());
    WriteInt(L"Baseline", L"Swap", cfg.baseSwapButtons ? 1 : 0, path.c_str());
    WriteInt(L"Baseline", L"DblClick", cfg.baseDoubleClickMs, path.c_str());
    WriteInt(L"Baseline", L"ScrollLines", cfg.baseScrollLines, path.c_str());

    for (size_t i = 0; i < cfg.profiles.size(); ++i) {
        const auto& p = cfg.profiles[i];
        std::wstring sec = L"Profile" + std::to_wstring(i);
        WritePrivateProfileStringW(sec.c_str(), L"Name", p.name.c_str(), path.c_str());
        WritePrivateProfileStringW(sec.c_str(), L"Process", p.processName.c_str(), path.c_str());
        WriteInt(sec.c_str(), L"IsDefault", p.isDefault ? 1 : 0, path.c_str());
        WriteInt(sec.c_str(), L"Enabled", p.enabled ? 1 : 0, path.c_str());
        WriteInt(sec.c_str(), L"SuperScroll", p.superScrollEnabled ? 1 : 0, path.c_str());
        WriteInt(sec.c_str(), L"SuperMultX10", static_cast<int>(p.superScrollMultiplier * 10.0 + 0.5), path.c_str());
        WriteInt(sec.c_str(), L"ReverseScroll", p.reverseScroll ? 1 : 0, path.c_str());
        WriteInt(sec.c_str(), L"ShiftHorizontal", p.shiftScrollHorizontal ? 1 : 0, path.c_str());
        WriteInt(sec.c_str(), L"MapCount", static_cast<int>(p.mappings.size()), path.c_str());

        for (size_t j = 0; j < p.mappings.size(); ++j) {
            const auto& m = p.mappings[j];
            std::wstring mkey = L"Map" + std::to_wstring(j);
            std::wstring val = std::to_wstring(static_cast<int>(m.button)) + L"|"
                + std::to_wstring(static_cast<int>(m.cadence)) + L"|"
                + std::to_wstring(static_cast<int>(m.scrollMode)) + L"|"
                + std::to_wstring(static_cast<int>(m.action.type)) + L"|"
                + std::to_wstring(static_cast<int>(m.action.preset)) + L"|"
                + std::to_wstring(m.enabled ? 1 : 0) + L"|"
                + m.action.argument;
            WritePrivateProfileStringW(sec.c_str(), mkey.c_str(), val.c_str(), path.c_str());
        }
    }

    WriteInt(L"Macros", L"Count", static_cast<int>(cfg.macros.size()), path.c_str());
    for (size_t i = 0; i < cfg.macros.size(); ++i) {
        const auto& mac = cfg.macros[i];
        std::wstring pfx = L"Macro" + std::to_wstring(i);
        std::wstring cleanName = SanitizeMacroName(mac.name);
        WritePrivateProfileStringW(L"Macros", (pfx + L"Name").c_str(), cleanName.c_str(), path.c_str());
        WriteInt(L"Macros", (pfx + L"Repeat").c_str(), mac.repeatCount, path.c_str());
        WriteInt(L"Macros", (pfx + L"UseDelays").c_str(), mac.useOriginalDelays ? 1 : 0, path.c_str());
        WriteInt(L"Macros", (pfx + L"FixedDelay").c_str(), mac.fixedDelayMs, path.c_str());

        std::wstring stepsStr;
        for (size_t s = 0; s < mac.steps.size(); ++s) {
            if (s > 0) stepsStr += L';';
            const auto& st = mac.steps[s];
            stepsStr += std::to_wstring(static_cast<int>(st.type)) + L","
                      + std::to_wstring(st.code) + L","
                      + std::to_wstring(st.delayMs) + L","
                      + std::to_wstring(st.y);
        }
        WritePrivateProfileStringW(L"Macros", (pfx + L"Steps").c_str(), stepsStr.c_str(), path.c_str());
    }
}

} // namespace cs::ConfigStore
