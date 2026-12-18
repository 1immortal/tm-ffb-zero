#pragma once

#include <windows.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace tmscanner {

struct GamePreset {
    std::string name;
    std::string exe;
    int gainPct = 0;
    int autocenterPct = 0;
    int mode = 0; // 0 = Raw HID (with DI fallback), 1 = DirectInput One-Shot
};

struct CatalogEntry {
    const char* exeLower;
    const char* displayName;
    const char* folderHintLower; // optional substring required in path (nullptr = any)
};

constexpr std::array<CatalogEntry, 62> kDrivingGameCatalog = {{
    { "drift racing online.exe",                    "CarX Drift Racing Online",           nullptr },
    { "carx street.exe",                            "CarX Street",                        nullptr },
    { "parkingsimulator.exe",                       "Parking Simulator",                  nullptr },
    { "parking simulator.exe",                      "Parking Simulator",                  nullptr },
    { "parkingsimulator-win64-shipping.exe",        "Parking Simulator",                  nullptr },
    { "parkingworld.exe",                           "Parking World",                      nullptr },
    { "parkingworld-win64-shipping.exe",            "Parking World",                      nullptr },
    { "acs.exe",                                    "Assetto Corsa",                      nullptr },
    { "ac2-win64-shipping.exe",                     "Assetto Corsa Competizione",         nullptr },
    { "assettocorsaevo.exe",                        "Assetto Corsa EVO",                  nullptr },
    { "beamng.drive.x64.exe",                       "BeamNG.drive",                       nullptr },
    { "beamng.drive.exe",                           "BeamNG.drive",                       nullptr },
    { "eurotrucks2.exe",                            "Euro Truck Simulator 2",             nullptr },
    { "amtrucks.exe",                               "American Truck Simulator",           nullptr },
    { "forzahorizon4.exe",                          "Forza Horizon 4",                    nullptr },
    { "forzahorizon5.exe",                          "Forza Horizon 5",                    nullptr },
    { "forza_gaming.desktop.x64_release_final.exe", "Forza Motorsport",                   nullptr },
    { "forzamotorsport.exe",                        "Forza Motorsport",                   nullptr },
    { "drt.exe",                                    "DiRT Rally",                         nullptr },
    { "dirtrally2.exe",                             "DiRT Rally 2.0",                     nullptr },
    { "wrc.exe",                                    "EA Sports WRC",                      nullptr },
    { "wrcg.exe",                                   "WRC Generations",                    nullptr },
    { "f1_22.exe",                                  "F1 22",                              nullptr },
    { "f1_23.exe",                                  "F1 23",                              nullptr },
    { "f1_24.exe",                                  "F1 24",                              nullptr },
    { "f1_25.exe",                                  "F1 25",                              nullptr },
    { "iracingsim64dx11.exe",                       "iRacing",                            nullptr },
    { "ams2avx.exe",                                "Automobilista 2",                    nullptr },
    { "ams2.exe",                                   "Automobilista 2",                    nullptr },
    { "rfactor2.exe",                               "rFactor 2",                          nullptr },
    { "le mans ultimate.exe",                       "Le Mans Ultimate",                   nullptr },
    { "pcars2avx.exe",                              "Project CARS 2",                     nullptr },
    { "pcars2.exe",                                 "Project CARS 2",                     nullptr },
    { "pcars3avx.exe",                              "Project CARS 3",                     nullptr },
    { "pcars3.exe",                                 "Project CARS 3",                     nullptr },
    { "wreckfest_x64.exe",                          "Wreckfest",                          nullptr },
    { "wreckfest.exe",                              "Wreckfest",                          nullptr },
    { "snowrunner.exe",                             "SnowRunner",                         nullptr },
    { "mudrunner.exe",                              "MudRunner",                          nullptr },
    { "expeditions.exe",                            "Expeditions: A MudRunner Game",      nullptr },
    { "citycardriving.exe",                         "City Car Driving",                   nullptr },
    { "starter.exe",                                "City Car Driving",                   "city car driving" },
    { "taxilife-win64-shipping.exe",                "Taxi Life",                          nullptr },
    { "bussimulator21-win64-shipping.exe",          "Bus Simulator 21",                   nullptr },
    { "needforspeedheat.exe",                       "Need for Speed Heat",                nullptr },
    { "needforspeedunbound.exe",                    "Need for Speed Unbound",             nullptr },
    { "needforspeedpayback.exe",                    "Need for Speed Payback",             nullptr },
    { "nfs13.exe",                                  "Need for Speed Most Wanted",         nullptr },
    { "thecrew2.exe",                               "The Crew 2",                         nullptr },
    { "thecrewmotorfest.exe",                       "The Crew Motorfest",                 nullptr },
    { "trackmania.exe",                             "Trackmania",                         nullptr },
    { "lfs.exe",                                    "Live for Speed",                     nullptr },
    { "rrre64.exe",                                 "RaceRoom Racing Experience",         nullptr },
    { "rrre.exe",                                   "RaceRoom Racing Experience",         nullptr },
    { "mysummercar.exe",                            "My Summer Car",                      nullptr },
    { "farmingsimulator2022game.exe",               "Farming Simulator 22",               nullptr },
    { "farmingsimulator2025game.exe",               "Farming Simulator 25",               nullptr },
    { "jdm-win64-shipping.exe",                     "JDM: Japanese Drift Master",         nullptr },
    { "driftce-win64-shipping.exe",                 "DRIFTCE",                            nullptr },
    { "drift21-win64-shipping.exe",                 "DRIFT21",                            nullptr },
    { "tdusc.exe",                                  "Test Drive Unlimited Solar Crown",   nullptr },
    { "motortown-win64-shipping.exe",               "Motor Town: Behind The Wheel",       nullptr },
}};

