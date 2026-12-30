#include "hook_engine.h"
#include "input_sender.h"
#include <algorithm>
#include <cmath>
#include <thread>

namespace cs {

HookEngine* HookEngine::s_instance = nullptr;

HookEngine::HookEngine() {
    s_instance = this;
}

HookEngine::~HookEngine() {
    Stop();
    if (s_instance == this) s_instance = nullptr;
}

void HookEngine::UpdateConfig(const AppConfig& cfg, const Profile& profile) {
    auto snap = std::make_shared<Snapshot>();
    snap->enabled = cfg.remappingEnabled;
    snap->holdMs = std::clamp(cfg.holdDurationMs, 200, 5000);
    snap->multiClickMs = std::clamp(cfg.multiClickWindowMs, 180, 900);
    int px = (std::max)(4, cfg.dragThresholdPx);
    snap->dragThreshSq = px * px;
    snap->rapidFlickMs = std::clamp(cfg.rapidFlickWindowMs, 140, 600);
    snap->superScroll = profile.superScrollEnabled;
    snap->superMult = std::clamp(profile.superScrollMultiplier, 0.5, 6.0);
    snap->reverseScroll = profile.reverseScroll;
    snap->shiftHorizontal = profile.shiftScrollHorizontal;
    snap->panicHotkey = cfg.panicHotkey;

    for (const auto& m : profile.mappings) {
        if (!m.enabled || !m.action.IsConfigured()) continue;
        int b = static_cast<int>(m.button);
        if (b < 0 || b >= 9) continue;

        if (m.IsScroll()) {
            snap->wheelMap[b].push_back(m);
            switch (m.scrollMode) {
                case ScrollTriggerMode::RightButtonChord: snap->usedAsChord[1] = true; break;
                case ScrollTriggerMode::MiddleButtonChord: snap->usedAsChord[2] = true; break;
                case ScrollTriggerMode::XButton1Chord: snap->usedAsChord[3] = true; break;
                case ScrollTriggerMode::XButton2Chord: snap->usedAsChord[4] = true; break;
                default: break;
            }
        } else {
            int c = static_cast<int>(m.cadence);
            if (c >= 0 && c < 6) {
                snap->hasBtnMap[b][c] = true;
                snap->btnMap[b][c] = m;
            }
        }
    }

    std::atomic_store(&_snapshot, std::shared_ptr<const Snapshot>(snap));
}

bool HookEngine::Start() {
    if (_mouseHook) return true;
    HMODULE mod = GetModuleHandleW(nullptr);
    _mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, mod, 0);
    _kbdHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, mod, 0);
    return _mouseHook != nullptr;
}

void HookEngine::Stop() {
    for (auto& st : _btnStates) st.holdGen.fetch_add(1);
    if (_mouseHook) { UnhookWindowsHookEx(_mouseHook); _mouseHook = nullptr; }
    if (_kbdHook) { UnhookWindowsHookEx(_kbdHook); _kbdHook = nullptr; }
}

void HookEngine::SetDown(int idx, bool down) {
    bool prev = _btnStates[idx].down.exchange(down);
    if (prev == down) return;
    if (down) _downCount.fetch_add(1);
    else _downCount.fetch_sub(1);
}

static MouseTarget GetXBtn(DWORD mouseData) {
    return (HIWORD(mouseData) == XBUTTON2) ? MouseTarget::XButton2 : MouseTarget::XButton1;
}

void HookEngine::StartRecording(bool recordMouseButtons, bool recordMouseMove) {
    std::lock_guard<std::mutex> lk(_recMutex);
    _recorded.clear();
    _recordMouse = recordMouseButtons;
    _recordMouseMove = recordMouseMove;
    _lastRecordMs = GetTickCount64();
    _lastMoveRecordMs = 0;
    _hasLastMovePt = false;
    _lastMovePt = { 0, 0 };
    _recording.store(true);
}

std::vector<MacroStep> HookEngine::StopRecording() {
    _recording.store(false);
    std::lock_guard<std::mutex> lk(_recMutex);
    std::vector<MacroStep> out = std::move(_recorded);
    _recorded.clear();
    return out;
}

