// TM FFB ZERO v2.4.0 \x97 Unofficial Force Feedback Killswitch for Thrustmaster Wheels
// UNOFFICIAL COMMUNITY TOOL \x97 Not affiliated with, endorsed by, or connected to
// Thrustmaster (Guillemot Corporation).
//
// Build (MinGW-w64): make

#define DIRECTINPUT_VERSION 0x0800
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dbt.h>
#include <dinput.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <setupapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "game_scanner.h"
#include "updater.h"

namespace {

constexpr uint16_t kVidThrustmaster = 0x044F;
constexpr int kAppIconId = 101;
constexpr const char* kAppVersion = "v2.4.0";
using tmscanner::GamePreset;

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT kTrayIconId = 1;
constexpr int kHotkeyToggleId = 1; // legacy (unused since v2.4.0)
constexpr int kHotkeyIdZero = 11;
constexpr int kHotkeyIdCustom = 12;
constexpr int kHotkeyIdOriginal = 13;

constexpr UINT_PTR IDT_GAME_WATCHER = 101;
constexpr UINT_PTR IDT_DEVICE_DEBOUNCE = 102;
constexpr UINT_PTR IDT_UPDATE_STARTUP = 103;
constexpr UINT_PTR IDT_UPDATE_HOURLY = 104;
constexpr UINT_PTR IDT_HK_BALLOON_CLEANUP = 105;
constexpr UINT WM_UPDATE_CHECK_DONE = WM_APP + 10;
constexpr UINT WM_UPDATE_DOWNLOAD_DONE = WM_APP + 11;
constexpr long long kUpdateCheckIntervalSec = 86400;
constexpr const char* kAutocenterGainHint =
    "Note: Thrustmaster firmware multiplies Auto-Center by Global Gain, so FFB Gain > 0% is required to feel Auto-Center.";

// Control IDs (Main Window)
enum ControlId : int {
    IDC_COMBO_DEVICE      = 1001,
    IDC_BTN_RESCAN        = 1002,
    IDC_BTN_RAWHID        = 1003,
    IDC_BTN_DI_ONCE       = 1004,
    IDC_BTN_DI_HOLD       = 1005,
    IDC_BTN_RESTORE       = 1006,
    IDC_BTN_DIAG          = 1007,
    IDC_BTN_CLEAR         = 1008,
    IDC_EDIT_LOG          = 1009,
    IDC_BTN_REPORT        = 1010,
    IDC_SLIDER_GAIN       = 1011,
    IDC_SLIDER_AUTOCENTER = 1012,
    IDC_BTN_APPLY_CUSTOM  = 1013,
    IDC_CHK_TRAY          = 1014,
    IDC_CHK_HOTKEY        = 1015,
    IDC_CHK_AUTO_APPLY    = 1016,
    IDC_BTN_PROFILES      = 1017,
    IDC_BTN_CHECK_UPDATES = 1018,
    IDC_EDIT_GAIN_PCT     = 1019,
    IDC_EDIT_AC_PCT       = 1020,
    IDC_BTN_HOTKEY_SET    = 1021,
    IDC_CHK_START_WIN     = 1022,
};

// Tray Menu IDs
enum TrayMenuId : UINT {
    IDM_TRAY_SHOW   = 2001,
    IDM_TRAY_TOGGLE = 2002,
    IDM_TRAY_EXIT   = 2003,
    IDM_TRAY_HK_ZERO = 2004,
    IDM_TRAY_HK_CUSTOM = 2005,
    IDM_TRAY_HK_ORIGINAL = 2006,
};

// Game Profiles & Presets Dialog Control IDs
enum ProfileCtrlId : int {
    IDC_PROF_ENABLE       = 3001,
    IDC_PROF_AUTORESTORE  = 3002,
    IDC_PROF_SCAN_STEAM   = 3003,
    IDC_PROF_SCAN_FOLDER  = 3004,
    IDC_PROF_LIST         = 3005,
    IDC_PROF_NAME         = 3006,
    IDC_PROF_EXE          = 3007,
    IDC_PROF_BROWSE       = 3008,
    IDC_PROF_SLIDER_GAIN  = 3009,
    IDC_PROF_SLIDER_AC    = 3010,
    IDC_PROF_MODE         = 3011,
    IDC_PROF_SAVE_PRESET  = 3012,
    IDC_PROF_TEST         = 3013,
    IDC_PROF_REMOVE       = 3014,
    IDC_PROF_CLOSE        = 3015,
    IDC_PROF_EDIT_GAIN    = 3016,
    IDC_PROF_EDIT_AC      = 3017,
};

// Motorsport / Racing Color Palette
constexpr COLORREF kColBg           = RGB(16, 18, 23);    // #101217 Deep carbon
constexpr COLORREF kColHeaderBg     = RGB(20, 23, 31);    // #14171F Header surface
constexpr COLORREF kColCard         = RGB(25, 29, 38);    // #191D26 Gunmetal card
constexpr COLORREF kColCardBorder   = RGB(40, 46, 61);    // #282E3D Crisp border
constexpr COLORREF kColStripe       = RGB(31, 36, 48);    // #1F2430 Subtle diagonal stripe
constexpr COLORREF kColRed          = RGB(225, 6, 0);     // #E10600 Racing red
constexpr COLORREF kColRedHover     = RGB(255, 36, 30);   // #FF241E Racing red hover
constexpr COLORREF kColRedPress     = RGB(184, 5, 0);     // #B80500 Racing red press
constexpr COLORREF kColGreen        = RGB(0, 230, 118);   // #00E676 Telemetry green
constexpr COLORREF kColGreenBg      = RGB(12, 54, 34);    // #0C3622 Active fill
constexpr COLORREF kColGreenBgHover = RGB(18, 72, 46);    // #12482E Active hover
constexpr COLORREF kColAmber        = RGB(255, 179, 0);   // #FFB300 Warning amber
constexpr COLORREF kColCyan         = RGB(56, 189, 248);  // #38BDF8 Ready / Custom
constexpr COLORREF kColTextPrimary  = RGB(245, 247, 250); // #F5F7FA Crisp white
constexpr COLORREF kColTextSilver   = RGB(148, 160, 180); // #94A0B4 Silver
constexpr COLORREF kColTextMuted    = RGB(108, 119, 138); // #6C778A Muted
constexpr COLORREF kColBtnBg        = RGB(33, 39, 52);    // #212734 Secondary button
constexpr COLORREF kColBtnHover     = RGB(44, 52, 70);    // #2C3446 Secondary hover
constexpr COLORREF kColBtnPress     = RGB(24, 28, 38);    // #181C26 Secondary press
constexpr COLORREF kColBtnBorder    = RGB(56, 66, 88);    // #384258 Button border
constexpr COLORREF kColLogBg        = RGB(11, 13, 17);    // #0B0D11 Telemetry log bg
constexpr COLORREF kColLogText      = RGB(214, 222, 235); // #D6DEEB Telemetry log fg
constexpr COLORREF kColFooterBg     = RGB(13, 15, 20);    // #0D0F14 Footer strip

// Verified Thrustmaster PIDs from Kimplul/hid-tmff2 (0x60 output report)
struct KnownWheelSpec {
    uint16_t pid;
    const char* modelName;
    bool rawHid0x60Supported;
    uint16_t rawHidReportBytes;
};

constexpr std::array<KnownWheelSpec, 14> kKnownThrustmasterPids = {{
    { 0xB696, "T248 / T248X (PC Mode)",       true,  64 },
    { 0xB66E, "T300RS (PS3 Normal / PC)",     true,  64 },
    { 0xB66F, "T300RS (PS3 Advanced Mode)",   true,  64 },
    { 0xB66D, "T300RS (PS4 Normal Mode)",     true,  32 },
    { 0xB669, "TX Racing Wheel (PC Mode)",    true,  64 },
    { 0xB689, "TS-PC Racer",                  true,  64 },
    { 0xB692, "TS-XW Racer (PC Mode)",        true,  64 },
    { 0xB677, "T150 (PC Mode)",               false,  0 },
    { 0xB67F, "TMX (PC Mode)",                false,  0 },
    { 0xB65E, "T500RS",                       false,  0 },
    { 0xB681, "T-GT (PC Mode)",               false,  0 },
    { 0xB69A, "T-GT II (PC Mode)",            false,  0 },
    { 0xB69B, "T128 (PC Mode)",               false,  0 },
    { 0xB69C, "T128X (PC Mode)",              false,  0 },
}};

const KnownWheelSpec* LookupKnownPid(uint16_t pid) {
    for (const auto& spec : kKnownThrustmasterPids) {
        if (spec.pid == pid) return &spec;
    }
    return nullptr;
}

struct DeviceInfo {
    DIDEVICEINSTANCEA inst{};
    uint16_t vid = 0;
    uint16_t pid = 0;
    bool hasFfb = false;
    DWORD devType = 0;
    DWORD axes = 0;
    DWORD buttons = 0;
    DWORD povs = 0;
};

struct HidEntry {
    std::string path;
    uint16_t vid = 0;
    uint16_t pid = 0;
    uint16_t version = 0;
    std::string product;
    bool hasCaps = false;
    USHORT usagePage = 0;
    USHORT usage = 0;
    USHORT inputLen = 0;
    USHORT outputLen = 0;
    USHORT featureLen = 0;
};

enum class StatusState {
    NoWheel,
    Ready,
    FfbOff,
    CustomFfb,
    LockActive,
    GameWatchActive,
};

struct AppConfig {
    int customGain = 0;
    int customAutocenter = 0;
    bool minimizeToTray = true;
    bool hotkeyEnabled = false;
    UINT hotkeyMods = MOD_CONTROL | MOD_ALT;
    UINT hotkeyVk = 'F';
    // v2.4.0: three action hotkeys (vk 0 = cleared / disabled)
    UINT hkMods[3] = {MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_ALT};
    UINT hkVk[3] = {'0', 'C', 'R'};
    int customTargetGain = 35;
    int customTargetAc = 0;
    bool autoApplyOnConnect = false;
    bool watcherEnabled = false;
    bool watcherAutoRestore = true;
    long long lastUpdateCheckEpoch = 0;
    bool autoCheckUpdates = true;
    std::vector<GamePreset> presets;
};

struct AppState {
    HWND hwnd = nullptr;
    HWND comboDevice = nullptr;
    HWND btnRescan = nullptr;
    HWND btnRawHid = nullptr;
    HWND btnDiOnce = nullptr;
    HWND btnDiHold = nullptr;
    HWND btnRestore = nullptr;
    HWND btnDiag = nullptr;
    HWND btnReport = nullptr;
    HWND sliderGain = nullptr;
    HWND sliderAutocenter = nullptr;
    HWND editGainPct = nullptr;
    HWND editAcPct = nullptr;
    bool updatingControls = false;
    HWND btnApplyCustom = nullptr;
    HWND chkTray = nullptr;
    HWND chkHotkey = nullptr;
    HWND btnHotkeySet = nullptr;
    int hotkeyChipW = 0;
    HWND chkAutoApply = nullptr;
    HWND chkStartWin = nullptr;
    bool startWithWindows = false;
    HWND btnProfiles = nullptr;
    HWND btnClear = nullptr;
    HWND btnCheckUpdates = nullptr;
    HWND editLog = nullptr;
    HWND tooltip = nullptr;

    int dpi = 96;
    bool comInitialized = false;
    bool trayAdded = false;
    bool hotkeyRegistered = false;
    bool hkRegistered[3] = {false, false, false};
    bool ffbCurrentlyKilled = false;
    bool watchedGameRunning = false;
    std::string activeGameName;
    std::string activePillText;
    bool updateAvailable = false;
    bool updateCheckRunning = false;
    bool updateDownloadRunning = false;
    std::string latestVersion;
    std::string latestTag;
    std::string latestHtmlUrl;
    std::string latestExeUrl;
    std::string latestZipUrl;
    std::string latestZipName;
    HDEVNOTIFY hDevNotify = nullptr;

    IDirectInput8A* di = nullptr;
    IDirectInputDevice8A* heldDev = nullptr;
    std::string heldDevName;

    std::vector<DeviceInfo> devices;
    int selectedIdx = -1;
    StatusState status = StatusState::NoWheel;
    int hoveredBtnId = 0;

    AppConfig cfg;
    std::string configPath;

    // GDI resources
    HFONT fontTitle = nullptr;
    HFONT fontSubtitle = nullptr;
    HFONT fontSection = nullptr;
    HFONT fontUi = nullptr;
    HFONT fontUiBold = nullptr;
    HFONT fontBtnPrimary = nullptr;
    HFONT fontPill = nullptr;
    HFONT fontSmall = nullptr;
    HFONT fontMono = nullptr;

    HBRUSH brushBg = nullptr;
    HBRUSH brushCard = nullptr;
    HBRUSH brushLogBg = nullptr;
    HBRUSH brushComboBg = nullptr;
    HBRUSH brushPctBg = nullptr;
};

AppState gApp;

int S(int px) {
    return MulDiv(px, gApp.dpi, 96);
}

std::string Hex16(uint16_t v) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%04X", static_cast<unsigned>(v));
    return buf;
}

std::string ToLowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string TrimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string FormatHr(HRESULT hr) {
    const char* name = nullptr;
    switch (static_cast<uint32_t>(hr)) {
        case static_cast<uint32_t>(DI_OK):                 name = "DI_OK"; break;
        case static_cast<uint32_t>(S_FALSE):               name = "S_FALSE / DI_PROPNOEFFECT"; break;
        case static_cast<uint32_t>(DIERR_ACQUIRED):        name = "DIERR_ACQUIRED"; break;
        case static_cast<uint32_t>(DIERR_NOTACQUIRED):     name = "DIERR_NOTACQUIRED"; break;
        case static_cast<uint32_t>(DIERR_OTHERAPPHASPRIO): name = "DIERR_OTHERAPPHASPRIO / ACCESSDENIED"; break;
        case static_cast<uint32_t>(DIERR_UNSUPPORTED):     name = "DIERR_UNSUPPORTED"; break;
        case static_cast<uint32_t>(DIERR_INPUTLOST):       name = "DIERR_INPUTLOST"; break;
        case static_cast<uint32_t>(DIERR_INVALIDPARAM):    name = "DIERR_INVALIDPARAM"; break;
        case static_cast<uint32_t>(DIERR_NOTINITIALIZED):  name = "DIERR_NOTINITIALIZED"; break;
        case static_cast<uint32_t>(DIERR_OBJECTNOTFOUND):  name = "DIERR_OBJECTNOTFOUND"; break;
        case static_cast<uint32_t>(DIERR_DEVICENOTREG):    name = "DIERR_DEVICENOTREG"; break;
        case static_cast<uint32_t>(DIERR_DEVICEFULL):      name = "DIERR_DEVICEFULL"; break;
        case static_cast<uint32_t>(DIERR_EFFECTPLAYING):   name = "DIERR_EFFECTPLAYING"; break;
        case static_cast<uint32_t>(E_HANDLE):              name = "E_HANDLE"; break;
        case static_cast<uint32_t>(E_FAIL):                name = "E_FAIL"; break;
        default: break;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned>(hr));
    std::string out(buf);
    if (name) {
        out += " (";
        out += name;
        out += ")";
    }
    return out;
}

std::string FormatWinErr(DWORD err) {
    char* msgBuf = nullptr;
    DWORD len = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, 0, reinterpret_cast<LPSTR>(&msgBuf), 0, nullptr);
    std::ostringstream oss;
    oss << "Win32 error " << err;
    if (len > 0 && msgBuf) {
        std::string s(msgBuf, len);
        while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) {
            s.pop_back();
        }
        oss << " (" << s << ")";
        LocalFree(msgBuf);
    }
    return oss.str();
}

std::string NowTimestamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "[%02u:%02u:%02u] ",
                  static_cast<unsigned>(st.wHour),
                  static_cast<unsigned>(st.wMinute),
                  static_cast<unsigned>(st.wSecond));
    return buf;
}

void AppendLog(const std::string& text) {
    if (!gApp.editLog) return;
    std::string stamped;
    std::istringstream iss(text);
    std::string line;
    std::string ts = NowTimestamp();
    bool first = true;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) {
            stamped += ts + line + "\r\n";
            first = false;
        } else {
            stamped += "           " + line + "\r\n";
        }
    }
    if (first) stamped = ts + "\r\n";
    int len = GetWindowTextLengthA(gApp.editLog);
    SendMessageA(gApp.editLog, EM_SETSEL, static_cast<WPARAM>(len), static_cast<LPARAM>(len));
    SendMessageA(gApp.editLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(stamped.c_str()));
    SendMessageA(gApp.editLog, EM_SCROLLCARET, 0, 0);
}

bool CopyTextToClipboard(HWND owner, const std::string& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (!hMem) {
        CloseClipboard();
        return false;
    }
    void* ptr = GlobalLock(hMem);
    if (ptr) {
        std::memcpy(ptr, text.c_str(), text.size() + 1);
        GlobalUnlock(hMem);
        SetClipboardData(CF_TEXT, hMem);
    } else {
        GlobalFree(hMem);
    }
    CloseClipboard();
    return true;
}

void UpdateProfilesButtonLabel() {
    if (!gApp.btnProfiles) return;
    std::ostringstream oss;
    if (gApp.cfg.watcherEnabled) {
        oss << "GAME PROFILES (" << gApp.cfg.presets.size() << " ON)";
    } else {
        oss << "GAME PROFILES...";
    }
    SetWindowTextA(gApp.btnProfiles, oss.str().c_str());
    InvalidateRect(gApp.btnProfiles, nullptr, FALSE);
}

void SetStatus(StatusState st) {
    gApp.status = st;
    if (gApp.hwnd) InvalidateRect(gApp.hwnd, nullptr, FALSE);
    if (gApp.btnDiHold) {
        SetWindowTextA(gApp.btnDiHold,
                       gApp.heldDev ? "RELEASE FFB LOCK (ACTIVE)" : "HOLD FFB OFF (BACKGROUND)");
        InvalidateRect(gApp.btnDiHold, nullptr, FALSE);
    }
}

void TryEnableDarkTitleBar(HWND hwnd) {
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    if (!dwm) return;
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<DwmSetWindowAttributeFn>(
        reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
    if (fn) {
        BOOL dark = TRUE;
        if (FAILED(fn(hwnd, 20, &dark, sizeof(dark)))) {
            fn(hwnd, 19, &dark, sizeof(dark));
        }
    }
    FreeLibrary(dwm);
}

int QueryWindowDpi(HWND hwnd) {
    HMODULE user32 = GetModuleHandleA("user32.dll");
    if (user32) {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        auto fn = reinterpret_cast<GetDpiForWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForWindow")));
        if (fn && hwnd) {
            UINT d = fn(hwnd);
            if (d >= 72 && d <= 480) return static_cast<int>(d);
        }
    }
    HDC hdc = GetDC(hwnd);
    int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
    if (hdc) ReleaseDC(hwnd, hdc);
    return dpi > 0 ? dpi : 96;
}

// -----------------------------------------------------------------------------
// Config Persistence (tm-ffb-zero.ini next to exe, fallback %APPDATA%)
// -----------------------------------------------------------------------------

std::string ResolveConfigPath() {
    char exePath[MAX_PATH]{};
    DWORD n = GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string localIni;
    if (n > 0 && n < MAX_PATH) {
        std::string p(exePath, n);
        size_t slash = p.find_last_of("\\/");
        if (slash != std::string::npos) {
            localIni = p.substr(0, slash + 1) + "tm-ffb-zero.ini";
            HANDLE h = CreateFileA(localIni.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                CloseHandle(h);
                return localIni;
            }
        }
    }
    char appData[MAX_PATH]{};
    if (GetEnvironmentVariableA("APPDATA", appData, MAX_PATH) > 0) {
        std::string dir = std::string(appData) + "\\TM-FFB-Zero";
        CreateDirectoryA(dir.c_str(), nullptr);
        return dir + "\\config.ini";
    }
    return localIni.empty() ? "tm-ffb-zero.ini" : localIni;
}


// -----------------------------------------------------------------------------
// v2.4.0: three action hotkeys (0% FFB / Custom FFB / Original Driver FFB)
// -----------------------------------------------------------------------------
enum HotkeyAction : int { HK_ZERO = 0, HK_CUSTOM = 1, HK_ORIGINAL = 2, HK_COUNT = 3 };
const UINT kHkDefaultVk[3] = {'0', 'C', 'R'};
const int kHkIds[3] = {kHotkeyIdZero, kHotkeyIdCustom, kHotkeyIdOriginal};
const char* kHkActionName[3] = {"0% FFB", "Custom FFB", "Original / Driver FFB"};

std::string CurrentHotkeyText();
std::string FormatHotkey(UINT mods, UINT vk);

std::string ActionHotkeyText(int i) {
    if (i < 0 || i >= HK_COUNT || gApp.cfg.hkVk[i] == 0) return "Not set";
    return FormatHotkey(gApp.cfg.hkMods[i], gApp.cfg.hkVk[i]);
}

std::string CustomTargetText() {
    return std::to_string(gApp.cfg.customTargetGain) + "% / " + std::to_string(gApp.cfg.customTargetAc) + "%";
}

// Reads an optional integer key; returns false when the key is absent.
bool ReadIniOptionalInt(const char* f, const char* sec, const char* key, int& out) {
    char buf[64]{};
    DWORD n = GetPrivateProfileStringA(sec, key, "\x01", buf, sizeof(buf), f);
    if (n == 1 && buf[0] == '\x01') return false;
    std::string t = TrimAscii(buf);
    if (t.empty()) return false;
    out = std::atoi(t.c_str());
    return true;
}

void LoadActionHotkeys(const char* f) {
    const char* modKeys[3] = {"HotkeyZeroMods", "HotkeyCustomMods", "HotkeyOriginalMods"};
    const char* vkKeys[3] = {"HotkeyZeroVk", "HotkeyCustomVk", "HotkeyOriginalVk"};
    bool anyNew = false;
    for (int i = 0; i < HK_COUNT; ++i) {
        int v = 0;
        gApp.cfg.hkMods[i] = MOD_CONTROL | MOD_ALT;
        gApp.cfg.hkVk[i] = kHkDefaultVk[i];
        if (ReadIniOptionalInt(f, "Settings", modKeys[i], v)) {
            anyNew = true;
            gApp.cfg.hkMods[i] = static_cast<UINT>(v) & (MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN);
        }
        if (ReadIniOptionalInt(f, "Settings", vkKeys[i], v)) {
            anyNew = true;
            gApp.cfg.hkVk[i] = (v < 0 || v > 0xFE) ? kHkDefaultVk[i] : static_cast<UINT>(v);
        }
    }
    // Upgrade from <= v2.3.x: keep a user-customized single toggle hotkey as the 0% FFB hotkey.
    if (!anyNew) {
        int oldVk = 0, oldMods = 0;
        if (ReadIniOptionalInt(f, "Settings", "HotkeyVk", oldVk) && oldVk > 0 && oldVk <= 0xFE) {
            ReadIniOptionalInt(f, "Settings", "HotkeyMods", oldMods);
            UINT m = static_cast<UINT>(oldMods) & (MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN);
            if (!(oldVk == 'F' && m == (MOD_CONTROL | MOD_ALT))) {
                gApp.cfg.hkVk[HK_ZERO] = static_cast<UINT>(oldVk);
                gApp.cfg.hkMods[HK_ZERO] = m;
            }
        }
    }
    // Custom FFB target: default 35 / 0, seeded from the saved slider values when upgrading.
    int v = 0;
    if (ReadIniOptionalInt(f, "Settings", "custom_gain_percent", v)) {
        gApp.cfg.customTargetGain = std::clamp(v, 0, 100);
    } else if (gApp.cfg.customGain > 0 && gApp.cfg.customGain < 100) {
        gApp.cfg.customTargetGain = gApp.cfg.customGain;
    } else {
        gApp.cfg.customTargetGain = 35;
    }
    if (ReadIniOptionalInt(f, "Settings", "custom_autocenter_percent", v)) {
        gApp.cfg.customTargetAc = std::clamp(v, 0, 100);
    } else if (ReadIniOptionalInt(f, "Settings", "CustomAutocenter", v)) {
        gApp.cfg.customTargetAc = std::clamp(v, 0, 100);
    } else {
        gApp.cfg.customTargetAc = 0;
    }
}

void LoadActionHotkeys(const char* f);

void LoadConfig() {
    gApp.configPath = ResolveConfigPath();
    const char* f = gApp.configPath.c_str();
    gApp.cfg.customGain = std::clamp(static_cast<int>(GetPrivateProfileIntA("Settings", "CustomGain", 0, f)), 0, 100);
    gApp.cfg.customAutocenter = std::clamp(static_cast<int>(GetPrivateProfileIntA("Settings", "CustomAutocenter", 0, f)), 0, 100);
    gApp.cfg.minimizeToTray = GetPrivateProfileIntA("Settings", "MinimizeToTray", 1, f) != 0;
    gApp.cfg.hotkeyEnabled = GetPrivateProfileIntA("Settings", "HotkeyEnabled", 0, f) != 0;
    gApp.cfg.hotkeyMods = static_cast<UINT>(GetPrivateProfileIntA("Settings", "HotkeyMods", MOD_CONTROL | MOD_ALT, f)) & (MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN);
    gApp.cfg.hotkeyVk = static_cast<UINT>(GetPrivateProfileIntA("Settings", "HotkeyVk", 'F', f));
    if (gApp.cfg.hotkeyVk == 0 || gApp.cfg.hotkeyVk > 0xFE) gApp.cfg.hotkeyVk = 'F';
    LoadActionHotkeys(f);
    gApp.cfg.autoApplyOnConnect = GetPrivateProfileIntA("Settings", "AutoApplyOnConnect", 0, f) != 0;
    gApp.cfg.autoCheckUpdates = GetPrivateProfileIntA("Settings", "AutoCheckUpdates", 1, f) != 0;
    gApp.cfg.watcherEnabled = GetPrivateProfileIntA("Watcher", "Enabled", 0, f) != 0;
    gApp.cfg.watcherAutoRestore = GetPrivateProfileIntA("Watcher", "AutoRestore", 1, f) != 0;
    {
        char epochBuf[32]{};
        GetPrivateProfileStringA("Settings", "LastUpdateCheckEpoch", "0", epochBuf, sizeof(epochBuf), f);
        gApp.cfg.lastUpdateCheckEpoch = std::atoll(epochBuf);
        if (gApp.cfg.lastUpdateCheckEpoch < 0) gApp.cfg.lastUpdateCheckEpoch = 0;
    }

    gApp.cfg.presets.clear();
    int presetCount = static_cast<int>(GetPrivateProfileIntA("Presets", "Count", 0, f));
    for (int i = 0; i < presetCount && i < 256; ++i) {
        std::string sec = "Preset." + std::to_string(i);
        char nameBuf[256]{}, exeBuf[256]{};
        GetPrivateProfileStringA(sec.c_str(), "Name", "", nameBuf, sizeof(nameBuf), f);
        GetPrivateProfileStringA(sec.c_str(), "Exe", "", exeBuf, sizeof(exeBuf), f);
        std::string exe = TrimAscii(exeBuf);
        if (exe.empty()) continue;
        GamePreset gp{};
        gp.exe = exe;
        gp.name = TrimAscii(nameBuf);
        if (gp.name.empty()) gp.name = exe;
        gp.gainPct = std::clamp(static_cast<int>(GetPrivateProfileIntA(sec.c_str(), "Gain", 0, f)), 0, 100);
        gp.autocenterPct = std::clamp(static_cast<int>(GetPrivateProfileIntA(sec.c_str(), "Autocenter", 0, f)), 0, 100);
        gp.mode = std::clamp(static_cast<int>(GetPrivateProfileIntA(sec.c_str(), "Mode", 0, f)), 0, 1);
        gApp.cfg.presets.push_back(gp);
    }
    // Backward compatibility with v2.0.0 [Watcher] Games=a.exe;b.exe
    if (gApp.cfg.presets.empty()) {
        char buf[4096]{};
        DWORD got = GetPrivateProfileStringA("Watcher", "Games", "", buf, sizeof(buf), f);
        if (got > 0) {
            std::istringstream iss(buf);
            std::string item;
            while (std::getline(iss, item, ';')) {
                item = TrimAscii(item);
                if (!item.empty()) {
                    GamePreset gp{};
                    gp.name = item;
                    gp.exe = item;
                    gApp.cfg.presets.push_back(gp);
                }
            }
        }
    }
}

void SaveConfig() {
    if (gApp.configPath.empty()) gApp.configPath = ResolveConfigPath();
    const char* f = gApp.configPath.c_str();
    auto writeInt = [&](const char* sec, const char* key, int val) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", val);
        WritePrivateProfileStringA(sec, key, buf, f);
    };
    writeInt("Settings", "CustomGain", gApp.cfg.customGain);
    writeInt("Settings", "CustomAutocenter", gApp.cfg.customAutocenter);
    writeInt("Settings", "MinimizeToTray", gApp.cfg.minimizeToTray ? 1 : 0);
    writeInt("Settings", "HotkeyEnabled", gApp.cfg.hotkeyEnabled ? 1 : 0);
    writeInt("Settings", "HotkeyMods", static_cast<int>(gApp.cfg.hotkeyMods));
    writeInt("Settings", "HotkeyVk", static_cast<int>(gApp.cfg.hotkeyVk));
    writeInt("Settings", "HotkeyZeroMods", static_cast<int>(gApp.cfg.hkMods[0]));
    writeInt("Settings", "HotkeyZeroVk", static_cast<int>(gApp.cfg.hkVk[0]));
    writeInt("Settings", "HotkeyCustomMods", static_cast<int>(gApp.cfg.hkMods[1]));
    writeInt("Settings", "HotkeyCustomVk", static_cast<int>(gApp.cfg.hkVk[1]));
    writeInt("Settings", "HotkeyOriginalMods", static_cast<int>(gApp.cfg.hkMods[2]));
    writeInt("Settings", "HotkeyOriginalVk", static_cast<int>(gApp.cfg.hkVk[2]));
    writeInt("Settings", "custom_gain_percent", gApp.cfg.customTargetGain);
    writeInt("Settings", "custom_autocenter_percent", gApp.cfg.customTargetAc);
    writeInt("Settings", "AutoApplyOnConnect", gApp.cfg.autoApplyOnConnect ? 1 : 0);
    writeInt("Settings", "AutoCheckUpdates", gApp.cfg.autoCheckUpdates ? 1 : 0);
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%lld", gApp.cfg.lastUpdateCheckEpoch);
        WritePrivateProfileStringA("Settings", "LastUpdateCheckEpoch", buf, f);
    }
    writeInt("Watcher", "Enabled", gApp.cfg.watcherEnabled ? 1 : 0);
    writeInt("Watcher", "AutoRestore", gApp.cfg.watcherAutoRestore ? 1 : 0);
    writeInt("Presets", "Count", static_cast<int>(gApp.cfg.presets.size()));
    for (size_t i = 0; i < gApp.cfg.presets.size(); ++i) {
        const auto& gp = gApp.cfg.presets[i];
        std::string sec = "Preset." + std::to_string(i);
        WritePrivateProfileStringA(sec.c_str(), "Name", gp.name.c_str(), f);
        WritePrivateProfileStringA(sec.c_str(), "Exe", gp.exe.c_str(), f);
        writeInt(sec.c_str(), "Gain", gp.gainPct);
        writeInt(sec.c_str(), "Autocenter", gp.autocenterPct);
        writeInt(sec.c_str(), "Mode", gp.mode);
    }
}