inline std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool Contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

inline bool StartsWith(const std::string& s, const char* prefix) {
    size_t n = std::strlen(prefix);
    return s.size() >= n && s.compare(0, n, prefix) == 0;
}

inline bool IsIgnoredHelperExe(const std::string& exeLower) {
    static constexpr const char* kSkipPrefixes[] = {
        "unins", "crashreport", "ueprereq", "ue4prereq", "vcredist",
        "dxsetup", "unitycrashhandler", "easyanticheat", "battleye",
        "eac_", "redist", "setup", "install", "updater", "dotnet", "directx", "physx"
    };
    for (const char* p : kSkipPrefixes) {
        if (StartsWith(exeLower, p) || Contains(exeLower, p)) return true;
    }
    return false;
}

inline bool LooksLikeDrivingFolder(const std::string& folderLower) {
    static constexpr const char* kKeywords[] = {
        "parking", "drift", "racing", "racer", "rally", "truck", "forza",
        "assetto", "beamng", "motorsport", "f1 ", "wrc", "nascar", "kart",
        "driving", "carx", "taxi", "bus sim", "need for speed", "the crew",
        "wreckfest", "mudrunner", "snowrunner", "trackmania", "rfactor",
        "automobilista", "iracing", "le mans", "burnout", "test drive",
        "farming simulator", "motor town", "my summer car", "live for speed"
    };
    for (const char* kw : kKeywords) {
        if (Contains(folderLower, kw)) return true;
    }
    return false;
}

inline bool HasExePreset(const std::vector<GamePreset>& list, const std::string& exeLower) {
    for (const auto& p : list) {
        if (Lower(p.exe) == exeLower) return true;
    }
    return false;
}

inline void CollectDirScan(const std::string& dir, int depth, int maxDepth,
                           const std::string& topFolderName,
                           std::vector<GamePreset>& out,
                           const std::vector<GamePreset>& existing,
                           std::string& bestFallbackExe,
                           uint64_t& bestFallbackSize,
                           bool& matchedCatalogInTree) {
    if (depth > maxDepth) return;
    std::string pattern = dir;
    if (!pattern.empty() && pattern.back() != '\\' && pattern.back() != '/') pattern += '\\';
    pattern += '*';

    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;

    std::string dirLow = Lower(dir);
    do {
        if (std::strcmp(fd.cFileName, ".") == 0 || std::strcmp(fd.cFileName, "..") == 0) continue;
        std::string full = dir;
        if (!full.empty() && full.back() != '\\' && full.back() != '/') full += '\\';
        full += fd.cFileName;

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            std::string nextTop = (depth == 0) ? std::string(fd.cFileName) : topFolderName;
            if (depth == 0) {
                std::string subBestExe;
                uint64_t subBestSize = 0;
                bool subMatched = false;
                CollectDirScan(full, depth + 1, maxDepth, nextTop, out, existing,
                               subBestExe, subBestSize, subMatched);
                if (!subMatched && !subBestExe.empty() && LooksLikeDrivingFolder(Lower(nextTop))) {
                    std::string exeLow = Lower(subBestExe);
                    if (!HasExePreset(existing, exeLow) && !HasExePreset(out, exeLow)) {
                        GamePreset gp{};
                        gp.name = nextTop;
                        gp.exe = subBestExe;
                        out.push_back(gp);
                    }
                }
            } else {
                CollectDirScan(full, depth + 1, maxDepth, nextTop, out, existing,
                               bestFallbackExe, bestFallbackSize, matchedCatalogInTree);
            }
        } else {
            std::string fname = fd.cFileName;
            std::string fLow = Lower(fname);
            if (fLow.size() > 4 && fLow.compare(fLow.size() - 4, 4, ".exe") == 0) {
                bool catalogHit = false;
                for (const auto& entry : kDrivingGameCatalog) {
                    if (fLow == entry.exeLower) {
                        if (entry.folderHintLower && !Contains(dirLow, entry.folderHintLower)) continue;
                        catalogHit = true;
                        matchedCatalogInTree = true;
                        if (!HasExePreset(existing, fLow) && !HasExePreset(out, fLow)) {
                            GamePreset gp{};
                            gp.name = entry.displayName;
                            gp.exe = fname;
                            out.push_back(gp);
                        }
                        break;
                    }
                }
                if (!catalogHit && !IsIgnoredHelperExe(fLow)) {
                    uint64_t sz = (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
                    // Prefer larger non-helper exe (usually the actual game binary)
                    if (bestFallbackExe.empty() || sz > bestFallbackSize) {
                        bestFallbackExe = fname;
                        bestFallbackSize = sz;
                    }
                }
            }
        }
    } while (FindNextFileA(h, &fd));

    FindClose(h);
}

