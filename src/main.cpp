// TM FFB ZERO \x97 Unofficial Force Feedback Killswitch for Thrustmaster Wheels
// UNOFFICIAL COMMUNITY TOOL \x97 Not affiliated with, endorsed by, or connected to
// Thrustmaster (Guillemot Corporation).
//
// Build (MinGW-w64): make

#define DIRECTINPUT_VERSION 0x0800
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <dinput.h>
#include <setupapi.h>
#include <shellapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr uint16_t kVidThrustmaster = 0x044F;
constexpr int kAppIconId = 101;

// Control IDs
enum ControlId : int {
    IDC_COMBO_DEVICE = 1001,
    IDC_BTN_RESCAN   = 1002,
    IDC_BTN_RAWHID   = 1003,
    IDC_BTN_DI_ONCE  = 1004,
    IDC_BTN_DI_HOLD  = 1005,
    IDC_BTN_RESTORE  = 1006,
    IDC_BTN_DIAG     = 1007,
    IDC_BTN_CLEAR    = 1008,
    IDC_EDIT_LOG     = 1009,
    IDC_BTN_REPORT   = 1010,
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
constexpr COLORREF kColGreenBg      = RGB(12, 54, 34);    // #0C3622 Active lock fill
constexpr COLORREF kColGreenBgHover = RGB(18, 72, 46);    // #12482E Active lock hover
constexpr COLORREF kColAmber        = RGB(255, 179, 0);   // #FFB300 Warning amber
constexpr COLORREF kColCyan         = RGB(56, 189, 248);  // #38BDF8 Ready indicator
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

// Verified Thrustmaster PIDs from Kimplul/hid-tmff2 (using 0x60 output report
// with t300rs_set_gain & t300rs_set_autocenter)
struct KnownWheelSpec {
    uint16_t pid;
    const char* modelName;
    bool rawHid0x60Supported;
    uint16_t rawHidReportBytes; // Total report length including Report ID byte (0x60)
};

constexpr std::array<KnownWheelSpec, 14> kKnownThrustmasterPids = {{
    // Verified in Kimplul/hid-tmff2 (src/hid-tmff2.h + src/tm*/hid-tm*.c)
    { 0xB696, "T248 / T248X (PC Mode)",       true,  64 },
    { 0xB66E, "T300RS (PS3 Normal / PC)",     true,  64 },
    { 0xB66F, "T300RS (PS3 Advanced Mode)",   true,  64 },
    { 0xB66D, "T300RS (PS4 Normal Mode)",     true,  32 },
    { 0xB669, "TX Racing Wheel (PC Mode)",    true,  64 },
    { 0xB689, "TS-PC Racer",                  true,  64 },
    { 0xB692, "TS-XW Racer (PC Mode)",        true,  64 },
    // Other known Thrustmaster wheels (DirectInput FFB Off only \x97 different/unverified HID)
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
    LockActive,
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
    HWND btnClear = nullptr;
    HWND btnReport = nullptr;
    HWND editLog = nullptr;
    HWND tooltip = nullptr;

    int dpi = 96;
    bool comInitialized = false;
    IDirectInput8A* di = nullptr;
    IDirectInputDevice8A* heldDev = nullptr;
    std::string heldDevName;

    std::vector<DeviceInfo> devices;
    int selectedIdx = -1;
    StatusState status = StatusState::NoWheel;
    int hoveredBtnId = 0;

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
    if (first) {
        stamped = ts + "\r\n";
    }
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

void SetStatus(StatusState st) {
    gApp.status = st;
    if (gApp.hwnd) {
        InvalidateRect(gApp.hwnd, nullptr, FALSE);
    }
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
        // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win11 / Win10 2004+), 19 = older Win10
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

    // Strictly Thrustmaster (VID 0x044F) only \x97 ignore all other manufacturers.
    if (vid != kVidThrustmaster) {
        return DIENUM_CONTINUE;
    }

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
    if (SUCCEEDED(hr)) {
        outVal = dip.dwData;
    }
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
        if (!SetupDiGetDeviceInterfaceDetailA(infoSet, &ifaceData, detail, reqSize, nullptr, nullptr)) {
            continue;
        }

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
            if (spec && spec->rawHid0x60Supported) {
                label << "  \x95  Raw HID + DI";
            } else {
                label << "  \x95  DirectInput";
            }
            SendMessageA(gApp.comboDevice, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(label.str().c_str()));
            if (d.pid == 0xB696) bestIdx = static_cast<int>(i);
            else if (d.hasFfb && !gApp.devices[static_cast<size_t>(bestIdx)].hasFfb) bestIdx = static_cast<int>(i);
        }
        gApp.selectedIdx = bestIdx;
        SendMessageA(gApp.comboDevice, CB_SETCURSEL, static_cast<WPARAM>(bestIdx), 0);
        if (!gApp.heldDev) SetStatus(StatusState::Ready);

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

void ActionRawHidKill() {
    std::ostringstream log;
    log << "--- KILL FFB: RAW HID (0x60 Gain=0 + Autocenter=0) ---\n";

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
            return;
        }
        filterPid = sel->pid;
        log << "Target: " << spec->modelName << " [044F:" << Hex16(sel->pid)
            << "], Report 0x60 (" << spec->rawHidReportBytes << " bytes)\n";
    } else {
        log << "No DirectInput wheel selected \x97 scanning all VID 0x044F HID interfaces for verified hid-tmff2 PIDs...\n";
    }

    auto hids = EnumerateThrustmasterHid();
    if (hids.empty()) {
        log << "No Thrustmaster HID interfaces (VID 0x044F) found.";
        AppendLog(log.str());
        return;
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

        std::vector<uint8_t> rptGain0(spec->rawHidReportBytes, 0);
        rptGain0[0] = 0x60;
        rptGain0[1] = 0x02; // cmd: set gain
        rptGain0[2] = 0x00; // gain = 0%

        std::vector<uint8_t> rptAcEnable(spec->rawHidReportBytes, 0);
        rptAcEnable[0] = 0x60;
        rptAcEnable[1] = 0x08; // cmd: autocenter
        rptAcEnable[2] = 0x04; // code: enable custom autocenter override
        rptAcEnable[3] = 0x01; // LE u16 = 0x0001
        rptAcEnable[4] = 0x00;

        std::vector<uint8_t> rptAcZero(spec->rawHidReportBytes, 0);
        rptAcZero[0] = 0x60;
        rptAcZero[1] = 0x08; // cmd: autocenter
        rptAcZero[2] = 0x03; // code: autocenter strength
        rptAcZero[3] = 0x00; // LE u16 = 0x0000
        rptAcZero[4] = 0x00;

        bool ok1 = SendHidOutputReport(h, rptGain0, "Gain=0% (60 02 00)", log);
        bool ok2 = SendHidOutputReport(h, rptAcEnable, "AC-Override (60 08 04 01 00)", log);
        bool ok3 = SendHidOutputReport(h, rptAcZero, "AC=0 (60 08 03 00 00)", log);
        CloseHandle(h);

        if (ok1 && ok2 && ok3) {
            ++succeeded;
            log << "  ==> SUCCESS: All 3 raw HID commands accepted! Test turning the wheel.";
        }
    }

    if (attempted == 0) {
        log << "No matching verified Thrustmaster HID interface with the expected output report length was exposed.\n"
            << "Thrustmaster's Windows driver may filter vendor HID \x97 click COPY DIAGNOSTICS to inspect, or use DirectInput mode.";
    } else if (succeeded > 0 && !gApp.heldDev) {
        SetStatus(StatusState::FfbOff);
    }

    AppendLog(log.str());
}

void ActionDirectInputOneShot() {
    const DeviceInfo* sel = CurrentDevice();
    if (!sel) {
        AppendLog("No Thrustmaster wheel selected. Connect your wheel and click Rescan.");
        return;
    }
    if (gApp.heldDev) {
        ReleaseHeldLock();
    }

    std::ostringstream log;
    log << "--- KILL FFB: DIRECTINPUT ONE-SHOT (" << sel->inst.tszProductName << ") ---\n";

    IDirectInputDevice8A* dev = nullptr;
    HRESULT hr = gApp.di->CreateDevice(sel->inst.guidInstance, &dev, nullptr);
    log << "  CreateDevice:                         " << FormatHr(hr) << "\n";
    if (FAILED(hr) || !dev) {
        AppendLog(log.str());
        return;
    }

    hr = dev->SetDataFormat(&c_dfDIJoystick2);
    log << "  SetDataFormat(c_dfDIJoystick2):       " << FormatHr(hr) << "\n";

    hr = dev->SetCooperativeLevel(gApp.hwnd, DISCL_EXCLUSIVE | DISCL_BACKGROUND);
    log << "  SetCooperativeLevel(EXCLUSIVE|BG):    " << FormatHr(hr) << "\n";
    if (FAILED(hr)) {
        log << "  [!] Close any game or Thrustmaster Control Panel holding exclusive access and retry.";
        dev->Release();
        AppendLog(log.str());
        return;
    }

    hr = SetDwordProp(dev, DIPROP_AUTOCENTER, DIPROPAUTOCENTER_OFF);
    log << "  SetProperty(AUTOCENTER = OFF):        " << FormatHr(hr) << "\n";

    hr = SetDwordProp(dev, DIPROP_FFGAIN, 0);
    log << "  SetProperty(FFGAIN = 0):              " << FormatHr(hr) << "\n";

    hr = dev->Acquire();
    log << "  Acquire():                            " << FormatHr(hr) << "\n";
    bool ok = false;
    if (SUCCEEDED(hr)) {
        HRESULT hrS = dev->SendForceFeedbackCommand(DISFFC_STOPALL);
        log << "  SendForceFeedbackCommand(STOPALL):    " << FormatHr(hrS) << "\n";

        HRESULT hrA = dev->SendForceFeedbackCommand(DISFFC_SETACTUATORSOFF);
        log << "  SendForceFeedbackCommand(ACTUATORSOFF):" << FormatHr(hrA) << "\n";

        HRESULT hrG2 = SetDwordProp(dev, DIPROP_FFGAIN, 0);
        log << "  SetProperty(FFGAIN = 0, acquired):    " << FormatHr(hrG2) << "\n";

        HRESULT hrU = dev->Unacquire();
        log << "  Unacquire():                          " << FormatHr(hrU) << "\n";
        ok = SUCCEEDED(hrA) || SUCCEEDED(hrG2);
    }

    dev->Release();
    if (ok) {
        log << "  ==> One-shot DirectInput FFB Off complete (wheel released for games).";
        SetStatus(StatusState::FfbOff);
    }
    AppendLog(log.str());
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
    if (FAILED(hr) || !dev) {
        AppendLog(log.str());
        return;
    }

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
    if (FAILED(hr)) {
        dev->Release();
        AppendLog(log.str());
        return;
    }

    log << "  SendForceFeedbackCommand(STOPALL):    "
        << FormatHr(dev->SendForceFeedbackCommand(DISFFC_STOPALL)) << "\n";
    log << "  SendForceFeedbackCommand(ACTUATORSOFF):"
        << FormatHr(dev->SendForceFeedbackCommand(DISFFC_SETACTUATORSOFF)) << "\n";
    log << "  SetProperty(FFGAIN = 0, acquired):    "
        << FormatHr(SetDwordProp(dev, DIPROP_FFGAIN, 0)) << "\n";

    gApp.heldDev = dev;
    gApp.heldDevName = sel->inst.tszProductName;
    log << "  ==> LOCK ACTIVE: Holding wheel in background with actuators OFF. Click again to release.";
    SetStatus(StatusState::LockActive);
    AppendLog(log.str());
}

void ActionRestoreNormalFfb() {
    if (gApp.heldDev) {
        ReleaseHeldLock();
    }

    const DeviceInfo* sel = CurrentDevice();
    if (!sel) {
        AppendLog("No Thrustmaster wheel selected. Connect your wheel and click Rescan.");
        return;
    }

    std::ostringstream log;
    log << "--- RESTORE NORMAL FFB (" << sel->inst.tszProductName << ") ---\n";

    IDirectInputDevice8A* dev = nullptr;
    HRESULT hr = gApp.di->CreateDevice(sel->inst.guidInstance, &dev, nullptr);
    log << "  CreateDevice:                         " << FormatHr(hr) << "\n";
    if (FAILED(hr) || !dev) {
        AppendLog(log.str());
        return;
    }

    dev->SetDataFormat(&c_dfDIJoystick2);
    hr = dev->SetCooperativeLevel(gApp.hwnd, DISCL_EXCLUSIVE | DISCL_BACKGROUND);
    log << "  SetCooperativeLevel(EXCLUSIVE|BG):    " << FormatHr(hr) << "\n";
    if (FAILED(hr)) {
        dev->Release();
        AppendLog(log.str());
        return;
    }

    log << "  SetProperty(AUTOCENTER = ON):         "
        << FormatHr(SetDwordProp(dev, DIPROP_AUTOCENTER, DIPROPAUTOCENTER_ON)) << "\n";
    log << "  SetProperty(FFGAIN = 10000):          "
        << FormatHr(SetDwordProp(dev, DIPROP_FFGAIN, 10000)) << "\n";

    hr = dev->Acquire();
    log << "  Acquire():                            " << FormatHr(hr) << "\n";
    if (SUCCEEDED(hr)) {
        log << "  SendForceFeedbackCommand(RESET):      "
            << FormatHr(dev->SendForceFeedbackCommand(DISFFC_RESET)) << "\n";
        log << "  SendForceFeedbackCommand(ACTUATORSON):"
            << FormatHr(dev->SendForceFeedbackCommand(DISFFC_SETACTUATORSON)) << "\n";
        log << "  Unacquire():                          "
            << FormatHr(dev->Unacquire()) << "\n";
    }

    dev->Release();
    log << "  ==> Normal FFB restored. (If you used Raw HID, you can also re-apply strength in Thrustmaster Control Panel or replug USB.)";
    SetStatus(StatusState::Ready);
    AppendLog(log.str());
}

std::string BuildDiagnosticsText() {
    std::ostringstream diag;
    diag << "=== TM FFB ZERO v1.0.3 DIAGNOSTICS (VID 0x044F ONLY) ===\r\n";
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

// The app stores UI text as Windows-1252 (ANSI). Convert to UTF-8 for URLs.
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

constexpr size_t kMaxIssueUrlLength = 3000;

void ActionReportIssue() {
    const std::string diag = BuildDiagnosticsText();
    const std::string logText = GetWindowTextString(gApp.editLog);

    std::string wheel = "No Thrustmaster wheel detected";
    const DeviceInfo* sel = CurrentDevice();
    if (sel) {
        wheel = std::string(sel->inst.tszProductName) + " (044F:" + Hex16(sel->pid) + ")";
    }

    std::string full = diag;
    if (!logText.empty()) {
        full += "\r\n\r\n=== TELEMETRY LOG ===\r\n" + logText;
    }
    bool copied = CopyTextToClipboard(gApp.hwnd, full);

    const std::string title = "TM FFB ZERO v1.0.3 issue: " + wheel;
    const std::string intro =
        "**App version:** v1.0.3\n"
        "**Wheel:** " + wheel + "\n\n"
        "### What happened?\n\n"
        "_Describe the problem here (what you clicked, what you expected, what the wheel did)._\n\n"
        "### Diagnostics\n\n";
    const std::string outro = "\n\n---\n_UNOFFICIAL community tool, not affiliated with Thrustmaster._\n";
    const std::string truncNote =
        "\n\n_[Truncated: the full diagnostics and telemetry log were copied to your clipboard"
        " \x97 paste them here (Ctrl+V).]_";

    const std::string prefix = "https://github.com/1immortal/tm-ffb-zero/issues/new?title=" +
                               PercentEncode(AnsiToUtf8(title)) + "&body=";

    std::string details = AnsiToUtf8(diag);
    std::string norm;
    for (char c : details) if (c != '\r') norm.push_back(c);
    details.swap(norm);

    auto buildBody = [&](const std::string& d, bool truncated) {
        return intro + "```" "text\n" + d + "\n" "```" + (truncated ? truncNote : std::string()) + outro;
    };

    std::string url = prefix + PercentEncode(buildBody(details, false));
    bool truncated = false;
    if (url.size() > kMaxIssueUrlLength) {
        truncated = true;
        size_t keep = details.size();
        while (keep > 0) {
            keep = keep > 40 ? keep - 40 : 0;
            while (keep > 0 && (static_cast<unsigned char>(details[keep]) & 0xC0) == 0x80) --keep;
            url = prefix + PercentEncode(buildBody(details.substr(0, keep), true));
            if (url.size() <= kMaxIssueUrlLength) break;
        }
    }

    std::ostringstream log;
    log << "--- REPORT ISSUE ---\n"
        << "  Wheel: " << wheel << "\n"
        << "  Full diagnostics" << (logText.empty() ? "" : " + telemetry log")
        << (copied ? " copied to clipboard." : ": [!] could not open clipboard.") << "\n"
        << "  Issue URL length: " << url.size() << " chars"
        << (truncated ? " (diagnostics truncated in URL; full text is in the clipboard)" : "") << "\n";

    HINSTANCE res = ShellExecuteA(gApp.hwnd, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    INT_PTR code = reinterpret_cast<INT_PTR>(res);
    if (code > 32) {
        log << "  ==> Opened the pre-filled GitHub issue page in your default browser. Review it and click Submit.";
    } else {
        log << "  [FAIL] ShellExecuteA returned " << code
            << ". Open https://github.com/1immortal/tm-ffb-zero/issues/new manually and paste the diagnostics from your clipboard.";
    }
    AppendLog(log.str());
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

void DrawOwnerButton(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int id = static_cast<int>(dis->CtlID);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool focused = (dis->itemState & ODS_FOCUS) != 0;
    bool hovered = (gApp.hoveredBtnId == id);

    COLORREF bg = kColBtnBg;
    COLORREF border = kColBtnBorder;
    COLORREF textCol = kColTextPrimary;
    HFONT font = gApp.fontUiBold;
    bool hasLeftAccent = false;
    COLORREF accentCol = kColRed;

    if (id == IDC_BTN_RAWHID) {
        bg = pressed ? kColRedPress : (hovered ? kColRedHover : kColRed);
        border = pressed ? kColRedPress : RGB(255, 86, 78);
        font = gApp.fontBtnPrimary;
    } else if (id == IDC_BTN_DI_HOLD && gApp.heldDev != nullptr) {
        bg = pressed ? RGB(8, 38, 24) : (hovered ? kColGreenBgHover : kColGreenBg);
        border = kColGreen;
        textCol = kColGreen;
    } else if (id == IDC_BTN_RESTORE) {
        bg = pressed ? kColBtnPress : (hovered ? kColBtnHover : kColBtnBg);
        border = hovered ? kColAmber : kColBtnBorder;
        hasLeftAccent = true;
        accentCol = kColAmber;
    } else if (id == IDC_BTN_CLEAR) {
        bg = pressed ? kColBg : (hovered ? kColBtnBg : kColCard);
        border = hovered ? kColBtnBorder : kColCardBorder;
        textCol = kColTextSilver;
        font = gApp.fontSmall;
    } else {
        bg = pressed ? kColBtnPress : (hovered ? kColBtnHover : kColBtnBg);
        border = hovered ? RGB(82, 96, 126) : kColBtnBorder;
        if (id == IDC_BTN_DI_ONCE || id == IDC_BTN_DI_HOLD || id == IDC_BTN_REPORT) {
            hasLeftAccent = true;
            accentCol = kColRed;
        }
    }

    if (focused && id != IDC_BTN_RAWHID) {
        border = RGB(225, 6, 0);
    }

    // Clear corners with card background
    HBRUSH cardBr = (id == IDC_BTN_CLEAR) ? gApp.brushCard : gApp.brushCard;
    FillRect(hdc, &rc, cardBr);

    FillRoundedRect(hdc, rc, S(8), bg, border, S(1));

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
    DrawTextA(hdc, text, -1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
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
            DrawTextA(hdc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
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

    // Double-buffered painting for zero flicker
    HDC hdc = CreateCompatibleDC(hdcScreen);
    HBITMAP bmp = CreateCompatibleBitmap(hdcScreen, W, H);
    HGDIOBJ oldBmp = SelectObject(hdc, bmp);

    // 1. Deep carbon background
    FillRect(hdc, &client, gApp.brushBg);

    // 2. Racing Header Banner (top 84px)
    int headerH = S(84);
    RECT headerRc{0, 0, W, headerH};
    HBRUSH hdrBr = CreateSolidBrush(kColHeaderBg);
    FillRect(hdc, &headerRc, hdrBr);
    DeleteObject(hdrBr);

    // Diagonal motorsport accent stripes in header
    {
        HBRUSH stBr = CreateSolidBrush(kColStripe);
        HPEN nullPen = CreatePen(PS_NULL, 0, 0);
        HGDIOBJ ob = SelectObject(hdc, stBr);
        HGDIOBJ op = SelectObject(hdc, nullPen);

        POINT p1[4] = {{W - S(230), 0}, {W - S(190), 0}, {W - S(220), headerH}, {W - S(260), headerH}};
        POINT p2[4] = {{W - S(175), 0}, {W - S(155), 0}, {W - S(185), headerH}, {W - S(205), headerH}};
        Polygon(hdc, p1, 4);
        Polygon(hdc, p2, 4);

        // Crisp racing-red slash on the left of title
        HBRUSH redBr = CreateSolidBrush(kColRed);
        SelectObject(hdc, redBr);
        POINT slash[4] = {{S(20), S(20)}, {S(28), S(20)}, {S(20), S(62)}, {S(12), S(62)}};
        Polygon(hdc, slash, 4);

        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(redBr);
        DeleteObject(stBr);
        DeleteObject(nullPen);
    }

    // Top 4px solid Racing Red bar
    RECT topBar{0, 0, W, S(4)};
    HBRUSH topRed = CreateSolidBrush(kColRed);
    FillRect(hdc, &topBar, topRed);
    DeleteObject(topRed);

    // Header bottom divider line
    RECT hdrDiv{0, headerH - S(1), W, headerH};
    HBRUSH divBr = CreateSolidBrush(kColCardBorder);
    FillRect(hdc, &hdrDiv, divBr);
    DeleteObject(divBr);

    // Title: "TM FFB " (white) + "ZERO" (racing red)
    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(hdc, gApp.fontTitle);
    const char* part1 = "TM FFB ";
    const char* part2 = "ZERO";
    SIZE sz1{};
    GetTextExtentPoint32A(hdc, part1, static_cast<int>(std::strlen(part1)), &sz1);

    SetTextColor(hdc, kColTextPrimary);
    TextOutA(hdc, S(38), S(16), part1, static_cast<int>(std::strlen(part1)));
    SetTextColor(hdc, kColRed);
    TextOutA(hdc, S(38) + sz1.cx, S(16), part2, static_cast<int>(std::strlen(part2)));

    // Subtitle
    SelectObject(hdc, gApp.fontSubtitle);
    SetTextColor(hdc, kColTextSilver);
    const char* sub = "Force Feedback Killswitch for Thrustmaster Wheels";
    TextOutA(hdc, S(38), S(52), sub, static_cast<int>(std::strlen(sub)));

    // Live Status Pill (top right)
    {
        const char* pillText = "NO WHEEL";
        COLORREF dotCol = kColAmber;
        COLORREF pillBorder = RGB(96, 72, 16);
        COLORREF pillBg = RGB(36, 28, 12);
        COLORREF pillFg = kColAmber;

        switch (gApp.status) {
            case StatusState::NoWheel:
                break;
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
            case StatusState::LockActive:
                pillText = "LOCK ACTIVE";
                dotCol = kColGreen;
                pillBorder = kColGreen;
                pillBg = kColGreenBg;
                pillFg = kColGreen;
                break;
        }

        RECT pillRc{W - S(156), S(28), W - S(20), S(58)};
        FillRoundedRect(hdc, pillRc, S(15), pillBg, pillBorder, S(1));

        // LED dot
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

    // Helper for card section headers
    auto drawCard = [&](int x, int y, int w, int h, const char* title) {
        RECT cr{x, y, x + w, y + h};
        FillRoundedRect(hdc, cr, S(10), kColCard, kColCardBorder, S(1));

        // Small racing-red accent pip next to section title
        RECT pip{x + S(14), y + S(13), x + S(17), y + S(25)};
        HBRUSH pbr = CreateSolidBrush(kColRed);
        FillRect(hdc, &pip, pbr);
        DeleteObject(pbr);

        SelectObject(hdc, gApp.fontSection);
        SetTextColor(hdc, kColTextSilver);
        TextOutA(hdc, x + S(24), y + S(11), title, static_cast<int>(std::strlen(title)));
    };

    int pad = S(18);
    int cardW = W - pad * 2;

    // 3. Device Card
    drawCard(pad, S(98), cardW, S(96), "THRUSTMASTER WHEEL  (VID 0x044F ONLY)");

    // Device capability sub-line inside Device Card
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
        RECT ir{pad + S(14), S(168), pad + cardW - S(14), S(188)};
        DrawTextA(hdc, s.c_str(), -1, &ir, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    } else {
        SetTextColor(hdc, kColTextMuted);
        const char* hint = "Plug in your Thrustmaster wheel in PC mode, let it calibrate, then click RESCAN.";
        RECT ir{pad + S(14), S(168), pad + cardW - S(14), S(188)};
        DrawTextA(hdc, hint, -1, &ir, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // 4. Actions Card
    drawCard(pad, S(206), cardW, S(164), "FORCE FEEDBACK CONTROLS");

    // 5. Telemetry Log Card
    int footerH = S(34);
    int logCardY = S(382);
    int logCardH = H - footerH - logCardY - S(12);
    drawCard(pad, logCardY, cardW, logCardH, "TELEMETRY LOG");

    // 6. Always-visible Unofficial Footer Disclaimer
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
}

void DestroyFontsAndBrushes() {
    auto delObj = [](auto& h) {
        if (h) { DeleteObject(h); h = nullptr; }
    };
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
        "Resets the DirectInput FFB state, re-enables motor actuators, sets gain back to 100%, "
        "and turns auto-center back on.");
    AddTooltip(gApp.btnDiag,
        "Prints full DirectInput capabilities, current gain/autocenter settings, and all Thrustmaster "
        "HID interfaces to the log and copies everything to your clipboard for troubleshooting.");
    AddTooltip(gApp.btnReport,
        "Opens a pre-filled GitHub issue on 1immortal/tm-ffb-zero in your browser with your wheel info, "
        "app version, and diagnostics. Also copies full diagnostics to your clipboard.");
    AddTooltip(gApp.btnClear, "Clears the telemetry log.");
}

void CreateChildControls(HWND hwnd) {
    RECT client{};
    GetClientRect(hwnd, &client);
    int W = client.right - client.left;
    int H = client.bottom - client.top;

    int pad = S(18);
    int cardW = W - pad * 2;
    int innerX = pad + S(14);
    int innerW = cardW - S(28);

    // Device dropdown + Rescan button
    int rescanW = S(96);
    int gap = S(10);
    gApp.comboDevice = CreateWindowExA(
        0, "COMBOBOX", "",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
        innerX, S(132), innerW - rescanW - gap, S(220),
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_COMBO_DEVICE)),
        GetModuleHandleA(nullptr), nullptr);
    SendMessageA(gApp.comboDevice, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontUi), TRUE);
    SendMessageA(gApp.comboDevice, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(24));
    SendMessageA(gApp.comboDevice, CB_SETITEMHEIGHT, 0, S(24));

    gApp.btnRescan = CreateOwnerBtn(
        hwnd, "RESCAN", IDC_BTN_RESCAN,
        innerX + innerW - rescanW, S(132), rescanW, S(30));

    // Action buttons inside Force Feedback Controls card
    int btnY1 = S(240);
    int btnH1 = S(38);
    gApp.btnRawHid = CreateOwnerBtn(
        hwnd, "KILL FFB \x97 RAW HID (0%)   \x95   ALL GAMES, NO LOCK", IDC_BTN_RAWHID,
        innerX, btnY1, innerW, btnH1);

    int halfW = (innerW - gap) / 2;
    int btnY2 = btnY1 + btnH1 + S(10);
    int btnH2 = S(34);
    gApp.btnDiOnce = CreateOwnerBtn(
        hwnd, "KILL FFB \x97 DIRECTINPUT ONE-SHOT", IDC_BTN_DI_ONCE,
        innerX, btnY2, halfW, btnH2);
    gApp.btnDiHold = CreateOwnerBtn(
        hwnd, "HOLD FFB OFF (BACKGROUND)", IDC_BTN_DI_HOLD,
        innerX + halfW + gap, btnY2, innerW - halfW - gap, btnH2);

    int btnY3 = btnY2 + btnH2 + S(10);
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

    // Telemetry Log header Clear button + Edit box
    int footerH = S(34);
    int logCardY = S(382);
    int logCardH = H - footerH - logCardY - S(12);

    gApp.btnClear = CreateOwnerBtn(
        hwnd, "CLEAR", IDC_BTN_CLEAR,
        pad + cardW - S(72), logCardY + S(8), S(58), S(20));

    gApp.editLog = CreateWindowExA(
        0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        innerX, logCardY + S(34), innerW, logCardH - S(46),
        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDIT_LOG)),
        GetModuleHandleA(nullptr), nullptr);
    SendMessageA(gApp.editLog, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontMono), TRUE);

    CreateTooltips(hwnd);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            gApp.hwnd = hwnd;
            gApp.dpi = QueryWindowDpi(hwnd);
            TryEnableDarkTitleBar(hwnd);
            CreateFontsAndBrushes();
            CreateChildControls(hwnd);

            HRESULT hr = DirectInput8Create(
                GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A,
                reinterpret_cast<void**>(&gApp.di), nullptr);
            if (FAILED(hr) || !gApp.di) {
                AppendLog("ERROR: DirectInput8Create failed: " + FormatHr(hr));
            } else {
                AppendLog("TM FFB ZERO v1.0.3 ready (Unofficial community tool \x97 not affiliated with Thrustmaster).");
                RefreshDeviceList(true);
            }
            return 0;
        }

        case WM_ERASEBKGND:
            return 1; // Handled in double-buffered WM_PAINT

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintMainWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            if (dis->CtlType == ODT_BUTTON) {
                DrawOwnerButton(dis);
                return TRUE;
            }
            if (dis->CtlType == ODT_COMBOBOX) {
                DrawOwnerComboItem(dis);
                return TRUE;
            }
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
            break;
        }

        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, kColTextPrimary);
            SetBkColor(hdc, kColLogBg);
            return reinterpret_cast<LRESULT>(gApp.brushComboBg);
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == IDC_COMBO_DEVICE && code == CBN_SELCHANGE) {
                int idx = static_cast<int>(SendMessageA(gApp.comboDevice, CB_GETCURSEL, 0, 0));
                if (idx >= 0 && idx < static_cast<int>(gApp.devices.size())) {
                    gApp.selectedIdx = idx;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (code == BN_CLICKED) {
                switch (id) {
                    case IDC_BTN_RESCAN:  RefreshDeviceList(true); break;
                    case IDC_BTN_RAWHID:  ActionRawHidKill(); break;
                    case IDC_BTN_DI_ONCE: ActionDirectInputOneShot(); break;
                    case IDC_BTN_DI_HOLD: ActionToggleHoldLock(); break;
                    case IDC_BTN_RESTORE: ActionRestoreNormalFfb(); break;
                    case IDC_BTN_DIAG:    ActionCopyDiagnostics(); break;
                    case IDC_BTN_REPORT:  ActionReportIssue(); break;
                    case IDC_BTN_CLEAR:   SetWindowTextA(gApp.editLog, ""); break;
                    default: break;
                }
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            ReleaseHeldLock(true);
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            ReleaseHeldLock(true);
            if (gApp.di) {
                gApp.di->Release();
                gApp.di = nullptr;
            }
            DestroyFontsAndBrushes();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    gApp.comInitialized = SUCCEEDED(hrCom);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES;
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

    // Query primary monitor DPI before sizing window
    HDC hdc0 = GetDC(nullptr);
    gApp.dpi = hdc0 ? GetDeviceCaps(hdc0, LOGPIXELSX) : 96;
    if (hdc0) ReleaseDC(nullptr, hdc0);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT rc{0, 0, S(700), S(590)};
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

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageA(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }

    if (gApp.comInitialized) {
        CoUninitialize();
    }
    return static_cast<int>(msg.wParam);
}