// -----------------------------------------------------------------------------
// DirectInput & HID Logic (Strictly Thrustmaster VID 0x044F)
// -----------------------------------------------------------------------------

struct EnumCtx {
    IDirectInput8A* di = nullptr;
    std::vector<DeviceInfo>* list = nullptr;
};

BOOL CALLBACK EnumThrustmasterCallback(const DIDEVICEINSTANCEA* pdidInstance, VOID* pContext) {
    auto* ctx = static_cast<EnumCtx*>(pContext);
    uint16_t vid = static_cast<uint16_t>(pdidInstance->guidProduct.Data1 & 0xFFFFu);
    uint16_t pid = static_cast<uint16_t>((pdidInstance->guidProduct.Data1 >> 16) & 0xFFFFu);
    if (vid != kVidThrustmaster) return DIENUM_CONTINUE;

    DeviceInfo info{};
    info.inst = *pdidInstance;
    info.vid = vid;
    info.pid = pid;
    info.devType = pdidInstance->dwDevType;

    IDirectInputDevice8A* dev = nullptr;
    if (SUCCEEDED(ctx->di->CreateDevice(pdidInstance->guidInstance, &dev, nullptr)) && dev) {
        DIDEVCAPS caps{};
        caps.dwSize = sizeof(caps);
        if (SUCCEEDED(dev->GetCapabilities(&caps))) {
            info.hasFfb = (caps.dwFlags & DIDC_FORCEFEEDBACK) != 0;
            info.axes = caps.dwAxes;
            info.buttons = caps.dwButtons;
            info.povs = caps.dwPOVs;
        }
        dev->Release();
    }
    ctx->list->push_back(info);
    return DIENUM_CONTINUE;
}

std::vector<DeviceInfo> EnumerateThrustmasterWheels(IDirectInput8A* di) {
    std::vector<DeviceInfo> list;
    if (!di) return list;
    EnumCtx ctx{di, &list};
    di->EnumDevices(DI8DEVCLASS_GAMECTRL, EnumThrustmasterCallback, &ctx, DIEDFL_ATTACHEDONLY);
    return list;
}

HRESULT SetDwordProp(IDirectInputDevice8A* dev, REFGUID prop, DWORD val) {
    DIPROPDWORD dip{};
    dip.diph.dwSize = sizeof(DIPROPDWORD);
    dip.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    dip.diph.dwObj = 0;
    dip.diph.dwHow = DIPH_DEVICE;
    dip.dwData = val;
    return dev->SetProperty(prop, &dip.diph);
}

HRESULT GetDwordProp(IDirectInputDevice8A* dev, REFGUID prop, DWORD& outVal) {
    DIPROPDWORD dip{};
    dip.diph.dwSize = sizeof(DIPROPDWORD);
    dip.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    dip.diph.dwObj = 0;
    dip.diph.dwHow = DIPH_DEVICE;
    HRESULT hr = dev->GetProperty(prop, &dip.diph);
    if (SUCCEEDED(hr)) outVal = dip.dwData;
    return hr;
}

std::vector<HidEntry> EnumerateThrustmasterHid() {
    std::vector<HidEntry> out;
    GUID hidGuid{};
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO infoSet = SetupDiGetClassDevsA(
        &hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (infoSet == INVALID_HANDLE_VALUE) return out;

    SP_DEVICE_INTERFACE_DATA ifaceData{};
    ifaceData.cbSize = sizeof(ifaceData);

    for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(infoSet, nullptr, &hidGuid, idx, &ifaceData); ++idx) {
        DWORD reqSize = 0;
        SetupDiGetDeviceInterfaceDetailA(infoSet, &ifaceData, nullptr, 0, &reqSize, nullptr);
        if (reqSize == 0) continue;

        std::vector<uint8_t> buf(reqSize, 0);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_A*>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
        if (!SetupDiGetDeviceInterfaceDetailA(infoSet, &ifaceData, detail, reqSize, nullptr, nullptr)) continue;

        HANDLE h = CreateFileA(
            detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;

        HIDD_ATTRIBUTES attrs{};
        attrs.Size = sizeof(attrs);
        if (HidD_GetAttributes(h, &attrs) && attrs.VendorID == kVidThrustmaster) {
            HidEntry e{};
            e.path = detail->DevicePath;
            e.vid = attrs.VendorID;
            e.pid = attrs.ProductID;
            e.version = attrs.VersionNumber;

            wchar_t prodW[128]{};
            if (HidD_GetProductString(h, prodW, sizeof(prodW))) {
                char prodA[256]{};
                int n = WideCharToMultiByte(CP_UTF8, 0, prodW, -1, prodA, sizeof(prodA), nullptr, nullptr);
                if (n > 0) e.product = prodA;
            }

            PHIDP_PREPARSED_DATA preparsed = nullptr;
            if (HidD_GetPreparsedData(h, &preparsed) && preparsed) {
                HIDP_CAPS caps{};
                if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                    e.hasCaps = true;
                    e.usagePage = caps.UsagePage;
                    e.usage = caps.Usage;
                    e.inputLen = caps.InputReportByteLength;
                    e.outputLen = caps.OutputReportByteLength;
                    e.featureLen = caps.FeatureReportByteLength;
                }
                HidD_FreePreparsedData(preparsed);
            }
            out.push_back(e);
        }
        CloseHandle(h);
    }

    SetupDiDestroyDeviceInfoList(infoSet);
    return out;
}

bool SendHidOutputReport(HANDLE h, const std::vector<uint8_t>& report, const char* label, std::ostringstream& log) {
    DWORD written = 0;
    if (WriteFile(h, report.data(), static_cast<DWORD>(report.size()), &written, nullptr)) {
        log << "  [OK] WriteFile(" << label << "): " << written << "/" << report.size() << " bytes\n";
        return true;
    }
    DWORD errW = GetLastError();
    if (HidD_SetOutputReport(h, const_cast<uint8_t*>(report.data()), static_cast<ULONG>(report.size()))) {
        log << "  [OK] HidD_SetOutputReport(" << label << "): " << report.size() << " bytes\n";
        return true;
    }
    DWORD errH = GetLastError();
    log << "  [FAIL] WriteFile(" << label << "): " << FormatWinErr(errW) << "\n"
        << "  [FAIL] HidD_SetOutputReport(" << label << "): " << FormatWinErr(errH) << "\n";
    return false;
}

bool SendRawHidLevels(uint16_t filterPid, int gainPct, int autocenterPct,
                      bool enableAutocenterOverride, std::ostringstream& log) {
    gainPct = std::clamp(gainPct, 0, 100);
    autocenterPct = std::clamp(autocenterPct, 0, 100);

    uint8_t gainByte = static_cast<uint8_t>((gainPct * 255 + 50) / 100);
    uint16_t acVal = static_cast<uint16_t>((static_cast<uint32_t>(autocenterPct) * 65535u + 50u) / 100u);

    auto hids = EnumerateThrustmasterHid();
    if (hids.empty()) {
        log << "No Thrustmaster HID interfaces (VID 0x044F) found.";
        return false;
    }

    int attempted = 0;
    int succeeded = 0;
    for (const auto& e : hids) {
        if (filterPid != 0 && e.pid != filterPid) continue;
        const auto* spec = LookupKnownPid(e.pid);
        if (!spec || !spec->rawHid0x60Supported) continue;
        if (!e.hasCaps || e.outputLen != spec->rawHidReportBytes) {
            log << "Skipping HID [044F:" << Hex16(e.pid) << "] OutLen=" << e.outputLen
                << " (expected " << spec->rawHidReportBytes << ")\n";
            continue;
        }

        ++attempted;
        log << "Opening HID [044F:" << Hex16(e.pid) << "] (" << spec->modelName
            << ") OutLen=" << e.outputLen << "...\n";

        HANDLE h = CreateFileA(
            e.path.c_str(), GENERIC_WRITE | GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            h = CreateFileA(
                e.path.c_str(), GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        }
        if (h == INVALID_HANDLE_VALUE) {
            log << "  [FAIL] CreateFile: " << FormatWinErr(GetLastError())
                << " (try running as Administrator, or use DirectInput mode)\n";
            continue;
        }

        std::vector<uint8_t> rptGain(spec->rawHidReportBytes, 0);
        rptGain[0] = 0x60;
        rptGain[1] = 0x02;
        rptGain[2] = gainByte;

        char gainLbl[48];
        std::snprintf(gainLbl, sizeof(gainLbl), "Gain=%d%% (60 02 %02X)", gainPct, gainByte);
        bool ok1 = SendHidOutputReport(h, rptGain, gainLbl, log);

        bool ok2 = true;
        bool ok3 = true;
        if (enableAutocenterOverride) {
            std::vector<uint8_t> rptAcEn(spec->rawHidReportBytes, 0);
            rptAcEn[0] = 0x60;
            rptAcEn[1] = 0x08;
            rptAcEn[2] = 0x04;
            rptAcEn[3] = 0x01;
            rptAcEn[4] = 0x00;
            ok2 = SendHidOutputReport(h, rptAcEn, "AC-Override=ON (60 08 04 01 00)", log);

            std::vector<uint8_t> rptAcVal(spec->rawHidReportBytes, 0);
            rptAcVal[0] = 0x60;
            rptAcVal[1] = 0x08;
            rptAcVal[2] = 0x03;
            rptAcVal[3] = static_cast<uint8_t>(acVal & 0xFFu);
            rptAcVal[4] = static_cast<uint8_t>((acVal >> 8) & 0xFFu);
            char acLbl[64];
            std::snprintf(acLbl, sizeof(acLbl), "AC=%d%% (60 08 03 %02X %02X)",
                          autocenterPct, rptAcVal[3], rptAcVal[4]);
            ok3 = SendHidOutputReport(h, rptAcVal, acLbl, log);
        } else {
            std::vector<uint8_t> rptAcDis(spec->rawHidReportBytes, 0);
            rptAcDis[0] = 0x60;
            rptAcDis[1] = 0x08;
            rptAcDis[2] = 0x04;
            rptAcDis[3] = 0x00;
            rptAcDis[4] = 0x00;
            ok2 = SendHidOutputReport(h, rptAcDis, "AC-Override=OFF (60 08 04 00 00)", log);
        }

        CloseHandle(h);
        if (ok1 && ok2 && ok3) ++succeeded;
    }

    if (attempted == 0) {
        log << "No matching verified Thrustmaster HID interface with the expected output report length was exposed.";
        return false;
    }
    return succeeded > 0;
}

bool DirectInputOneShot(IDirectInput8A* di, HWND hwnd, const DeviceInfo& target,
                        bool restore, std::ostringstream& log) {
    IDirectInputDevice8A* dev = nullptr;
    HRESULT hr = di->CreateDevice(target.inst.guidInstance, &dev, nullptr);
    log << "  CreateDevice:                         " << FormatHr(hr) << "\n";
    if (FAILED(hr) || !dev) return false;

    hr = dev->SetDataFormat(&c_dfDIJoystick2);
    log << "  SetDataFormat(c_dfDIJoystick2):       " << FormatHr(hr) << "\n";

    hr = dev->SetCooperativeLevel(hwnd, DISCL_EXCLUSIVE | DISCL_BACKGROUND);
    log << "  SetCooperativeLevel(EXCLUSIVE|BG):    " << FormatHr(hr) << "\n";
    if (FAILED(hr)) {
        dev->Release();
        return false;
    }

    if (restore) {
        log << "  SetProperty(AUTOCENTER = ON):         "
            << FormatHr(SetDwordProp(dev, DIPROP_AUTOCENTER, DIPROPAUTOCENTER_ON)) << "\n";
        log << "  SetProperty(FFGAIN = 10000):          "
            << FormatHr(SetDwordProp(dev, DIPROP_FFGAIN, 10000)) << "\n";
    } else {
        log << "  SetProperty(AUTOCENTER = OFF):        "
            << FormatHr(SetDwordProp(dev, DIPROP_AUTOCENTER, DIPROPAUTOCENTER_OFF)) << "\n";
        log << "  SetProperty(FFGAIN = 0):              "
            << FormatHr(SetDwordProp(dev, DIPROP_FFGAIN, 0)) << "\n";
    }

    hr = dev->Acquire();
    log << "  Acquire():                            " << FormatHr(hr) << "\n";
    bool ok = false;
    if (SUCCEEDED(hr)) {
        if (restore) {
            HRESULT hrR = dev->SendForceFeedbackCommand(DISFFC_RESET);
            log << "  SendForceFeedbackCommand(RESET):      " << FormatHr(hrR) << "\n";
            HRESULT hrOn = dev->SendForceFeedbackCommand(DISFFC_SETACTUATORSON);
            log << "  SendForceFeedbackCommand(ACTUATORSON):" << FormatHr(hrOn) << "\n";
            ok = SUCCEEDED(hrR) || SUCCEEDED(hrOn);
        } else {
            HRESULT hrS = dev->SendForceFeedbackCommand(DISFFC_STOPALL);
            log << "  SendForceFeedbackCommand(STOPALL):    " << FormatHr(hrS) << "\n";
            HRESULT hrA = dev->SendForceFeedbackCommand(DISFFC_SETACTUATORSOFF);
            log << "  SendForceFeedbackCommand(ACTUATORSOFF):" << FormatHr(hrA) << "\n";
            HRESULT hrG2 = SetDwordProp(dev, DIPROP_FFGAIN, 0);
            log << "  SetProperty(FFGAIN = 0, acquired):    " << FormatHr(hrG2) << "\n";
            ok = SUCCEEDED(hrA) || SUCCEEDED(hrG2);
        }
        log << "  Unacquire():                          " << FormatHr(dev->Unacquire()) << "\n";
    }

    dev->Release();
    return ok;
}

void ReleaseHeldLock(bool quiet = false) {
    if (!gApp.heldDev) return;
    HRESULT hrU = gApp.heldDev->Unacquire();
    gApp.heldDev->Release();
    gApp.heldDev = nullptr;
    if (!quiet) {
        std::ostringstream oss;
        oss << "Released background FFB lock on \"" << gApp.heldDevName
            << "\" \x97 Unacquire: " << FormatHr(hrU);
        AppendLog(oss.str());
    }
    gApp.heldDevName.clear();
    gApp.ffbCurrentlyKilled = false;
    SetStatus(gApp.devices.empty() ? StatusState::NoWheel : StatusState::Ready);
}

const DeviceInfo* CurrentDevice() {
    if (gApp.selectedIdx >= 0 && gApp.selectedIdx < static_cast<int>(gApp.devices.size())) {
        return &gApp.devices[static_cast<size_t>(gApp.selectedIdx)];
    }
    return nullptr;
}

void RefreshDeviceList(bool logResult) {
    gApp.devices = EnumerateThrustmasterWheels(gApp.di);
    SendMessageA(gApp.comboDevice, CB_RESETCONTENT, 0, 0);

    if (gApp.devices.empty()) {
        gApp.selectedIdx = -1;
        SendMessageA(gApp.comboDevice, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>("No Thrustmaster wheel (VID 0x044F) detected \x97 connect & click Rescan"));
        SendMessageA(gApp.comboDevice, CB_SETCURSEL, 0, 0);
        if (!gApp.heldDev) SetStatus(StatusState::NoWheel);
        if (logResult) {
            AppendLog("Rescan complete: 0 Thrustmaster wheels (VID 0x044F) found. Non-Thrustmaster controllers are ignored.");
        }
    } else {
        int bestIdx = 0;
        for (size_t i = 0; i < gApp.devices.size(); ++i) {
            const auto& d = gApp.devices[i];
            const auto* spec = LookupKnownPid(d.pid);
            std::ostringstream label;
            label << d.inst.tszProductName << "  [044F:" << Hex16(d.pid) << "]";
            label << ((spec && spec->rawHid0x60Supported) ? "  \x95  Raw HID + DI" : "  \x95  DirectInput");
            SendMessageA(gApp.comboDevice, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(label.str().c_str()));
            if (d.pid == 0xB696) bestIdx = static_cast<int>(i);
            else if (d.hasFfb && !gApp.devices[static_cast<size_t>(bestIdx)].hasFfb) bestIdx = static_cast<int>(i);
        }
        gApp.selectedIdx = bestIdx;
        SendMessageA(gApp.comboDevice, CB_SETCURSEL, static_cast<WPARAM>(bestIdx), 0);
        if (!gApp.heldDev && gApp.status == StatusState::NoWheel) SetStatus(StatusState::Ready);

        if (logResult) {
            std::ostringstream oss;
            oss << "Rescan complete: found " << gApp.devices.size()
                << " Thrustmaster device(s) (VID 0x044F). Selected: "
                << gApp.devices[static_cast<size_t>(bestIdx)].inst.tszProductName
                << " [044F:" << Hex16(gApp.devices[static_cast<size_t>(bestIdx)].pid) << "]";
            AppendLog(oss.str());
        }
    }
    InvalidateRect(gApp.hwnd, nullptr, FALSE);
}

bool ActionRawHidApply(int gainPct, int autocenterPct, const char* headerTitle, bool fromWatcher = false) {
    std::ostringstream log;
    log << "--- " << headerTitle << " (Gain=" << gainPct << "%, Auto-Center=" << autocenterPct << "%) ---\n";
    if (gainPct == 0 && autocenterPct > 0) log << kAutocenterGainHint << "\n";

    const DeviceInfo* sel = CurrentDevice();
    uint16_t filterPid = 0;
    if (sel) {
        const auto* spec = LookupKnownPid(sel->pid);
        if (!spec || !spec->rawHid0x60Supported) {
            log << "Selected wheel [044F:" << Hex16(sel->pid) << "] ("
                << (spec ? spec->modelName : sel->inst.tszProductName)
                << ") is NOT in the verified Kimplul/hid-tmff2 0x60 raw HID table.\n"
                << "Skipping raw HID send for safety. Use DirectInput One-Shot or Hold FFB Off instead.";
            AppendLog(log.str());
            return false;
        }
        filterPid = sel->pid;
        log << "Target: " << spec->modelName << " [044F:" << Hex16(sel->pid)
            << "], Report 0x60 (" << spec->rawHidReportBytes << " bytes)\n";
    } else {
        log << "No DirectInput wheel selected \x97 scanning VID 0x044F HID interfaces for verified hid-tmff2 PIDs...\n";
    }

    bool ok = SendRawHidLevels(filterPid, gainPct, autocenterPct, true, log);
    if (ok) {
        log << "  ==> SUCCESS: Raw HID commands accepted!";
        gApp.ffbCurrentlyKilled = (gainPct == 0 && autocenterPct == 0);
        if (!gApp.heldDev) {
            if (fromWatcher) SetStatus(StatusState::GameWatchActive);
            else SetStatus((gainPct == 0 && autocenterPct == 0) ? StatusState::FfbOff : StatusState::CustomFfb);
        }
    }
    AppendLog(log.str());
    return ok;
}

bool ActionDirectInputOneShot(bool fromWatcher = false) {
    const DeviceInfo* sel = CurrentDevice();
    if (!sel) {
        AppendLog("No Thrustmaster wheel selected. Connect your wheel and click Rescan.");
        return false;
    }
    if (gApp.heldDev) ReleaseHeldLock();

    std::ostringstream log;
    log << "--- KILL FFB: DIRECTINPUT ONE-SHOT (" << sel->inst.tszProductName << ") ---\n";
    bool ok = DirectInputOneShot(gApp.di, gApp.hwnd, *sel, false, log);
    if (ok) {
        log << "  ==> One-shot DirectInput FFB Off complete (wheel released for games).";
        gApp.ffbCurrentlyKilled = true;
        SetStatus(fromWatcher ? StatusState::GameWatchActive : StatusState::FfbOff);
    } else {
        log << "  [!] Close any game or Thrustmaster Control Panel holding exclusive access and retry.";
    }
    AppendLog(log.str());
    return ok;
}

void ActionToggleHoldLock() {
    if (gApp.heldDev) {
        ReleaseHeldLock();
        return;
    }
    const DeviceInfo* sel = CurrentDevice();
    if (!sel) {
        AppendLog("No Thrustmaster wheel selected. Connect your wheel and click Rescan.");
        return;
    }

    std::ostringstream log;
    log << "--- HOLD FFB OFF (BACKGROUND EXCLUSIVE LOCK): " << sel->inst.tszProductName << " ---\n";

    IDirectInputDevice8A* dev = nullptr;
    HRESULT hr = gApp.di->CreateDevice(sel->inst.guidInstance, &dev, nullptr);
    log << "  CreateDevice:                         " << FormatHr(hr) << "\n";
    if (FAILED(hr) || !dev) { AppendLog(log.str()); return; }

    dev->SetDataFormat(&c_dfDIJoystick2);
    hr = dev->SetCooperativeLevel(gApp.hwnd, DISCL_EXCLUSIVE | DISCL_BACKGROUND);
    log << "  SetCooperativeLevel(EXCLUSIVE|BG):    " << FormatHr(hr) << "\n";
    if (FAILED(hr)) {
        log << "  [!] Exclusive lock failed. Close any running game or Thrustmaster Control Panel.";
        dev->Release();
        AppendLog(log.str());
        return;
    }

    log << "  SetProperty(AUTOCENTER = OFF):        "
        << FormatHr(SetDwordProp(dev, DIPROP_AUTOCENTER, DIPROPAUTOCENTER_OFF)) << "\n";
    log << "  SetProperty(FFGAIN = 0):              "
        << FormatHr(SetDwordProp(dev, DIPROP_FFGAIN, 0)) << "\n";

    hr = dev->Acquire();
    log << "  Acquire():                            " << FormatHr(hr) << "\n";
    if (FAILED(hr)) { dev->Release(); AppendLog(log.str()); return; }

    log << "  SendForceFeedbackCommand(STOPALL):    "
        << FormatHr(dev->SendForceFeedbackCommand(DISFFC_STOPALL)) << "\n";
    log << "  SendForceFeedbackCommand(ACTUATORSOFF):"
        << FormatHr(dev->SendForceFeedbackCommand(DISFFC_SETACTUATORSOFF)) << "\n";
    log << "  SetProperty(FFGAIN = 0, acquired):    "
        << FormatHr(SetDwordProp(dev, DIPROP_FFGAIN, 0)) << "\n";

    gApp.heldDev = dev;
    gApp.heldDevName = sel->inst.tszProductName;
    gApp.ffbCurrentlyKilled = true;
    log << "  ==> LOCK ACTIVE: Holding wheel in background with actuators OFF. Click again to release.";
    SetStatus(StatusState::LockActive);
    AppendLog(log.str());
}

void ActionRestoreNormalFfb(const char* reason = nullptr) {
    if (gApp.heldDev) ReleaseHeldLock();

    std::ostringstream log;
    log << "--- RESTORE NORMAL FFB" << (reason ? std::string(" (") + reason + ")" : "") << " ---\n";

    const DeviceInfo* sel = CurrentDevice();
    uint16_t filterPid = sel ? sel->pid : 0;
    const auto* spec = sel ? LookupKnownPid(sel->pid) : nullptr;
    if (!sel || (spec && spec->rawHid0x60Supported)) {
        log << "[Raw HID 0x60] Restoring Gain=100% and disabling custom autocenter override...\n";
        SendRawHidLevels(filterPid, 100, 0, false, log);
    }

    if (sel && gApp.di) {
        log << "[DirectInput] Resetting " << sel->inst.tszProductName << "...\n";
        DirectInputOneShot(gApp.di, gApp.hwnd, *sel, true, log);
    } else if (!sel) {
        log << "No DirectInput Thrustmaster wheel selected for DirectInput reset.\n";
    }

    gApp.ffbCurrentlyKilled = false;
    SetStatus(gApp.devices.empty() ? StatusState::NoWheel : StatusState::Ready);
    log << "  ==> Normal FFB restored.";
    AppendLog(log.str());
}

void ActionSmartKillOrCustom(bool useCustom, const char* triggerLabel, bool fromWatcher = false) {
    int gain = useCustom ? gApp.cfg.customGain : 0;
    int ac = useCustom ? gApp.cfg.customAutocenter : 0;
    const DeviceInfo* sel = CurrentDevice();
    const auto* spec = sel ? LookupKnownPid(sel->pid) : nullptr;
    if (!sel || (spec && spec->rawHid0x60Supported)) {
        if (ActionRawHidApply(gain, ac, triggerLabel, fromWatcher)) return;
    }
    if (sel) {
        ActionDirectInputOneShot(fromWatcher);
    }
}

void ActionToggleFfbShortcut(const char* source) {
    if (gApp.ffbCurrentlyKilled || gApp.heldDev != nullptr) {
        ActionRestoreNormalFfb(source);
    } else {
        std::string title = std::string(source) + ": KILL FFB 0%";
        ActionSmartKillOrCustom(false, title.c_str(), false);
    }
}


// -----------------------------------------------------------------------------
// Issue reporting helpers: runtime state, active game, failure extraction
std::string CurrentHotkeyText();
// -----------------------------------------------------------------------------

std::string WindowsVersionString() {
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    auto fn = nt ? reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(nt, "RtlGetVersion"))) : nullptr;
    if (!fn || fn(&vi) != 0) return "Windows (version unknown)";
    std::string name = "Windows";
    if (vi.dwMajorVersion == 10 && vi.dwMinorVersion == 0) name = vi.dwBuildNumber >= 22000 ? "Windows 11" : "Windows 10";
    else if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 3) name = "Windows 8.1";
    else if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 2) name = "Windows 8";
    else if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 1) name = "Windows 7";
    std::ostringstream oss;
    oss << name << " (" << vi.dwMajorVersion << "." << vi.dwMinorVersion << " build " << vi.dwBuildNumber << ")";
    return oss.str();
}

const char* PresetModeName(int mode) {
    return mode == 1 ? "DirectInput" : "Raw HID";
}

struct ActiveGameInfo {
    int presetIdx = -1;
    std::string unconfiguredName;
    std::string unconfiguredExe;
};

// Live snapshot of running processes (taken when diagnostics/report runs).
ActiveGameInfo DetectActiveGame() {
    ActiveGameInfo info;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return info;
    std::vector<std::string> running;
    PROCESSENTRY32 pe{};
    pe.dwSize = sizeof(pe);
    if (Process32First(snap, &pe)) {
        do { running.push_back(ToLowerAscii(pe.szExeFile)); } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);

    for (size_t i = 0; i < gApp.cfg.presets.size() && info.presetIdx < 0; ++i) {
        std::string target = ToLowerAscii(gApp.cfg.presets[i].exe);
        for (const auto& r : running) {
            if (r == target) { info.presetIdx = static_cast<int>(i); break; }
        }
    }
    for (const auto& r : running) {
        bool configured = false;
        for (const auto& gp : gApp.cfg.presets) {
            if (ToLowerAscii(gp.exe) == r) { configured = true; break; }
        }
        if (configured) continue;
        for (const auto& c : tmscanner::kDrivingGameCatalog) {
            if (r == c.exeLower) {
                info.unconfiguredName = c.displayName;
                info.unconfiguredExe = r;
                return info;
            }
        }
    }
    return info;
}

