#include "app/config.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>

#include "app/ids.h"
#include "app/state.h"

IniWindow gIniWindow;

static std::wstring gIniPath;
static const wchar_t* const SECTION = L"EQ";
static const wchar_t* const RUN_KEY =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* const RUN_VALUE = L"GraphicEQ";

static void MakeIniPath() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    const size_t pos = p.find_last_of(L'\\');
    gIniPath = (pos == std::wstring::npos ? L"." : p.substr(0, pos)) +
               L"\\GraphicEQ.ini";
}

void ConfigInit() {
    MakeIniPath();
}

void LoadIni() {
    if (gIniPath.empty()) {
        return;
    }

    wchar_t b[64] = {};
    GetPrivateProfileStringW(SECTION, L"X", L"", b, 64, gIniPath.c_str());
    if (*b) {
        gIniWindow.hasXY = true;
        gIniWindow.x = static_cast<int>(wcstol(b, nullptr, 10));
        GetPrivateProfileStringW(SECTION, L"Y", L"0", b, 64, gIniPath.c_str());
        gIniWindow.y = static_cast<int>(wcstol(b, nullptr, 10));
    }

    GetPrivateProfileStringW(SECTION, L"W", L"", b, 64, gIniPath.c_str());
    if (*b) {
        gIniWindow.hasWH = true;
        gIniWindow.w =
            std::clamp(static_cast<int>(wcstol(b, nullptr, 10)),
                       MIN_WIDTH, MAX_WIDTH);
    }

    gState.width = gIniWindow.hasWH ? gIniWindow.w : DEFAULT_WIDTH;
    gState.bands = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(
            SECTION, L"Bands", gState.bands, gIniPath.c_str())),
        3, 19);
    gState.sensitivity = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(
            SECTION, L"Sensitivity", gState.sensitivity, gIniPath.c_str())),
        0, 100);
    gState.opacity = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(
            SECTION, L"Opacity", gState.opacity, gIniPath.c_str())),
        0, 100);
    gState.color = static_cast<COLORREF>(
        GetPrivateProfileIntW(SECTION, L"Color",
                              static_cast<int>(gState.color),
                              gIniPath.c_str()));
    gState.traffic =
        GetPrivateProfileIntW(SECTION, L"Traffic", 0, gIniPath.c_str()) != 0;
    gState.showPeak =
        GetPrivateProfileIntW(SECTION, L"Peak", 1, gIniPath.c_str()) != 0;
    gState.topmost =
        GetPrivateProfileIntW(SECTION, L"Topmost", 1, gIniPath.c_str()) != 0;
    gState.hideOnHover =
        GetPrivateProfileIntW(SECTION, L"HideOnHover", 0,
                              gIniPath.c_str()) != 0;
    gState.startup =
        GetPrivateProfileIntW(SECTION, L"Startup", 0, gIniPath.c_str()) != 0;

    // Equalizador global. Os ganhos ficam em décimos de dB para evitar
    // problemas de formatação de ponto flutuante no .ini.
    gState.eqEnabled =
        GetPrivateProfileIntW(SECTION, L"EqEnabled", 0, gIniPath.c_str()) != 0;

    wchar_t device[1024] = {};
    GetPrivateProfileStringW(SECTION, L"EqInput", L"", device, 1024,
                             gIniPath.c_str());
    gState.eqInputId = device;
    device[0] = L'\0';
    GetPrivateProfileStringW(SECTION, L"EqOutput", L"", device, 1024,
                             gIniPath.c_str());
    gState.eqOutputId = device;

    for (int i = 0; i < EQ_BANDS; ++i) {
        wchar_t key[32];
        swprintf(key, 32, L"EqGain%d", i);
        wchar_t value[64] = {};
        GetPrivateProfileStringW(SECTION, key, L"0", value, 64,
                                 gIniPath.c_str());
        const long tenths = wcstol(value, nullptr, 10);
        const float db = std::clamp(static_cast<float>(tenths) / 10.0f,
                                    -120.0f, 12.0f);
        gState.eqGains[static_cast<std::size_t>(i)] = db;
    }
}

void SaveIni() {
    if (gIniPath.empty()) {
        return;
    }

    wchar_t b[1024];
    auto wr = [&](const wchar_t* key, int value) {
        swprintf(b, 1024, L"%d", value);
        WritePrivateProfileStringW(SECTION, key, b, gIniPath.c_str());
    };
    auto wrText = [&](const wchar_t* key, const std::wstring& value) {
        WritePrivateProfileStringW(SECTION, key, value.c_str(),
                                   gIniPath.c_str());
    };

    RECT rc = {};
    if (gMain && GetWindowRect(gMain, &rc)) {
        wr(L"X", rc.left);
        wr(L"Y", rc.top);
    }
    wr(L"W", gState.width);

    wr(L"Bands", gState.bands);
    wr(L"Sensitivity", gState.sensitivity);
    wr(L"Opacity", gState.opacity);
    wr(L"Color", static_cast<int>(gState.color));
    wr(L"Traffic", gState.traffic ? 1 : 0);
    wr(L"Peak", gState.showPeak ? 1 : 0);
    wr(L"Topmost", gState.topmost ? 1 : 0);
    wr(L"HideOnHover", gState.hideOnHover ? 1 : 0);
    wr(L"Startup", gState.startup ? 1 : 0);

    wr(L"EqEnabled", gState.eqEnabled ? 1 : 0);
    wrText(L"EqInput", gState.eqInputId);
    wrText(L"EqOutput", gState.eqOutputId);
    for (int i = 0; i < EQ_BANDS; ++i) {
        wchar_t key[32];
        swprintf(key, 32, L"EqGain%d", i);
        wr(key, static_cast<int>(
                   std::lround(gState.eqGains[static_cast<std::size_t>(i)] *
                               10.0f)));
    }
}

bool SetStartup(bool on) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }

    bool ok = false;
    if (on) {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const std::wstring cmd = L"\"" + std::wstring(exe) + L"\"";
        ok = RegSetValueExW(
                 key, RUN_VALUE, 0, REG_SZ,
                 reinterpret_cast<const BYTE*>(cmd.c_str()),
                 static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))) ==
             ERROR_SUCCESS;
    } else {
        const LSTATUS status = RegDeleteValueW(key, RUN_VALUE);
        ok = status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
    }
    RegCloseKey(key);
    return ok;
}
