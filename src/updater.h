// TM FFB ZERO - GitHub Releases update checker & download helpers (WinHTTP only)
#pragma once

#include <windows.h>
#include <winhttp.h>

#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace tmupdate {

constexpr const wchar_t* kUpdateUserAgent = L"TM-FFB-Zero/2.2.0";
constexpr const wchar_t* kReleasesPage = L"https://github.com/1immortal/tm-ffb-zero/releases";

struct ReleaseInfo {
    std::string tag;       // e.g. "v2.3.0"
    std::string version;   // e.g. "2.3.0"
    std::string htmlUrl;
    std::string body;
    std::string exeUrl;    // asset named exactly "TM-FFB-Zero.exe"
    std::string zipUrl;    // asset "TM-FFB-Zero-*-win64.zip"
    std::string zipName;
};

struct HttpResult {
    bool ok = false;
    DWORD status = 0;
    DWORD winErr = 0;
    std::string data;
};

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

// GET an https URL (follows redirects, TLS 1.2+). If outFile is non-empty the body is written to that file.
inline HttpResult HttpGet(const std::string& url, const std::string& outFile, size_t maxBytes = 256u * 1024u * 1024u) {
    HttpResult res;
    std::wstring wurl = Utf8ToWide(url);
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[4096]{};
    uc.lpszHostName = host; uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path;  uc.dwUrlPathLength = 4095;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { res.winErr = GetLastError(); return res; }

    HINTERNET ses = WinHttpOpen(kUpdateUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) {
        ses = WinHttpOpen(kUpdateUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!ses) { res.winErr = GetLastError(); return res; }
    WinHttpSetTimeouts(ses, 8000, 8000, 15000, 30000);
    DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    if (!WinHttpSetOption(ses, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof(protos))) {
        protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        WinHttpSetOption(ses, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof(protos));
    }

    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (!con) { res.winErr = GetLastError(); WinHttpCloseHandle(ses); return res; }
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) { res.winErr = GetLastError(); WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return res; }

    const wchar_t* hdrs = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
    HANDLE file = INVALID_HANDLE_VALUE;
    if (WinHttpSendRequest(req, hdrs, static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD sz = sizeof(res.status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &res.status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (!outFile.empty()) {
            file = CreateFileA(outFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) res.winErr = GetLastError();
        }
        bool ioOk = outFile.empty() || file != INVALID_HANDLE_VALUE;
        size_t total = 0;
        while (ioOk) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) { ioOk = false; res.winErr = GetLastError(); break; }
            if (avail == 0) break;
            std::vector<char> buf(avail);
            DWORD got = 0;
            if (!WinHttpReadData(req, buf.data(), avail, &got)) { ioOk = false; res.winErr = GetLastError(); break; }
            if (got == 0) break;
            total += got;
            if (total > maxBytes) { ioOk = false; res.winErr = ERROR_FILE_TOO_LARGE; break; }
            if (file != INVALID_HANDLE_VALUE) {
                DWORD wr = 0;
                if (!WriteFile(file, buf.data(), got, &wr, nullptr) || wr != got) { ioOk = false; res.winErr = GetLastError(); break; }
            } else {
                res.data.append(buf.data(), got);
            }
        }
        if (file != INVALID_HANDLE_VALUE) { CloseHandle(file); file = INVALID_HANDLE_VALUE; }
        res.ok = ioOk && res.status >= 200 && res.status < 300;
    } else {
        res.winErr = GetLastError();
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return res;
}

// -----------------------------------------------------------------------------
// Minimal JSON helpers (objects/arrays/strings with escapes)
// -----------------------------------------------------------------------------

inline void SkipWs(const std::string& s, size_t& i) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
}

inline void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

inline bool ParseHex4(const std::string& s, size_t i, uint32_t& v) {
    if (i + 4 > s.size()) return false;
    v = 0;
    for (int k = 0; k < 4; ++k) {
        char c = s[i + static_cast<size_t>(k)];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
        else return false;
    }
    return true;
}

// s[i] must be '"'. On success i points past the closing quote.
inline bool ParseJsonString(const std::string& s, size_t& i, std::string& out) {
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    out.clear();
    while (i < s.size()) {
        char c = s[i++];
        if (c == '"') return true;
        if (c != '\\') { out += c; continue; }
        if (i >= s.size()) return false;
        char e = s[i++];
        switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                uint32_t cp = 0;
                if (!ParseHex4(s, i, cp)) return false;
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                    uint32_t lo = 0;
                    if (ParseHex4(s, i + 2, lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i += 6;
                    }
                }
                AppendUtf8(out, cp);
                break;
            }
            default: return false;
        }
    }
    return false;
}

// Skips any JSON value starting at i; returns [start,end) of the value.
inline bool SkipJsonValue(const std::string& s, size_t& i) {
    SkipWs(s, i);
    if (i >= s.size()) return false;
    char c = s[i];
    if (c == '"') { std::string tmp; return ParseJsonString(s, i, tmp); }
    if (c == '{' || c == '[') {
        int depth = 0;
        while (i < s.size()) {
            char d = s[i];
            if (d == '"') { std::string tmp; if (!ParseJsonString(s, i, tmp)) return false; continue; }
            if (d == '{' || d == '[') ++depth;
            else if (d == '}' || d == ']') { --depth; if (depth == 0) { ++i; return true; } }
            ++i;
        }
        return false;
    }
    while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' &&
           !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return true;
}