std::string BuildActiveGameSection() {
    ActiveGameInfo info = DetectActiveGame();
    std::ostringstream oss;
    oss << "Active Game & Preset:\r\n";
    if (info.presetIdx >= 0) {
        const auto& gp = gApp.cfg.presets[static_cast<size_t>(info.presetIdx)];
        oss << "  Active Game: " << gp.name << " (" << gp.exe << ") \x97 Preset: FFB " << gp.gainPct
            << "%, AC " << gp.autocenterPct << "%, Mode " << PresetModeName(gp.mode) << "\r\n";
    } else {
        oss << "  Active Game: None detected running\r\n";
    }
    if (!info.unconfiguredExe.empty()) {
        oss << "  Detected unconfigured driving game: " << info.unconfiguredName << " (" << info.unconfiguredExe << ")\r\n";
    }
    if (gApp.watchedGameRunning && !gApp.activeGameName.empty()) {
        oss << "  Watcher last applied preset for: " << gApp.activeGameName << "\r\n";
    }
    oss << "Configured Game Profiles (" << gApp.cfg.presets.size() << "):\r\n";
    for (const auto& gp : gApp.cfg.presets) {
        oss << "  - " << gp.name << " (" << gp.exe << "): FFB " << gp.gainPct << "%, AC " << gp.autocenterPct
            << "%, Mode " << PresetModeName(gp.mode) << "\r\n";
    }
    return oss.str();
}

std::string BuildRuntimeStateSection() {
    const DeviceInfo* sel = CurrentDevice();
    std::ostringstream oss;
    oss << "App & Wheel Runtime State:\r\n";
    oss << "  App version: " << kAppVersion << "\r\n";
    oss << "  Windows: " << WindowsVersionString() << "\r\n";
    oss << "  Selected wheel: " << (sel ? (std::string(sel->inst.tszProductName) + " (044F:" + Hex16(sel->pid) + ")") : std::string("none")) << "\r\n";
    oss << "  Main-window sliders: FFB Gain " << gApp.cfg.customGain << "%, Auto-Center " << gApp.cfg.customAutocenter << "%\r\n";
    oss << "  Background Hold active: " << (gApp.heldDev != nullptr ? "Yes" : "No")
        << (gApp.heldDev ? (" (" + gApp.heldDevName + ")") : std::string()) << "\r\n";
    oss << "  FFB Killed state: " << (gApp.ffbCurrentlyKilled ? "Yes (0%)" : "No") << "\r\n";
    oss << "  Game Watcher: " << (gApp.cfg.watcherEnabled ? "Enabled" : "Disabled")
        << ", Auto-restore on exit: " << (gApp.cfg.watcherAutoRestore ? "Yes" : "No") << "\r\n";
    oss << "  Hotkeys: " << (gApp.cfg.hotkeyEnabled ? "Enabled" : "Disabled") << "\r\n";
    for (int i = 0; i < HK_COUNT; ++i) {
        oss << "    " << kHkActionName[i] << ": " << ActionHotkeyText(i)
            << (gApp.cfg.hotkeyEnabled && gApp.cfg.hkVk[i] != 0 && !gApp.hkRegistered[i] ? " (NOT registered)" : "") << "\r\n";
    }
    oss << "  Custom FFB target: Gain " << gApp.cfg.customTargetGain << "%, Auto-Center " << gApp.cfg.customTargetAc << "%\r\n";
    oss << "  Auto-apply on start / USB plug-in: " << (gApp.cfg.autoApplyOnConnect ? "Enabled" : "Disabled") << "\r\n";
    return oss.str();
}

std::vector<std::string> SplitLogLines(const std::string& logText) {
    std::vector<std::string> lines;
    std::istringstream iss(logText);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    while (!lines.empty() && TrimAscii(lines.back()).empty()) lines.pop_back();
    return lines;
}

bool IsFailureLogLine(const std::string& line) {
    std::string l = ToLowerAscii(line);
    return l.find("[fail]") != std::string::npos || l.find("[!]") != std::string::npos ||
           l.find("failed") != std::string::npos || l.find("failure") != std::string::npos ||
           l.find("error") != std::string::npos || l.find("0x8") != std::string::npos;
}

std::string ExtractFailureLines(const std::string& logText, size_t maxLines = 25) {
    std::vector<std::string> hits;
    for (const auto& line : SplitLogLines(logText)) {
        if (IsFailureLogLine(line)) hits.push_back(line);
    }
    std::ostringstream oss;
    if (hits.empty()) {
        oss << "(no failure or warning lines found in the telemetry log)";
        return oss.str();
    }
    size_t start = hits.size() > maxLines ? hits.size() - maxLines : 0;
    if (start > 0) oss << "... (" << start << " earlier failure line(s) omitted; full log in clipboard)\n";
    for (size_t i = start; i < hits.size(); ++i) oss << hits[i] << (i + 1 < hits.size() ? "\n" : "");
    return oss.str();
}

std::string RecentTelemetryLines(const std::string& logText, size_t count = 18) {
    auto lines = SplitLogLines(logText);
    if (lines.empty()) return "(telemetry log is empty)";
    size_t start = lines.size() > count ? lines.size() - count : 0;
    std::ostringstream oss;
    if (start > 0) oss << "... (" << start << " earlier line(s) omitted; full log in clipboard)\n";
    for (size_t i = start; i < lines.size(); ++i) oss << lines[i] << (i + 1 < lines.size() ? "\n" : "");
    return oss.str();
}

std::string StripCr(const std::string& s) {
    std::string out;
    for (char c : s) if (c != '\r') out.push_back(c);
    return out;
}

std::string BuildDiagnosticsText() {
    std::ostringstream diag;
    diag << "=== TM FFB ZERO " << kAppVersion << " DIAGNOSTICS (VID 0x044F ONLY) ===\r\n";
    diag << "Config file: " << gApp.configPath << "\r\n";
    diag << "\r\n" << BuildRuntimeStateSection();
    diag << "\r\n" << BuildActiveGameSection() << "\r\n";
    diag << "DirectInput Thrustmaster devices: " << gApp.devices.size() << "\r\n";

    for (size_t i = 0; i < gApp.devices.size(); ++i) {
        const auto& d = gApp.devices[i];
        const auto* spec = LookupKnownPid(d.pid);
        diag << "  [" << i << "] " << d.inst.tszProductName
             << " | VID:PID=044F:" << Hex16(d.pid)
             << " | Model=" << (spec ? spec->modelName : "Unknown Thrustmaster")
             << " | RawHID_0x60=" << ((spec && spec->rawHid0x60Supported) ? "VERIFIED" : "NO")
             << " | FFB=" << (d.hasFfb ? "YES" : "NO")
             << " | Axes=" << d.axes << " Btns=" << d.buttons << " POVs=" << d.povs << "\r\n";
    }

    const DeviceInfo* sel = CurrentDevice();
    if (sel && gApp.di) {
        diag << "\r\nSelected device DirectInput properties:\r\n";
        IDirectInputDevice8A* dev = nullptr;
        HRESULT hr = gApp.di->CreateDevice(sel->inst.guidInstance, &dev, nullptr);
        if (SUCCEEDED(hr) && dev) {
            DIDEVCAPS caps{};
            caps.dwSize = sizeof(caps);
            if (SUCCEEDED(dev->GetCapabilities(&caps))) {
                diag << "  DIDEVCAPS.dwFlags=0x" << std::uppercase << std::hex << caps.dwFlags
                     << " dwFFSamplePeriod=" << std::dec << caps.dwFFSamplePeriod
                     << " dwFFMinTimeResolution=" << caps.dwFFMinTimeResolution << "\r\n";
            }
            DWORD val = 0;
            HRESULT hrG = GetDwordProp(dev, DIPROP_FFGAIN, val);
            diag << "  DIPROP_FFGAIN:     " << FormatHr(hrG);
            if (SUCCEEDED(hrG)) diag << " -> " << val;
            diag << "\r\n";

            HRESULT hrA = GetDwordProp(dev, DIPROP_AUTOCENTER, val);
            diag << "  DIPROP_AUTOCENTER: " << FormatHr(hrA);
            if (SUCCEEDED(hrA)) diag << " -> " << val;
            diag << "\r\n";
            dev->Release();
        } else {
            diag << "  CreateDevice failed: " << FormatHr(hr) << "\r\n";
        }
    }

    auto hids = EnumerateThrustmasterHid();
    diag << "\r\nThrustmaster HID interfaces (VID 0x044F): " << hids.size() << "\r\n";
    for (size_t i = 0; i < hids.size(); ++i) {
        const auto& e = hids[i];
        diag << "  [" << i << "] 044F:" << Hex16(e.pid)
             << " ver=0x" << Hex16(e.version)
             << " prod=\"" << e.product << "\"";
        if (e.hasCaps) {
            diag << " UsagePage=0x" << Hex16(e.usagePage)
                 << " Usage=0x" << Hex16(e.usage)
                 << " In=" << e.inputLen << " Out=" << e.outputLen << " Feat=" << e.featureLen;
        }
        diag << "\r\n      Path: " << e.path << "\r\n";
    }
    diag << "=== END DIAGNOSTICS ===";
    return diag.str();
}

void ActionCopyDiagnostics() {
    std::string out = BuildDiagnosticsText();
    bool copied = CopyTextToClipboard(gApp.hwnd, out);
    AppendLog(out + (copied ? "\n==> Diagnostics copied to clipboard!" : "\n[!] Could not open clipboard."));
}

std::string GetWindowTextString(HWND h) {
    if (!h) return {};
    int len = GetWindowTextLengthA(h);
    if (len <= 0) return {};
    std::string s(static_cast<size_t>(len) + 1, '\0');
    int got = GetWindowTextA(h, &s[0], len + 1);
    s.resize(static_cast<size_t>(got > 0 ? got : 0));
    return s;
}

std::string AnsiToUtf8(const std::string& ansi) {
    if (ansi.empty()) return {};
    int wn = MultiByteToWideChar(CP_ACP, 0, ansi.data(), static_cast<int>(ansi.size()), nullptr, 0);
    if (wn <= 0) return ansi;
    std::wstring w(static_cast<size_t>(wn), L'\0');
    MultiByteToWideChar(CP_ACP, 0, ansi.data(), static_cast<int>(ansi.size()), &w[0], wn);
    int un = WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, nullptr, 0, nullptr, nullptr);
    if (un <= 0) return ansi;
    std::string u(static_cast<size_t>(un), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, &u[0], un, nullptr, nullptr);
    return u;
}

std::string PercentEncode(const std::string& in) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(in.size() * 3);
    for (unsigned char c : in) {
        bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (unreserved) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

void ActionReportIssue() {
    constexpr size_t kMaxIssueUrlLength = 3000;
    const std::string diag = BuildDiagnosticsText();
    const std::string logText = GetWindowTextString(gApp.editLog);

    std::string wheel = "No Thrustmaster wheel detected";
    const DeviceInfo* sel = CurrentDevice();
    if (sel) {
        wheel = std::string(sel->inst.tszProductName) + " (044F:" + Hex16(sel->pid) + ")";
    }

    std::string full = diag;
    if (!logText.empty()) full += "\r\n\r\n=== TELEMETRY LOG ===\r\n" + logText;
    bool copied = CopyTextToClipboard(gApp.hwnd, full);

    ActiveGameInfo active = DetectActiveGame();
    std::string gameShort = "None detected running";
    if (active.presetIdx >= 0) {
        const auto& gp = gApp.cfg.presets[static_cast<size_t>(active.presetIdx)];
        gameShort = gp.name + " (" + gp.exe + ")";
    } else if (!active.unconfiguredExe.empty()) {
        gameShort = active.unconfiguredName + " (" + active.unconfiguredExe + ", unconfigured)";
    }

    const std::string title = std::string("TM FFB ZERO ") + kAppVersion + " issue: " + wheel +
                              (gameShort == "None detected running" ? std::string() : (" / " + gameShort));
    const std::string prefix = "https://github.com/1immortal/tm-ffb-zero/issues/new?title=" +
                               PercentEncode(AnsiToUtf8(title)) + "&body=";

    // Sections in priority order: header -> failures -> recent telemetry -> diagnostics.
    std::string header =
        std::string("**App version:** ") + kAppVersion + "\n"
        "**Windows:** " + WindowsVersionString() + "\n"
        "**Wheel:** " + wheel + "\n"
        "**Active game:** " + gameShort + "\n\n"
        "### What happened?\n\n"
        "_Describe the problem here (what you clicked, what you expected, what the wheel did)._\n\n" +
        StripCr(BuildActiveGameSection()) + "\n" +
        StripCr(BuildRuntimeStateSection());
    std::string failures = ExtractFailureLines(logText);
    std::string recent = RecentTelemetryLines(logText, 18);
    std::string details = StripCr(diag);
    const std::string fence(3, static_cast<char>(96));
    const std::string outro = "\n\n---\n_UNOFFICIAL community tool, not affiliated with Thrustmaster._\n";
    const std::string truncNote =
        "\n_[Truncated: the full diagnostics, game profiles and telemetry log were copied to your clipboard"
        " \x97 paste them here (Ctrl+V).]_";

    auto buildBody = [&]() {
        std::string b = header + "\n### Failure / Error Log\n\n" + fence + "text\n" + failures + "\n" + fence + "\n";
        if (!recent.empty()) b += "\n### Recent Telemetry (last lines)\n\n" + fence + "text\n" + recent + "\n" + fence + "\n";
        if (!details.empty()) b += "\n### Diagnostics\n\n" + fence + "text\n" + details + "\n" + fence + "\n";
        return b;
    };
    auto urlFor = [&](const std::string& body, bool truncated) {
        return prefix + PercentEncode(body + (truncated ? truncNote : std::string()) + outro);
    };

    std::string url = urlFor(buildBody(), false);
    bool truncated = false;
    auto shrinkBottom = [&](std::string& section) {
        while (url.size() > kMaxIssueUrlLength && !section.empty()) {
            truncated = true;
            size_t keep = section.size() > 60 ? section.size() - 60 : 0;
            // Prefer cutting at a line boundary.
            size_t nl = section.rfind('\n', keep);
            if (nl != std::string::npos && nl > 0) keep = nl;
            while (keep > 0 && (static_cast<unsigned char>(section[keep]) & 0xC0) == 0x80) --keep;
            section.resize(keep);
            url = urlFor(buildBody(), true);
        }
    };
    // Drop from the bottom first: diagnostics, then recent telemetry, then failures, then header.
    shrinkBottom(details);
    shrinkBottom(recent);
    shrinkBottom(failures);
    shrinkBottom(header);

    std::ostringstream log;
    log << "--- REPORT ISSUE ---\n"
        << "  Wheel: " << wheel << "\n"
        << "  Active game: " << gameShort << "\n"
        << "  Full diagnostics + game profiles" << (logText.empty() ? "" : " + telemetry log")
        << (copied ? " copied to clipboard." : ": [!] could not open clipboard.") << "\n"
        << "  Issue URL length: " << url.size() << " chars"
        << (truncated ? " (truncated from the bottom in URL; full text in clipboard)" : "") << "\n";

    HINSTANCE res = ShellExecuteA(gApp.hwnd, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    INT_PTR code = reinterpret_cast<INT_PTR>(res);
    if (code > 32) {
        log << "  ==> Opened pre-filled GitHub issue page in your default browser.";
    } else {
        log << "  [FAIL] ShellExecuteA returned " << code
            << ". Open https://github.com/1immortal/tm-ffb-zero/issues/new manually and paste from clipboard.";
    }
    AppendLog(log.str());
}

// -----------------------------------------------------------------------------
// System Tray & Global Hotkey
// -----------------------------------------------------------------------------

std::string CurrentHotkeyText();

void AddTrayIcon(HWND hwnd) {
    if (gApp.trayAdded) return;
    NOTIFYICONDATAA nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = LoadIconA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(kAppIconId));
    std::string tip = std::string("TM FFB ZERO ") + kAppVersion + " (Unofficial)";
    if (gApp.cfg.hotkeyEnabled) tip += " - right-click for FFB hotkeys";
    std::snprintf(nid.szTip, sizeof(nid.szTip), "%s", tip.c_str());
    gApp.trayAdded = Shell_NotifyIconA(NIM_ADD, &nid) != FALSE;
}

void RemoveTrayIcon(HWND hwnd) {
    if (!gApp.trayAdded) return;
    NOTIFYICONDATAA nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayIconId;
    Shell_NotifyIconA(NIM_DELETE, &nid);
    gApp.trayAdded = false;
}

void ShowFromTray(HWND hwnd) {
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

void HideToTray(HWND hwnd) {
    AddTrayIcon(hwnd);
    ShowWindow(hwnd, SW_HIDE);
}


std::string HotkeyKeyName(UINT vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, static_cast<char>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    switch (vk) {
        case VK_SPACE: return "Space";
        case VK_RETURN: return "Enter";
        case VK_TAB: return "Tab";
        case VK_BACK: return "Backspace";
        case VK_INSERT: return "Insert";
        case VK_DELETE: return "Delete";
        case VK_HOME: return "Home";
        case VK_END: return "End";
        case VK_PRIOR: return "Page Up";
        case VK_NEXT: return "Page Down";
        case VK_LEFT: return "Left";
        case VK_RIGHT: return "Right";
        case VK_UP: return "Up";
        case VK_DOWN: return "Down";
        case VK_MULTIPLY: return "Num *";
        case VK_ADD: return "Num +";
        case VK_SUBTRACT: return "Num -";
        case VK_DIVIDE: return "Num /";
        case VK_DECIMAL: return "Num .";
        case VK_OEM_3: return "`";
        case VK_OEM_MINUS: return "-";
        case VK_OEM_PLUS: return "=";
        case VK_OEM_4: return "[";
        case VK_OEM_6: return "]";
        case VK_OEM_5: return "\\";
        case VK_OEM_1: return ";";
        case VK_OEM_7: return "'";
        case VK_OEM_COMMA: return ",";
        case VK_OEM_PERIOD: return ".";
        case VK_OEM_2: return "/";
        default: break;
    }
    UINT sc = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    char name[64]{};
    if (sc && GetKeyNameTextA(static_cast<LONG>(sc << 16), name, sizeof(name)) > 0) return name;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "VK 0x%02X", static_cast<unsigned>(vk));
    return buf;
}

std::string FormatHotkey(UINT mods, UINT vk) {
    std::string s;
    if (mods & MOD_CONTROL) s += "Ctrl+";
    if (mods & MOD_ALT) s += "Alt+";
    if (mods & MOD_SHIFT) s += "Shift+";
    if (mods & MOD_WIN) s += "Win+";
    s += HotkeyKeyName(vk);
    return s;
}

std::string CurrentHotkeyText() {
    return FormatHotkey(gApp.cfg.hotkeyMods, gApp.cfg.hotkeyVk);
}

// AUTOMATION & STARTUP row 2: [Hotkey] [key chip] [CHANGE...]  ... gap ... [Auto-apply...]
// Column 2 starts at innerX + kAutoCol2Offset. The chip shrinks (text ellipsized) if a long
// hotkey would push CHANGE... closer than kAutoClusterGap to column 2.
constexpr int kAutoCol2Offset = 292;
constexpr int kAutoClusterGap = 20;
constexpr int kChangeBtnW = 86;
constexpr int kHotkeysBtnW = 100;

int HotkeyChipWidthFor(const std::string& text) {
    HWND ref = gApp.hwnd;
    HDC hdc = GetDC(ref);
    HGDIOBJ old = SelectObject(hdc, gApp.fontUiBold);
    SIZE sz{};
    GetTextExtentPoint32A(hdc, text.c_str(), static_cast<int>(text.size()), &sz);
    SelectObject(hdc, old);
    ReleaseDC(ref, hdc);
    return sz.cx + S(18);
}

void LayoutHotkeyCluster() {
    if (!gApp.btnHotkeySet || !gApp.hwnd) return;
    // v2.4.0: fixed position right after the "Hotkeys" checkbox; summary text follows the button.
    SetWindowPos(gApp.btnHotkeySet, nullptr, S(16) + S(14) + S(92), S(526), S(kHotkeysBtnW), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(gApp.hwnd, nullptr, FALSE);
    return;

    int innerX = S(16) + S(14);
    int chipX = innerX + S(76);
    int col2X = innerX + S(kAutoCol2Offset);
    int maxChangeRight = col2X - S(kAutoClusterGap);
    int chipW = HotkeyChipWidthFor(CurrentHotkeyText());
    int maxChipW = maxChangeRight - S(kChangeBtnW) - S(8) - chipX;
    if (chipW > maxChipW) chipW = std::max(maxChipW, S(30));
    gApp.hotkeyChipW = chipW;
    int changeX = chipX + chipW + S(8);
    SetWindowPos(gApp.btnHotkeySet, nullptr, changeX, S(526), S(kChangeBtnW), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(gApp.hwnd, nullptr, FALSE);
}

void UpdateHotkeyCheckboxLabel() {
    if (!gApp.chkHotkey) return;
    std::string t = "Hotkeys";
    SetWindowTextA(gApp.chkHotkey, t.c_str());
    if (gApp.hwnd) InvalidateRect(gApp.hwnd, nullptr, FALSE);
    LayoutHotkeyCluster();
    InvalidateRect(gApp.chkHotkey, nullptr, FALSE);
}


void ShowHotkeyBalloon(const std::string& title, const std::string& text) {
    bool addedHere = false;
    if (!gApp.trayAdded) {
        AddTrayIcon(gApp.hwnd);
        addedHere = gApp.trayAdded;
    }
    if (!gApp.trayAdded) return;
    NOTIFYICONDATAA nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = gApp.hwnd;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_INFO;
    std::snprintf(nid.szInfoTitle, sizeof(nid.szInfoTitle), "%s", title.c_str());
    std::snprintf(nid.szInfo, sizeof(nid.szInfo), "%s", text.c_str());
    nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconA(NIM_MODIFY, &nid);
    if (addedHere) {
        // Keep the icon only while minimized; remove the temporary one shortly after.
        SetTimer(gApp.hwnd, IDT_HK_BALLOON_CLEANUP, 6000, nullptr);
    }
}

void SetPctEditText(HWND edit, int v);

void SyncMainSlidersTo(int gain, int ac) {
    gApp.updatingControls = true;
    gApp.cfg.customGain = std::clamp(gain, 0, 100);
    gApp.cfg.customAutocenter = std::clamp(ac, 0, 100);
    if (gApp.sliderGain) { SendMessageA(gApp.sliderGain, TBM_SETPOS, TRUE, gApp.cfg.customGain); InvalidateRect(gApp.sliderGain, nullptr, FALSE); }
    if (gApp.sliderAutocenter) { SendMessageA(gApp.sliderAutocenter, TBM_SETPOS, TRUE, gApp.cfg.customAutocenter); InvalidateRect(gApp.sliderAutocenter, nullptr, FALSE); }
    SetPctEditText(gApp.editGainPct, gApp.cfg.customGain);
    SetPctEditText(gApp.editAcPct, gApp.cfg.customAutocenter);
    gApp.updatingControls = false;
}

// Runs one of the three hotkey actions (also used by the tray menu).
void RunHotkeyAction(int action, const char* source) {
    std::string src = source ? source : "HOTKEY";
    std::string msg;
    if (gApp.heldDev) ReleaseHeldLock(true);
    if (action == HK_ZERO) {
        SyncMainSlidersTo(0, 0);
        ActionRawHidApply(0, 0, (src + ": 0% FFB").c_str());
        msg = "0% FFB applied (Gain 0%, Auto-Center 0%).";
    } else if (action == HK_CUSTOM) {
        int g = gApp.cfg.customTargetGain;
        int a = gApp.cfg.customTargetAc;
        SyncMainSlidersTo(g, a);
        ActionRawHidApply(g, a, (src + ": CUSTOM FFB " + CustomTargetText()).c_str());
        msg = "Custom FFB applied (Gain " + std::to_string(g) + "%, Auto-Center " + std::to_string(a) + "%).";
    } else {
        ActionRestoreNormalFfb((src + ": ORIGINAL / DRIVER FFB").c_str());
        msg = "Original / Driver FFB restored (Gain 100%, Auto-Center override off).";
    }
    AppendLog("[Hotkey] " + src + " -> " + std::string(kHkActionName[action]) + ": " + msg);
    ShowHotkeyBalloon(std::string("TM FFB ZERO - ") + kHkActionName[action], msg);
    SaveConfig();
}

std::string HotkeySummaryText() {
    if (!gApp.cfg.hotkeyEnabled) return "Hotkeys off";
    int n = 0;
    for (int i = 0; i < HK_COUNT; ++i) if (gApp.cfg.hkVk[i] != 0 && gApp.hkRegistered[i]) ++n;
    if (n == 0) return "None active";
    return std::to_string(n) + " active";
}

std::string HotkeyTooltipText() {
    std::string t = "Global FFB hotkeys (work mid-game without alt-tabbing):\n";
    for (int i = 0; i < HK_COUNT; ++i) {
        t += "  " + std::string(kHkActionName[i]) + ": " + ActionHotkeyText(i);
        if (i == HK_CUSTOM) t += "  (target " + CustomTargetText() + ")";
        if (gApp.cfg.hkVk[i] != 0 && gApp.cfg.hotkeyEnabled && !gApp.hkRegistered[i]) t += "  [not registered]";
        t += "\n";
    }
    t += gApp.cfg.hotkeyEnabled ? "Hotkeys are enabled." : "Hotkeys are disabled (tick the Hotkeys checkbox).";
    t += "\nClick HOTKEYS... to change them or the Custom FFB target.";
    return t;
}

std::string gHotkeyTipStorage;

void RefreshHotkeyTooltip() {
    if (!gApp.tooltip || !gApp.btnHotkeySet) return;
    gHotkeyTipStorage = HotkeyTooltipText();
    TOOLINFOA ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = gApp.hwnd;
    ti.uId = reinterpret_cast<UINT_PTR>(gApp.btnHotkeySet);
    ti.lpszText = const_cast<char*>(gHotkeyTipStorage.c_str());
    SendMessageA(gApp.tooltip, TTM_UPDATETIPTEXTA, 0, reinterpret_cast<LPARAM>(&ti));
    ti.uId = reinterpret_cast<UINT_PTR>(gApp.chkHotkey);
    SendMessageA(gApp.tooltip, TTM_UPDATETIPTEXTA, 0, reinterpret_cast<LPARAM>(&ti));
}

void ApplyHotkeySetting(HWND hwnd, bool logChange) {
    for (int i = 0; i < HK_COUNT; ++i) {
        if (gApp.hkRegistered[i]) {
            UnregisterHotKey(hwnd, kHkIds[i]);
            gApp.hkRegistered[i] = false;
        }
    }
    if (gApp.hotkeyRegistered) {
        UnregisterHotKey(hwnd, kHotkeyToggleId);
        gApp.hotkeyRegistered = false;
    }
    if (gApp.cfg.hotkeyEnabled) {
        std::string ok, fail;
        for (int i = 0; i < HK_COUNT; ++i) {
            if (gApp.cfg.hkVk[i] == 0) continue;
            if (RegisterHotKey(hwnd, kHkIds[i], gApp.cfg.hkMods[i] | MOD_NOREPEAT, gApp.cfg.hkVk[i])) {
                gApp.hkRegistered[i] = true;
                ok += (ok.empty() ? "" : ", ") + std::string(kHkActionName[i]) + " = " + ActionHotkeyText(i);
            } else {
                fail += (fail.empty() ? "" : ", ") + std::string(kHkActionName[i]) + " = " + ActionHotkeyText(i);
            }
        }
        if (logChange) {
            if (!ok.empty()) AppendLog("Global hotkeys registered: " + ok + ".");
            if (!fail.empty()) AppendLog("[!] Could not register hotkey(s): " + fail + " (may be used by another app).");
            if (ok.empty() && fail.empty()) AppendLog("Global hotkeys enabled, but all three are cleared.");
        }
    } else if (logChange) {
        AppendLog("Global hotkeys disabled.");
    }
    if (gApp.chkHotkey) InvalidateRect(gApp.chkHotkey, nullptr, FALSE);
    if (gApp.hwnd) InvalidateRect(gApp.hwnd, nullptr, FALSE);
    RefreshHotkeyTooltip();
}

// -----------------------------------------------------------------------------
// Editable percentage text boxes synced with sliders (two-way)
// -----------------------------------------------------------------------------

void SetPctEditText(HWND edit, int v) {
    if (!edit) return;
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%d", std::clamp(v, 0, 100));
    SetWindowTextA(edit, buf);
}

// Returns false if the text is empty / not a number.
bool ReadPctEditText(HWND edit, int& out) {
    char buf[16]{};
    GetWindowTextA(edit, buf, sizeof(buf));
    std::string t = TrimAscii(buf);
    if (t.empty()) return false;
    for (char c : t) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    out = std::atoi(t.c_str());
    return true;
}

HWND CreatePctEdit(HWND parent, int id, int x, int y, int w, int h, int initial) {
    HWND e = CreateWindowExA(
        0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_CENTER | ES_MULTILINE | ES_AUTOHSCROLL,
        x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleA(nullptr), nullptr);
    SendMessageA(e, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontUiBold), TRUE);
    SendMessageA(e, EM_LIMITTEXT, 3, 0);
    SetPctEditText(e, initial);
    return e;
}

// -----------------------------------------------------------------------------
// GitHub Update Checker & Self-Updater (WinHTTP, built-in Windows DLL only)
// -----------------------------------------------------------------------------

long long NowEpochSec() {
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u{};
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return static_cast<long long>(u.QuadPart / 10000000ULL) - 11644473600LL;
}

std::string GetTempDirA() {
    char buf[MAX_PATH]{};
    DWORD n = GetTempPathA(MAX_PATH, buf);
    std::string t = (n > 0 && n < MAX_PATH) ? std::string(buf, n) : "C:\\Windows\\Temp\\";
    if (!t.empty() && t.back() != '\\') t += '\\';
    return t;
}

std::string CurrentExePath() {
    char buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH * 2);
    return (n > 0) ? std::string(buf, n) : std::string();
}

void FillRoundedRect(HDC hdc, const RECT& rc, int radius, COLORREF fill, COLORREF border, int borderW);

// -----------------------------------------------------------------------------
// Start with Windows (HKCU Run key, same value the NSIS installer writes)
// -----------------------------------------------------------------------------

constexpr const char* kRunKeyPath = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const char* kStartupApprovedPath =
    "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr const char* kRunValueName = "TM FFB ZERO";

bool ReadStartWithWindows() {
    HKEY key = nullptr;
    bool present = false;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        DWORD type = 0, size = 0;
        if (RegQueryValueExA(key, kRunValueName, nullptr, &type, nullptr, &size) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ) && size > 1) {
            present = true;
        }
        RegCloseKey(key);
    }
    if (!present) return false;
    // Task Manager's Startup tab disables an entry via StartupApproved (first byte odd = disabled).
    if (RegOpenKeyExA(HKEY_CURRENT_USER, kStartupApprovedPath, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        BYTE data[16]{};
        DWORD type = 0, size = sizeof(data);
        if (RegQueryValueExA(key, kRunValueName, nullptr, &type, data, &size) == ERROR_SUCCESS &&
            type == REG_BINARY && size >= 1 && (data[0] & 1)) {
            present = false;
        }
        RegCloseKey(key);
    }
    return present;
}

