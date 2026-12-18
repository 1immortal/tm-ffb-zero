# TM FFB ZERO

> **DISCLAIMER — UNOFFICIAL COMMUNITY TOOL**
>
> **TM FFB ZERO** is an **unofficial, independent, open-source community utility**. It has **nothing to do with**, and is **not affiliated with, endorsed by, sponsored by, or connected to Thrustmaster or Guillemot Corporation S.A.** All product names, trademarks, and registered trademarks are the property of their respective owners. Use at your own risk.

---


![TM FFB ZERO main window](assets/screenshot-main.png)

![Hover tooltip explaining the Raw HID kill option](assets/screenshot-tooltip.png)

Hover over any control to see a short explanation of what it does.

**TM FFB ZERO** is a lightweight, zero-dependency native Windows (x64) GUI launcher designed to disable Force Feedback (0%) across all games on **Thrustmaster** steering wheels (`VID 0x044F`), including wheels whose official control panel enforces a minimum FFB floor (such as the T248 / T248X's 20% minimum).

## Features

- **Strictly Thrustmaster-only (`VID 0x044F`)** — automatically filters out non-Thrustmaster controllers and gamepads.
- **Racing-themed native Win32 GUI** — dark carbon & racing-red motorsport interface, per-monitor DPI aware, dark Windows title bar, zero external runtime dependencies (no .NET, no VC++ Redistributable, no Electron).
- **Multiple 0% Force Feedback methods:**
  1. **Kill FFB — Raw HID (0%)** *(verified `hid-tmff2` PIDs only)*: Sends the native Thrustmaster `0x60` HID output reports (Global Gain = 0%, Autocenter Override = On, Autocenter Strength = 0) directly to the wheel firmware without holding a DirectInput lock, so any game can open the wheel normally.
  2. **Kill FFB — DirectInput One-Shot**: Sets `DIPROP_AUTOCENTER = OFF`, `DIPROP_FFGAIN = 0`, issues `DISFFC_STOPALL` and `DISFFC_SETACTUATORSOFF`, then unacquires the wheel so games can use it.
  3. **Hold FFB Off (Background)**: Toggleable exclusive background DirectInput lock (`DISCL_EXCLUSIVE | DISCL_BACKGROUND`) with actuators off and gain 0. Useful for games or mappers (like `x360ce`) that read steering/pedals non-exclusively while preventing games from re-enabling FFB.
  4. **Restore Normal FFB**: Resets the device, re-enables actuators, sets gain to 100% (`10000`), and turns autocenter back on.
  5. **Copy Diagnostics**: Dumps DirectInput capabilities/properties and all exposed `VID 0x044F` HID interfaces to the telemetry log and copies them to the clipboard for troubleshooting.
  6. **Report Issue**: Opens a pre-filled new GitHub issue on `1immortal/tm-ffb-zero` in your default browser, including the app version, your selected wheel (name + VID:PID), and diagnostics. It also copies the full diagnostics and telemetry log to the clipboard, so you can paste them if the pre-filled text was shortened to keep the link short. Nothing is submitted until you review the issue and click **Submit** on GitHub; the app uses no GitHub token.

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

> Have a Thrustmaster wheel and tested TM FFB ZERO? Open an issue or PR with your wheel model, mode, and **Copy Diagnostics** output to help update the table!

---

## Quick Start (Windows)

1. Download `TM-FFB-Zero-v1.0.3-win64.zip` from the [Releases](../../releases) page and extract `TM-FFB-Zero.exe`.
2. Connect your Thrustmaster wheel in **PC mode** and let it finish its startup calibration.
3. Run `TM-FFB-Zero.exe` (no installation required).
   - **Windows SmartScreen note:** Because this is an unsigned open-source community binary, Windows Defender SmartScreen may show a warning on first run. Click **More info → Run anyway** (or build it yourself from source below).
4. Select your Thrustmaster wheel in the dropdown and try:
   - **KILL FFB — RAW HID (0%)** first (if your PID is verified) — cleanest all-games option. *(If Windows blocks raw HID writes, try running as Administrator.)*
   - **KILL FFB — DIRECTINPUT ONE-SHOT** if Raw HID is unavailable or filtered by the Windows driver.
   - **HOLD FFB OFF (BACKGROUND)** if a game re-enables FFB on launch (click again to release the lock).
5. Click **RESTORE NORMAL FFB** (or unplug/replug USB) whenever you want normal force feedback back.
6. If something doesn't work, click **REPORT ISSUE**. Your browser opens a pre-filled GitHub issue with your wheel info and diagnostics (also copied to your clipboard). Describe the problem and click **Submit new issue**.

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
  -ldinput8 -ldxguid -lole32 -lhid -lsetupapi -lcomctl32 -lgdi32 -luser32 -lshell32
```

## License

[MIT License](LICENSE) — Unofficial community project; not affiliated with Thrustmaster or Guillemot Corporation.
