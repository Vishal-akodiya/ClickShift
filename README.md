# ClickShift

A lightweight, standalone **Native Win32 C++** mouse button remapper for Windows with a modern **Dark Obsidian Fluent** UI, app auto-profiles, and non-blocking scroll shortcuts.

- **Zero dependencies:** Static standalone executable (~1.2 MB) — no .NET runtime, no VC++ Redistributable required.
- **Built by Vishal Akodiya** — free and open source under the MIT License.

## Features

### Non-Blocking Scroll Shortcuts
Each scroll shortcut uses a trigger mode so normal scrolling keeps working:
- **Right-Click + Scroll** *(default)* — Hold Right-Click and scroll to trigger Copy/Paste. Normal scrolling and normal right-click context menus stay untouched.
- **Wheel-Click / Back / Forward + Scroll** — Mouse-only chords.
- **Ctrl / Alt / Shift + Scroll** — Modifier combos with safe modifier masking.
- **Double Flick (2×) / Triple Flick (3×)** — No modifier key needed; gentle ticks scroll normally.
- **Pass-Through** — Scrolls normally *and* triggers the action with a cooldown.
- **Always Replace** — Optional legacy mode (shows a warning and 1-click fix when enabled).

### Pages
1. **Buttons** — Interactive vector mouse diagram (with live pulse feedback), 3×3 target chips, 1×/2×/3×/Hold (plus expandable 4×/5×) click actions, and categorized preset picker (38 built-in shortcuts).
2. **Scroll & Speed** — Quick 1-click wheel shortcuts, Scroll Feel controls (lines per notch, Super Scroll boost, reverse scroll, Shift+Scroll sideways), Mouse Speed controls (pointer speed, double-click speed, hold delay, pointer precision, swap L/R buttons, Restore Original PC Settings), and a live **Try It Here** test area.
3. **Macros** — Record, edit, save, and replay keyboard & mouse macro sequences (with optional delays and repeat counts) and bind them to any button or scroll chord via the **Macros** submenu.
4. **App Profiles** — Auto-switch mappings by active app process (`chrome`, `code`, etc.) with create/duplicate/delete and instant profile switching.
5. **Settings** — Default scroll trigger mode, Windows startup & system tray toggles, floating HUD toast toggle, global pause/resume hotkey (`Ctrl + Alt + P`), Open Config Folder, Restart as Admin, and Reset All to Defaults.

On first launch, ClickShift reads your live Windows mouse and scroll settings without modifying them.

## Build from Source

Requires **either** Visual Studio 2022 C++ Build Tools (`cl.exe`) **or** 64-bit MinGW-w64 (e.g. WinLibs UCRT `g++.exe`).

```bat
ClickShiftNative\build.bat
```

Output executable: `publish_native\ClickShift.exe`

You can also open `ClickShiftNative` with CMake (`CMakeLists.txt`).

## Command-Line Flags
- `--minimized` — Starts minimized to the system tray (used automatically for Windows startup). Manual launches always open the main window.

## Configuration
Settings and profiles are stored locally in:
```text
%AppData%\ClickShift\native.ini
```

## Code Signing Policy

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

- **Signed artifacts:** Only official Windows release builds of `ClickShift.exe` produced by the [GitHub Actions release workflow](.github/workflows/release.yml) from this public repository are signed via SignPath.
- **Build & key security:** All release binaries are built in GitHub Actions on `windows-latest` directly from source using `ClickShiftNative/build.bat --nopause`. Signing keys are stored exclusively in SignPath's Hardware Security Module (HSM) and are never exported or accessible to maintainers.
- **Privacy & network behavior:** ClickShift operates locally and does not collect telemetry, send usage analytics, or make outbound network requests. All settings and profiles are stored locally on the user's machine in `%AppData%\ClickShift\native.ini`.

### Team Roles
- **Committers and Reviewers:** [Vishal Akodiya](https://github.com/Vishal-akodiya)
- **Signing Approvers:** [Vishal Akodiya](https://github.com/Vishal-akodiya)

All accounts with repository write access or SignPath approver permissions are protected with multi-factor authentication (MFA).

### Verify a Release Signature
After downloading `ClickShift.exe` from GitHub Releases, you can verify its Authenticode signature in PowerShell:
```powershell
Get-AuthenticodeSignature .\ClickShift.exe
```
Or right-click `ClickShift.exe` → **Properties** → **Digital Signatures** to confirm it is signed by **SignPath Foundation**.

## License
[MIT License](LICENSE) © 2026 Vishal Akodiya