bool WriteStartWithWindows(bool enable) {
    if (enable) {
        HKEY key = nullptr;
        if (RegCreateKeyExA(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
            ERROR_SUCCESS) {
            return false;
        }
        std::string cmd = "\"" + CurrentExePath() + "\" --minimized";
        LONG r = RegSetValueExA(key, kRunValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                                static_cast<DWORD>(cmd.size() + 1));
        RegCloseKey(key);
        if (r != ERROR_SUCCESS) return false;
        // Clear a Task Manager "Disabled" flag so the entry really starts at login.
        if (RegOpenKeyExA(HKEY_CURRENT_USER, kStartupApprovedPath, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
            BYTE data[12] = {0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
            RegSetValueExA(key, kRunValueName, 0, REG_BINARY, data, sizeof(data));
            RegCloseKey(key);
        }
        return true;
    }
    HKEY key = nullptr;
    LONG r = RegOpenKeyExA(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key);
    if (r == ERROR_FILE_NOT_FOUND) return true;
    if (r != ERROR_SUCCESS) return false;
    r = RegDeleteValueA(key, kRunValueName);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) return false;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, kStartupApprovedPath, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        RegDeleteValueA(key, kRunValueName);
        RegCloseKey(key);
    }
    return true;
}

void SyncStartWithWindows(bool logChange) {
    bool now = ReadStartWithWindows();
    if (now != gApp.startWithWindows) {
        gApp.startWithWindows = now;
        if (gApp.chkStartWin) InvalidateRect(gApp.chkStartWin, nullptr, FALSE);
        if (logChange) {
            AppendLog(std::string("Start with Windows is now ") + (now ? "ON" : "OFF") +
                      " (changed outside the app, e.g. Setup or Task Manager).");
        }
    }
}

// -----------------------------------------------------------------------------
// v2.3.0 dark input frames, dark dropdowns, slim custom sliders
// -----------------------------------------------------------------------------

constexpr COLORREF kColInputBg = RGB(11, 13, 17);

// Strokes a 1px border on the parent strictly OUTSIDE a borderless child control.
// Never fills, so it can never cover the child's own content even without WS_CLIPCHILDREN.
void DrawChildFrame(HWND parent, HDC hdc, HWND child, int inflate) {
    if (!child || !IsWindowVisible(child)) return;
    RECT rc{};
    GetWindowRect(child, &rc);
    MapWindowPoints(nullptr, parent, reinterpret_cast<POINT*>(&rc), 2);
    InflateRect(&rc, S(inflate), S(inflate));
    HBRUSH br = CreateSolidBrush(GetFocus() == child ? kColRed : kColBtnBorder);
    FrameRect(hdc, &rc, br);
    DeleteObject(br);
}

LRESULT CALLBACK DarkEditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
        case WM_NCCALCSIZE:
            if (wp) {
                auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                InflateRect(&p->rgrc[0], -S(5), -S(5));
                return 0;
            }
            break;
        case WM_NCPAINT: {
            HDC hdc = GetWindowDC(hwnd);
            if (hdc) {
                RECT wr{};
                GetWindowRect(hwnd, &wr);
                // Save the screen origin BEFORE moving wr to window-relative coords.
                const int ox = wr.left;
                const int oy = wr.top;
                OffsetRect(&wr, -ox, -oy);
                // Window DC covers the client area too. On real Windows nothing clips
                // WM_NCPAINT to the non-client border, so exclude the client rect;
                // otherwise the frame fill erases the edit text on every frame redraw.
                RECT cr{};
                GetClientRect(hwnd, &cr);
                MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&cr), 2);
                OffsetRect(&cr, -ox, -oy); // now window-relative, e.g. (5, 5, w-5, h-5)
                int saved = SaveDC(hdc);
                ExcludeClipRect(hdc, cr.left, cr.top, cr.right, cr.bottom);
                bool pct = (GetWindowLongPtrA(hwnd, GWL_STYLE) & ES_CENTER) != 0;
                FillRoundedRect(hdc, wr, S(6), pct ? RGB(14, 17, 23) : kColInputBg,
                                GetFocus() == hwnd ? kColRed : kColBtnBorder, S(1));
                RestoreDC(hdc, saved);
                ReleaseDC(hwnd, hdc);
            }
            return 0;
        }
        case WM_SETFOCUS:
        case WM_KILLFOCUS: {
            LRESULT r = DefSubclassProc(hwnd, msg, wp, lp);
            // No SWP_FRAMECHANGED here: it can reset EM_SETRECT text formatting on real Windows.
            RedrawWindow(hwnd, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
            return r;
        }
        default: break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void MakeDarkEdit(HWND edit, bool verticalCenter) {
    if (!edit) return;
    SetWindowSubclass(edit, DarkEditSubclassProc, 7, 0);
    SetWindowPos(edit, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    if (verticalCenter) {
        RECT cr{};
        GetClientRect(edit, &cr);
        HDC hdc = GetDC(edit);
        HGDIOBJ old = SelectObject(hdc, reinterpret_cast<HFONT>(SendMessageA(edit, WM_GETFONT, 0, 0)));
        TEXTMETRICA tm{};
        GetTextMetricsA(hdc, &tm);
        SelectObject(hdc, old);
        ReleaseDC(edit, hdc);
        int th = tm.tmHeight;
        int top = std::max<int>(0, (cr.bottom - th) / 2);
        RECT fr{0, top, cr.right, top + th + S(1)};
        SendMessageA(edit, EM_SETRECT, 0, reinterpret_cast<LPARAM>(&fr));
    }
}

void DrawDarkCombo(HWND hwnd, HDC hdc) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    bool focused = (GetFocus() == hwnd) || (SendMessageA(hwnd, CB_GETDROPPEDSTATE, 0, 0) != 0);
    bool enabled = IsWindowEnabled(hwnd) != FALSE;
    FillRoundedRect(hdc, rc, S(6), kColInputBg, focused ? kColRed : kColBtnBorder, S(1));

    int arrowW = S(26);
    RECT textRc{rc.left + S(9), rc.top + S(1), rc.right - arrowW, rc.bottom - S(1)};
    char buf[256]{};
    int sel = static_cast<int>(SendMessageA(hwnd, CB_GETCURSEL, 0, 0));
    COLORREF col = kColTextPrimary;
    if (sel >= 0) {
        SendMessageA(hwnd, CB_GETLBTEXT, static_cast<WPARAM>(sel), reinterpret_cast<LPARAM>(buf));
    }
    if (hwnd == gApp.comboDevice && gApp.devices.empty()) col = kColAmber;
    if (!enabled) col = kColTextMuted;

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, col);
    HGDIOBJ old = SelectObject(hdc, gApp.fontUi);
    DrawTextA(hdc, buf, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    // Dark arrow zone + silver chevron
    int cx = rc.right - arrowW / 2 - S(1);
    int cy = (rc.top + rc.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, std::max(1, S(2)), kColTextSilver);
    HGDIOBJ op = SelectObject(hdc, pen);
    MoveToEx(hdc, cx - S(4), cy - S(2), nullptr);
    LineTo(hdc, cx, cy + S(2));
    LineTo(hdc, cx + S(5), cy - S(3));
    SelectObject(hdc, op);
    DeleteObject(pen);
    SelectObject(hdc, old);
}

LRESULT CALLBACK DarkComboSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            HGDIOBJ ob = SelectObject(mem, bmp);
            DrawDarkCombo(hwnd, mem);
            BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, ob);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP: {
            LRESULT r = DefSubclassProc(hwnd, msg, wp, lp);
            InvalidateRect(hwnd, nullptr, FALSE);
            return r;
        }
        default: break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// Slim dark trackbar. Wine does not reliably deliver NM_CUSTOMDRAW for trackbars,
// so the control is fully owner-painted in a subclass (works on Windows and Wine).
std::map<HWND, bool> gSliderDragging;

void PaintSlider(HWND tb, HDC hdc) {
    RECT rc{};
    GetClientRect(tb, &rc);
    FillRect(hdc, &rc, gApp.brushCard);
    RECT ch{};
    SendMessageA(tb, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&ch));
    RECT th{};
    SendMessageA(tb, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&th));
    int cy = (rc.top + rc.bottom) / 2;
    int t = std::max(2, S(4));
    int half = S(6);
    RECT track{ch.left + half, cy - t / 2, ch.right - half, cy - t / 2 + t};
    if (track.right <= track.left) return;
    FillRoundedRect(hdc, track, t, RGB(44, 51, 68), RGB(44, 51, 68), 1);
    int thumbCx = (th.left + th.right) / 2;
    thumbCx = std::clamp(thumbCx, static_cast<int>(track.left), static_cast<int>(track.right));
    if (thumbCx > track.left + 1) {
        RECT fill{track.left, track.top, thumbCx, track.bottom};
        FillRoundedRect(hdc, fill, t, kColRed, kColRed, 1);
    }
    int w = S(12);
    int h = S(18);
    RECT body{thumbCx - w / 2, cy - h / 2, thumbCx - w / 2 + w, cy - h / 2 + h};
    bool dragging = gSliderDragging[tb];
    bool focused = (GetFocus() == tb);
    FillRoundedRect(hdc, body, S(5), dragging ? RGB(255, 255, 255) : RGB(214, 222, 235),
                    focused ? kColRed : RGB(120, 132, 154), S(1));
}

void SliderSetFromX(HWND tb, int x) {
    RECT ch{};
    SendMessageA(tb, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&ch));
    int half = S(6);
    int left = ch.left + half;
    int right = ch.right - half;
    int mn = static_cast<int>(SendMessageA(tb, TBM_GETRANGEMIN, 0, 0));
    int mx = static_cast<int>(SendMessageA(tb, TBM_GETRANGEMAX, 0, 0));
    if (right <= left) return;
    int pos = mn + MulDiv(std::clamp(x, left, right) - left, mx - mn, right - left);
    SendMessageA(tb, TBM_SETPOS, TRUE, pos);
    SendMessageA(GetParent(tb), WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, pos), reinterpret_cast<LPARAM>(tb));
    InvalidateRect(tb, nullptr, FALSE);
}

LRESULT CALLBACK SliderSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, std::max<LONG>(1, rc.right), std::max<LONG>(1, rc.bottom));
            HGDIOBJ ob = SelectObject(mem, bmp);
            PaintSlider(hwnd, mem);
            BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, ob);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd);
            gSliderDragging[hwnd] = true;
            SetCapture(hwnd);
            SliderSetFromX(hwnd, static_cast<int>(static_cast<short>(LOWORD(lp))));
            return 0;
        case WM_MOUSEMOVE:
            if (gSliderDragging[hwnd]) SliderSetFromX(hwnd, static_cast<int>(static_cast<short>(LOWORD(lp))));
            return 0;
        case WM_LBUTTONUP:
            if (gSliderDragging[hwnd]) {
                gSliderDragging[hwnd] = false;
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_CAPTURECHANGED:
            gSliderDragging[hwnd] = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        case WM_KEYDOWN:
        case WM_KEYUP:
        case WM_MOUSEWHEEL:
        case WM_SETFOCUS:
        case WM_KILLFOCUS: {
            LRESULT r = DefSubclassProc(hwnd, msg, wp, lp);
            InvalidateRect(hwnd, nullptr, FALSE);
            return r;
        }
        default: break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}


DWORD WINAPI UpdateCheckThreadProc(LPVOID param) {
    bool manual = param != nullptr;
    auto* cr = new tmupdate::CheckResult(tmupdate::CheckLatestRelease());
    if (!gApp.hwnd || !PostMessageA(gApp.hwnd, WM_UPDATE_CHECK_DONE, manual ? 1 : 0, reinterpret_cast<LPARAM>(cr))) {
        delete cr;
    }
    return 0;
}

void StartUpdateCheck(bool manual) {
    if (gApp.updateCheckRunning || gApp.updateDownloadRunning) {
        if (manual) AppendLog("Update check or download already in progress, please wait...");
        return;
    }
    gApp.updateCheckRunning = true;
    if (manual) {
        AppendLog("Checking GitHub Releases (1immortal/tm-ffb-zero) for updates...");
        if (gApp.btnCheckUpdates) SetWindowTextA(gApp.btnCheckUpdates, "CHECKING...");
    }
    HANDLE h = CreateThread(nullptr, 0, UpdateCheckThreadProc, manual ? reinterpret_cast<LPVOID>(1) : nullptr, 0, nullptr);
    if (h) {
        CloseHandle(h);
    } else {
        gApp.updateCheckRunning = false;
        if (gApp.btnCheckUpdates) SetWindowTextA(gApp.btnCheckUpdates, "CHECK UPDATES");
    }
}

void MaybeAutoUpdateCheck(const char* why) {
    if (!gApp.cfg.autoCheckUpdates) return;
    long long now = NowEpochSec();
    if (gApp.cfg.lastUpdateCheckEpoch > 0 && now - gApp.cfg.lastUpdateCheckEpoch < kUpdateCheckIntervalSec) return;
    if (gApp.updateCheckRunning || gApp.updateDownloadRunning) return;
    AppendLog(std::string("Automatic daily update check (") + why + ")...");
    StartUpdateCheck(false);
}

void UpdateCheckButtonLabel() {
    if (!gApp.btnCheckUpdates) return;
    if (gApp.updateDownloadRunning) SetWindowTextA(gApp.btnCheckUpdates, "DOWNLOADING...");
    else if (gApp.updateAvailable) SetWindowTextA(gApp.btnCheckUpdates, ("UPDATE v" + gApp.latestVersion).c_str());
    else SetWindowTextA(gApp.btnCheckUpdates, "CHECK UPDATES");
    InvalidateRect(gApp.btnCheckUpdates, nullptr, FALSE);
}

void ShowTrayUpdateBalloon(const std::string& ver) {
    if (!gApp.trayAdded) return;
    NOTIFYICONDATAA nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = gApp.hwnd;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_INFO;
    std::string title = "TM FFB ZERO update available";
    std::string text = "Version v" + ver + " is available on GitHub. Open TM FFB ZERO and click UPDATE v" + ver + " to install it.";
    std::snprintf(nid.szInfoTitle, sizeof(nid.szInfoTitle), "%s", title.c_str());
    std::snprintf(nid.szInfo, sizeof(nid.szInfo), "%s", text.c_str());
    nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconA(NIM_MODIFY, &nid);
}