// Finds a direct member of the object starting at objStart ('{'). Returns value [vs, ve).
inline bool FindMember(const std::string& s, size_t objStart, const char* key, size_t& vs, size_t& ve) {
    size_t i = objStart;
    SkipWs(s, i);
    if (i >= s.size() || s[i] != '{') return false;
    ++i;
    while (i < s.size()) {
        SkipWs(s, i);
        if (i >= s.size() || s[i] == '}') return false;
        std::string k;
        if (!ParseJsonString(s, i, k)) return false;
        SkipWs(s, i);
        if (i >= s.size() || s[i] != ':') return false;
        ++i;
        SkipWs(s, i);
        size_t start = i;
        if (!SkipJsonValue(s, i)) return false;
        if (k == key) { vs = start; ve = i; return true; }
        SkipWs(s, i);
        if (i < s.size() && s[i] == ',') ++i;
    }
    return false;
}

inline bool MemberString(const std::string& s, size_t objStart, const char* key, std::string& out) {
    size_t vs = 0, ve = 0;
    if (!FindMember(s, objStart, key, vs, ve) || vs >= s.size() || s[vs] != '"') return false;
    size_t i = vs;
    return ParseJsonString(s, i, out);
}

inline std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool EndsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

inline bool ParseReleaseJson(const std::string& json, ReleaseInfo& out) {
    size_t root = 0;
    SkipWs(json, root);
    if (!MemberString(json, root, "tag_name", out.tag) || out.tag.empty()) return false;
    out.version = (!out.tag.empty() && (out.tag[0] == 'v' || out.tag[0] == 'V')) ? out.tag.substr(1) : out.tag;
    MemberString(json, root, "html_url", out.htmlUrl);
    MemberString(json, root, "body", out.body);
    size_t as = 0, ae = 0;
    if (FindMember(json, root, "assets", as, ae) && as < json.size() && json[as] == '[') {
        size_t i = as + 1;
        while (i < json.size()) {
            SkipWs(json, i);
            if (i >= json.size() || json[i] == ']') break;
            if (json[i] == '{') {
                std::string name, url;
                MemberString(json, i, "name", name);
                MemberString(json, i, "browser_download_url", url);
                if (!url.empty()) {
                    // Exact match only: never pick TM-FFB-Zero-vX.Y.Z-Setup.exe
                    if (Lower(name) == "tm-ffb-zero.exe") {
                        out.exeUrl = url;
                    } else {
                        std::string ln = Lower(name);
                        if (ln.rfind("tm-ffb-zero-", 0) == 0 && EndsWith(ln, "-win64.zip")) {
                            out.zipUrl = url;
                            out.zipName = name;
                        }
                    }
                }
            }
            if (!SkipJsonValue(json, i)) break;
            SkipWs(json, i);
            if (i < json.size() && json[i] == ',') ++i;
        }
    }
    return true;
}

// Semver compare of "vX.Y.Z" strings: >0 if a newer than b.
inline int CompareVersions(const std::string& a, const std::string& b) {
    auto parse = [](const std::string& v, long out[3]) {
        size_t i = 0;
        while (i < v.size() && !std::isdigit(static_cast<unsigned char>(v[i]))) ++i;
        for (int k = 0; k < 3; ++k) {
            out[k] = 0;
            while (i < v.size() && std::isdigit(static_cast<unsigned char>(v[i]))) {
                out[k] = out[k] * 10 + (v[i] - '0');
                ++i;
            }
            if (i < v.size() && v[i] == '.') ++i; else break;
        }
    };
    long va[3]{}, vb[3]{};
    parse(a, va);
    parse(b, vb);
    for (int k = 0; k < 3; ++k) {
        if (va[k] != vb[k]) return va[k] > vb[k] ? 1 : -1;
    }
    return 0;
}

struct CheckResult {
    bool ok = false;
    std::string error;
    ReleaseInfo rel;
};

inline CheckResult CheckLatestRelease() {
    CheckResult cr;
    HttpResult hr = HttpGet("https://api.github.com/repos/1immortal/tm-ffb-zero/releases/latest", "", 8u * 1024u * 1024u);
    if (!hr.ok) {
        char buf[128];
        if (hr.status) std::snprintf(buf, sizeof(buf), "GitHub API returned HTTP %lu", static_cast<unsigned long>(hr.status));
        else std::snprintf(buf, sizeof(buf), "Network error (WinHTTP error %lu)", static_cast<unsigned long>(hr.winErr));
        cr.error = buf;
        return cr;
    }
    if (!ParseReleaseJson(hr.data, cr.rel)) {
        cr.error = "Could not parse GitHub release information.";
        return cr;
    }
    cr.ok = true;
    return cr;
}

} // namespace tmupdate