size_t HookEngine::RecordedStepCount() const {
    std::lock_guard<std::mutex> lk(_recMutex);
    return _recorded.size();
}

void HookEngine::RecordStep(MacroStepType type, int code, int y) {
    if (!_recording.load()) return;
    ULONGLONG now = GetTickCount64();
    {
        std::lock_guard<std::mutex> lk(_recMutex);
        if (_recorded.size() >= 2048) return;
        // Ignore stray MouseUp from releasing the "Record Macro" button right as recording starts
        if (_recorded.empty() && type == MacroStepType::MouseUp) return;
        if (!_recorded.empty() && now > _lastRecordMs) {
            ULONGLONG delta = now - _lastRecordMs;
            if (delta >= 15) {
                int ms = static_cast<int>((std::min)(delta, static_cast<ULONGLONG>(5000)));
                _recorded.push_back({ MacroStepType::Delay, 0, ms, 0 });
            }
        }
        _recorded.push_back({ type, code, 0, y });
        _lastRecordMs = now;
    }
    if (onRecordUpdated) onRecordUpdated();
}

LRESULT CALLBACK HookEngine::KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode >= 0 && s_instance) {
        const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if (info->dwExtraInfo != kSyntheticTag) {
            bool isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            bool isUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
            if (isDown && info->vkCode == VK_ESCAPE) {
                if (s_instance->onEscapePressed && s_instance->onEscapePressed()) {
                    return 1;
                }
            }
            if (isDown) {
                auto snap = std::atomic_load(&s_instance->_snapshot);
                if (snap && !snap->panicHotkey.IsEmpty() && snap->panicHotkey.vk == static_cast<int>(info->vkCode)) {
                    if (snap->panicHotkey.ctrl == InputSender::IsCtrlDown() &&
                        snap->panicHotkey.alt == InputSender::IsAltDown() &&
                        snap->panicHotkey.shift == InputSender::IsShiftDown()) {
                        auto cb = s_instance->onPanicHotkey;
                        if (cb) std::thread(cb).detach();
                        return 1;
                    }
                }
            }
            if (s_instance->_recording.load() && (isDown || isUp)) {
                s_instance->RecordStep(isDown ? MacroStepType::KeyDown : MacroStepType::KeyUp,
                                       static_cast<int>(info->vkCode));
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

LRESULT CALLBACK HookEngine::MouseProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode < 0 || !s_instance)
        return CallNextHookEx(nullptr, nCode, wParam, lParam);

    auto snap = std::atomic_load(&s_instance->_snapshot);
    if (!snap) return CallNextHookEx(nullptr, nCode, wParam, lParam);

    if (wParam == WM_MOUSEMOVE) {
        const auto* mi = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (mi->dwExtraInfo != kSyntheticTag && s_instance->_macroPlaying.load())
            return 1; // Let macro cursor glide smoothly without physical mouse fighting it (Esc stops)
        if (mi->dwExtraInfo != kSyntheticTag && s_instance->_recording.load() && s_instance->_recordMouseMove) {
            ULONGLONG now = GetTickCount64();
            long long dx = static_cast<long long>(mi->pt.x) - static_cast<long long>(s_instance->_lastMovePt.x);
            long long dy = static_cast<long long>(mi->pt.y) - static_cast<long long>(s_instance->_lastMovePt.y);
            bool moved = !s_instance->_hasLastMovePt || (dx * dx + dy * dy >= 4);
            if (moved && (!s_instance->_hasLastMovePt || now - s_instance->_lastMoveRecordMs >= 16)) {
                s_instance->_hasLastMovePt = true;
                s_instance->_lastMoveRecordMs = now;
                s_instance->_lastMovePt = mi->pt;
                s_instance->RecordStep(MacroStepType::MouseMove, mi->pt.x, mi->pt.y);
            }
        }
        if (s_instance->_downCount.load() == 0 || !snap->enabled)
            return CallNextHookEx(nullptr, nCode, wParam, lParam);
        if (mi->dwExtraInfo != kSyntheticTag)
            s_instance->HandleMouseMove(mi->pt, *snap);
        return CallNextHookEx(nullptr, nCode, wParam, lParam);
    }

    const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
    if (info->dwExtraInfo == kSyntheticTag)
        return CallNextHookEx(nullptr, nCode, wParam, lParam);

    if (s_instance->_recording.load() && s_instance->_recordMouse) {
        auto ensureMoveBeforeClick = [&]() {
            if (s_instance->_recordMouseMove) {
                long long dx = static_cast<long long>(info->pt.x) - static_cast<long long>(s_instance->_lastMovePt.x);
                long long dy = static_cast<long long>(info->pt.y) - static_cast<long long>(s_instance->_lastMovePt.y);
                if (!s_instance->_hasLastMovePt || (dx * dx + dy * dy >= 1)) {
                    s_instance->_hasLastMovePt = true;
                    s_instance->_lastMovePt = info->pt;
                    s_instance->_lastMoveRecordMs = GetTickCount64();
                    s_instance->RecordStep(MacroStepType::MouseMove, info->pt.x, info->pt.y);
                }
            }
        };
        switch (wParam) {
            case WM_LBUTTONDOWN: ensureMoveBeforeClick(); s_instance->RecordStep(MacroStepType::MouseDown, static_cast<int>(MouseTarget::Left)); break;
            case WM_LBUTTONUP:   s_instance->RecordStep(MacroStepType::MouseUp, static_cast<int>(MouseTarget::Left)); break;
            case WM_RBUTTONDOWN: ensureMoveBeforeClick(); s_instance->RecordStep(MacroStepType::MouseDown, static_cast<int>(MouseTarget::Right)); break;
            case WM_RBUTTONUP:   s_instance->RecordStep(MacroStepType::MouseUp, static_cast<int>(MouseTarget::Right)); break;
            case WM_MBUTTONDOWN: ensureMoveBeforeClick(); s_instance->RecordStep(MacroStepType::MouseDown, static_cast<int>(MouseTarget::Middle)); break;
            case WM_MBUTTONUP:   s_instance->RecordStep(MacroStepType::MouseUp, static_cast<int>(MouseTarget::Middle)); break;
            case WM_XBUTTONDOWN: ensureMoveBeforeClick(); s_instance->RecordStep(MacroStepType::MouseDown, static_cast<int>(GetXBtn(info->mouseData))); break;
            case WM_XBUTTONUP:   s_instance->RecordStep(MacroStepType::MouseUp, static_cast<int>(GetXBtn(info->mouseData))); break;
            default: break;
        }
    }

    if (!snap->enabled) {
        switch (wParam) {
            case WM_LBUTTONDOWN: s_instance->SetDown(0, true); break;
            case WM_LBUTTONUP: s_instance->SetDown(0, false); break;
            case WM_RBUTTONDOWN: s_instance->SetDown(1, true); break;
            case WM_RBUTTONUP: s_instance->SetDown(1, false); break;
            case WM_MBUTTONDOWN: s_instance->SetDown(2, true); break;
            case WM_MBUTTONUP: s_instance->SetDown(2, false); break;
            case WM_XBUTTONDOWN: s_instance->SetDown(static_cast<int>(GetXBtn(info->mouseData)), true); break;
            case WM_XBUTTONUP: s_instance->SetDown(static_cast<int>(GetXBtn(info->mouseData)), false); break;
            default: break;
        }
        return CallNextHookEx(nullptr, nCode, wParam, lParam);
    }

    switch (wParam) {
        case WM_LBUTTONDOWN: if (s_instance->HandleButtonDown(MouseTarget::Left, *info, *snap)) return 1; break;
        case WM_LBUTTONUP:   if (s_instance->HandleButtonUp(MouseTarget::Left, *snap)) return 1; break;
        case WM_RBUTTONDOWN: if (s_instance->HandleButtonDown(MouseTarget::Right, *info, *snap)) return 1; break;
        case WM_RBUTTONUP:   if (s_instance->HandleButtonUp(MouseTarget::Right, *snap)) return 1; break;
        case WM_MBUTTONDOWN: if (s_instance->HandleButtonDown(MouseTarget::Middle, *info, *snap)) return 1; break;
        case WM_MBUTTONUP:   if (s_instance->HandleButtonUp(MouseTarget::Middle, *snap)) return 1; break;
        case WM_XBUTTONDOWN: if (s_instance->HandleButtonDown(GetXBtn(info->mouseData), *info, *snap)) return 1; break;
        case WM_XBUTTONUP:   if (s_instance->HandleButtonUp(GetXBtn(info->mouseData), *snap)) return 1; break;
        case WM_MOUSEWHEEL:  if (s_instance->HandleWheel(false, *info, *snap)) return 1; break;
        case WM_MOUSEHWHEEL: if (s_instance->HandleWheel(true, *info, *snap)) return 1; break;
        default: break;
    }

    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

void HookEngine::HandleMouseMove(POINT pt, const Snapshot& snap) {
    for (int i = 0; i < 5; ++i) {
        auto& st = _btnStates[i];
        if (!st.down.load()) continue;
        int dx = pt.x - st.downPt.x;
        int dy = pt.y - st.downPt.y;
        if (dx * dx + dy * dy >= snap.dragThreshSq) {
            st.holdGen.fetch_add(1);
            if (st.deferredDown && !st.chordConsumed && !st.passedDown) {
                st.deferredDown = false;
                st.passedDown = true;
                auto btn = static_cast<MouseTarget>(i);
                InputSender::SendMouseDown(btn);
            }
        }
    }
}

bool HookEngine::HandleButtonDown(MouseTarget btn, const MSLLHOOKSTRUCT& info, const Snapshot& snap) {
    int idx = static_cast<int>(btn);
    auto& st = _btnStates[idx];
    SetDown(idx, true);
    st.downPt = info.pt;
    st.chordConsumed = false;
    st.holdTriggered = false;
    st.deferredDown = false;
    st.passedDown = false;
    uint64_t gen = st.holdGen.fetch_add(1) + 1;

    if (onPulse) onPulse(btn, false);

    if (snap.hasBtnMap[idx][static_cast<int>(ClickCadence::Hold)]) {
        auto action = snap.btnMap[idx][static_cast<int>(ClickCadence::Hold)].action;
        int holdMs = snap.holdMs;
        std::wstring label = std::wstring(TargetName(btn)) + L" (Hold) → " + action.Summary();
        std::thread([this, idx, gen, holdMs, action, label, btn]() {
            Sleep(static_cast<DWORD>(holdMs));
            auto& s = _btnStates[idx];
            if (s.holdGen.load() == gen && s.down.load() && !s.chordConsumed) {
                s.holdTriggered = true;
                DispatchActionAsync(action, label, btn);
            }
        }).detach();
    }

    // Never defer Left Click so dragging & selection stay instant.
    if (btn != MouseTarget::Left) {
        bool defer = snap.usedAsChord[idx]
            || (snap.hasBtnMap[idx][0] && snap.btnMap[idx][0].suppressOriginal)
            || (snap.hasBtnMap[idx][5] && snap.btnMap[idx][5].suppressOriginal);
        if (defer) {
            st.deferredDown = true;
            return true;
        }
    }

    st.passedDown = true;
    return false;
}

bool HookEngine::HandleButtonUp(MouseTarget btn, const Snapshot& snap) {
    int idx = static_cast<int>(btn);
    auto& st = _btnStates[idx];
    bool wasDeferred = st.deferredDown;
    bool wasPassed = st.passedDown;
    bool wasChord = st.chordConsumed;
    bool wasHold = st.holdTriggered;

    SetDown(idx, false);
    st.deferredDown = false;
    st.passedDown = false;
    st.holdGen.fetch_add(1);

    if (wasChord) {
        st.chordConsumed = false;
        if (wasPassed) InputSender::SendMouseUp(btn);
        return true;
    }
    if (wasHold && wasDeferred) { st.holdTriggered = false; return true; }
    if (wasHold) { st.holdTriggered = false; return false; }

    ULONGLONG now = GetTickCount64();
    if (now - st.lastUpMs <= static_cast<ULONGLONG>(snap.multiClickMs))
        st.clickCount = (std::min)(st.clickCount + 1, 5);
    else
        st.clickCount = 1;
    st.lastUpMs = now;

    int cIdx = st.clickCount - 1;
    if (snap.hasBtnMap[idx][cIdx]) {
        auto action = snap.btnMap[idx][cIdx].action;
        std::wstring label = std::wstring(TargetName(btn)) + L" (" + CadenceName(static_cast<ClickCadence>(cIdx)) + L") → " + action.Summary();
        DispatchActionAsync(action, label, btn);
        if (wasDeferred && (snap.btnMap[idx][cIdx].suppressOriginal || btn != MouseTarget::Left))
            return true;
    }

    if (wasDeferred) {
        InputSender::SendMouseClick(btn);
        return true;
    }

    return false;
}

bool HookEngine::HandleWheel(bool horizontal, const MSLLHOOKSTRUCT& info, const Snapshot& snap) {
    short rawDelta = static_cast<short>(HIWORD(info.mouseData));
    if (rawDelta == 0) return false;

    MouseTarget target = horizontal
        ? (rawDelta > 0 ? MouseTarget::TiltRight : MouseTarget::TiltLeft)
        : (rawDelta > 0 ? MouseTarget::ScrollUp : MouseTarget::ScrollDown);

    int tIdx = static_cast<int>(target);
    auto& tr = _wheel[tIdx];
    ULONGLONG now = GetTickCount64();
    if (now - tr.lastTickMs > 450) tr.accum = 0;
    tr.lastTickMs = now;

    const auto& mappings = snap.wheelMap[tIdx];
    if (!mappings.empty()) {
        bool rmb = _btnStates[1].down.load();
        bool mmb = _btnStates[2].down.load();
        bool x1 = _btnStates[3].down.load();
        bool x2 = _btnStates[4].down.load();
        bool ctrl = InputSender::IsCtrlDown();
        bool alt = InputSender::IsAltDown();
        bool shift = InputSender::IsShiftDown();

        auto effectiveCooldown = [](const ButtonMapping& m) -> ULONGLONG {
            if (m.action.type == ActionType::Preset &&
                (m.action.preset == PresetId::VolumeUp || m.action.preset == PresetId::VolumeDown)) {
                return static_cast<ULONGLONG>((std::min)((std::max)(m.cooldownMs, 0), 60));
            }
            return static_cast<ULONGLONG>((std::max)(m.cooldownMs, 0));
        };

        // 1. Chord & modifier modes
        for (const auto& m : mappings) {
            bool match = false;
            switch (m.scrollMode) {
                case ScrollTriggerMode::RightButtonChord: match = rmb; break;
                case ScrollTriggerMode::MiddleButtonChord: match = mmb; break;
                case ScrollTriggerMode::XButton1Chord: match = x1; break;
                case ScrollTriggerMode::XButton2Chord: match = x2; break;
                case ScrollTriggerMode::CtrlModifier: match = ctrl && !alt; break;
                case ScrollTriggerMode::AltModifier: match = alt && !ctrl; break;
                case ScrollTriggerMode::ShiftModifier: match = shift && !ctrl && !alt; break;
                default: break;
            }
            if (!match) continue;
            MarkChordConsumed(m.scrollMode);
            tr.accum += std::abs(static_cast<int>(rawDelta));
            if (tr.accum >= WHEEL_DELTA) {
                tr.accum = 0;
                if (now - tr.lastTriggerMs >= effectiveCooldown(m)) {
                    tr.lastTriggerMs = now;
                    DispatchActionAsync(m.action, std::wstring(ScrollModeName(m.scrollMode)) + L" → " + m.action.Summary(), target);
                }
            }
            return true;
        }

        // 2. Rapid Flick
        for (const auto& m : mappings) {
            if (m.scrollMode != ScrollTriggerMode::RapidFlick2 && m.scrollMode != ScrollTriggerMode::RapidFlick3) continue;
            int need = (m.scrollMode == ScrollTriggerMode::RapidFlick2) ? 2 : 3;
            tr.accum += std::abs(static_cast<int>(rawDelta));
            if (tr.accum >= WHEEL_DELTA) {
                tr.accum = 0;
                tr.flickCount = (now - tr.lastFlickMs <= static_cast<ULONGLONG>(snap.rapidFlickMs)) ? tr.flickCount + 1 : 1;
                tr.lastFlickMs = now;
                if (tr.flickCount >= need && now - tr.lastTriggerMs >= effectiveCooldown(m)) {
                    tr.flickCount = 0;
                    tr.lastTriggerMs = now;
                    DispatchActionAsync(m.action, std::wstring(ScrollModeName(m.scrollMode)) + L" → " + m.action.Summary(), target);
                    return true;
                }
            }
            break;
        }

        // 3. Always Replace
        for (const auto& m : mappings) {
            if (m.scrollMode != ScrollTriggerMode::AlwaysReplace) continue;
            tr.accum += std::abs(static_cast<int>(rawDelta));
            if (tr.accum >= WHEEL_DELTA) {
                tr.accum = 0;
                if (now - tr.lastTriggerMs >= effectiveCooldown(m)) {
                    tr.lastTriggerMs = now;
                    DispatchActionAsync(m.action, m.action.Summary(), target);
                }
            }
            return true;
        }

        // 4. Pass-Through
        for (const auto& m : mappings) {
            if (m.scrollMode != ScrollTriggerMode::PassThrough) continue;
            tr.accum += std::abs(static_cast<int>(rawDelta));
            if (tr.accum >= WHEEL_DELTA) {
                tr.accum = 0;
                if (now - tr.lastTriggerMs >= effectiveCooldown(m)) {
                    tr.lastTriggerMs = now;
                    DispatchActionAsync(m.action, m.action.Summary(), target);
                }
            }
            break;
        }
    }

    if (onPulse) onPulse(target, false);

    if (!horizontal && snap.shiftHorizontal && InputSender::IsShiftDown() &&
        !InputSender::IsCtrlDown() && !InputSender::IsAltDown()) {
        int hDelta = snap.reverseScroll ? rawDelta : -rawDelta;
        std::thread([hDelta]() { InputSender::SendMouseWheel(hDelta, true); }).detach();
        return true;
    }

    bool rev = !horizontal && snap.reverseScroll;
    bool sup = snap.superScroll && std::fabs(snap.superMult - 1.0) > 0.05;
    if (rev || sup) {
        double mult = sup ? snap.superMult : 1.0;
        int out = static_cast<int>(std::llround(rawDelta * mult * (rev ? -1.0 : 1.0)));
        if (out == 0) out = rawDelta > 0 ? 1 : -1;
        std::thread([out, horizontal]() { InputSender::SendMouseWheel(out, horizontal); }).detach();
        return true;
    }

    return false;
}

void HookEngine::MarkChordConsumed(ScrollTriggerMode mode) {
    int idx = -1;
    switch (mode) {
        case ScrollTriggerMode::RightButtonChord: idx = 1; break;
        case ScrollTriggerMode::MiddleButtonChord: idx = 2; break;
        case ScrollTriggerMode::XButton1Chord: idx = 3; break;
        case ScrollTriggerMode::XButton2Chord: idx = 4; break;
        default: break;
    }
    if (idx >= 0) {
        _btnStates[idx].chordConsumed = true;
        _btnStates[idx].holdGen.fetch_add(1);
    }
}

void HookEngine::DispatchActionAsync(ActionDef action, std::wstring label, MouseTarget target) {
    if (onPulse) onPulse(target, true);
    auto cb = onAction;
    if (cb) std::thread([cb, action, label]() { cb(action, label); }).detach();
}

} // namespace cs