void OfferOpenReleasesPage(HWND owner, const std::string& msg) {
    std::string m = msg + "\n\nOpen the GitHub Releases page in your browser instead?";
    if (MessageBoxA(owner, m.c_str(), "TM FFB ZERO - Update", MB_YESNO | MB_ICONWARNING) == IDYES) {
        std::string url = gApp.latestHtmlUrl.empty() ? "https://github.com/1immortal/tm-ffb-zero/releases"
                                                     : gApp.latestHtmlUrl;
        ShellExecuteA(owner, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

bool VerifyDownloadedExe(const std::string& path, std::string& why) {
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { why = "downloaded file not found"; return false; }
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    char mz[2]{};
    DWORD rd = 0;
    ReadFile(h, mz, 2, &rd, nullptr);
    CloseHandle(h);
    if (rd != 2 || mz[0] != 'M' || mz[1] != 'Z') { why = "downloaded file is not a Windows executable (missing MZ header)"; return false; }
    if (sz.QuadPart < 100 * 1024) { why = "downloaded file is too small (" + std::to_string(sz.QuadPart) + " bytes)"; return false; }
    return true;
}

bool RunHiddenAndWait(const std::string& cmd, DWORD timeoutMs, DWORD& exitCode) {
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');
    if (!CreateProcessA(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    DWORD w = WaitForSingleObject(pi.hProcess, timeoutMs);
    exitCode = 1;
    if (w == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &exitCode);
    else TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return w == WAIT_OBJECT_0;
}

struct DownloadJob {
    std::string exeUrl;
    std::string zipUrl;
};

struct DownloadResult {
    bool ok = false;
    std::string newExePath;
    std::string error;
};

DWORD WINAPI UpdateDownloadThreadProc(LPVOID param) {
    auto* job = static_cast<DownloadJob*>(param);
    auto* res = new DownloadResult();
    std::string tmp = GetTempDirA();
    std::string target = tmp + "TM-FFB-Zero-update.exe";
    DeleteFileA(target.c_str());

    auto tryDirect = [&](const std::string& url) -> bool {
        if (url.empty()) return false;
        tmupdate::HttpResult hr = tmupdate::HttpGet(url, target);
        std::string why;
        if (hr.ok && VerifyDownloadedExe(target, why)) return true;
        if (!hr.ok) {
            res->error = hr.status ? ("download failed: HTTP " + std::to_string(hr.status))
                                   : ("download failed: WinHTTP error " + std::to_string(hr.winErr));
        } else {
            res->error = why;
        }
        DeleteFileA(target.c_str());
        return false;
    };

    bool got = tryDirect(job->exeUrl);
    if (!got && !job->zipUrl.empty()) {
        std::string zip = tmp + "TM-FFB-Zero-update.zip";
        std::string dir = tmp + "TM-FFB-Zero-update-extract";
        DeleteFileA(zip.c_str());
        tmupdate::HttpResult hr = tmupdate::HttpGet(job->zipUrl, zip);
        if (hr.ok) {
            DWORD code = 1;
            std::string tar = "tar.exe -xf \"" + zip + "\" -C \"" + dir + "\"";
            CreateDirectoryA(dir.c_str(), nullptr);
            bool extracted = RunHiddenAndWait(tar, 60000, code) && code == 0;
            std::string cand = dir + "\\TM-FFB-Zero.exe";
            std::string why;
            if (!extracted || !VerifyDownloadedExe(cand, why)) {
                std::string ps = "powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"Expand-Archive -LiteralPath '" +
                                 zip + "' -DestinationPath '" + dir + "' -Force\"";
                extracted = RunHiddenAndWait(ps, 120000, code) && code == 0;
            }
            if (extracted && VerifyDownloadedExe(cand, why)) {
                DeleteFileA(target.c_str());
                got = CopyFileA(cand.c_str(), target.c_str(), FALSE) != FALSE;
                if (!got) res->error = "could not copy extracted TM-FFB-Zero.exe: " + FormatWinErr(GetLastError());
            } else {
                res->error = "could not extract TM-FFB-Zero.exe from the release zip" + (why.empty() ? std::string() : (" (" + why + ")"));
            }
            DeleteFileA((dir + "\\TM-FFB-Zero.exe").c_str());
            DeleteFileA((dir + "\\README.md").c_str());
            RemoveDirectoryA(dir.c_str());
        } else {
            res->error = hr.status ? ("zip download failed: HTTP " + std::to_string(hr.status))
                                   : ("zip download failed: WinHTTP error " + std::to_string(hr.winErr));
        }
        DeleteFileA(zip.c_str());
    }
    if (got) {
        res->ok = true;
        res->newExePath = target;
    } else if (res->error.empty()) {
        res->error = "no downloadable TM-FFB-Zero.exe or win64 .zip asset found in the latest release";
    }
    delete job;
    if (!gApp.hwnd || !PostMessageA(gApp.hwnd, WM_UPDATE_DOWNLOAD_DONE, 0, reinterpret_cast<LPARAM>(res))) delete res;
    return 0;
}

bool WriteUpdaterScript(const std::string& newExe, const std::string& curExe, std::string& scriptPath, std::string& err) {
    scriptPath = GetTempDirA() + "tm-ffb-zero-apply-update.cmd";
    std::string body =
        "@echo off\r\n"
        "setlocal\r\n"
        "set \"SRC=" + newExe + "\"\r\n"
        "set \"DST=" + curExe + "\"\r\n"
        "set \"PID=" + std::to_string(GetCurrentProcessId()) + "\"\r\n"
        "set /a WAITED=0\r\n"
        ":waitloop\r\n"
        "tasklist /FI \"PID eq %PID%\" 2>NUL | find \"%PID%\" >NUL\r\n"
        "if errorlevel 1 goto replace\r\n"
        "set /a WAITED+=1\r\n"
        "if %WAITED% GEQ 60 goto replace\r\n"
        "ping -n 2 127.0.0.1 >NUL\r\n"
        "goto waitloop\r\n"
        ":replace\r\n"
        "set /a TRIES=0\r\n"
        ":moveloop\r\n"
        "move /y \"%SRC%\" \"%DST%\" >NUL 2>&1\r\n"
        "if not errorlevel 1 goto launch\r\n"
        "set /a TRIES+=1\r\n"
        "if %TRIES% GEQ 30 goto failed\r\n"
        "ping -n 2 127.0.0.1 >NUL\r\n"
        "goto moveloop\r\n"
        ":launch\r\n"
        "start \"\" \"%DST%\"\r\n"
        "goto done\r\n"
        ":failed\r\n"
        "start \"\" \"%DST%\"\r\n"
        ":done\r\n"
        "endlocal\r\n"
        "del \"%~f0\"\r\n";
    HANDLE h = CreateFileA(scriptPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = "cannot write updater script: " + FormatWinErr(GetLastError()); return false; }
    DWORD wr = 0;
    BOOL ok = WriteFile(h, body.data(), static_cast<DWORD>(body.size()), &wr, nullptr);
    CloseHandle(h);
    if (!ok || wr != body.size()) { err = "cannot write updater script"; return false; }
    return true;
}

// Checks whether the folder containing the running exe is writable by creating a
// temporary probe file there. (Opening the running exe itself with GENERIC_WRITE
// always fails with ERROR_SHARING_VIOLATION on Windows, even in a writable folder.)
bool CanWriteExeDirectory(const std::string& exePath) {
    size_t slash = exePath.find_last_of("\\/");
    if (slash == std::string::npos) return false;
    std::string dir = exePath.substr(0, slash);
    if (dir.size() == 2 && dir[1] == ':') dir += '\\';  // "C:" -> "C:\\"
    std::string probe = dir + "\\.tm-ffb-zero-write-test-" + std::to_string(GetCurrentProcessId()) + ".tmp";
    HANDLE h = CreateFileA(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);  // FILE_FLAG_DELETE_ON_CLOSE removes the probe file
    DeleteFileA(probe.c_str());  // harmless no-op if already deleted
    return true;
}

void StartUpdateDownload(HWND owner) {
    if (gApp.updateDownloadRunning) return;
    std::string cur = CurrentExePath();
    if (cur.empty() || !CanWriteExeDirectory(cur)) {
        AppendLog("[!] Update: the folder containing TM-FFB-Zero.exe is not writable (" + cur + ").");
        OfferOpenReleasesPage(owner, "TM FFB ZERO cannot replace its own executable because the folder is not writable.\n"
                                     "You can install the update manually (or reinstall with the Setup installer into your user Programs folder).");
        return;
    }
    if (gApp.latestExeUrl.empty() && gApp.latestZipUrl.empty()) {
        AppendLog("[!] Update: the latest release has no TM-FFB-Zero.exe or portable zip asset.");
        OfferOpenReleasesPage(owner, "The latest GitHub release does not contain a downloadable TM-FFB-Zero.exe.");
        return;
    }
    auto* job = new DownloadJob{gApp.latestExeUrl, gApp.latestZipUrl};
    gApp.updateDownloadRunning = true;
    UpdateCheckButtonLabel();
    AppendLog("Downloading TM FFB ZERO v" + gApp.latestVersion + " from GitHub (" +
              std::string(gApp.latestExeUrl.empty() ? gApp.latestZipName : "TM-FFB-Zero.exe") + ")...");
    HANDLE h = CreateThread(nullptr, 0, UpdateDownloadThreadProc, job, 0, nullptr);
    if (h) CloseHandle(h);
    else { delete job; gApp.updateDownloadRunning = false; UpdateCheckButtonLabel(); }
}

void HandleUpdateCheckDone(HWND hwnd, bool manual, tmupdate::CheckResult* cr) {
    gApp.updateCheckRunning = false;
    if (!cr) return;
    tmupdate::CheckResult r = *cr;
    delete cr;
    if (!r.ok) {
        AppendLog("[!] Update check failed: " + r.error);
        UpdateCheckButtonLabel();
        if (manual) OfferOpenReleasesPage(hwnd, "Could not check for updates.\n" + r.error);
        return;
    }
    gApp.cfg.lastUpdateCheckEpoch = NowEpochSec();
    SaveConfig();
    gApp.latestTag = r.rel.tag;
    gApp.latestVersion = r.rel.version;
    gApp.latestHtmlUrl = r.rel.htmlUrl;
    gApp.latestExeUrl = r.rel.exeUrl;
    gApp.latestZipUrl = r.rel.zipUrl;
    gApp.latestZipName = r.rel.zipName;

    int cmp = tmupdate::CompareVersions(r.rel.version, kAppVersion);
    bool newer = cmp > 0;
    bool wasAvailable = gApp.updateAvailable;
    gApp.updateAvailable = newer;
    UpdateCheckButtonLabel();

    if (newer) {
        AppendLog("Update available: TM FFB ZERO v" + r.rel.version + " (you have " + std::string(kAppVersion) +
                  "). Click UPDATE v" + r.rel.version + " to download and install it.");
        if (manual) {
            std::string m = "A new version of TM FFB ZERO is available!\n\nCurrent version: " + std::string(kAppVersion) +
                            "\nLatest version:  v" + r.rel.version +
                            "\n\nDownload and install v" + r.rel.version +
                            " from GitHub now? The app will restart automatically and keep your saved settings/presets.";
            if (MessageBoxA(hwnd, m.c_str(), "TM FFB ZERO - Update Available", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                StartUpdateDownload(hwnd);
            }
        } else if (!wasAvailable && !IsWindowVisible(hwnd)) {
            ShowTrayUpdateBalloon(r.rel.version);
        }
    } else {
        AppendLog("TM FFB ZERO " + std::string(kAppVersion) + " is up to date (latest GitHub release: " + r.rel.tag + ").");
        if (manual) {
            std::string m = "You are already on the latest version (" + std::string(kAppVersion) + ").";
            if (cmp < 0) m += "\n\n(The latest published GitHub release is " + r.rel.tag + ".)";
            MessageBoxA(hwnd, m.c_str(), "TM FFB ZERO - Check Updates", MB_OK | MB_ICONINFORMATION);
        }
    }
}

void HandleUpdateDownloadDone(HWND hwnd, DownloadResult* res) {
    gApp.updateDownloadRunning = false;
    UpdateCheckButtonLabel();
    if (!res) return;
    DownloadResult r = *res;
    delete res;
    if (!r.ok) {
        AppendLog("[!] Update download failed: " + r.error);
        OfferOpenReleasesPage(hwnd, "The update could not be downloaded.\n" + r.error);
        return;
    }
    std::string cur = CurrentExePath();
    std::string script, err;
    if (!WriteUpdaterScript(r.newExePath, cur, script, err)) {
        AppendLog("[!] " + err);
        OfferOpenReleasesPage(hwnd, err);
        return;
    }
    SaveConfig();
    HINSTANCE hi = ShellExecuteA(nullptr, "open", script.c_str(), nullptr, GetTempDirA().c_str(), SW_HIDE);
    if (reinterpret_cast<INT_PTR>(hi) <= 32) {
        AppendLog("[!] Could not launch the updater script: " + script);
        OfferOpenReleasesPage(hwnd, "The updater script could not be started.");
        return;
    }
    AppendLog("Update v" + gApp.latestVersion + " downloaded and verified. Restarting TM FFB ZERO to apply it...");
    PostMessageA(hwnd, WM_CLOSE, 0, 0);
}

// -----------------------------------------------------------------------------
// Per-Game Process Watcher (2s polling via CreateToolhelp32Snapshot)
// -----------------------------------------------------------------------------

void ApplyGamePreset(const GamePreset& gp, const char* triggerPrefix, bool fromWatcher) {
    std::string hdr = std::string(triggerPrefix) + ": " + gp.name + " (" + gp.exe + ")";
    gApp.activePillText = "GAME: " + gp.name + " (" + std::to_string(gp.gainPct) + "%)";
    if (gp.mode == 1) {
        ActionDirectInputOneShot(fromWatcher);
    } else {
        const DeviceInfo* sel = CurrentDevice();
        const auto* spec = sel ? LookupKnownPid(sel->pid) : nullptr;
        if (!sel || (spec && spec->rawHid0x60Supported)) {
            if (ActionRawHidApply(gp.gainPct, gp.autocenterPct, hdr.c_str(), fromWatcher)) return;
        }
        if (sel) ActionDirectInputOneShot(fromWatcher);
    }
}

bool IsProcessRunning(const std::string& exeName) {
    if (exeName.empty()) return false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    std::string target = ToLowerAscii(exeName);
    PROCESSENTRY32 pe{};
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32First(snap, &pe)) {
        do {
            if (ToLowerAscii(pe.szExeFile) == target) { found = true; break; }
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

int FindRunningWatchedPresetIndex() {
    if (gApp.cfg.presets.empty()) return -1;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;

    std::vector<std::string> targets;
    targets.reserve(gApp.cfg.presets.size());
    for (const auto& gp : gApp.cfg.presets) targets.push_back(ToLowerAscii(gp.exe));

    PROCESSENTRY32 pe{};
    pe.dwSize = sizeof(pe);
    int foundIdx = -1;
    if (Process32First(snap, &pe)) {
        do {
            std::string exe = ToLowerAscii(pe.szExeFile);
            for (size_t i = 0; i < targets.size(); ++i) {
                if (exe == targets[i]) {
                    foundIdx = static_cast<int>(i);
                    break;
                }
            }
            if (foundIdx >= 0) break;
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return foundIdx;
}

void PollGameWatcher() {
    if (!gApp.cfg.watcherEnabled || gApp.cfg.presets.empty()) return;
    int idx = FindRunningWatchedPresetIndex();
    if (idx >= 0 && !gApp.watchedGameRunning) {
        const auto& gp = gApp.cfg.presets[static_cast<size_t>(idx)];
        gApp.watchedGameRunning = true;
        gApp.activeGameName = gp.name;
        ApplyGamePreset(gp, "GAME WATCHER PRESET", true);
    } else if (idx < 0 && gApp.watchedGameRunning) {
        std::string prev = gApp.activeGameName;
        gApp.watchedGameRunning = false;
        gApp.activeGameName.clear();
        gApp.activePillText.clear();
        if (gApp.cfg.watcherAutoRestore) {
            std::string reason = "Game exited: " + prev;
            ActionRestoreNormalFfb(reason.c_str());
        } else {
            AppendLog("Watched game exited (" + prev + "). Auto-restore is disabled.");
            if (!gApp.heldDev) {
                SetStatus(gApp.devices.empty() ? StatusState::NoWheel : StatusState::Ready);
            }
        }
    }
}

void UpdateWatcherTimer(HWND hwnd) {
    KillTimer(hwnd, IDT_GAME_WATCHER);
    if (gApp.cfg.watcherEnabled && !gApp.cfg.presets.empty()) {
        SetTimer(hwnd, IDT_GAME_WATCHER, 2000, nullptr);
    } else {
        gApp.watchedGameRunning = false;
        gApp.activeGameName.clear();
        gApp.activePillText.clear();
    }
    UpdateProfilesButtonLabel();
}

// -----------------------------------------------------------------------------
// Custom Motorsport GDI Drawing
// -----------------------------------------------------------------------------

void FillRoundedRect(HDC hdc, const RECT& rc, int radius, COLORREF fill, COLORREF border, int borderW = 1) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, borderW, border);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);
}

bool IsCheckboxControl(int id) {
    return id == IDC_CHK_TRAY || id == IDC_CHK_HOTKEY || id == IDC_CHK_AUTO_APPLY ||
           id == IDC_CHK_START_WIN || id == IDC_PROF_ENABLE || id == IDC_PROF_AUTORESTORE;
}

bool GetCheckboxState(int id) {
    switch (id) {
        case IDC_CHK_TRAY:         return gApp.cfg.minimizeToTray;
        case IDC_CHK_HOTKEY:       return gApp.cfg.hotkeyEnabled;
        case IDC_CHK_AUTO_APPLY:   return gApp.cfg.autoApplyOnConnect;
        case IDC_CHK_START_WIN:    return gApp.startWithWindows;
        case IDC_PROF_ENABLE:      return gApp.cfg.watcherEnabled;
        case IDC_PROF_AUTORESTORE: return gApp.cfg.watcherAutoRestore;
        default: return false;
    }
}

void DrawOwnerCheckbox(const DRAWITEMSTRUCT* dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int id = static_cast<int>(dis->CtlID);
    bool checked = GetCheckboxState(id);
    bool hovered = (gApp.hoveredBtnId == id);

    FillRect(hdc, &rc, gApp.brushCard);

    int boxSz = S(16);
    int boxY = (rc.top + rc.bottom - boxSz) / 2;
    RECT boxRc{rc.left + S(2), boxY, rc.left + S(2) + boxSz, boxY + boxSz};
    COLORREF boxFill = checked ? kColRed : kColLogBg;
    COLORREF boxBorder = checked ? kColRedHover : (hovered ? kColTextSilver : kColBtnBorder);
    FillRoundedRect(hdc, boxRc, S(4), boxFill, boxBorder, S(1));

    if (checked) {
        HPEN pen = CreatePen(PS_SOLID, std::max(2, S(2)), kColTextPrimary);
        HGDIOBJ op = SelectObject(hdc, pen);
        MoveToEx(hdc, boxRc.left + S(3), boxRc.top + S(8), nullptr);
        LineTo(hdc, boxRc.left + S(6), boxRc.top + S(11));
        LineTo(hdc, boxRc.left + S(12), boxRc.top + S(5));
        SelectObject(hdc, op);
        DeleteObject(pen);
    }

    char text[128]{};
    GetWindowTextA(dis->hwndItem, text, sizeof(text));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, hovered ? kColTextPrimary : kColTextSilver);
    HGDIOBJ oldF = SelectObject(hdc, gApp.fontUi);
    RECT tr{boxRc.right + S(8), rc.top, rc.right, rc.bottom};
    DrawTextA(hdc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(hdc, oldF);
}

void DrawOwnerButton(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    int id = static_cast<int>(dis->CtlID);
    if (IsCheckboxControl(id)) {
        DrawOwnerCheckbox(dis);
        return;
    }

    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool focused = (dis->itemState & ODS_FOCUS) != 0;
    bool hovered = (gApp.hoveredBtnId == id);

    COLORREF bg = kColBtnBg;
    COLORREF border = kColBtnBorder;
    COLORREF textCol = kColTextPrimary;
    HFONT font = gApp.fontUiBold;
    bool hasLeftAccent = false;
    COLORREF accentCol = kColRed;

    if (id == IDC_BTN_RAWHID || id == IDC_PROF_SAVE_PRESET || id == 4002 /* IDC_HK_SAVE */) {
        bg = pressed ? kColRedPress : (hovered ? kColRedHover : kColRed);
        border = pressed ? kColRedPress : RGB(255, 86, 78);
        font = (id == IDC_BTN_RAWHID) ? gApp.fontBtnPrimary : gApp.fontUiBold;
    } else if (id == IDC_BTN_DI_HOLD && gApp.heldDev != nullptr) {
        bg = pressed ? RGB(8, 38, 24) : (hovered ? kColGreenBgHover : kColGreenBg);
        border = kColGreen;
        textCol = kColGreen;
    } else if (id == IDC_BTN_APPLY_CUSTOM || id == IDC_PROF_TEST || id == IDC_PROF_SCAN_FOLDER) {
        bg = pressed ? kColBtnPress : (hovered ? kColBtnHover : kColBtnBg);
        border = hovered ? kColCyan : kColBtnBorder;
        hasLeftAccent = true;
        accentCol = kColCyan;
    } else if (id == IDC_BTN_PROFILES && gApp.cfg.watcherEnabled) {
        bg = pressed ? RGB(8, 38, 24) : (hovered ? kColGreenBgHover : kColGreenBg);
        border = kColGreen;
        textCol = kColGreen;
    } else if (id == IDC_BTN_RESTORE) {
        bg = pressed ? kColBtnPress : (hovered ? kColBtnHover : kColBtnBg);
        border = hovered ? kColAmber : kColBtnBorder;
        hasLeftAccent = true;
        accentCol = kColAmber;
    } else if (id == IDC_BTN_CHECK_UPDATES && gApp.updateAvailable) {
        bg = pressed ? RGB(70, 48, 0) : (hovered ? RGB(96, 66, 0) : RGB(64, 44, 0));
        border = kColAmber;
        textCol = kColAmber;
        font = gApp.fontSmall;
    } else if (id == IDC_BTN_CHECK_UPDATES) {
        bg = pressed ? kColBg : (hovered ? kColBtnBg : kColCard);
        border = hovered ? kColBtnBorder : kColCardBorder;
        textCol = kColTextSilver;
        font = gApp.fontSmall;
    } else if (id == IDC_BTN_CLEAR) {
        bg = pressed ? kColBg : (hovered ? kColBtnBg : kColCard);
        border = hovered ? kColBtnBorder : kColCardBorder;
        textCol = kColTextSilver;
        font = gApp.fontSmall;
    } else {
        bg = pressed ? kColBtnPress : (hovered ? kColBtnHover : kColBtnBg);
        border = hovered ? RGB(82, 96, 126) : kColBtnBorder;
        if (id == IDC_BTN_DI_ONCE || id == IDC_BTN_DI_HOLD || id == IDC_BTN_REPORT || id == IDC_PROF_SCAN_STEAM) {
            hasLeftAccent = true;
            accentCol = kColRed;
        }
    }

    if (focused && id != IDC_BTN_RAWHID && id != IDC_PROF_SAVE_PRESET && id != 4002 /* IDC_HK_SAVE */) {
        border = kColRed;
    }

    FillRect(hdc, &rc, gApp.brushCard);
    FillRoundedRect(hdc, rc, S(6), bg, border, S(1));

    if (hasLeftAccent) {
        RECT acc{rc.left + S(1), rc.top + S(6), rc.left + S(4), rc.bottom - S(6)};
        HBRUSH abr = CreateSolidBrush(accentCol);
        FillRect(hdc, &acc, abr);
        DeleteObject(abr);
    }

    char text[128]{};
    GetWindowTextA(dis->hwndItem, text, sizeof(text));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textCol);
    HGDIOBJ oldFont = SelectObject(hdc, font);

    RECT textRc = rc;
    if (pressed) OffsetRect(&textRc, 0, S(1));
    DrawTextA(hdc, text, -1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
}

void DrawOwnerComboItem(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool selected = (dis->itemState & ODS_SELECTED) != 0;

    COLORREF bg = selected ? RGB(44, 52, 70) : kColLogBg;
    HBRUSH br = CreateSolidBrush(bg);
    FillRect(hdc, &rc, br);
    DeleteObject(br);

    if (dis->itemID != static_cast<UINT>(-1)) {
        char buf[256]{};
        LRESULT len = SendMessageA(dis->hwndItem, CB_GETLBTEXT, dis->itemID, reinterpret_cast<LPARAM>(buf));
        if (len != CB_ERR) {
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, gApp.devices.empty() ? kColAmber : kColTextPrimary);
            HGDIOBJ oldF = SelectObject(hdc, gApp.fontUi);
            RECT tr = rc;
            tr.left += S(8);
            tr.right -= S(6);
            DrawTextA(hdc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(hdc, oldF);
        }
    }
}

LRESULT CALLBACK ButtonHoverSubclassProc(
    HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_MOUSEMOVE) {
        int id = GetDlgCtrlID(hwnd);
        if (gApp.hoveredBtnId != id) {
            gApp.hoveredBtnId = id;
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    } else if (msg == WM_MOUSELEAVE) {
        int id = GetDlgCtrlID(hwnd);
        if (gApp.hoveredBtnId == id) {
            gApp.hoveredBtnId = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void PaintMainWindow(HWND hwnd, HDC hdcScreen) {
    RECT client{};
    GetClientRect(hwnd, &client);
    int W = client.right - client.left;
    int H = client.bottom - client.top;
    if (W <= 0 || H <= 0) return;

    HDC hdc = CreateCompatibleDC(hdcScreen);
    HBITMAP bmp = CreateCompatibleBitmap(hdcScreen, W, H);
    HGDIOBJ oldBmp = SelectObject(hdc, bmp);

    // 1. Carbon background
    FillRect(hdc, &client, gApp.brushBg);

    // 2. Racing Header Banner (top 78px)
    int headerH = S(78);
    RECT headerRc{0, 0, W, headerH};
    HBRUSH hdrBr = CreateSolidBrush(kColHeaderBg);
    FillRect(hdc, &headerRc, hdrBr);
    DeleteObject(hdrBr);

    {
        HBRUSH stBr = CreateSolidBrush(kColStripe);
        HPEN nullPen = CreatePen(PS_NULL, 0, 0);
        HGDIOBJ ob = SelectObject(hdc, stBr);
        HGDIOBJ op = SelectObject(hdc, nullPen);

        POINT p1[4] = {{W - S(235), 0}, {W - S(195), 0}, {W - S(225), headerH}, {W - S(265), headerH}};
        POINT p2[4] = {{W - S(180), 0}, {W - S(160), 0}, {W - S(190), headerH}, {W - S(210), headerH}};
        Polygon(hdc, p1, 4);
        Polygon(hdc, p2, 4);

        HBRUSH redBr = CreateSolidBrush(kColRed);
        SelectObject(hdc, redBr);
        POINT slash[4] = {{S(20), S(18)}, {S(28), S(18)}, {S(20), S(58)}, {S(12), S(58)}};
        Polygon(hdc, slash, 4);

        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(redBr);
        DeleteObject(stBr);
        DeleteObject(nullPen);
    }

    RECT topBar{0, 0, W, S(4)};
    HBRUSH topRed = CreateSolidBrush(kColRed);
    FillRect(hdc, &topBar, topRed);
    DeleteObject(topRed);

    RECT hdrDiv{0, headerH - S(1), W, headerH};
    HBRUSH divBr = CreateSolidBrush(kColCardBorder);
    FillRect(hdc, &hdrDiv, divBr);
    DeleteObject(divBr);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(hdc, gApp.fontTitle);
    const char* part1 = "TM FFB ";
    const char* part2 = "ZERO";
    SIZE sz1{}, sz2{};
    GetTextExtentPoint32A(hdc, part1, static_cast<int>(std::strlen(part1)), &sz1);
    GetTextExtentPoint32A(hdc, part2, static_cast<int>(std::strlen(part2)), &sz2);

    SetTextColor(hdc, kColTextPrimary);
    TextOutA(hdc, S(38), S(14), part1, static_cast<int>(std::strlen(part1)));
    SetTextColor(hdc, kColRed);
    TextOutA(hdc, S(38) + sz1.cx, S(14), part2, static_cast<int>(std::strlen(part2)));

    SelectObject(hdc, gApp.fontSmall);
    SetTextColor(hdc, kColTextMuted);
    TextOutA(hdc, S(38) + sz1.cx + sz2.cx + S(8), S(26), kAppVersion, static_cast<int>(std::strlen(kAppVersion)));

    SelectObject(hdc, gApp.fontSubtitle);
    SetTextColor(hdc, kColTextSilver);
    const char* sub = "Force Feedback Killswitch for Thrustmaster Wheels";
    TextOutA(hdc, S(38), S(48), sub, static_cast<int>(std::strlen(sub)));

    // Live Status Pill
    {
        const char* pillText = "NO WHEEL";
        COLORREF dotCol = kColAmber;
        COLORREF pillBorder = RGB(96, 72, 16);
        COLORREF pillBg = RGB(36, 28, 12);
        COLORREF pillFg = kColAmber;

        switch (gApp.status) {
            case StatusState::NoWheel: break;
            case StatusState::Ready:
                pillText = "READY";
                dotCol = kColCyan;
                pillBorder = RGB(38, 78, 108);
                pillBg = RGB(16, 30, 44);
                pillFg = kColTextPrimary;
                break;
            case StatusState::FfbOff:
                pillText = "FFB OFF";
                dotCol = kColGreen;
                pillBorder = RGB(16, 118, 66);
                pillBg = kColGreenBg;
                pillFg = kColGreen;
                break;
            case StatusState::CustomFfb:
                pillText = "CUSTOM FFB";
                dotCol = kColCyan;
                pillBorder = kColCyan;
                pillBg = RGB(14, 38, 56);
                pillFg = kColCyan;
                break;
            case StatusState::LockActive:
                pillText = "LOCK ACTIVE";
                dotCol = kColGreen;
                pillBorder = kColGreen;
                pillBg = kColGreenBg;
                pillFg = kColGreen;
                break;
            case StatusState::GameWatchActive:
                pillText = gApp.activePillText.empty() ? "GAME ACTIVE" : gApp.activePillText.c_str();
                dotCol = kColGreen;
                pillBorder = kColGreen;
                pillBg = kColGreenBg;
                pillFg = kColGreen;
                break;
        }

        int pillW = (gApp.status == StatusState::GameWatchActive && !gApp.activePillText.empty()) ? S(240) : S(138);
        RECT pillRc{W - S(18) - pillW, S(24), W - S(18), S(54)};
        FillRoundedRect(hdc, pillRc, S(15), pillBg, pillBorder, S(1));

        int dotD = S(8);
        int dotX = pillRc.left + S(14);
        int dotY = (pillRc.top + pillRc.bottom - dotD) / 2;
        HBRUSH dbr = CreateSolidBrush(dotCol);
        HPEN dpen = CreatePen(PS_SOLID, 1, dotCol);
        HGDIOBJ ob = SelectObject(hdc, dbr);
        HGDIOBJ op = SelectObject(hdc, dpen);
        Ellipse(hdc, dotX, dotY, dotX + dotD, dotY + dotD);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(dbr);
        DeleteObject(dpen);

        SelectObject(hdc, gApp.fontPill);
        SetTextColor(hdc, pillFg);
        RECT ptr = pillRc;
        ptr.left = dotX + dotD + S(8);
        ptr.right -= S(10);
        DrawTextA(hdc, pillText, -1, &ptr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    auto drawCard = [&](int x, int y, int w, int h, const char* title) {
        RECT cr{x, y, x + w, y + h};
        FillRoundedRect(hdc, cr, S(10), kColCard, kColCardBorder, S(1));
        RECT pip{x + S(14), y + S(12), x + S(17), y + S(23)};
        HBRUSH pbr = CreateSolidBrush(kColRed);
        FillRect(hdc, &pip, pbr);
        DeleteObject(pbr);
        SelectObject(hdc, gApp.fontSection);
        SetTextColor(hdc, kColTextSilver);
        TextOutA(hdc, x + S(24), y + S(10), title, static_cast<int>(std::strlen(title)));
    };

    int pad = S(16);
    int cardW = W - pad * 2;

    // Card 1: Wheel
    drawCard(pad, S(90), cardW, S(88), "THRUSTMASTER WHEEL  (VID 0x044F ONLY)");
    SelectObject(hdc, gApp.fontSmall);
    const DeviceInfo* sel = CurrentDevice();
    if (sel) {
        const auto* spec = LookupKnownPid(sel->pid);
        std::ostringstream info;
        info << "PID 0x" << Hex16(sel->pid) << " (" << (spec ? spec->modelName : "Generic Thrustmaster") << ")"
             << "   \x95   DirectInput FFB: " << (sel->hasFfb ? "YES" : "NO")
             << "   \x95   Raw HID 0x60: " << ((spec && spec->rawHid0x60Supported) ? "VERIFIED" : "NOT VERIFIED (use DirectInput)");
        SetTextColor(hdc, (spec && spec->rawHid0x60Supported) ? kColGreen : kColTextSilver);
        std::string s = info.str();
        RECT ir{pad + S(14), S(156), pad + cardW - S(14), S(174)};
        DrawTextA(hdc, s.c_str(), -1, &ir, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    } else {
        SetTextColor(hdc, kColTextMuted);
        const char* hint = "Plug in your Thrustmaster wheel in PC mode, let it calibrate, then click RESCAN.";
        RECT ir{pad + S(14), S(156), pad + cardW - S(14), S(174)};
        DrawTextA(hdc, hint, -1, &ir, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    // Card 2: Force Feedback Controls
    drawCard(pad, S(188), cardW, S(154), "FORCE FEEDBACK CONTROLS");

    // Card 3: Custom Strength (Raw HID)
    drawCard(pad, S(352), cardW, S(102), "CUSTOM STRENGTH  (RAW HID 0x60)");
    {
        SelectObject(hdc, gApp.fontUi);
        SetTextColor(hdc, kColTextSilver);
        RECT lbl1{pad + S(14), S(382), pad + S(98), S(410)};
        RECT lbl2{pad + S(14), S(416), pad + S(98), S(444)};
        DrawTextA(hdc, "FFB Gain", -1, &lbl1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextA(hdc, "Auto-Center", -1, &lbl2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(hdc, gApp.fontUiBold);
        SetTextColor(hdc, kColCyan);
        int pctX = pad + cardW - S(206) + S(44) + S(4);
        RECT v1{pctX, S(382), pctX + S(14), S(410)};
        RECT v2{pctX, S(416), pctX + S(14), S(444)};
        DrawTextA(hdc, "%", -1, &v1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextA(hdc, "%", -1, &v2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    // Card 4: Automation & Startup (2x2 toggle grid + Game Profiles)
    drawCard(pad, S(464), cardW, S(96), "AUTOMATION & STARTUP");
    {
        int innerX = pad + S(14);
        int rowH = S(28);
        // v2.4.0: [Hotkeys] [HOTKEYS...] [summary]   ... gap ... [Auto-apply on start/plug]
        int sumX = innerX + S(92) + S(kHotkeysBtnW) + S(10);
        int col2X = innerX + S(kAutoCol2Offset);
        RECT sr{sumX, S(524), col2X - S(10), S(524) + rowH};
        std::string sum = HotkeySummaryText();
        SelectObject(hdc, gApp.fontSmall);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, gApp.cfg.hotkeyEnabled ? kColTextSilver : kColTextMuted);
        DrawTextA(hdc, sum.c_str(), -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    // Card 5: Telemetry Log
    int footerH = S(32);
    int logCardY = S(570);
    int logCardH = H - footerH - logCardY - S(10);
    drawCard(pad, logCardY, cardW, logCardH, "TELEMETRY LOG");

    // Footer Disclaimer
    RECT footRc{0, H - footerH, W, H};
    HBRUSH fbr = CreateSolidBrush(kColFooterBg);
    FillRect(hdc, &footRc, fbr);
    DeleteObject(fbr);

    RECT footTop{0, H - footerH, W, H - footerH + S(1)};
    HBRUSH ftbr = CreateSolidBrush(kColCardBorder);
    FillRect(hdc, &footTop, ftbr);
    DeleteObject(ftbr);

    SelectObject(hdc, gApp.fontSmall);
    SetTextColor(hdc, kColTextMuted);
    const char* disc = "UNOFFICIAL COMMUNITY TOOL \x97 Not affiliated with, endorsed by, or connected to Thrustmaster (Guillemot Corporation).";
    DrawTextA(hdc, disc, -1, &footRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    SelectObject(hdc, oldFont);
    BitBlt(hdcScreen, 0, 0, W, H, hdc, 0, 0, SRCCOPY);
    SelectObject(hdc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(hdc);
}

void CreateFontsAndBrushes() {
    auto mkFont = [](int pt, int weight, const char* face) {
        return CreateFontA(
            -MulDiv(pt, gApp.dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    };

    gApp.fontTitle      = mkFont(19, FW_EXTRABOLD, "Segoe UI");
    gApp.fontSubtitle   = mkFont(9,  FW_NORMAL,    "Segoe UI");
    gApp.fontSection    = mkFont(8,  FW_BOLD,      "Segoe UI");
    gApp.fontUi         = mkFont(9,  FW_NORMAL,    "Segoe UI");
    gApp.fontUiBold     = mkFont(9,  FW_SEMIBOLD,  "Segoe UI");
    gApp.fontBtnPrimary = mkFont(10, FW_BOLD,      "Segoe UI");
    gApp.fontPill       = mkFont(8,  FW_BOLD,      "Segoe UI");
    gApp.fontSmall      = mkFont(8,  FW_NORMAL,    "Segoe UI");
    gApp.fontMono       = mkFont(9,  FW_NORMAL,    "Consolas");

    gApp.brushBg      = CreateSolidBrush(kColBg);
    gApp.brushCard    = CreateSolidBrush(kColCard);
    gApp.brushLogBg   = CreateSolidBrush(kColLogBg);
    gApp.brushComboBg = CreateSolidBrush(kColLogBg);
    gApp.brushPctBg   = CreateSolidBrush(RGB(14, 17, 23));
}

void DestroyFontsAndBrushes() {
    auto delObj = [](auto& h) { if (h) { DeleteObject(h); h = nullptr; } };
    delObj(gApp.fontTitle);
    delObj(gApp.fontSubtitle);
    delObj(gApp.fontSection);
    delObj(gApp.fontUi);
    delObj(gApp.fontUiBold);
    delObj(gApp.fontBtnPrimary);
    delObj(gApp.fontPill);
    delObj(gApp.fontSmall);
    delObj(gApp.fontMono);
    delObj(gApp.brushBg);
    delObj(gApp.brushCard);
    delObj(gApp.brushLogBg);
    delObj(gApp.brushComboBg);
}

HWND CreateOwnerBtn(HWND parent, const char* text, int id, int x, int y, int w, int h) {
    HWND btn = CreateWindowExA(
        0, "BUTTON", text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleA(nullptr), nullptr);
    SetWindowSubclass(btn, ButtonHoverSubclassProc, 1, 0);
    return btn;
}

void AddTooltip(HWND tool, const char* text) {
    if (!gApp.tooltip || !tool) return;
    TOOLINFOA ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = GetParent(tool);
    ti.uId = reinterpret_cast<UINT_PTR>(tool);
    ti.lpszText = const_cast<char*>(text);
    SendMessageA(gApp.tooltip, TTM_ADDTOOLA, 0, reinterpret_cast<LPARAM>(&ti));
}

void CreateTooltips(HWND hwnd) {
    gApp.tooltip = CreateWindowExA(
        WS_EX_TOPMOST, TOOLTIPS_CLASSA, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        hwnd, nullptr, GetModuleHandleA(nullptr), nullptr);
    if (!gApp.tooltip) return;

    SetWindowPos(gApp.tooltip, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SendMessageA(gApp.tooltip, TTM_SETMAXTIPWIDTH, 0, S(340));
    SendMessageA(gApp.tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 350);
    SendMessageA(gApp.tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 32767);

    AddTooltip(gApp.comboDevice,
        "Lists only detected Thrustmaster wheels (VID 0x044F). "
        "Other gamepads and controllers are ignored.");
    AddTooltip(gApp.btnRescan,
        "Re-scans USB/DirectInput for newly connected or power-cycled Thrustmaster wheels.");
    AddTooltip(gApp.btnRawHid,
        "Sends Thrustmaster's native vendor HID commands (Report 0x60) directly to the wheel firmware "
        "to set global gain and the auto-center spring to 0%, without holding DirectInput open. "
        "Best option for all games on supported models (T248/T248X, T300RS, TX, TS-PC, TS-XW).");
    AddTooltip(gApp.btnDiOnce,
        "Opens the wheel via DirectInput, turns auto-center off, sets FFB gain to 0%, stops active effects, "
        "turns motor actuators off, then releases the wheel so any game can open it normally.");
    AddTooltip(gApp.btnDiHold,
        "Kills FFB via DirectInput and keeps an exclusive background lock active while you play. "
        "Blocks games from taking FFB control; works best with games/mappers (like x360ce) that read "
        "steering non-exclusively. Click again to release.");
    AddTooltip(gApp.btnRestore,
        "Restores Raw HID (100% gain, default auto-center) on supported wheels and resets the DirectInput "
        "FFB state (actuators on, 100% gain, auto-center on).");
    AddTooltip(gApp.btnDiag,
        "Prints full DirectInput capabilities, current gain/autocenter settings, and all Thrustmaster "
        "HID interfaces to the log and copies everything to your clipboard for troubleshooting.");
    AddTooltip(gApp.btnReport,
        "Opens a pre-filled GitHub issue on 1immortal/tm-ffb-zero in your browser with your wheel info, "
        "app version, the active game and its preset, configured game profiles, runtime state, failure/error "
        "log lines, recent telemetry, and diagnostics. Also copies the full diagnostics and telemetry log to your clipboard.");
    AddTooltip(gApp.sliderGain,
        "Custom global Force Feedback gain (0% to 100%) sent via Raw HID Report 0x60. "
        "Lets you go below the official Thrustmaster 20% minimum (e.g. 5% or 10%).");
    AddTooltip(gApp.sliderAutocenter,
        "Custom auto-center spring strength (0% to 100%) sent via Raw HID Report 0x60. Note: Thrustmaster firmware multiplies Auto-Center by Global Gain, so FFB Gain > 0% is required to feel Auto-Center.");
    AddTooltip(gApp.editGainPct,
        "Type an exact FFB Gain percentage (0 to 100). It stays in sync with the FFB Gain slider; click APPLY CUSTOM to send it.");
    AddTooltip(gApp.editAcPct,
        "Type an exact Auto-Center percentage (0 to 100). It stays in sync with the Auto-Center slider; click APPLY CUSTOM to send it.");
    AddTooltip(gApp.btnApplyCustom,
        "Sends the FFB Gain and Auto-Center slider values to your Thrustmaster wheel via Raw HID (0x60) "
        "and saves them to config.");
    AddTooltip(gApp.chkTray,
        "When enabled, minimizing TM FFB ZERO hides it to the Windows system tray. "
        "Double-click the tray icon to restore, or right-click to toggle FFB / Exit.");
    gHotkeyTipStorage = HotkeyTooltipText();
    AddTooltip(gApp.btnHotkeySet, gHotkeyTipStorage.c_str());
    AddTooltip(gApp.chkHotkey, gHotkeyTipStorage.c_str());
    AddTooltip(gApp.chkStartWin,
        "Starts TM FFB ZERO minimized to the system tray when you sign in to Windows. "
        "Uses the same HKCU Run entry as the Setup installer's \"Start with Windows\" option, "
        "so this checkbox always reflects Setup and Task Manager's Startup tab.");
    AddTooltip(gApp.chkAutoApply,
        "Automatically applies 0% (or your Custom slider values if >0%) on app startup and whenever "
        "a Thrustmaster wheel is plugged in.");
    AddTooltip(gApp.btnProfiles,
        "Configure per-game auto-profiles: watch for specific game .exe processes every 2 seconds "
        "to automatically kill FFB on launch and restore FFB when the game exits.");
    AddTooltip(gApp.btnClear, "Clears the telemetry log.");
    AddTooltip(gApp.btnCheckUpdates,
        "Checks GitHub Releases for 1immortal/tm-ffb-zero and can download & install updates automatically. "
        "TM FFB ZERO also checks silently once a day in the background and highlights this button when a newer "
        "version is available. Your saved settings and game presets are kept after updating.");
}

// -----------------------------------------------------------------------------
// Game Profiles & Driving Game Scanner Modal Dialog (Dark Motorsport Theme)
// -----------------------------------------------------------------------------

struct ProfilesDlgState {
    HWND hwnd = nullptr;
    HWND tooltip = nullptr;
    HWND chkEnable = nullptr;
    HWND chkRestore = nullptr;
    HWND btnScanSteam = nullptr;
    HWND btnScanFolder = nullptr;
    HWND list = nullptr;
    HWND editName = nullptr;
    HWND editExe = nullptr;
    HWND btnBrowse = nullptr;
    HWND sliderGain = nullptr;
    HWND sliderAc = nullptr;
    HWND editGainBox = nullptr;
    HWND editAcBox = nullptr;
    bool updatingControls = false;
    HWND comboMode = nullptr;
    HWND btnSave = nullptr;
    HWND btnTest = nullptr;
    HWND btnRemove = nullptr;
    HWND btnClose = nullptr;
    int editGain = 0;
    int editAc = 0;
    int selectedIdx = -1;
    std::string statusBanner = "Scan Steam or a game folder to auto-detect driving games, or add presets manually.";
};

ProfilesDlgState gProfDlg;

void AddDialogTooltip(HWND tip, HWND tool, const char* text) {
    if (!tip || !tool) return;
    TOOLINFOA ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = GetParent(tool);
    ti.uId = reinterpret_cast<UINT_PTR>(tool);
    ti.lpszText = const_cast<char*>(text);
    SendMessageA(tip, TTM_ADDTOOLA, 0, reinterpret_cast<LPARAM>(&ti));
}

std::string FormatPresetRow(const GamePreset& gp) {
    std::ostringstream oss;
    oss << gp.name << "   \x95   " << gp.exe
        << "   \x95   FFB " << gp.gainPct << "%  |  AC " << gp.autocenterPct << "%  |  "
        << (gp.mode == 0 ? "Raw HID" : "DirectInput");
    return oss.str();
}

void PopulateProfilesList(int selectIdx = -1) {
    if (!gProfDlg.list) return;
    SendMessageA(gProfDlg.list, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < gApp.cfg.presets.size(); ++i) {
        std::string row = FormatPresetRow(gApp.cfg.presets[i]);
        LRESULT at = SendMessageA(gProfDlg.list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
        if (at >= 0) SendMessageA(gProfDlg.list, LB_SETITEMDATA, static_cast<WPARAM>(at), static_cast<LPARAM>(i));
    }
    if (selectIdx >= 0 && selectIdx < static_cast<int>(gApp.cfg.presets.size())) {
        SendMessageA(gProfDlg.list, LB_SETCURSEL, static_cast<WPARAM>(selectIdx), 0);
        gProfDlg.selectedIdx = selectIdx;
    } else {
        gProfDlg.selectedIdx = -1;
    }
}

void LoadPresetIntoEditor(int idx) {
    if (idx < 0 || idx >= static_cast<int>(gApp.cfg.presets.size())) return;
    const auto& gp = gApp.cfg.presets[static_cast<size_t>(idx)];
    gProfDlg.selectedIdx = idx;
    SetWindowTextA(gProfDlg.editName, gp.name.c_str());
    SetWindowTextA(gProfDlg.editExe, gp.exe.c_str());
    gProfDlg.editGain = gp.gainPct;
    gProfDlg.editAc = gp.autocenterPct;
    SendMessageA(gProfDlg.sliderGain, TBM_SETPOS, TRUE, gp.gainPct);
    InvalidateRect(gProfDlg.sliderGain, nullptr, FALSE);
    SendMessageA(gProfDlg.sliderAc, TBM_SETPOS, TRUE, gp.autocenterPct);
    InvalidateRect(gProfDlg.sliderAc, nullptr, FALSE);
    gProfDlg.updatingControls = true;
    SetPctEditText(gProfDlg.editGainBox, gp.gainPct);
    SetPctEditText(gProfDlg.editAcBox, gp.autocenterPct);
    gProfDlg.updatingControls = false;
    SendMessageA(gProfDlg.comboMode, CB_SETCURSEL, static_cast<WPARAM>(gp.mode), 0);
    InvalidateRect(gProfDlg.hwnd, nullptr, FALSE);
}

GamePreset ReadPresetFromEditor() {
    GamePreset gp{};
    gp.name = TrimAscii(GetWindowTextString(gProfDlg.editName));
    std::string rawExe = TrimAscii(GetWindowTextString(gProfDlg.editExe));
    size_t slash = rawExe.find_last_of("\\/");
    if (slash != std::string::npos) rawExe = rawExe.substr(slash + 1);
    if (!rawExe.empty() && ToLowerAscii(rawExe).find(".exe") == std::string::npos) rawExe += ".exe";
    gp.exe = rawExe;
    if (gp.name.empty()) gp.name = gp.exe;
    gp.gainPct = std::clamp(gProfDlg.editGain, 0, 100);
    gp.autocenterPct = std::clamp(gProfDlg.editAc, 0, 100);
    int m = static_cast<int>(SendMessageA(gProfDlg.comboMode, CB_GETCURSEL, 0, 0));
    gp.mode = (m == 1) ? 1 : 0;
    return gp;
}

void DrawModeComboItem(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool selected = (dis->itemState & ODS_SELECTED) != 0;
    HBRUSH br = CreateSolidBrush(selected ? RGB(44, 52, 70) : kColLogBg);
    FillRect(hdc, &rc, br);
    DeleteObject(br);
    if (dis->itemID != static_cast<UINT>(-1)) {
        char buf[128]{};
        if (SendMessageA(dis->hwndItem, CB_GETLBTEXT, dis->itemID, reinterpret_cast<LPARAM>(buf)) != CB_ERR) {
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, kColTextPrimary);
            HGDIOBJ of = SelectObject(hdc, gApp.fontUi);
            RECT tr = rc;
            tr.left += S(8);
            DrawTextA(hdc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, of);
        }
    }
}

void DrawPresetListItem(const DRAWITEMSTRUCT* dis) {
    if (!dis || dis->itemID == static_cast<UINT>(-1)) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool selected = (dis->itemState & ODS_SELECTED) != 0;
    HBRUSH bg = CreateSolidBrush(kColInputBg);
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);
    if (selected) {
        RECT sel{rc.left + S(3), rc.top + S(1), rc.right - S(3), rc.bottom - S(1)};
        FillRoundedRect(hdc, sel, S(5), RGB(44, 52, 70), RGB(44, 52, 70), 1);
        RECT bar{sel.left, sel.top + S(3), sel.left + S(3), sel.bottom - S(3)};
        HBRUSH rb = CreateSolidBrush(kColRed);
        FillRect(hdc, &bar, rb);
        DeleteObject(rb);
    }
    size_t idx = static_cast<size_t>(dis->itemData);
    if (idx >= gApp.cfg.presets.size()) return;
    const GamePreset& gp = gApp.cfg.presets[idx];
    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ old = SelectObject(hdc, selected ? gApp.fontUiBold : gApp.fontUi);
    int x = rc.left + S(12);
    int y = rc.top;
    auto put = [&](const std::string& t, COLORREF c) {
        SetTextColor(hdc, c);
        RECT tr{x, y, rc.right - S(6), rc.bottom};
        DrawTextA(hdc, t.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SIZE sz{};
        GetTextExtentPoint32A(hdc, t.c_str(), static_cast<int>(t.size()), &sz);
        x += sz.cx;
    };
    const std::string sep = "   \x95   ";
    put(gp.name, kColTextPrimary);
    put(sep, kColTextMuted);
    put(gp.exe, kColTextSilver);
    put(sep, kColTextMuted);
    put("FFB " + std::to_string(gp.gainPct) + "%", kColCyan);
    put("  |  AC " + std::to_string(gp.autocenterPct) + "%", kColCyan);
    put("  |  ", kColTextMuted);
    put(gp.mode == 0 ? "Raw HID" : "DirectInput", kColTextSilver);
    SelectObject(hdc, old);
    if ((dis->itemState & ODS_FOCUS) && (dis->itemState & ODS_SELECTED)) {
        // selection already highlighted
    }
}

LRESULT CALLBACK ProfilesWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            gProfDlg.hwnd = hwnd;
            gProfDlg.editGain = 0;
            gProfDlg.editAc = 0;
            gProfDlg.selectedIdx = -1;
            gProfDlg.statusBanner = "Scan Steam or a game folder to auto-detect driving games, or add presets manually.";
            TryEnableDarkTitleBar(hwnd);

            RECT cr{};
            GetClientRect(hwnd, &cr);
            int W = cr.right - cr.left;
            int pad = S(16);
            int cardW = W - pad * 2;
            int innerX = pad + S(12);
            int innerW = cardW - S(24);
            int gap = S(8);

            // Top card: Watcher toggles + Scan Steam + Scan Folder
            gProfDlg.chkEnable = CreateOwnerBtn(
                hwnd, "Enable Game Watcher (2s)", IDC_PROF_ENABLE,
                innerX, S(25), S(186), S(28));
            gProfDlg.chkRestore = CreateOwnerBtn(
                hwnd, "Auto-restore on exit", IDC_PROF_AUTORESTORE,
                innerX + S(194), S(25), S(156), S(28));
            gProfDlg.btnScanSteam = CreateOwnerBtn(
                hwnd, "SCAN STEAM", IDC_PROF_SCAN_STEAM,
                innerX + innerW - S(246), S(24), S(116), S(30));
            gProfDlg.btnScanFolder = CreateOwnerBtn(
                hwnd, "SCAN FOLDER...", IDC_PROF_SCAN_FOLDER,
                innerX + innerW - S(122), S(24), S(122), S(30));

            // Middle card: Preset List
            gProfDlg.list = CreateWindowExA(
                0, "LISTBOX", "",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY |
                    LBS_OWNERDRAWFIXED,
                innerX + S(1), S(105), innerW - S(2), S(156),
                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROF_LIST)),
                GetModuleHandleA(nullptr), nullptr);
            SendMessageA(gProfDlg.list, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontUi), TRUE);
            PopulateProfilesList(gApp.cfg.presets.empty() ? -1 : 0);

            // Bottom card: Preset Editor
            int browseW = S(96);
            int nameW = (innerW - browseW - gap * 2) / 2;
            int exeW = innerW - nameW - browseW - gap * 2;
            gProfDlg.editName = CreateWindowExA(
                0, "EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                innerX, S(313), nameW, S(28),
                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROF_NAME)),
                GetModuleHandleA(nullptr), nullptr);
            SendMessageA(gProfDlg.editName, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontUi), TRUE);
            SendMessageA(gProfDlg.editName, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Game Name (e.g. Parking Simulator)"));

            gProfDlg.editExe = CreateWindowExA(
                0, "EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                innerX + nameW + gap, S(313), exeW, S(28),
                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROF_EXE)),
                GetModuleHandleA(nullptr), nullptr);
            SendMessageA(gProfDlg.editExe, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontUi), TRUE);
            SendMessageA(gProfDlg.editExe, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Game .exe (e.g. ParkingSimulator.exe)"));
            MakeDarkEdit(gProfDlg.editName, false);
            MakeDarkEdit(gProfDlg.editExe, false);

            gProfDlg.btnBrowse = CreateOwnerBtn(
                hwnd, "BROWSE...", IDC_PROF_BROWSE,
                innerX + innerW - browseW, S(313), browseW, S(28));

            // Sliders row (side-by-side: Gain on left, Auto-Center on right)
            int halfW = (innerW - S(16)) / 2;
            int slW = halfW - S(144);
            gProfDlg.sliderGain = CreateWindowExA(
                0, TRACKBAR_CLASSA, "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                innerX + S(74), S(354), slW, S(28),
                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROF_SLIDER_GAIN)),
                GetModuleHandleA(nullptr), nullptr);
            SendMessageA(gProfDlg.sliderGain, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
            SetWindowSubclass(gProfDlg.sliderGain, SliderSubclassProc, 9, 0);
            SendMessageA(gProfDlg.sliderGain, TBM_SETPOS, TRUE, 0);
            InvalidateRect(gProfDlg.sliderGain, nullptr, FALSE);

            int rightX = innerX + halfW + S(16);
            gProfDlg.sliderAc = CreateWindowExA(
                0, TRACKBAR_CLASSA, "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                rightX + S(82), S(354), slW, S(28),
                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROF_SLIDER_AC)),
                GetModuleHandleA(nullptr), nullptr);
            SendMessageA(gProfDlg.sliderAc, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
            SetWindowSubclass(gProfDlg.sliderAc, SliderSubclassProc, 9, 0);
            SendMessageA(gProfDlg.sliderAc, TBM_SETPOS, TRUE, 0);
            InvalidateRect(gProfDlg.sliderAc, nullptr, FALSE);

            gProfDlg.editGainBox = CreatePctEdit(hwnd, IDC_PROF_EDIT_GAIN, innerX + halfW - S(62), S(354), S(44), S(28), gProfDlg.editGain);
            gProfDlg.editAcBox = CreatePctEdit(hwnd, IDC_PROF_EDIT_AC, innerX + innerW - S(62), S(354), S(44), S(28), gProfDlg.editAc);
            MakeDarkEdit(gProfDlg.editGainBox, true);
            MakeDarkEdit(gProfDlg.editAcBox, true);

            // Mode dropdown + Action buttons row
            int modeW = S(168);
            gProfDlg.comboMode = CreateWindowExA(
                0, "COMBOBOX", "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                innerX + S(48), S(396), modeW, S(120),
                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROF_MODE)),
                GetModuleHandleA(nullptr), nullptr);
            SendMessageA(gProfDlg.comboMode, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontUi), TRUE);
            SendMessageA(gProfDlg.comboMode, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(22));
            SendMessageA(gProfDlg.comboMode, CB_SETITEMHEIGHT, 0, S(24));
            SetWindowSubclass(gProfDlg.comboMode, DarkComboSubclassProc, 8, 0);
            SendMessageA(gProfDlg.comboMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Raw HID (0x60)"));
            SendMessageA(gProfDlg.comboMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("DirectInput One-Shot"));
            SendMessageA(gProfDlg.comboMode, CB_SETCURSEL, 0, 0);

            int bSaveW = S(104), bTestW = S(96), bRemW = S(96), bCloseW = S(96);
            int bx = innerX + innerW - (bSaveW + bTestW + bRemW + bCloseW + gap * 3);
            gProfDlg.btnSave = CreateOwnerBtn(hwnd, "SAVE / ADD", IDC_PROF_SAVE_PRESET, bx, S(395), bSaveW, S(30));
            bx += bSaveW + gap;
            gProfDlg.btnTest = CreateOwnerBtn(hwnd, "TEST NOW", IDC_PROF_TEST, bx, S(395), bTestW, S(30));
            bx += bTestW + gap;
            gProfDlg.btnRemove = CreateOwnerBtn(hwnd, "REMOVE", IDC_PROF_REMOVE, bx, S(395), bRemW, S(30));
            bx += bRemW + gap;
            gProfDlg.btnClose = CreateOwnerBtn(hwnd, "CLOSE", IDC_PROF_CLOSE, bx, S(395), bCloseW, S(30));

            if (!gApp.cfg.presets.empty()) LoadPresetIntoEditor(0);

            // Tooltips (~32.7s)
            gProfDlg.tooltip = CreateWindowExA(
                WS_EX_TOPMOST, TOOLTIPS_CLASSA, nullptr,
                WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, GetModuleHandleA(nullptr), nullptr);
            if (gProfDlg.tooltip) {
                SetWindowPos(gProfDlg.tooltip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                SendMessageA(gProfDlg.tooltip, TTM_SETMAXTIPWIDTH, 0, S(340));
                SendMessageA(gProfDlg.tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 350);
                SendMessageA(gProfDlg.tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 32767);
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.chkEnable, "Polls running processes every 2 seconds and applies the matching game's FFB preset automatically.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.chkRestore, "Automatically restores normal 100% FFB when all watched games exit.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.btnScanSteam, "Scans all Steam library folders across drives (from Registry + libraryfolders.vdf) for 50+ popular driving/racing/parking games.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.btnScanFolder, "Pick any custom games folder to scan (up to depth 3) for driving games and auto-add presets.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.editGainBox, "Type an exact per-game FFB Gain percentage (0 to 100). Stays in sync with the FFB Gain slider.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.editAcBox, "Type an exact per-game Auto-Center percentage (0 to 100). Stays in sync with the Auto-Center slider.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.sliderGain, "Per-game FFB Gain (0% to 100%) applied when this game launches.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.sliderAc, "Per-game Auto-Center spring strength (0% to 100%) applied when this game launches. Note: Thrustmaster firmware multiplies Auto-Center by Global Gain, so FFB Gain > 0% is required to feel Auto-Center.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.comboMode, "Raw HID (0x60) sets firmware gain/autocenter without locking DirectInput (falls back to DirectInput on unsupported PIDs).");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.btnSave, "Saves changes to the selected preset (matching by .exe) or adds a new preset. If that game is currently running, the preset is applied live to the wheel immediately.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.btnTest, "Immediately applies this preset's Gain, Auto-Center, and Mode to your connected Thrustmaster wheel.");
                AddDialogTooltip(gProfDlg.tooltip, gProfDlg.btnRemove, "Removes the selected game preset from the list.");
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT cr{};
            GetClientRect(hwnd, &cr);
            int W = cr.right - cr.left;
            int H = cr.bottom - cr.top;
            FillRect(hdc, &cr, gApp.brushBg);

            RECT topBar{0, 0, W, S(4)};
            HBRUSH rb = CreateSolidBrush(kColRed);
            FillRect(hdc, &topBar, rb);
            DeleteObject(rb);

            int pad = S(16);
            int cardW = W - pad * 2;
            int innerX = pad + S(12);
            int innerW = cardW - S(24);

            auto drawDlgCard = [&](int y, int h, const char* title) {
                RECT r{pad, y, pad + cardW, y + h};
                FillRoundedRect(hdc, r, S(10), kColCard, kColCardBorder, S(1));
                if (title) {
                    RECT pip{pad + S(12), y + S(11), pad + S(15), y + S(22)};
                    HBRUSH pb = CreateSolidBrush(kColRed);
                    FillRect(hdc, &pip, pb);
                    DeleteObject(pb);
                    SetBkMode(hdc, TRANSPARENT);
                    SelectObject(hdc, gApp.fontSection);
                    SetTextColor(hdc, kColTextSilver);
                    TextOutA(hdc, pad + S(22), y + S(9), title, static_cast<int>(std::strlen(title)));
                }
            };

            drawDlgCard(S(14), S(48), nullptr);
            drawDlgCard(S(72), S(202), "CONFIGURED GAME PRESETS");
            drawDlgCard(S(284), S(158), "PRESET EDITOR");

            SetBkMode(hdc, TRANSPARENT);
            HGDIOBJ of = SelectObject(hdc, gApp.fontUi);
            SetTextColor(hdc, kColTextSilver);
            int halfW = (innerW - S(16)) / 2;
            int rightX = innerX + halfW + S(16);
            RECT lg{innerX, S(354), innerX + S(72), S(382)};
            RECT la{rightX, S(354), rightX + S(80), S(382)};
            RECT lm{innerX, S(395), innerX + S(46), S(425)};
            DrawTextA(hdc, "FFB Gain", -1, &lg, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextA(hdc, "Auto-Center", -1, &la, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextA(hdc, "Mode", -1, &lm, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, gApp.fontUiBold);
            SetTextColor(hdc, kColCyan);
            RECT vg{innerX + halfW - S(14), S(354), innerX + halfW, S(382)};
            RECT va{innerX + innerW - S(14), S(354), innerX + innerW, S(382)};
            DrawTextA(hdc, "%", -1, &vg, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextA(hdc, "%", -1, &va, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            // Dark 1px frame around the borderless preset list
            DrawChildFrame(hwnd, hdc, gProfDlg.list, 1);

            // Status banner at bottom
            RECT sb{pad, H - S(34), pad + cardW, H - S(10)};
            SelectObject(hdc, gApp.fontSmall);
            SetTextColor(hdc, kColTextSilver);
            DrawTextA(hdc, gProfDlg.statusBanner.c_str(), -1, &sb, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(hdc, of);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (mis->CtlType == ODT_LISTBOX) { mis->itemHeight = static_cast<UINT>(S(24)); return TRUE; }
            break;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            if (dis->CtlType == ODT_COMBOBOX) { DrawModeComboItem(dis); return TRUE; }
            if (dis->CtlType == ODT_LISTBOX) { DrawPresetListItem(dis); return TRUE; }
            DrawOwnerButton(dis);
            return TRUE;
        }

        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            HWND ctrl = reinterpret_cast<HWND>(lp);
            if (ctrl == gProfDlg.editGainBox || ctrl == gProfDlg.editAcBox) {
                SetTextColor(hdc, kColCyan);
                SetBkColor(hdc, RGB(14, 17, 23));
                return reinterpret_cast<LRESULT>(gApp.brushPctBg);
            }
            SetTextColor(hdc, kColTextPrimary);
            SetBkColor(hdc, kColLogBg);
            return reinterpret_cast<LRESULT>(gApp.brushLogBg);
        }

        case WM_CTLCOLORSTATIC: {
            HWND ctrl = reinterpret_cast<HWND>(lp);
            if (ctrl == gProfDlg.sliderGain || ctrl == gProfDlg.sliderAc) {
                SetBkColor(reinterpret_cast<HDC>(wp), kColCard);
                return reinterpret_cast<LRESULT>(gApp.brushCard);
            }
            break;
        }

        case WM_HSCROLL: {
            HWND ctrl = reinterpret_cast<HWND>(lp);
            if (ctrl == gProfDlg.sliderGain) {
                gProfDlg.editGain = static_cast<int>(SendMessageA(gProfDlg.sliderGain, TBM_GETPOS, 0, 0));
                gProfDlg.updatingControls = true;
                SetPctEditText(gProfDlg.editGainBox, gProfDlg.editGain);
                gProfDlg.updatingControls = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (ctrl == gProfDlg.sliderAc) {
                gProfDlg.editAc = static_cast<int>(SendMessageA(gProfDlg.sliderAc, TBM_GETPOS, 0, 0));
                gProfDlg.updatingControls = true;
                SetPctEditText(gProfDlg.editAcBox, gProfDlg.editAc);
                gProfDlg.updatingControls = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if ((id == IDC_PROF_EDIT_GAIN || id == IDC_PROF_EDIT_AC) && !gProfDlg.updatingControls) {
                bool isGain = (id == IDC_PROF_EDIT_GAIN);
                HWND edit = isGain ? gProfDlg.editGainBox : gProfDlg.editAcBox;
                HWND slider = isGain ? gProfDlg.sliderGain : gProfDlg.sliderAc;
                int& val = isGain ? gProfDlg.editGain : gProfDlg.editAc;
                if (code == EN_CHANGE) {
                    int v = 0;
                    if (ReadPctEditText(edit, v)) {
                        int c = std::clamp(v, 0, 100);
                        val = c;
                        gProfDlg.updatingControls = true;
                        SendMessageA(slider, TBM_SETPOS, TRUE, c);
                        InvalidateRect(slider, nullptr, FALSE);
                        if (c != v) SetPctEditText(edit, c);
                        gProfDlg.updatingControls = false;
                    }
                    return 0;
                }
                if (code == EN_KILLFOCUS) {
                    gProfDlg.updatingControls = true;
                    SetPctEditText(edit, val);
                    gProfDlg.updatingControls = false;
                    return 0;
                }
            }
            if (id == IDC_PROF_LIST && code == LBN_SELCHANGE) {
                int sel = static_cast<int>(SendMessageA(gProfDlg.list, LB_GETCURSEL, 0, 0));
                if (sel >= 0) LoadPresetIntoEditor(sel);
                return 0;
            }
            if (code == BN_CLICKED) {
                switch (id) {
                    case IDC_PROF_ENABLE:
                        gApp.cfg.watcherEnabled = !gApp.cfg.watcherEnabled;
                        InvalidateRect(gProfDlg.chkEnable, nullptr, FALSE);
                        break;
                    case IDC_PROF_AUTORESTORE:
                        gApp.cfg.watcherAutoRestore = !gApp.cfg.watcherAutoRestore;
                        InvalidateRect(gProfDlg.chkRestore, nullptr, FALSE);
                        break;
                    case IDC_PROF_SCAN_STEAM: {
                        int libCount = 0;
                        auto found = tmscanner::ScanSteamForDrivingGames(gApp.cfg.presets, libCount);
                        for (const auto& gp : found) gApp.cfg.presets.push_back(gp);
                        SaveConfig();
                        PopulateProfilesList(found.empty() ? gProfDlg.selectedIdx : static_cast<int>(gApp.cfg.presets.size()) - 1);
                        if (!found.empty()) LoadPresetIntoEditor(static_cast<int>(gApp.cfg.presets.size()) - 1);
                        gProfDlg.statusBanner = "Steam scan (" + std::to_string(libCount) + " library folder(s)): added " +
                                                std::to_string(found.size()) + " new driving game(s).";
                        AppendLog(gProfDlg.statusBanner);
                        InvalidateRect(hwnd, nullptr, FALSE);
                        break;
                    }
                    case IDC_PROF_SCAN_FOLDER: {
                        BROWSEINFOA bi{};
                        bi.hwndOwner = hwnd;
                        bi.lpszTitle = "Select a folder containing your games (e.g. D:\\Games or steamapps\\common)";
                        bi.ulFlags = BIF_NEWDIALOGSTYLE | BIF_RETURNONLYFSDIRS;
                        PIDLIST_ABSOLUTE pidl = SHBrowseForFolderA(&bi);
                        if (pidl) {
                            char pathBuf[MAX_PATH]{};
                            if (SHGetPathFromIDListA(pidl, pathBuf)) {
                                auto found = tmscanner::ScanFolderForDrivingGames(pathBuf, gApp.cfg.presets);
                                for (const auto& gp : found) gApp.cfg.presets.push_back(gp);
                                SaveConfig();
                                PopulateProfilesList(found.empty() ? gProfDlg.selectedIdx : static_cast<int>(gApp.cfg.presets.size()) - 1);
                                if (!found.empty()) LoadPresetIntoEditor(static_cast<int>(gApp.cfg.presets.size()) - 1);
                                gProfDlg.statusBanner = "Folder scan (" + std::string(pathBuf) + "): added " +
                                                        std::to_string(found.size()) + " new driving game(s).";
                                AppendLog(gProfDlg.statusBanner);
                                InvalidateRect(hwnd, nullptr, FALSE);
                            }
                            CoTaskMemFree(pidl);
                        }
                        break;
                    }
                    case IDC_PROF_BROWSE: {
                        char fileBuf[MAX_PATH]{};
                        OPENFILENAMEA ofn{};
                        ofn.lStructSize = sizeof(ofn);
                        ofn.hwndOwner = hwnd;
                        ofn.lpstrFilter = "Game Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
                        ofn.lpstrFile = fileBuf;
                        ofn.nMaxFile = MAX_PATH;
                        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                        if (GetOpenFileNameA(&ofn)) {
                            std::string full(fileBuf);
                            size_t sl = full.find_last_of("\\/");
                            std::string exe = (sl != std::string::npos) ? full.substr(sl + 1) : full;
                            SetWindowTextA(gProfDlg.editExe, exe.c_str());
                            if (TrimAscii(GetWindowTextString(gProfDlg.editName)).empty()) {
                                std::string nm = exe;
                                if (nm.size() > 4) nm.resize(nm.size() - 4);
                                SetWindowTextA(gProfDlg.editName, nm.c_str());
                            }
                        }
                        break;
                    }
                    case IDC_PROF_SAVE_PRESET: {
                        GamePreset gp = ReadPresetFromEditor();
                        if (gp.exe.empty()) {
                            gProfDlg.statusBanner = "Enter a game .exe name (or click Browse...) before saving.";
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        }
                        std::string low = ToLowerAscii(gp.exe);
                        int matchIdx = -1;
                        for (size_t i = 0; i < gApp.cfg.presets.size(); ++i) {
                            if (ToLowerAscii(gApp.cfg.presets[i].exe) == low) { matchIdx = static_cast<int>(i); break; }
                        }
                        if (matchIdx >= 0) {
                            gApp.cfg.presets[static_cast<size_t>(matchIdx)] = gp;
                            PopulateProfilesList(matchIdx);
                            gProfDlg.statusBanner = "Updated preset: " + gp.name + " (" + gp.exe + ").";
                        } else {
                            gApp.cfg.presets.push_back(gp);
                            int ni = static_cast<int>(gApp.cfg.presets.size()) - 1;
                            PopulateProfilesList(ni);
                            gProfDlg.statusBanner = "Added preset: " + gp.name + " (" + gp.exe + ").";
                        }
                        SaveConfig();
                        if (IsProcessRunning(gp.exe)) {
                            ApplyGamePreset(gp, "LIVE PRESET UPDATE", false);
                            gApp.watchedGameRunning = true;
                            gApp.activeGameName = gp.name;
                            AppendLog("Live preset update: " + gp.name + " is running - applied FFB " +
                                      std::to_string(gp.gainPct) + "%, Auto-Center " + std::to_string(gp.autocenterPct) + "%.");
                            gProfDlg.statusBanner = "Saved preset: " + gp.name + " - applied LIVE to the running game (FFB " +
                                                    std::to_string(gp.gainPct) + "%, AC " + std::to_string(gp.autocenterPct) + "%).";
                            if (!gApp.cfg.watcherEnabled) {
                                gProfDlg.statusBanner += " Enable Game Watcher to auto-restore on exit.";
                            }
                        }
                        InvalidateRect(hwnd, nullptr, FALSE);
                        break;
                    }
                    case IDC_PROF_TEST: {
                        GamePreset gp = ReadPresetFromEditor();
                        if (gp.exe.empty()) gp.name = "Custom Test";
                        ApplyGamePreset(gp, "TEST PRESET", false);
                        gProfDlg.statusBanner = "Tested preset (" + gp.name + ": FFB " +
                                                std::to_string(gp.gainPct) + "%, AC " + std::to_string(gp.autocenterPct) + "%).";
                        InvalidateRect(hwnd, nullptr, FALSE);
                        break;
                    }
                    case IDC_PROF_REMOVE: {
                        int sel = static_cast<int>(SendMessageA(gProfDlg.list, LB_GETCURSEL, 0, 0));
                        if (sel >= 0 && sel < static_cast<int>(gApp.cfg.presets.size())) {
                            std::string removed = gApp.cfg.presets[static_cast<size_t>(sel)].name;
                            gApp.cfg.presets.erase(gApp.cfg.presets.begin() + sel);
                            SaveConfig();
                            int nextSel = gApp.cfg.presets.empty() ? -1 : std::min(sel, static_cast<int>(gApp.cfg.presets.size()) - 1);
                            PopulateProfilesList(nextSel);
                            if (nextSel >= 0) LoadPresetIntoEditor(nextSel);
                            gProfDlg.statusBanner = "Removed preset: " + removed + ".";
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                        break;
                    }
                    case IDC_PROF_CLOSE:
                        SendMessageA(hwnd, WM_CLOSE, 0, 0);
                        break;
                    default: break;
                }
            }
            return 0;
        }

        case WM_CLOSE:
            SaveConfig();
            UpdateWatcherTimer(gApp.hwnd);
            EnableWindow(gApp.hwnd, TRUE);
            SetForegroundWindow(gApp.hwnd);
            DestroyWindow(hwnd);
            gProfDlg = {};
            if (gApp.cfg.watcherEnabled) {
                AppendLog("Game Profiles saved (" + std::to_string(gApp.cfg.presets.size()) + " preset(s), watcher ON).");
                PollGameWatcher();
            } else {
                AppendLog("Game Profiles saved (" + std::to_string(gApp.cfg.presets.size()) + " preset(s), watcher OFF).");
            }
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}



// -----------------------------------------------------------------------------
// Configure Global Hotkeys dialog (v2.4.0, dark motorsport theme)
// -----------------------------------------------------------------------------

enum HotkeyDlgId : int {
    IDC_HK_RESET  = 4001,
    IDC_HK_SAVE   = 4002,
    IDC_HK_CANCEL = 4003,
    IDC_HK_CHANGE0 = 4010,
    IDC_HK_CLEAR0  = 4011,
    IDC_HK_CHANGE1 = 4012,
    IDC_HK_CLEAR1  = 4013,
    IDC_HK_CHANGE2 = 4014,
    IDC_HK_CLEAR2  = 4015,
    IDC_HK_USE_CURRENT = 4020,
    IDC_HK_EDIT_GAIN = 4021,
    IDC_HK_EDIT_AC = 4022,
};

struct HotkeyDlgState {
    HWND hwnd = nullptr;
    HWND btnReset = nullptr;
    HWND btnSave = nullptr;
    HWND btnCancel = nullptr;
    HWND btnChange[3] = {nullptr, nullptr, nullptr};
    HWND btnClear[3] = {nullptr, nullptr, nullptr};
    HWND btnUseCurrent = nullptr;
    HWND editGain = nullptr;
    HWND editAc = nullptr;
    HWND tooltip = nullptr;
    UINT mods[3] = {MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_ALT};
    UINT vk[3] = {'0', 'C', 'R'};
    int capturing = -1;          // row currently capturing a combo, -1 = none
    UINT capPrevMods = 0;
    UINT capPrevVk = 0;
    bool hintWarn = false;
    std::string hint = "Click CHANGE on a row, then press the new key combination. Esc cancels.";
};
HotkeyDlgState gHkDlg;

bool IsModifierVk(UINT vk) {
    return vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
           vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
           vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_LWIN || vk == VK_RWIN;
}

void HotkeyDlgSetHint(HWND hwnd, const std::string& h, bool warn) {
    gHkDlg.hint = h;
    gHkDlg.hintWarn = warn;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void HotkeyDlgEndCapture(HWND hwnd) {
    gHkDlg.capturing = -1;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void HotkeyDlgCaptureKey(HWND hwnd, UINT vk) {
    if (gHkDlg.capturing < 0) {
        if (vk == VK_ESCAPE) SendMessageA(hwnd, WM_CLOSE, 0, 0);
        return;
    }
    int row = gHkDlg.capturing;
    if (vk == VK_ESCAPE) {
        gHkDlg.mods[row] = gHkDlg.capPrevMods;
        gHkDlg.vk[row] = gHkDlg.capPrevVk;
        HotkeyDlgEndCapture(hwnd);
        HotkeyDlgSetHint(hwnd, "Change cancelled. Click CHANGE on a row to set a hotkey.", false);
        return;
    }
    if (IsModifierVk(vk)) return;
    UINT mods = 0;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
    if (GetKeyState(VK_MENU) & 0x8000) mods |= MOD_ALT;
    if (GetKeyState(VK_SHIFT) & 0x8000) mods |= MOD_SHIFT;
    bool isFKey = (vk >= VK_F1 && vk <= VK_F24);
    if (mods == 0 && !isFKey) {
        HotkeyDlgSetHint(hwnd, "Please add Ctrl, Alt or Shift (only F1-F12 can be used without a modifier).", true);
        return;
    }
    if (vk == VK_TAB) {
        HotkeyDlgSetHint(hwnd, "Tab cannot be used as a hotkey. Press another key combination.", true);
        return;
    }
    for (int i = 0; i < HK_COUNT; ++i) {
        if (i != row && gHkDlg.vk[i] != 0 && gHkDlg.vk[i] == vk && gHkDlg.mods[i] == mods) {
            HotkeyDlgSetHint(hwnd, FormatHotkey(mods, vk) + " is already used by \"" + kHkActionName[i] +
                             "\". Press a different combination, or Esc to cancel.", true);
            return;
        }
    }
    gHkDlg.mods[row] = mods;
    gHkDlg.vk[row] = vk;
    HotkeyDlgEndCapture(hwnd);
    HotkeyDlgSetHint(hwnd, std::string(kHkActionName[row]) + " hotkey: " + FormatHotkey(mods, vk) + ". Click SAVE to apply.", false);
}

LRESULT CALLBACK HotkeyDlgButtonSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_GETDLGCODE) {
        LRESULT r = DefSubclassProc(hwnd, msg, wp, lp);
        if (gHkDlg.capturing >= 0) r |= DLGC_WANTALLKEYS;
        return r;
    }
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && gHkDlg.capturing >= 0) {
        if (gHkDlg.hwnd) HotkeyDlgCaptureKey(gHkDlg.hwnd, static_cast<UINT>(wp));
        return 0;
    }
    if ((msg == WM_SYSCHAR || msg == WM_CHAR) && gHkDlg.capturing >= 0) return 0;
    return DefSubclassProc(hwnd, msg, wp, lp);
}

int HotkeyDlgReadPct(HWND edit, int fallback) {
    int v = 0;
    if (ReadPctEditText(edit, v)) return std::clamp(v, 0, 100);
    return fallback;
}

LRESULT CALLBACK HotkeyDlgWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            gHkDlg.hwnd = hwnd;
            for (int i = 0; i < HK_COUNT; ++i) {
                gHkDlg.mods[i] = gApp.cfg.hkMods[i];
                gHkDlg.vk[i] = gApp.cfg.hkVk[i];
            }
            gHkDlg.capturing = -1;
            gHkDlg.hintWarn = false;
            gHkDlg.hint = "Click CHANGE on a row, then press the new key combination. Esc cancels.";
            TryEnableDarkTitleBar(hwnd);
            for (int i = 0; i < HK_COUNT; ++i) {
                int y = S(52) + i * S(40);
                gHkDlg.btnChange[i] = CreateOwnerBtn(hwnd, "CHANGE", IDC_HK_CHANGE0 + i * 2, S(366), y + S(1), S(84), S(26));
                gHkDlg.btnClear[i] = CreateOwnerBtn(hwnd, "CLEAR", IDC_HK_CLEAR0 + i * 2, S(458), y + S(1), S(72), S(26));
            }
            gHkDlg.editGain = CreatePctEdit(hwnd, IDC_HK_EDIT_GAIN, S(116), S(214), S(48), S(28), gApp.cfg.customTargetGain);
            gHkDlg.editAc = CreatePctEdit(hwnd, IDC_HK_EDIT_AC, S(292), S(214), S(48), S(28), gApp.cfg.customTargetAc);
            MakeDarkEdit(gHkDlg.editGain, true);
            MakeDarkEdit(gHkDlg.editAc, true);
            gHkDlg.btnUseCurrent = CreateOwnerBtn(hwnd, "USE CURRENT", IDC_HK_USE_CURRENT, S(396), S(213), S(134), S(30));

            int y = S(312);
            gHkDlg.btnReset = CreateOwnerBtn(hwnd, "RESET DEFAULTS", IDC_HK_RESET, S(20), y, S(150), S(30));
            gHkDlg.btnSave = CreateOwnerBtn(hwnd, "SAVE", IDC_HK_SAVE, S(326), y, S(96), S(30));
            gHkDlg.btnCancel = CreateOwnerBtn(hwnd, "CANCEL", IDC_HK_CANCEL, S(434), y, S(96), S(30));

            HWND subs[] = {gHkDlg.btnReset, gHkDlg.btnSave, gHkDlg.btnCancel, gHkDlg.btnUseCurrent,
                           gHkDlg.btnChange[0], gHkDlg.btnChange[1], gHkDlg.btnChange[2],
                           gHkDlg.btnClear[0], gHkDlg.btnClear[1], gHkDlg.btnClear[2],
                           gHkDlg.editGain, gHkDlg.editAc};
            for (HWND h : subs) SetWindowSubclass(h, HotkeyDlgButtonSubclassProc, 1, 0);

            gHkDlg.tooltip = CreateWindowExA(WS_EX_TOPMOST, TOOLTIPS_CLASSA, nullptr,
                                             WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                             CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                             hwnd, nullptr, GetModuleHandleA(nullptr), nullptr);
            if (gHkDlg.tooltip) {
                SendMessageA(gHkDlg.tooltip, TTM_SETMAXTIPWIDTH, 0, S(340));
                SendMessageA(gHkDlg.tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 350);
                SendMessageA(gHkDlg.tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 32767);
                const char* chTips[3] = {
                    "Change the 0% FFB hotkey: click, then press the new combination (Ctrl/Alt/Shift + a key, or F1-F12 alone). Esc cancels.",
                    "Change the Custom FFB hotkey: click, then press the new combination (Ctrl/Alt/Shift + a key, or F1-F12 alone). Esc cancels.",
                    "Change the Original / Driver FFB hotkey: click, then press the new combination (Ctrl/Alt/Shift + a key, or F1-F12 alone). Esc cancels."};
                for (int i = 0; i < HK_COUNT; ++i) {
                    AddDialogTooltip(gHkDlg.tooltip, gHkDlg.btnChange[i], chTips[i]);
                    AddDialogTooltip(gHkDlg.tooltip, gHkDlg.btnClear[i], "Clears this hotkey so the action has no shortcut. Click SAVE to apply.");
                }
                AddDialogTooltip(gHkDlg.tooltip, gHkDlg.editGain, "Custom FFB target: FFB Gain percentage (0 to 100) applied by the Custom FFB hotkey.");
                AddDialogTooltip(gHkDlg.tooltip, gHkDlg.editAc, "Custom FFB target: Auto-Center percentage (0 to 100) applied by the Custom FFB hotkey.");
                AddDialogTooltip(gHkDlg.tooltip, gHkDlg.btnUseCurrent, "Copies the main window's current FFB Gain and Auto-Center slider values into the Custom FFB target.");
                AddDialogTooltip(gHkDlg.tooltip, gHkDlg.btnReset, "Resets the three hotkeys to Ctrl+Alt+0, Ctrl+Alt+C and Ctrl+Alt+R. Click SAVE to apply.");
                AddDialogTooltip(gHkDlg.tooltip, gHkDlg.btnSave, "Saves the hotkeys and the Custom FFB target, and registers them.");
                AddDialogTooltip(gHkDlg.tooltip, gHkDlg.btnCancel, "Closes without saving.");
            }
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_GETDLGCODE:
            return DLGC_WANTALLKEYS;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            HotkeyDlgCaptureKey(hwnd, static_cast<UINT>(wp));
            return 0;
        case WM_SYSCHAR:
        case WM_CHAR:
            return 0;
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, kColCyan);
            SetBkColor(hdc, RGB(14, 17, 23));
            return reinterpret_cast<LRESULT>(gApp.brushPctBg);
        }
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            if (dis->CtlType == ODT_BUTTON) { DrawOwnerButton(dis); return TRUE; }
            break;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdcScreen = BeginPaint(hwnd, &ps);
            RECT cr{};
            GetClientRect(hwnd, &cr);
            int W = cr.right - cr.left;
            int H = cr.bottom - cr.top;
            HDC hdc = CreateCompatibleDC(hdcScreen);
            HBITMAP bmp = CreateCompatibleBitmap(hdcScreen, W, H);
            HGDIOBJ oldBmp = SelectObject(hdc, bmp);
            FillRect(hdc, &cr, gApp.brushBg);
            RECT topBar{0, 0, W, S(4)};
            HBRUSH rb = CreateSolidBrush(kColRed);
            FillRect(hdc, &topBar, rb);
            DeleteObject(rb);

            auto cardTitle = [&](RECT card, const char* title) {
                FillRoundedRect(hdc, card, S(10), kColCard, kColCardBorder, S(1));
                RECT pip{card.left + S(14), card.top + S(12), card.left + S(17), card.top + S(23)};
                HBRUSH pb = CreateSolidBrush(kColRed);
                FillRect(hdc, &pip, pb);
                DeleteObject(pb);
                SelectObject(hdc, gApp.fontSection);
                SetTextColor(hdc, kColTextSilver);
                TextOutA(hdc, card.left + S(24), card.top + S(10), title, static_cast<int>(std::strlen(title)));
            };
            SetBkMode(hdc, TRANSPARENT);
            HGDIOBJ oldFont = SelectObject(hdc, gApp.fontSection);

            RECT card1{S(16), S(14), W - S(16), S(180)};
            cardTitle(card1, "GLOBAL HOTKEYS");
            for (int i = 0; i < HK_COUNT; ++i) {
                int y = S(52) + i * S(40);
                SelectObject(hdc, gApp.fontUi);
                SetTextColor(hdc, kColTextPrimary);
                RECT lr{S(32), y, S(200), y + S(28)};
                DrawTextA(hdc, kHkActionName[i], -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                RECT chip{S(210), y + S(1), S(354), y + S(27)};
                bool cap = (gHkDlg.capturing == i);
                bool none = (gHkDlg.vk[i] == 0);
                FillRoundedRect(hdc, chip, S(6), RGB(14, 17, 23), cap ? kColRed : kColBtnBorder, S(1));
                std::string text = cap ? "Press keys..." : (none ? "Not set" : FormatHotkey(gHkDlg.mods[i], gHkDlg.vk[i]));
                SelectObject(hdc, gApp.fontUiBold);
                SetTextColor(hdc, cap ? kColRed : (none ? kColTextMuted : kColCyan));
                DrawTextA(hdc, text.c_str(), -1, &chip, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            }

            RECT card2{S(16), S(190), W - S(16), S(258)};
            cardTitle(card2, "CUSTOM FFB TARGET");
            SelectObject(hdc, gApp.fontUi);
            SetTextColor(hdc, kColTextSilver);
            RECT g1{S(32), S(214), S(112), S(242)};
            DrawTextA(hdc, "FFB Gain", -1, &g1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT a1{S(206), S(214), S(288), S(242)};
            DrawTextA(hdc, "Auto-Center", -1, &a1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, gApp.fontUiBold);
            SetTextColor(hdc, kColCyan);
            RECT p1{S(170), S(214), S(186), S(242)};
            DrawTextA(hdc, "%", -1, &p1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT p2{S(346), S(214), S(362), S(242)};
            DrawTextA(hdc, "%", -1, &p2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, gApp.fontSmall);
            SetTextColor(hdc, gHkDlg.hintWarn ? kColAmber : kColTextMuted);
            RECT rh{S(24), S(266), W - S(24), S(306)};
            DrawTextA(hdc, gHkDlg.hint.c_str(), -1, &rh, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);

            SelectObject(hdc, oldFont);
            BitBlt(hdcScreen, 0, 0, W, H, hdc, 0, 0, SRCCOPY);
            SelectObject(hdc, oldBmp);
            DeleteObject(bmp);
            DeleteDC(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if ((id == IDC_HK_EDIT_GAIN || id == IDC_HK_EDIT_AC) && code == EN_KILLFOCUS) {
                HWND e = reinterpret_cast<HWND>(lp);
                int v = 0;
                if (ReadPctEditText(e, v) && (v < 0 || v > 100)) SetPctEditText(e, std::clamp(v, 0, 100));
                return 0;
            }
            if (code == BN_CLICKED) {
                for (int i = 0; i < HK_COUNT; ++i) {
                    if (id == IDC_HK_CHANGE0 + i * 2) {
                        if (gHkDlg.capturing >= 0 && gHkDlg.capturing != i) {
                            int prev = gHkDlg.capturing;
                            gHkDlg.mods[prev] = gHkDlg.capPrevMods;
                            gHkDlg.vk[prev] = gHkDlg.capPrevVk;
                        }
                        gHkDlg.capturing = i;
                        gHkDlg.capPrevMods = gHkDlg.mods[i];
                        gHkDlg.capPrevVk = gHkDlg.vk[i];
                        SetFocus(hwnd);
                        HotkeyDlgSetHint(hwnd, std::string("Press the new combination for \"") + kHkActionName[i] + "\" (e.g. Ctrl+Shift+K or F9). Esc cancels.", false);
                        return 0;
                    }
                    if (id == IDC_HK_CLEAR0 + i * 2) {
                        if (gHkDlg.capturing == i) gHkDlg.capturing = -1;
                        gHkDlg.vk[i] = 0;
                        HotkeyDlgSetHint(hwnd, std::string(kHkActionName[i]) + " hotkey cleared. Click SAVE to apply.", false);
                        return 0;
                    }
                }
                if (id == IDC_HK_USE_CURRENT) {
                    SetPctEditText(gHkDlg.editGain, gApp.cfg.customGain);
                    SetPctEditText(gHkDlg.editAc, gApp.cfg.customAutocenter);
                    HotkeyDlgSetHint(hwnd, "Custom FFB target set to the current slider values (" +
                                     std::to_string(gApp.cfg.customGain) + "% / " + std::to_string(gApp.cfg.customAutocenter) + "%). Click SAVE to apply.", false);
                    return 0;
                }
                if (id == IDC_HK_RESET) {
                    gHkDlg.capturing = -1;
                    for (int i = 0; i < HK_COUNT; ++i) {
                        gHkDlg.mods[i] = MOD_CONTROL | MOD_ALT;
                        gHkDlg.vk[i] = kHkDefaultVk[i];
                    }
                    HotkeyDlgSetHint(hwnd, "Reset to defaults: Ctrl+Alt+0, Ctrl+Alt+C, Ctrl+Alt+R. Click SAVE to apply.", false);
                    return 0;
                }
                if (id == IDC_HK_CANCEL) {
                    SendMessageA(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                }
                if (id == IDC_HK_SAVE) {
                    if (gHkDlg.capturing >= 0) {
                        HotkeyDlgSetHint(hwnd, "Finish the hotkey change first: press a combination, or Esc to cancel.", true);
                        return 0;
                    }
                    for (int i = 0; i < HK_COUNT; ++i) {
                        for (int j = i + 1; j < HK_COUNT; ++j) {
                            if (gHkDlg.vk[i] != 0 && gHkDlg.vk[i] == gHkDlg.vk[j] && gHkDlg.mods[i] == gHkDlg.mods[j]) {
                                HotkeyDlgSetHint(hwnd, std::string("\"") + kHkActionName[i] + "\" and \"" + kHkActionName[j] +
                                                 "\" share " + FormatHotkey(gHkDlg.mods[i], gHkDlg.vk[i]) + ". Give each action its own combination.", true);
                                return 0;
                            }
                        }
                    }
                    UINT oldMods[3], oldVk[3];
                    for (int i = 0; i < HK_COUNT; ++i) {
                        oldMods[i] = gApp.cfg.hkMods[i];
                        oldVk[i] = gApp.cfg.hkVk[i];
                        gApp.cfg.hkMods[i] = gHkDlg.mods[i];
                        gApp.cfg.hkVk[i] = gHkDlg.vk[i];
                    }
                    gApp.cfg.customTargetGain = HotkeyDlgReadPct(gHkDlg.editGain, gApp.cfg.customTargetGain);
                    gApp.cfg.customTargetAc = HotkeyDlgReadPct(gHkDlg.editAc, gApp.cfg.customTargetAc);
                    ApplyHotkeySetting(gApp.hwnd, false);
                    std::string failed;
                    if (gApp.cfg.hotkeyEnabled) {
                        for (int i = 0; i < HK_COUNT; ++i) {
                            bool changed = oldMods[i] != gApp.cfg.hkMods[i] || oldVk[i] != gApp.cfg.hkVk[i];
                            if (changed && gApp.cfg.hkVk[i] != 0 && !gApp.hkRegistered[i]) {
                                failed += (failed.empty() ? "" : ", ") + std::string(kHkActionName[i]) + " = " + ActionHotkeyText(i);
                                gApp.cfg.hkMods[i] = oldMods[i];
                                gApp.cfg.hkVk[i] = oldVk[i];
                            }
                        }
                        if (!failed.empty()) ApplyHotkeySetting(gApp.hwnd, false);
                    }
                    SaveConfig();
                    UpdateHotkeyCheckboxLabel();
                    RefreshHotkeyTooltip();
                    if (!failed.empty()) {
                        AppendLog("[!] Hotkey(s) could not be registered (already in use by another app): " + failed + ". Previous combination(s) kept.");
                        for (int i = 0; i < HK_COUNT; ++i) {
                            gHkDlg.mods[i] = gApp.cfg.hkMods[i];
                            gHkDlg.vk[i] = gApp.cfg.hkVk[i];
                        }
                        HotkeyDlgSetHint(hwnd, "Could not register: " + failed + " (probably used by another app). Previous combination(s) kept.", true);
                        return 0;
                    }
                    std::string summary;
                    for (int i = 0; i < HK_COUNT; ++i) summary += (i ? ", " : "") + std::string(kHkActionName[i]) + " = " + ActionHotkeyText(i);
                    AppendLog("Global hotkeys saved: " + summary + ". Custom FFB target: " + CustomTargetText() +
                              (gApp.cfg.hotkeyEnabled ? "." : " (hotkeys are currently disabled; enable the Hotkeys checkbox to use them)."));
                    SendMessageA(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                }
            }
            break;
        }
        case WM_CLOSE:
            EnableWindow(gApp.hwnd, TRUE);
            SetForegroundWindow(gApp.hwnd);
            DestroyWindow(hwnd);
            gHkDlg = {};
            ApplyHotkeySetting(gApp.hwnd, false);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void OpenHotkeyDialog(HWND parent) {
    static bool registered = false;
    const char* cls = "TMFFBZeroHotkeyDlg";
    if (!registered) {
        WNDCLASSEXA wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = HotkeyDlgWndProc;
        wc.hInstance = GetModuleHandleA(nullptr);
        wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(kAppIconId));
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.lpszClassName = cls;
        if (RegisterClassExA(&wc)) registered = true;
    }
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    RECT rc{0, 0, S(550), S(360)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    RECT pr{};
    GetWindowRect(parent, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    // Suspend the global hotkeys while the dialog is open, so pressing an existing
    // combination during key capture reaches the dialog (conflict detection) instead
    // of triggering the action. Re-registered in WM_CLOSE.
    for (int i = 0; i < HK_COUNT; ++i) {
        if (gApp.hkRegistered[i]) {
            UnregisterHotKey(parent, kHkIds[i]);
            gApp.hkRegistered[i] = false;
        }
    }
    EnableWindow(parent, FALSE);
    HWND dlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME, cls, "Configure Global Hotkeys",
        style, x, y, w, h, parent, nullptr, GetModuleHandleA(nullptr), nullptr);
    if (!dlg) {
        EnableWindow(parent, TRUE);
        return;
    }
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
    SetFocus(dlg);
}

void OpenGameProfilesDialog(HWND parent) {
    static bool registered = false;
    const char* cls = "TMFFBZeroProfilesDlg";
    if (!registered) {
        WNDCLASSEXA wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ProfilesWndProc;
        wc.hInstance = GetModuleHandleA(nullptr);
        wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(kAppIconId));
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.lpszClassName = cls;
        if (RegisterClassExA(&wc)) registered = true;
    }

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    RECT rc{0, 0, S(700), S(486)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    RECT pr{};
    GetWindowRect(parent, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    EnableWindow(parent, FALSE);
    HWND dlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME, cls, "Game Profiles & Driving Game Scanner",
        style, x, y, w, h, parent, nullptr, GetModuleHandleA(nullptr), nullptr);
    if (!dlg) {
        EnableWindow(parent, TRUE);
        return;
    }
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
}

// -----------------------------------------------------------------------------
// Main Window Child Controls & WndProc
// -----------------------------------------------------------------------------

void CreateChildControls(HWND hwnd) {
    RECT client{};
    GetClientRect(hwnd, &client);
    int W = client.right - client.left;
    int H = client.bottom - client.top;

    int pad = S(16);
    int cardW = W - pad * 2;
    int innerX = pad + S(14);
    int innerW = cardW - S(28);
    int gap = S(10);

    // Card 1: Device Dropdown + Rescan
    int rescanW = S(96);
    gApp.comboDevice = CreateWindowExA(
        0, "COMBOBOX", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
        innerX, S(122), innerW - rescanW - gap, S(220),
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_COMBO_DEVICE)),
        GetModuleHandleA(nullptr), nullptr);
    SendMessageA(gApp.comboDevice, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontUi), TRUE);
    SendMessageA(gApp.comboDevice, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(22));
    SendMessageA(gApp.comboDevice, CB_SETITEMHEIGHT, 0, S(24));
    SetWindowSubclass(gApp.comboDevice, DarkComboSubclassProc, 8, 0);

    gApp.btnRescan = CreateOwnerBtn(
        hwnd, "RESCAN", IDC_BTN_RESCAN,
        innerX + innerW - rescanW, S(122), rescanW, S(28));

    // Card 2: Force Feedback Controls
    int btnY1 = S(218);
    int btnH1 = S(36);
    gApp.btnRawHid = CreateOwnerBtn(
        hwnd, "KILL FFB \x97 RAW HID (0%)   \x95   ALL GAMES, NO LOCK", IDC_BTN_RAWHID,
        innerX, btnY1, innerW, btnH1);

    int halfW = (innerW - gap) / 2;
    int btnY2 = btnY1 + btnH1 + S(8);
    int btnH2 = S(30);
    gApp.btnDiOnce = CreateOwnerBtn(
        hwnd, "KILL FFB \x97 DIRECTINPUT ONE-SHOT", IDC_BTN_DI_ONCE,
        innerX, btnY2, halfW, btnH2);
    gApp.btnDiHold = CreateOwnerBtn(
        hwnd, "HOLD FFB OFF (BACKGROUND)", IDC_BTN_DI_HOLD,
        innerX + halfW + gap, btnY2, innerW - halfW - gap, btnH2);

    int btnY3 = btnY2 + btnH2 + S(8);
    int thirdW = (innerW - gap * 2) / 3;
    gApp.btnRestore = CreateOwnerBtn(
        hwnd, "RESTORE NORMAL FFB", IDC_BTN_RESTORE,
        innerX, btnY3, thirdW, btnH2);
    gApp.btnDiag = CreateOwnerBtn(
        hwnd, "COPY DIAGNOSTICS", IDC_BTN_DIAG,
        innerX + thirdW + gap, btnY3, thirdW, btnH2);
    gApp.btnReport = CreateOwnerBtn(
        hwnd, "REPORT ISSUE", IDC_BTN_REPORT,
        innerX + (thirdW + gap) * 2, btnY3, innerW - (thirdW + gap) * 2, btnH2);

    // Card 3: Custom Strength Sliders + Apply Custom (28px rows)
    int sliderX = pad + S(104);
    int applyW = S(132);
    int pctW = S(44);
    int pctEditX = pad + cardW - S(206);
    int sliderW = pctEditX - S(10) - sliderX;

    gApp.sliderGain = CreateWindowExA(
        0, TRACKBAR_CLASSA, "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
        sliderX, S(382), sliderW, S(28),
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SLIDER_GAIN)),
        GetModuleHandleA(nullptr), nullptr);
    SendMessageA(gApp.sliderGain, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    SetWindowSubclass(gApp.sliderGain, SliderSubclassProc, 9, 0);
    SendMessageA(gApp.sliderGain, TBM_SETPOS, TRUE, gApp.cfg.customGain);
    InvalidateRect(gApp.sliderGain, nullptr, FALSE);

    gApp.sliderAutocenter = CreateWindowExA(
        0, TRACKBAR_CLASSA, "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
        sliderX, S(416), sliderW, S(28),
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SLIDER_AUTOCENTER)),
        GetModuleHandleA(nullptr), nullptr);
    SendMessageA(gApp.sliderAutocenter, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    SetWindowSubclass(gApp.sliderAutocenter, SliderSubclassProc, 9, 0);
    SendMessageA(gApp.sliderAutocenter, TBM_SETPOS, TRUE, gApp.cfg.customAutocenter);
    InvalidateRect(gApp.sliderAutocenter, nullptr, FALSE);

    gApp.editGainPct = CreatePctEdit(hwnd, IDC_EDIT_GAIN_PCT, pctEditX, S(382), pctW, S(28), gApp.cfg.customGain);
    gApp.editAcPct = CreatePctEdit(hwnd, IDC_EDIT_AC_PCT, pctEditX, S(416), pctW, S(28), gApp.cfg.customAutocenter);
    MakeDarkEdit(gApp.editGainPct, true);
    MakeDarkEdit(gApp.editAcPct, true);

    // APPLY CUSTOM: 30px tall, vertically centered between the two 28px rows.
    gApp.btnApplyCustom = CreateOwnerBtn(
        hwnd, "APPLY CUSTOM", IDC_BTN_APPLY_CUSTOM,
        pad + cardW - S(14) - applyW, S(398), applyW, S(30));

    // Card 4: Automation & Startup - 2x2 toggle grid + Game Profiles
    int profW = S(150);
    int col2X = innerX + S(kAutoCol2Offset);
    int row1Y = S(492);
    int row2Y = S(524);
    int rowH = S(28);
    gApp.chkTray = CreateOwnerBtn(hwnd, "Minimize to tray", IDC_CHK_TRAY, innerX, row1Y, S(220), rowH);
    gApp.chkStartWin = CreateOwnerBtn(hwnd, "Start with Windows", IDC_CHK_START_WIN, col2X, row1Y, S(190), rowH);
    gApp.startWithWindows = ReadStartWithWindows();
    gApp.chkHotkey = CreateOwnerBtn(hwnd, "Hotkeys", IDC_CHK_HOTKEY, innerX, row2Y, S(88), rowH);
    gApp.btnHotkeySet = CreateOwnerBtn(hwnd, "HOTKEYS...", IDC_BTN_HOTKEY_SET, innerX + S(160), row2Y + S(2), S(kChangeBtnW), S(24));
    UpdateHotkeyCheckboxLabel();
    gApp.chkAutoApply = CreateOwnerBtn(hwnd, "Auto-apply on start/plug", IDC_CHK_AUTO_APPLY, col2X, row2Y, S(190), rowH);
    gApp.btnProfiles = CreateOwnerBtn(
        hwnd, "GAME PROFILES...", IDC_BTN_PROFILES,
        innerX + innerW - profW, row1Y + (row2Y + rowH - row1Y - S(30)) / 2, profW, S(30));
    UpdateProfilesButtonLabel();

    // Card 5: Telemetry Log
    int footerH = S(32);
    int logCardY = S(570);
    int logCardH = H - footerH - logCardY - S(10);

    gApp.btnClear = CreateOwnerBtn(
        hwnd, "CLEAR", IDC_BTN_CLEAR,
        pad + cardW - S(14) - S(64), logCardY + S(6), S(64), S(24));

    gApp.btnCheckUpdates = CreateOwnerBtn(
        hwnd, "CHECK UPDATES", IDC_BTN_CHECK_UPDATES,
        pad + cardW - S(14) - S(64) - S(8) - S(130), logCardY + S(6), S(130), S(24));
    UpdateCheckButtonLabel();

    gApp.editLog = CreateWindowExA(
        0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        innerX, logCardY + S(32), innerW, logCardH - S(42),
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDIT_LOG)),
        GetModuleHandleA(nullptr), nullptr);
    SendMessageA(gApp.editLog, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontMono), TRUE);

    CreateTooltips(hwnd);
}

void ShowTrayContextMenu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    bool visible = IsWindowVisible(hwnd) != FALSE;
    AppendMenuA(menu, MF_STRING, IDM_TRAY_SHOW, visible ? "Hide Window" : "Show TM FFB ZERO");
    auto trayLabel = [&](const char* base, int i) {
        std::string t = base;
        if (i == HK_CUSTOM) t += " (" + CustomTargetText() + ")";
        if (gApp.cfg.hkVk[i] != 0) t += "\t" + ActionHotkeyText(i);
        return t;
    };
    {
        std::string t0 = trayLabel("0% FFB", HK_ZERO);
        std::string t1 = trayLabel("Custom FFB", HK_CUSTOM);
        std::string t2 = trayLabel("Original / Driver FFB", HK_ORIGINAL);
        AppendMenuA(menu, MF_STRING, IDM_TRAY_HK_ZERO, t0.c_str());
        AppendMenuA(menu, MF_STRING, IDM_TRAY_HK_CUSTOM, t1.c_str());
        AppendMenuA(menu, MF_STRING, IDM_TRAY_HK_ORIGINAL, t2.c_str());
    }
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(menu, MF_STRING, IDM_TRAY_EXIT, "Exit");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageA(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            gApp.hwnd = hwnd;
            gApp.dpi = QueryWindowDpi(hwnd);
            TryEnableDarkTitleBar(hwnd);
            CreateFontsAndBrushes();
            CreateChildControls(hwnd);

            GUID hidGuid{};
            HidD_GetHidGuid(&hidGuid);
            DEV_BROADCAST_DEVICEINTERFACE_A filter{};
            filter.dbcc_size = sizeof(filter);
            filter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
            filter.dbcc_classguid = hidGuid;
            gApp.hDevNotify = RegisterDeviceNotificationA(hwnd, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);

            HRESULT hr = DirectInput8Create(
                GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A,
                reinterpret_cast<void**>(&gApp.di), nullptr);
            if (FAILED(hr) || !gApp.di) {
                AppendLog("ERROR: DirectInput8Create failed: " + FormatHr(hr));
            } else {
                AppendLog(std::string("TM FFB ZERO ") + kAppVersion + " ready (Unofficial community tool \x97 not affiliated with Thrustmaster).");
                RefreshDeviceList(true);
            }

            if (gApp.cfg.hotkeyEnabled) ApplyHotkeySetting(hwnd, true);
            UpdateWatcherTimer(hwnd);
            SetTimer(hwnd, IDT_UPDATE_STARTUP, 4000, nullptr);
            SetTimer(hwnd, IDT_UPDATE_HOURLY, 60 * 60 * 1000, nullptr);
            if (gApp.cfg.autoApplyOnConnect && !gApp.devices.empty()) {
                bool useCustom = (gApp.cfg.customGain > 0 || gApp.cfg.customAutocenter > 0);
                ActionSmartKillOrCustom(useCustom, "AUTO-APPLY ON STARTUP", false);
            }
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintMainWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_SHOWWINDOW:
            if (wp) SyncStartWithWindows(true);
            break;

        case WM_ACTIVATE:
            if (LOWORD(wp) != WA_INACTIVE) SyncStartWithWindows(true);
            break;

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            if (dis->CtlType == ODT_BUTTON) { DrawOwnerButton(dis); return TRUE; }
            if (dis->CtlType == ODT_COMBOBOX) { DrawOwnerComboItem(dis); return TRUE; }
            break;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            HWND ctrl = reinterpret_cast<HWND>(lp);
            if (ctrl == gApp.editLog) {
                SetTextColor(hdc, kColLogText);
                SetBkColor(hdc, kColLogBg);
                return reinterpret_cast<LRESULT>(gApp.brushLogBg);
            }
            if (ctrl == gApp.sliderGain || ctrl == gApp.sliderAutocenter) {
                SetBkColor(hdc, kColCard);
                return reinterpret_cast<LRESULT>(gApp.brushCard);
            }
            if (ctrl == gApp.editGainPct || ctrl == gApp.editAcPct) {
                SetTextColor(hdc, kColCyan);
                SetBkColor(hdc, RGB(14, 17, 23));
                return reinterpret_cast<LRESULT>(gApp.brushPctBg);
            }
            break;
        }

        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, kColTextPrimary);
            SetBkColor(hdc, kColLogBg);
            return reinterpret_cast<LRESULT>(gApp.brushComboBg);
        }

        case WM_HSCROLL: {
            HWND ctrl = reinterpret_cast<HWND>(lp);
            if (ctrl == gApp.sliderGain) {
                gApp.cfg.customGain = static_cast<int>(SendMessageA(gApp.sliderGain, TBM_GETPOS, 0, 0));
                gApp.updatingControls = true;
                SetPctEditText(gApp.editGainPct, gApp.cfg.customGain);
                gApp.updatingControls = false;
                RECT inv{S(470), S(376), S(600), S(412)};
                InvalidateRect(hwnd, &inv, FALSE);
                return 0;
            }
            if (ctrl == gApp.sliderAutocenter) {
                gApp.cfg.customAutocenter = static_cast<int>(SendMessageA(gApp.sliderAutocenter, TBM_GETPOS, 0, 0));
                gApp.updatingControls = true;
                SetPctEditText(gApp.editAcPct, gApp.cfg.customAutocenter);
                gApp.updatingControls = false;
                RECT inv{S(470), S(410), S(600), S(446)};
                InvalidateRect(hwnd, &inv, FALSE);
                return 0;
            }
            break;
        }

        case WM_SIZE:
            if (wp == SIZE_MINIMIZED && gApp.cfg.minimizeToTray) {
                HideToTray(hwnd);
                return 0;
            }
            break;

        case WM_TRAYICON:
            if (lp == WM_LBUTTONDBLCLK) {
                ShowFromTray(hwnd);
            } else if (lp == WM_RBUTTONUP) {
                ShowTrayContextMenu(hwnd);
            }
            return 0;

        case WM_HOTKEY:
            for (int i = 0; i < HK_COUNT; ++i) {
                if (static_cast<int>(wp) == kHkIds[i]) {
                    std::string src = "HOTKEY " + ActionHotkeyText(i);
                    RunHotkeyAction(i, src.c_str());
                    return 0;
                }
            }
            break;

        case WM_DEVICECHANGE:
            if (wp == DBT_DEVICEARRIVAL || wp == DBT_DEVICEREMOVECOMPLETE || wp == DBT_DEVNODES_CHANGED) {
                SetTimer(hwnd, IDT_DEVICE_DEBOUNCE, 600, nullptr);
            }
            return TRUE;

        case WM_UPDATE_CHECK_DONE:
            HandleUpdateCheckDone(hwnd, wp != 0, reinterpret_cast<tmupdate::CheckResult*>(lp));
            return 0;

        case WM_UPDATE_DOWNLOAD_DONE:
            HandleUpdateDownloadDone(hwnd, reinterpret_cast<DownloadResult*>(lp));
            return 0;

        case WM_TIMER:
            if (wp == IDT_UPDATE_STARTUP) {
                KillTimer(hwnd, IDT_UPDATE_STARTUP);
                MaybeAutoUpdateCheck("startup");
                return 0;
            }
            if (wp == IDT_UPDATE_HOURLY) {
                MaybeAutoUpdateCheck("hourly check");
                return 0;
            }
            if (wp == IDT_GAME_WATCHER) {
                PollGameWatcher();
                return 0;
            }
            if (wp == IDT_HK_BALLOON_CLEANUP) {
                KillTimer(hwnd, IDT_HK_BALLOON_CLEANUP);
                if (gApp.trayAdded && IsWindowVisible(hwnd)) RemoveTrayIcon(hwnd);
                return 0;
            }
            if (wp == IDT_DEVICE_DEBOUNCE) {
                KillTimer(hwnd, IDT_DEVICE_DEBOUNCE);
                size_t prevCount = gApp.devices.size();
                RefreshDeviceList(true);
                if (gApp.cfg.autoApplyOnConnect && gApp.devices.size() > prevCount && !gApp.devices.empty()) {
                    bool useCustom = (gApp.cfg.customGain > 0 || gApp.cfg.customAutocenter > 0);
                    ActionSmartKillOrCustom(useCustom, "AUTO-APPLY ON PLUG-IN", false);
                }
                return 0;
            }
            break;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if ((id == IDC_EDIT_GAIN_PCT || id == IDC_EDIT_AC_PCT) && !gApp.updatingControls) {
                bool isGain = (id == IDC_EDIT_GAIN_PCT);
                HWND edit = isGain ? gApp.editGainPct : gApp.editAcPct;
                HWND slider = isGain ? gApp.sliderGain : gApp.sliderAutocenter;
                int& val = isGain ? gApp.cfg.customGain : gApp.cfg.customAutocenter;
                if (code == EN_CHANGE) {
                    int v = 0;
                    if (ReadPctEditText(edit, v)) {
                        int c = std::clamp(v, 0, 100);
                        val = c;
                        gApp.updatingControls = true;
                        SendMessageA(slider, TBM_SETPOS, TRUE, c);
                        InvalidateRect(slider, nullptr, FALSE);
                        if (c != v) SetPctEditText(edit, c);
                        gApp.updatingControls = false;
                    }
                    return 0;
                }
                if (code == EN_KILLFOCUS) {
                    gApp.updatingControls = true;
                    SetPctEditText(edit, val);
                    gApp.updatingControls = false;
                    return 0;
                }
            }
            if (id == IDC_COMBO_DEVICE && code == CBN_SELCHANGE) {
                int idx = static_cast<int>(SendMessageA(gApp.comboDevice, CB_GETCURSEL, 0, 0));
                if (idx >= 0 && idx < static_cast<int>(gApp.devices.size())) {
                    gApp.selectedIdx = idx;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (id == IDM_TRAY_SHOW) {
                if (IsWindowVisible(hwnd)) HideToTray(hwnd);
                else ShowFromTray(hwnd);
                return 0;
            }
            if (id == IDM_TRAY_TOGGLE) {
                ActionToggleFfbShortcut("TRAY MENU");
                return 0;
            }
            if (id == IDM_TRAY_HK_ZERO || id == IDM_TRAY_HK_CUSTOM || id == IDM_TRAY_HK_ORIGINAL) {
                RunHotkeyAction(id == IDM_TRAY_HK_ZERO ? HK_ZERO : (id == IDM_TRAY_HK_CUSTOM ? HK_CUSTOM : HK_ORIGINAL), "TRAY MENU");
                return 0;
            }
            if (id == IDM_TRAY_EXIT) {
                SendMessageA(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            if (code == BN_CLICKED) {
                switch (id) {
                    case IDC_BTN_RESCAN:  RefreshDeviceList(true); break;
                    case IDC_BTN_RAWHID:  ActionRawHidApply(0, 0, "KILL FFB: RAW HID 0%"); break;
                    case IDC_BTN_DI_ONCE: ActionDirectInputOneShot(); break;
                    case IDC_BTN_DI_HOLD: ActionToggleHoldLock(); break;
                    case IDC_BTN_RESTORE: ActionRestoreNormalFfb(); break;
                    case IDC_BTN_DIAG:    ActionCopyDiagnostics(); break;
                    case IDC_BTN_REPORT:  ActionReportIssue(); break;
                    case IDC_BTN_APPLY_CUSTOM:
                        SaveConfig();
                        ActionRawHidApply(gApp.cfg.customGain, gApp.cfg.customAutocenter, "APPLY CUSTOM RAW HID");
                        break;
                    case IDC_CHK_TRAY:
                        gApp.cfg.minimizeToTray = !gApp.cfg.minimizeToTray;
                        InvalidateRect(gApp.chkTray, nullptr, FALSE);
                        SaveConfig();
                        break;
                    case IDC_CHK_HOTKEY:
                        gApp.cfg.hotkeyEnabled = !gApp.cfg.hotkeyEnabled;
                        InvalidateRect(gApp.chkHotkey, nullptr, FALSE);
                        ApplyHotkeySetting(hwnd, true);
                        SaveConfig();
                        break;
                    case IDC_CHK_START_WIN: {
                        bool want = !ReadStartWithWindows();
                        if (WriteStartWithWindows(want)) {
                            gApp.startWithWindows = want;
                            AppendLog(want
                                ? "Start with Windows ENABLED (HKCU Run: \"" + CurrentExePath() + "\" --minimized)."
                                : "Start with Windows DISABLED (removed HKCU Run entry \"TM FFB ZERO\").");
                        } else {
                            gApp.startWithWindows = ReadStartWithWindows();
                            AppendLog("[!] Could not update the Start with Windows registry entry (HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run).");
                        }
                        InvalidateRect(gApp.chkStartWin, nullptr, FALSE);
                        break;
                    }
                    case IDC_CHK_AUTO_APPLY:
                        gApp.cfg.autoApplyOnConnect = !gApp.cfg.autoApplyOnConnect;
                        InvalidateRect(gApp.chkAutoApply, nullptr, FALSE);
                        SaveConfig();
                        AppendLog(gApp.cfg.autoApplyOnConnect
                                  ? "Auto-apply on start / wheel plug-in ENABLED."
                                  : "Auto-apply on start / wheel plug-in DISABLED.");
                        break;
                    case IDC_BTN_PROFILES:
                        OpenGameProfilesDialog(hwnd);
                        break;
                    case IDC_BTN_HOTKEY_SET:
                        OpenHotkeyDialog(hwnd);
                        break;
                    case IDC_BTN_CLEAR:
                        SetWindowTextA(gApp.editLog, "");
                        break;
                    case IDC_BTN_CHECK_UPDATES:
                        if (gApp.updateAvailable && !gApp.updateCheckRunning && !gApp.updateDownloadRunning) {
                            std::string m = "A new version of TM FFB ZERO is available!\n\nCurrent version: " + std::string(kAppVersion) +
                                            "\nLatest version:  v" + gApp.latestVersion +
                                            "\n\nDownload and install v" + gApp.latestVersion +
                                            " from GitHub now? The app will restart automatically and keep your saved settings/presets.";
                            if (MessageBoxA(hwnd, m.c_str(), "TM FFB ZERO - Update Available", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                                StartUpdateDownload(hwnd);
                            }
                        } else {
                            StartUpdateCheck(true);
                        }
                        break;
                    default: break;
                }
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            SaveConfig();
            ReleaseHeldLock(true);
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, IDT_GAME_WATCHER);
            KillTimer(hwnd, IDT_DEVICE_DEBOUNCE);
            KillTimer(hwnd, IDT_UPDATE_STARTUP);
            KillTimer(hwnd, IDT_UPDATE_HOURLY);
            if (gApp.hotkeyRegistered) {
                UnregisterHotKey(hwnd, kHotkeyToggleId);
                gApp.hotkeyRegistered = false;
            }
            for (int i = 0; i < HK_COUNT; ++i) {
                if (gApp.hkRegistered[i]) {
                    UnregisterHotKey(hwnd, kHkIds[i]);
                    gApp.hkRegistered[i] = false;
                }
            }
            if (gApp.hDevNotify) {
                UnregisterDeviceNotification(gApp.hDevNotify);
                gApp.hDevNotify = nullptr;
            }
            RemoveTrayIcon(hwnd);
            ReleaseHeldLock(true);
            if (gApp.di) { gApp.di->Release(); gApp.di = nullptr; }
            DestroyFontsAndBrushes();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// -----------------------------------------------------------------------------
// CLI Parsing & Headless Execution
// -----------------------------------------------------------------------------

struct CliOptions {
    bool headless = false;
    bool killHid = false;
    bool killDi = false;
    bool restore = false;
    bool hasGain = false;
    bool hasAutocenter = false;
    int gain = 0;
    int autocenter = 0;
    bool silent = false;
    bool minimized = false;
    bool showHelp = false;
    std::string scanFolder;
    bool checkUpdate = false;
};

std::vector<std::string> SplitCommandLine() {
    std::vector<std::string> args;
    int argc = 0;
    LPWSTR* argvW = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argvW) return args;
    for (int i = 1; i < argc; ++i) {
        int n = WideCharToMultiByte(CP_UTF8, 0, argvW[i], -1, nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            std::string s(static_cast<size_t>(n - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, argvW[i], -1, &s[0], n, nullptr, nullptr);
            args.push_back(s);
        }
    }
    LocalFree(argvW);
    return args;
}

CliOptions ParseCli(const std::vector<std::string>& args) {
    CliOptions opt{};
    for (size_t i = 0; i < args.size(); ++i) {
        std::string a = ToLowerAscii(args[i]);
        if (a == "--kill-hid") { opt.killHid = true; opt.headless = true; }
        else if (a == "--kill-di") { opt.killDi = true; opt.headless = true; }
        else if (a == "--restore") { opt.restore = true; opt.headless = true; }
        else if (a == "--silent") { opt.silent = true; }
        else if (a == "--minimized") { opt.minimized = true; }
        else if (a == "--help" || a == "-h" || a == "/?") { opt.showHelp = true; opt.headless = true; }
        else if (a == "--check-update") { opt.checkUpdate = true; opt.headless = true; }
        else if (a == "--scan-folder" && i + 1 < args.size()) { opt.scanFolder = args[++i]; opt.headless = true; }
        else if (a == "--gain" && i + 1 < args.size()) {
            opt.hasGain = true;
            opt.gain = std::clamp(std::atoi(args[++i].c_str()), 0, 100);
            opt.headless = true;
        } else if (a == "--autocenter" && i + 1 < args.size()) {
            opt.hasAutocenter = true;
            opt.autocenter = std::clamp(std::atoi(args[++i].c_str()), 0, 100);
            opt.headless = true;
        }
    }
    return opt;
}

void EmitCliOutput(const std::string& text, bool silent, bool isHelp) {
    if (silent) return;
    // Honor stdout redirection (e.g. "TM-FFB-Zero.exe --check-update > out.txt" or pipes).
    HANDLE hRedirect = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD ftype = (hRedirect && hRedirect != INVALID_HANDLE_VALUE) ? GetFileType(hRedirect) : FILE_TYPE_UNKNOWN;
    if (ftype == FILE_TYPE_DISK || ftype == FILE_TYPE_PIPE) {
        DWORD written = 0;
        std::string out = text + "\r\n";
        WriteFile(hRedirect, out.data(), static_cast<DWORD>(out.size()), &written, nullptr);
        return;
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        if (hOut && hOut != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            std::string out = "\r\n" + text + "\r\n";
            WriteFile(hOut, out.data(), static_cast<DWORD>(out.size()), &written, nullptr);
        }
        FreeConsole();
    } else if (isHelp) {
        MessageBoxA(nullptr, text.c_str(), "TM FFB ZERO \x97 Command-Line Usage", MB_OK | MB_ICONINFORMATION);
    }
}

int RunHeadlessCli(const CliOptions& opt) {
    if (opt.checkUpdate) {
        tmupdate::CheckResult cr = tmupdate::CheckLatestRelease();
        std::ostringstream oss;
        oss << "TM FFB ZERO " << kAppVersion << " - GitHub update check (1immortal/tm-ffb-zero)\n";
        if (!cr.ok) {
            oss << "Update check failed: " << cr.error;
            EmitCliOutput(oss.str(), opt.silent, false);
            return 1;
        }
        int cmp = tmupdate::CompareVersions(cr.rel.version, kAppVersion);
        oss << "Current version: " << kAppVersion << "\nLatest version:  " << cr.rel.tag << "\n";
        oss << (cmp > 0 ? "Update available." : "You are on the latest version.");
        if (!cr.rel.exeUrl.empty()) oss << "\nDirect .exe asset: " << cr.rel.exeUrl;
        if (!cr.rel.zipUrl.empty()) oss << "\nPortable zip asset: " << cr.rel.zipUrl;
        EmitCliOutput(oss.str(), opt.silent, false);
        return cmp > 0 ? 2 : 0;
    }

    if (!opt.scanFolder.empty()) {
        LoadConfig();
        auto found = tmscanner::ScanFolderForDrivingGames(opt.scanFolder, gApp.cfg.presets);
        for (const auto& gp : found) gApp.cfg.presets.push_back(gp);
        SaveConfig();
        std::ostringstream oss;
        oss << "Scanned " << opt.scanFolder << ": found " << found.size() << " driving game(s)\n";
        for (const auto& gp : found) oss << "  - " << gp.name << " (" << gp.exe << ")\n";
        EmitCliOutput(oss.str(), opt.silent, false);
        return found.empty() ? 1 : 0;
    }

    if (opt.showHelp) {
        const std::string usage =
            std::string("TM FFB ZERO ") + kAppVersion + " (Unofficial Thrustmaster FFB Killswitch)\n"
            "Not affiliated with Thrustmaster / Guillemot Corporation.\n\n"
            "Usage:\n"
            "  TM-FFB-Zero.exe [options]\n\n"
            "Options:\n"
            "  --kill-hid            Send Raw HID 0% gain & 0% autocenter and exit\n"
            "  --gain <0-100>        Send custom Raw HID global gain (0-100%) and exit\n"
            "  --autocenter <0-100>  Send custom Raw HID autocenter (0-100%) and exit\n"
            "  --kill-di             Run DirectInput One-Shot FFB Off and exit\n"
            "  --restore             Restore normal FFB (Raw HID + DirectInput) and exit\n"
            "  --silent              Suppress console/dialog output (exit 0=ok, 1=fail)\n"
            "  --minimized           Launch GUI minimized to the system tray\n"
            "  --scan-folder <path>  Scan a games folder, save discovered presets, and exit\n"
            "  --check-update        Check GitHub Releases (exit 0=up to date, 2=update available, 1=error)\n"
            "  --help                Show this usage summary\n";
        EmitCliOutput(usage, opt.silent, true);
        return 0;
    }

    std::ostringstream log;
    bool ok = false;

    if (opt.restore) {
        bool okHid = SendRawHidLevels(0, 100, 0, false, log);
        bool okDi = false;
        IDirectInput8A* di = nullptr;
        if (SUCCEEDED(DirectInput8Create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION,
                                         IID_IDirectInput8A, reinterpret_cast<void**>(&di), nullptr)) && di) {
            auto devs = EnumerateThrustmasterWheels(di);
            for (const auto& d : devs) {
                if (DirectInputOneShot(di, GetDesktopWindow(), d, true, log)) okDi = true;
            }
            di->Release();
        }
        ok = okHid || okDi;
    } else if (opt.killHid || opt.hasGain || opt.hasAutocenter) {
        int g = opt.hasGain ? opt.gain : 0;
        int ac = opt.hasAutocenter ? opt.autocenter : 0;
        ok = SendRawHidLevels(0, g, ac, true, log);
    } else if (opt.killDi) {
        IDirectInput8A* di = nullptr;
        if (SUCCEEDED(DirectInput8Create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION,
                                         IID_IDirectInput8A, reinterpret_cast<void**>(&di), nullptr)) && di) {
            auto devs = EnumerateThrustmasterWheels(di);
            for (const auto& d : devs) {
                if (DirectInputOneShot(di, GetDesktopWindow(), d, false, log)) ok = true;
            }
            di->Release();
        }
    }

    EmitCliOutput(log.str(), opt.silent, false);
    return ok ? 0 : 1;
}

} // namespace

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    gApp.comInitialized = SUCCEEDED(hrCom);

    CliOptions cli = ParseCli(SplitCommandLine());
    if (cli.headless) {
        int code = RunHeadlessCli(cli);
        if (gApp.comInitialized) CoUninitialize();
        return code;
    }

    LoadConfig();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    const char* kClassName = "TMFFBZeroMainWindow";
    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(kAppIconId));
    wc.hIconSm = LoadIconA(hInst, MAKEINTRESOURCEA(kAppIconId));
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kClassName;
    if (!RegisterClassExA(&wc)) {
        if (gApp.comInitialized) CoUninitialize();
        return 1;
    }

    HDC hdc0 = GetDC(nullptr);
    gApp.dpi = hdc0 ? GetDeviceCaps(hdc0, LOGPIXELSX) : 96;
    if (hdc0) ReleaseDC(nullptr, hdc0);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT rc{0, 0, S(720), S(724)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;

    RECT work{};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    int posX = work.left + ((work.right - work.left) - winW) / 2;
    int posY = work.top + ((work.bottom - work.top) - winH) / 2;

    HWND hwnd = CreateWindowExA(
        0, kClassName, "TM FFB ZERO \x97 Unofficial Thrustmaster FFB Killswitch",
        style, posX, posY, winW, winH, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        if (gApp.comInitialized) CoUninitialize();
        return 1;
    }

    if (cli.minimized) {
        HideToTray(hwnd);
    } else {
        ShowWindow(hwnd, nCmdShow);
        UpdateWindow(hwnd);
    }

    MSG msg{};
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageA(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    if (gApp.comInitialized) CoUninitialize();
    return static_cast<int>(msg.wParam);
}
