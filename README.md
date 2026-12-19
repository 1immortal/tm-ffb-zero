# TM FFB ZERO

> **DISCLAIMER — UNOFFICIAL COMMUNITY TOOL**
>
> **TM FFB ZERO** is an **unofficial, independent, open-source community utility**. It has **nothing to do with**, and is **not affiliated with, endorsed by, sponsored by, or connected to Thrustmaster or Guillemot Corporation S.A.** All product names, trademarks, and registered trademarks are the property of their respective owners. Use at your own risk.

---

![TM FFB ZERO v2.4.0 main window](assets/screenshot-main.png)

![Hover tooltip explaining the Raw HID kill option](assets/screenshot-tooltip.png)

![Game Profiles & Driving Game Scanner](assets/screenshot-profiles.png)

![Configure Global Hotkeys dialog](assets/screenshot-hotkey.png)

Hover over any control to see a detailed explanation (~32.7 s display time).

**TM FFB ZERO** is a lightweight, zero-dependency native Windows (x64) GUI & CLI utility designed to disable or fine-tune Force Feedback (`0%–100%`) across all games on **Thrustmaster** steering wheels (`VID 0x044F`), including wheels whose official control panel enforces a minimum FFB floor (such as the T248 / T248X's 20% minimum).

## Features (v2.4.0)

- **Strictly Thrustmaster-only (`VID 0x044F`)** — automatically filters out non-Thrustmaster controllers and gamepads.
- **Racing-themed native Win32 GUI** — dark carbon & racing-red motorsport interface, per-monitor DPI aware, dark Windows title bar, zero external runtime dependencies (only built-in Windows DLLs).
- **Refreshed layout (v2.4.0):** Cleaner, consistent sizing across the main window, Game Profiles and the hotkey dialog: one 28 px row height for dropdowns, text boxes, sliders and checkbox rows, 30 px secondary buttons, and a 30 px **APPLY CUSTOM** centered beside the two slider rows. Native light Windows borders on text boxes, percentage boxes, dropdowns and the preset list are replaced by thin dark 1 px borders (racing red when focused), dropdowns get a dark closed state with a silver chevron, sliders are slim dark tracks with a red fill and a silver thumb, and the preset list uses a dark selection highlight. The same dark carbon / gunmetal / racing-red colors are kept.
- **Start with Windows (in-app toggle):** The **AUTOMATION & STARTUP** card has a 2x2 grid: *Minimize to tray* and **Start with Windows** on top, *Hotkeys* (with **HOTKEYS...** and a short "3 active" summary) and *Auto-apply on start/plug* below. **Start with Windows** writes or removes the same `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` entry (`"TM FFB ZERO"` = `"<path>\TM-FFB-Zero.exe" --minimized`) that the Setup installer's *Start with Windows* option uses, and re-reads it on startup and whenever the window is shown or activated, so it stays in sync with Setup and Task Manager's Startup tab (including entries disabled there).
- **Multiple Force Feedback controls:**
  1. **Kill FFB — Raw HID (0%)** *(verified `hid-tmff2` PIDs only)*: Sends Thrustmaster's native `0x60` HID output reports (Global Gain = 0%, Autocenter Override = On, Autocenter Strength = 0) directly to the wheel firmware without holding a DirectInput lock.
  2. **Kill FFB — DirectInput One-Shot**: Sets `DIPROP_AUTOCENTER = OFF`, `DIPROP_FFGAIN = 0`, issues `DISFFC_STOPALL` and `DISFFC_SETACTUATORSOFF`, then unacquires the wheel so games can use it.
  3. **Hold FFB Off (Background)**: Toggleable exclusive background DirectInput lock (`DISCL_EXCLUSIVE | DISCL_BACKGROUND`) with actuators off and gain 0.
  4. **Restore Normal FFB**: Restores Raw HID (100% gain, disables custom autocenter override) on verified PIDs and resets the DirectInput FFB state (actuators on, 100% gain, auto-center on).
  5. **Copy Diagnostics** & **Report Issue**: Copies full DirectInput + `VID 0x044F` HID diagnostics to the clipboard, or opens a pre-filled GitHub issue in your browser (uses no GitHub token; nothing is submitted until you click Submit).
- **Custom Strength Sliders (0%–100%, Raw HID `0x60`):** Fine-tune **FFB Gain** and **Auto-Center** independently (even below Thrustmaster's 20% minimum, e.g. 5% or 10%) and save them with **Apply Custom**. You can also type an exact percentage into the editable numeric box next to each slider (kept in sync both ways, clamped to 0-100). Note: Thrustmaster firmware multiplies Auto-Center by Global Gain, so FFB Gain > 0% is required to feel Auto-Center.
- **Three Customizable Global Hotkeys (v2.4.0):** Minimize cleanly to the Windows system tray (double-click to restore; right-click for quick actions) and switch FFB mid-game with three global hotkeys, active when the **Hotkeys** checkbox is ticked:
  - **0% FFB** (default `Ctrl+Alt+0`): sets FFB Gain and Auto-Center to 0% and applies immediately.
  - **Custom FFB** (default `Ctrl+Alt+C`): applies your saved **Custom FFB target** (default Gain 35% / Auto-Center 0%). The target is stored separately (`custom_gain_percent`, `custom_autocenter_percent`), so pressing 0% FFB never erases it.
  - **Original / Driver FFB** (default `Ctrl+Alt+R`): restores 100% gain and turns off our Auto-Center override, the same as **RESTORE NORMAL FFB**, so the Thrustmaster driver and the game take back control.

  Click **HOTKEYS...** in the **AUTOMATION & STARTUP** card to open **Configure Global Hotkeys**: each row has a key chip plus **CHANGE** (press the new combination, `Esc` cancels) and **CLEAR** (disables that hotkey). Two actions cannot share the same combination; a conflict is shown inline. Set the Custom FFB target's Gain % and Auto-Center % there, or click **USE CURRENT** to copy the main window's slider values. **RESET DEFAULTS**, **SAVE** and **CANCEL** finish the dialog. Hover **HOTKEYS...** to see all three shortcuts and the Custom FFB target. The tray menu lists **0% FFB**, **Custom FFB (X% / Y%)** and **Original / Driver FFB** with their shortcuts, and each trigger shows a tray balloon and is logged in the telemetry log. The hotkeys are saved as `HotkeyZeroMods/Vk`, `HotkeyCustomMods/Vk`, `HotkeyOriginalMods/Vk` (a `Vk` of `0` means cleared). When upgrading from v2.3.x, a customized old toggle hotkey becomes the 0% FFB hotkey, and the Custom FFB target is seeded from your saved slider values.
- **Driving Game Scanner & Per-Game Presets (Process Watcher):** Click **Game Profiles...** to **Scan Steam** (reads Registry + `libraryfolders.vdf` across all drives) or **Scan Folder...** (any custom games directory up to depth 3) against a built-in catalog of 50+ driving, racing, drifting, trucking, and parking games plus a smart folder heuristic. Assign each game its own **FFB Gain %**, **Auto-Center %**, and **Mode** (`Raw HID` or `DirectInput`), test presets immediately with **Test Now**, and **SAVE / ADD** applies the preset live if that game is currently running, and let the 2-second process watcher auto-apply on launch and auto-restore normal FFB on exit. Persisted in `tm-ffb-zero.ini` (`[Preset.0]`, `[Preset.1]`, ...).
- **Built-in GitHub Update Checker & Self-Updater:** Click **CHECK UPDATES** (in the Telemetry Log header) to check GitHub Releases for `1immortal/tm-ffb-zero` over HTTPS (WinHTTP). If a newer version exists, TM FFB ZERO offers to download the release `TM-FFB-Zero.exe` (or the portable zip as fallback), verifies it, replaces itself via a small temporary updater script, and restarts with your settings and presets kept. A silent background check runs at most once a day (`LastUpdateCheckEpoch` in `tm-ffb-zero.ini`), including while minimized to the tray; it can be turned off with `AutoCheckUpdates=0` in `tm-ffb-zero.ini` or by unchecking **Daily update check** in the Setup installer (the **CHECK UPDATES** button always works). v2.2.2 fixed the self-updater wrongly reporting that the app folder is not writable. When an update is found the button turns into a highlighted **UPDATE vX.Y.Z** badge (plus a tray notification if minimized). No popup interrupts you at launch.
- **Windows Installer:** `TM-FFB-Zero-v2.4.0-Setup.exe` installs per-user into `%LOCALAPPDATA%\Programs\TM FFB ZERO` without administrator rights, with optional desktop shortcut and optional start-with-Windows (minimized), Start Menu shortcuts, and a standard uninstall entry. Upgrades keep `tm-ffb-zero.ini`.
- **Auto-Apply on Startup & Wheel Plug-In:** Listens for USB HID arrival/removal (`WM_DEVICECHANGE`) to automatically rescan Thrustmaster wheels and optionally auto-apply your FFB setting on startup or plug-in.
- **Headless CLI Flags:** Run from shortcuts, batch scripts, or Steam Launch Options without opening the GUI.

---

## Command-Line Flags (CLI)

```text
TM-FFB-Zero.exe [options]

  --kill-hid            Send Raw HID 0% gain & 0% autocenter and exit
  --gain <0-100>        Send custom Raw HID global gain (0-100%) and exit
  --autocenter <0-100>  Send custom Raw HID autocenter (0-100%) and exit
  --kill-di             Run DirectInput One-Shot FFB Off and exit
  --restore             Restore normal FFB (Raw HID + DirectInput) and exit
  --silent              Suppress console/dialog output (exit code 0 = ok, 1 = fail)
  --minimized           Launch GUI directly minimized to the system tray
  --scan-folder <path>  Scan a games folder, save discovered presets, and exit
  --check-update        Check GitHub Releases (exit 0 = up to date, 2 = update available, 1 = error)
  --help                Show usage summary
```

---

## Thrustmaster Wheel Compatibility Table

Raw HID (`0x60`) commands are **only** sent to USB PIDs verified against the open-source [Kimplul/hid-tmff2](https://github.com/Kimplul/hid-tmff2) Linux driver. For all other Thrustmaster (`VID 0x044F`) wheels, Raw HID is intentionally skipped for safety and DirectInput FFB Off is used instead.

| Wheel Model | USB PID (PC Mode) | DirectInput FFB Off | Raw HID (`0x60`) | Status |
| :--- | :--- | :---: | :---: | :---: |
| **T248 / T248X** | `0xB696` | Supported | Verified (64-byte) | **Tested** (T248X via Raw HID in CarX Drift) |
| **T300RS (PS3 Normal / PC)** | `0xB66E` | Supported | Verified (64-byte) | Not yet tested |
| **T300RS (PS3 Advanced)** | `0xB66F` | Supported | Verified (64-byte) | Not yet tested |
| **T300RS (PS4 Normal)** | `0xB66D` | Supported | Verified (32-byte) | Not yet tested |
| **TX Racing Wheel** | `0xB669` | Supported | Verified (64-byte) | Not yet tested |
| **TS-PC Racer** | `0xB689` | Supported | Verified (64-byte) | Not yet tested |
| **TS-XW Racer** | `0xB692` | Supported | Verified (64-byte) | Not yet tested |
| **T150** | `0xB677` | Supported | Not supported (different protocol) | Not yet tested |
| **TMX** | `0xB67F` | Supported | Not supported (different protocol) | Not yet tested |
| **T500RS** | `0xB65E` | Supported | Not supported (different protocol) | Not yet tested |
| **T-GT / T-GT II** | `0xB681` / `0xB69A` | Supported | Not verified | Not yet tested |
| **T128 / T128X** | `0xB69B` / `0xB69C` | Supported | Not verified | Not yet tested |
| **Other Thrustmaster Wheels (`VID 0x044F`)** | Various | Supported | Skipped unless PID verified | Not yet tested |

> Have a Thrustmaster wheel and tested TM FFB ZERO? Click **Report Issue** or open a PR with your wheel model, mode, and **Copy Diagnostics** output to help update the table!

---

## Quick Start (Windows)

1. Download **`TM-FFB-Zero-v2.4.0-Setup.exe`** (recommended) from the [Releases](../../releases) page and run it, or download the portable `TM-FFB-Zero-v2.4.0-win64.zip` and extract `TM-FFB-Zero.exe`.
2. Connect your Thrustmaster wheel in **PC mode** and let it finish its startup calibration.
3. Run `TM-FFB-Zero.exe` (the portable zip needs no installation).
   - **Windows SmartScreen note:** Because this is an unsigned open-source community binary, Windows Defender SmartScreen may show a warning on first run. Click **More info → Run anyway** (or build it yourself from source below).
4. Select your Thrustmaster wheel and choose:
   - **KILL FFB — RAW HID (0%)** for instant 0% FFB across all games without locking DirectInput *(or dial in custom 0%–100% Gain / Auto-Center sliders and click **APPLY CUSTOM**)*.
   - **KILL FFB — DIRECTINPUT ONE-SHOT** or **HOLD FFB OFF (BACKGROUND)** if your wheel uses DirectInput only.
   - **GAME PROFILES...** to auto-apply FFB settings whenever selected game `.exe` files run, and auto-restore when they exit.
5. Click **RESTORE NORMAL FFB** (or press `Ctrl+Alt+R` for Original / Driver FFB if Hotkeys are enabled) whenever you want normal force feedback back.
6. If something doesn't work, click **REPORT ISSUE** to open a pre-filled GitHub issue with your wheel info, the active game and its preset, configured game profiles, runtime state, failure/error log lines, recent telemetry and diagnostics (the full diagnostics and telemetry log are also copied to the clipboard).

---

## Build from Source

Requires **MinGW-w64** (`x86_64-w64-mingw32-g++` and `x86_64-w64-mingw32-windres`) on Linux, macOS, or MSYS2/Windows:

```bash
make
```

Or compile directly without `make`:

```bash
x86_64-w64-mingw32-windres -I src src/resource.rc -O coff -o resource.o
x86_64-w64-mingw32-g++ -mwindows -std=c++17 -O2 -Wall -Wextra -Werror -s \
  -static -static-libgcc -static-libstdc++ \
  -o TM-FFB-Zero.exe src/main.cpp resource.o \
  -ldinput8 -ldxguid -lole32 -lhid -lsetupapi -lcomctl32 -lgdi32 -luser32 -lshell32 -lcomdlg32 -ladvapi32 -lwinhttp
```

Build the Windows installer (requires NSIS `makensis`):

```bash
make installer   # -> /workspace/TM-FFB-Zero-v2.4.0-Setup.exe
```

## License

[MIT License](LICENSE) — Unofficial community project; not affiliated with Thrustmaster or Guillemot Corporation.