inline std::vector<GamePreset> ScanFolderForDrivingGames(
    const std::string& rootDir, const std::vector<GamePreset>& existing) {
    std::vector<GamePreset> found;
    if (rootDir.empty()) return found;

    std::string topName = rootDir;
    while (!topName.empty() && (topName.back() == '\\' || topName.back() == '/')) topName.pop_back();
    size_t slash = topName.find_last_of("\\/");
    if (slash != std::string::npos) topName = topName.substr(slash + 1);

    std::string rootBestExe;
    uint64_t rootBestSize = 0;
    bool rootMatched = false;
    CollectDirScan(rootDir, 0, 3, topName, found, existing, rootBestExe, rootBestSize, rootMatched);

    if (!rootMatched && !rootBestExe.empty() && LooksLikeDrivingFolder(Lower(topName))) {
        std::string exeLow = Lower(rootBestExe);
        if (!HasExePreset(existing, exeLow) && !HasExePreset(found, exeLow)) {
            GamePreset gp{};
            gp.name = topName;
            gp.exe = rootBestExe;
            found.push_back(gp);
        }
    }
    return found;
}

inline std::string ReadRegString(HKEY root, const char* subkey, const char* valueName) {
    HKEY hk = nullptr;
    if (RegOpenKeyExA(root, subkey, 0, KEY_READ, &hk) != ERROR_SUCCESS) return {};
    char buf[MAX_PATH * 2]{};
    DWORD sz = sizeof(buf);
    DWORD type = 0;
    std::string out;
    if (RegQueryValueExA(hk, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && sz > 0) {
        out.assign(buf);
    }
    RegCloseKey(hk);
    return out;
}

inline std::vector<std::string> FindSteamCommonFolders() {
    std::vector<std::string> steamRoots;
    auto addUnique = [](std::vector<std::string>& v, std::string p) {
        if (p.empty()) return;
        for (char& c : p) if (c == '/') c = '\\';
        while (p.size() > 3 && p.back() == '\\') p.pop_back();
        std::string low = Lower(p);
        for (const auto& e : v) if (Lower(e) == low) return;
        DWORD attr = GetFileAttributesA(p.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            v.push_back(p);
        }
    };

    addUnique(steamRoots, ReadRegString(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath"));
    addUnique(steamRoots, ReadRegString(HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Valve\\Steam", "InstallPath"));
    addUnique(steamRoots, ReadRegString(HKEY_LOCAL_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath"));
    addUnique(steamRoots, "C:\\Program Files (x86)\\Steam");
    addUnique(steamRoots, "C:\\Program Files\\Steam");

    std::vector<std::string> commonFolders;
    for (const auto& root : steamRoots) {
        addUnique(commonFolders, root + "\\steamapps\\common");

        std::ifstream ifs(root + "\\steamapps\\libraryfolders.vdf");
        if (!ifs) continue;
        std::string line;
        while (std::getline(ifs, line)) {
            std::string low = Lower(line);
            size_t pPos = low.find("\"path\"");
            if (pPos == std::string::npos) continue;
            size_t q1 = line.find('"', pPos + 6);
            if (q1 == std::string::npos) continue;
            size_t q2 = line.find('"', q1 + 1);
            if (q2 == std::string::npos) continue;
            std::string raw = line.substr(q1 + 1, q2 - q1 - 1);
            std::string unescaped;
            for (size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') {
                    unescaped.push_back('\\');
                    ++i;
                } else {
                    unescaped.push_back(raw[i]);
                }
            }
            addUnique(commonFolders, unescaped + "\\steamapps\\common");
        }
    }
    return commonFolders;
}

inline std::vector<GamePreset> ScanSteamForDrivingGames(
    const std::vector<GamePreset>& existing, int& outLibraryCount) {
    auto commons = FindSteamCommonFolders();
    outLibraryCount = static_cast<int>(commons.size());
    std::vector<GamePreset> allFound;
    for (const auto& dir : commons) {
        std::vector<GamePreset> merged = existing;
        merged.insert(merged.end(), allFound.begin(), allFound.end());
        auto hits = ScanFolderForDrivingGames(dir, merged);
        allFound.insert(allFound.end(), hits.begin(), hits.end());
    }
    return allFound;
}

} // namespace tmscanner
