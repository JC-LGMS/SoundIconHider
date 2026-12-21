// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// SoundIconHiderGui.cpp — interface Win32 moderne (GDI+) : activer/désactiver,
// démarrage avec Windows, état et journaux.
// Réutilise SoundIconHider.exe (on --log / off) pour la logique d'activation.

#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <richedit.h>

#include "../common/Lang.h"
#include "LogClassifier.h"

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdiplus.lib")

namespace {

using namespace Gdiplus;
using sih::ClassifyLogLine;
using sih::LogSeverity;

constexpr wchar_t kRegSubKey[] = L"Software\\SoundIconHider";
constexpr wchar_t kRunKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"SoundIconHider";
constexpr wchar_t kMutexName[] = L"Local\\SoundIconHiderAgent";
constexpr wchar_t kWindowClass[] = L"SoundIconHiderGuiWindow";
constexpr UINT_PTR kTimerId = 1;
constexpr int kIdToggle = 101;
constexpr int kIdAutostart = 102;
constexpr int kIdLogAgent = 103;
constexpr int kIdLogPayload = 104;
constexpr int kIdThemeAuto = 105;
constexpr int kIdThemeLight = 106;
constexpr int kIdThemeDark = 107;
constexpr int kIdLangAuto = 108;
constexpr int kIdLangFr = 109;
constexpr int kIdLangEn = 110;
constexpr size_t kMaxLogLines = 250;
constexpr int kWindowWidth = 440;
constexpr int kMinHeight = 700;
constexpr int kDefaultHeight = 780;

constexpr wchar_t kPersonalizeKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
constexpr wchar_t kAccentKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";
constexpr wchar_t kDwmKey[] = L"Software\\Microsoft\\Windows\\DWM";

struct Theme {
    bool dark = false;
    bool highContrast = false;
    COLORREF accentBase = RGB(0, 103, 192);
    COLORREF bg = RGB(243, 243, 243);
    COLORREF card = RGB(255, 255, 255);
    COLORREF border = RGB(224, 224, 224);
    COLORREF text = RGB(26, 26, 26);
    COLORREF muted = RGB(96, 96, 96);
    COLORREF accent = RGB(0, 103, 192);
    COLORREF onAccent = RGB(255, 255, 255);
    COLORREF green = RGB(15, 123, 15);
    COLORREF logText = RGB(45, 45, 45);
    COLORREF agent = RGB(0, 103, 192);
    COLORREF payload = RGB(112, 72, 160);
    COLORREF agentBg = RGB(243, 247, 252);
    COLORREF payloadBg = RGB(249, 245, 252);
    COLORREF errorText = RGB(168, 20, 20);
    COLORREF errorBg = RGB(253, 228, 228);
    COLORREF warnText = RGB(132, 76, 0);
    COLORREF warnBg = RGB(255, 243, 208);
    COLORREF switchOff = RGB(234, 234, 234);
    COLORREF switchOffBorder = RGB(178, 178, 178);
    COLORREF switchKnob = RGB(92, 92, 92);
};

struct StatusInfo {
    DWORD enabled = 0;
    DWORD pid = 0;
    DWORD applied = 0;
    DWORD hookPid = 0;
    DWORD hookEarly = 0;
    bool agent = false;

    bool masked() const {
        return pid != 0 && applied == pid;
    }
};

struct App {
    HWND window = nullptr;
    HWND toggle = nullptr;
    HWND autostart = nullptr;
    HWND themeAuto = nullptr;
    HWND themeLight = nullptr;
    HWND themeDark = nullptr;
    HWND langAuto = nullptr;
    HWND langFr = nullptr;
    HWND langEn = nullptr;
    HWND logAgent = nullptr;
    HWND logPayload = nullptr;
    HFONT fontCardTitle = nullptr;
    HFONT fontSmall = nullptr;
    HFONT fontLabel = nullptr;
    HFONT fontValue = nullptr;
    HFONT fontLogTitle = nullptr;
    HFONT fontLog = nullptr;
    HBRUSH cardBrush = nullptr;
    HBRUSH agentBrush = nullptr;
    HBRUSH payloadBrush = nullptr;
    HICON iconBig = nullptr;
    HICON iconSmall = nullptr;
    bool richEdit = false;
    Theme theme;
    int themeMode = 0;
    bool themeReady = false;
    sih::Lang lang = sih::Lang::Fr;
    int langMode = 0;
    bool langReady = false;
    HANDLE child = nullptr;
    int dpi = 96;
    bool enabled = false;
    bool autostartWanted = false;
    bool minimized = false;
    unsigned minimizedTicks = 0;
    std::wstring lastAgentLog;
    std::wstring lastPayloadLog;
    std::wstring agentLogText;
    std::wstring payloadLogText;
    struct LogStamp {
        bool valid = false;
        ULONGLONG size = 0;
        FILETIME time{};
    };
    LogStamp agentStamp;
    LogStamp payloadStamp;
    StatusInfo status;
    std::wstring lastStatusKey;
};

App g;

const wchar_t* T(const wchar_t* fr, const wchar_t* en) {
    return sih::Tr(g.lang, fr, en);
}

struct LayoutRects {
    RECT main{};
    RECT autoStart{};
    RECT theme{};
    RECT lang{};
    RECT status{};
    RECT logs{};
    RECT toggleButton{};
    RECT autoButton{};
    RECT themeAutoButton{};
    RECT themeLightButton{};
    RECT themeDarkButton{};
    RECT langAutoButton{};
    RECT langFrButton{};
    RECT langEnButton{};
    RECT logAgentLabel{};
    RECT logAgent{};
    RECT logPayloadLabel{};
    RECT logPayload{};
};

int Px(int value) {
    return MulDiv(value, g.dpi, 96);
}

Color GdiColor(COLORREF color, BYTE alpha = 255) {
    return Color(alpha, GetRValue(color), GetGValue(color), GetBValue(color));
}

int MonitorDpi(HMONITOR monitor) {
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static GetDpiForMonitorFn getDpi = []() {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        return shcore ? reinterpret_cast<GetDpiForMonitorFn>(
                            GetProcAddress(shcore, "GetDpiForMonitor"))
                      : nullptr;
    }();
    UINT dx = 0, dy = 0;
    if (getDpi && monitor &&
        SUCCEEDED(getDpi(monitor, 0 /* MDT_EFFECTIVE_DPI */, &dx, &dy)) &&
        dx > 0) {
        return static_cast<int>(dx);
    }
    return 96;
}

bool MonitorWorkArea(HMONITOR monitor, RECT& work) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (monitor && GetMonitorInfoW(monitor, &info)) {
        work = info.rcWork;
        return true;
    }
    return false;
}

std::wstring ModuleDir() {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        return L"";
    }
    std::wstring s(path, n);
    size_t slash = s.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : s.substr(0, slash + 1);
}

std::wstring ModulePath(const wchar_t* name) {
    return ModuleDir() + name;
}

DWORD ReadDword(const wchar_t* name, DWORD defaultValue = 0) {
    DWORD value = defaultValue;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, name, RRF_RT_REG_DWORD,
                     &type, &value, &size) != ERROR_SUCCESS) {
        return defaultValue;
    }
    return value;
}

bool WriteDword(const wchar_t* name, DWORD value) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRegSubKey, name, REG_DWORD,
                           &value, sizeof(value)) == ERROR_SUCCESS;
}

// ---------------------------------------------------------------------------
// Thème : clair/sombre (Auto = réglage Windows) + couleur d'accentuation
// ---------------------------------------------------------------------------
COLORREF MixColor(COLORREF a, COLORREF b, int percentB) {
    const int pa = 100 - percentB;
    return RGB((GetRValue(a) * pa + GetRValue(b) * percentB) / 100,
               (GetGValue(a) * pa + GetGValue(b) * percentB) / 100,
               (GetBValue(a) * pa + GetBValue(b) * percentB) / 100);
}

int Luma(COLORREF c) {
    return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
}

bool SystemUsesDarkTheme() {
    DWORD value = 1;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kPersonalizeKey, L"AppsUseLightTheme",
                     RRF_RT_REG_DWORD, &type, &value, &size) != ERROR_SUCCESS) {
        return false;
    }
    return value == 0;
}

bool SystemHighContrast() {
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof(hc);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) &&
           (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

COLORREF SystemAccentColor() {
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    // AccentColorMenu est stocké en 0xAABBGGRR (COLORREF).
    if (RegGetValueW(HKEY_CURRENT_USER, kAccentKey, L"AccentColorMenu",
                     RRF_RT_REG_DWORD, &type, &value, &size) == ERROR_SUCCESS &&
        (value & 0xFFFFFF) != 0) {
        return RGB(value & 0xFF, (value >> 8) & 0xFF, (value >> 16) & 0xFF);
    }
    size = sizeof(value);
    // Repli : ColorizationColor du DWM, stocké en 0xAARRGGBB.
    if (RegGetValueW(HKEY_CURRENT_USER, kDwmKey, L"ColorizationColor",
                     RRF_RT_REG_DWORD, &type, &value, &size) == ERROR_SUCCESS) {
        const COLORREF color =
            RGB((value >> 16) & 0xFF, (value >> 8) & 0xFF, value & 0xFF);
        if ((color & 0xFFFFFF) != 0) {
            return color;
        }
    }
    return RGB(0, 103, 192);
}

void BuildTheme(bool dark, COLORREF accentBase, bool highContrast) {
    Theme t;
    t.dark = dark;
    t.highContrast = highContrast;
    t.accentBase = accentBase;
    if (highContrast) {
        // Palette système « Contraste élevé ».
        t.bg = GetSysColor(COLOR_WINDOW);
        t.card = t.bg;
        t.border = GetSysColor(COLOR_WINDOWFRAME);
        t.text = GetSysColor(COLOR_WINDOWTEXT);
        t.muted = t.text;
        t.accent = GetSysColor(COLOR_HIGHLIGHT);
        t.onAccent = GetSysColor(COLOR_HIGHLIGHTTEXT);
        t.green = t.text;
        t.logText = t.text;
        t.agent = GetSysColor(COLOR_HIGHLIGHT);
        t.payload = GetSysColor(COLOR_HIGHLIGHT);
        t.agentBg = t.bg;
        t.payloadBg = t.bg;
        t.errorText = GetSysColor(COLOR_HIGHLIGHTTEXT);
        t.errorBg = GetSysColor(COLOR_HIGHLIGHT);
        t.warnText = GetSysColor(COLOR_HIGHLIGHTTEXT);
        t.warnBg = GetSysColor(COLOR_HIGHLIGHT);
        t.switchOff = GetSysColor(COLOR_BTNFACE);
        t.switchOffBorder = GetSysColor(COLOR_BTNTEXT);
        t.switchKnob = GetSysColor(COLOR_BTNTEXT);
        g.theme = t;
        g.themeReady = true;
        return;
    }
    // En thème sombre, l'accent système est éclairci pour rester lisible.
    t.accent = dark ? MixColor(accentBase, RGB(255, 255, 255), 22)
                    : accentBase;
    t.onAccent = Luma(t.accent) > 150 ? RGB(20, 20, 20) : RGB(255, 255, 255);
    if (dark) {
        t.bg = RGB(28, 28, 28);
        t.card = RGB(40, 40, 40);
        t.border = RGB(64, 64, 64);
        t.text = RGB(240, 240, 240);
        t.muted = RGB(170, 170, 170);
        t.green = RGB(108, 203, 119);
        t.logText = RGB(225, 225, 225);
        t.agent = RGB(122, 180, 255);
        t.payload = RGB(196, 158, 255);
        t.agentBg = RGB(33, 39, 48);
        t.payloadBg = RGB(40, 35, 47);
        t.errorText = RGB(255, 150, 150);
        t.errorBg = RGB(78, 30, 30);
        t.warnText = RGB(255, 205, 120);
        t.warnBg = RGB(74, 53, 20);
        t.switchOff = RGB(70, 70, 70);
        t.switchOffBorder = RGB(105, 105, 105);
        t.switchKnob = RGB(200, 200, 200);
    } else {
        t.bg = RGB(243, 243, 243);
        t.card = RGB(255, 255, 255);
        t.border = RGB(224, 224, 224);
        t.text = RGB(26, 26, 26);
        t.muted = RGB(96, 96, 96);
        t.green = RGB(15, 123, 15);
        t.logText = RGB(45, 45, 45);
        t.agent = RGB(0, 103, 192);
        t.payload = RGB(112, 72, 160);
        t.agentBg = RGB(243, 247, 252);
        t.payloadBg = RGB(249, 245, 252);
        t.errorText = RGB(168, 20, 20);
        t.errorBg = RGB(253, 228, 228);
        t.warnText = RGB(132, 76, 0);
        t.warnBg = RGB(255, 243, 208);
        t.switchOff = RGB(234, 234, 234);
        t.switchOffBorder = RGB(178, 178, 178);
        t.switchKnob = RGB(92, 92, 92);
    }
    g.theme = t;
    g.themeReady = true;
}

// Relit le mode (GuiTheme), le thème système et l'accent ; true si changement.
bool ComputeTheme() {
    int mode = static_cast<int>(ReadDword(L"GuiTheme", 0));
    if (mode < 0 || mode > 2) {
        mode = 0;
    }
    const bool dark = mode == 2 || (mode == 0 && SystemUsesDarkTheme());
    const bool highContrast = SystemHighContrast();
    const COLORREF accentBase = SystemAccentColor();
    const bool changed = !g.themeReady || g.themeMode != mode ||
                         g.theme.dark != dark ||
                         g.theme.highContrast != highContrast ||
                         g.theme.accentBase != accentBase;
    g.themeMode = mode;
    if (changed) {
        BuildTheme(dark, accentBase, highContrast);
    }
    return changed;
}

// Relit Lang (0 auto, 1 fr, 2 en) et la langue système ; true si changement.
bool ComputeLanguage() {
    const int mode = static_cast<int>(sih::ReadLangValue());
    const sih::Lang next = mode == 1   ? sih::Lang::Fr
                           : mode == 2 ? sih::Lang::En
                                       : sih::SystemLang();
    const bool changed = !g.langReady || g.langMode != mode || g.lang != next;
    g.langMode = mode;
    g.lang = next;
    g.langReady = true;
    return changed;
}

void ApplyDarkLogScrollBars(HWND edit) {
    using SetWindowThemeFn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    static auto setWindowTheme = []() {
        HMODULE uxtheme = LoadLibraryW(L"uxtheme.dll");
        return uxtheme ? reinterpret_cast<SetWindowThemeFn>(
                             GetProcAddress(uxtheme, "SetWindowTheme"))
                       : nullptr;
    }();
    if (setWindowTheme && edit) {
        setWindowTheme(edit, g.theme.dark ? L"DarkMode_Explorer" : L"Explorer",
                       nullptr);
    }
}

void CreateThemeBrushes() {
    HBRUSH oldCard = g.cardBrush;
    HBRUSH oldAgent = g.agentBrush;
    HBRUSH oldPayload = g.payloadBrush;
    g.cardBrush = CreateSolidBrush(g.theme.card);
    g.agentBrush = CreateSolidBrush(g.theme.agentBg);
    g.payloadBrush = CreateSolidBrush(g.theme.payloadBg);
    if (oldCard) {
        DeleteObject(oldCard);
    }
    if (oldAgent) {
        DeleteObject(oldAgent);
    }
    if (oldPayload) {
        DeleteObject(oldPayload);
    }
}

HRESULT SetDwmAttribute(HWND hwnd, DWORD attribute, LPCVOID value, DWORD size) {
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetWindowAttributeFn setAttribute = []() {
        HMODULE dwmapi = LoadLibraryW(L"dwmapi.dll");
        return dwmapi ? reinterpret_cast<DwmSetWindowAttributeFn>(
                            GetProcAddress(dwmapi, "DwmSetWindowAttribute"))
                      : nullptr;
    }();
    return setAttribute ? setAttribute(hwnd, attribute, value, size)
                        : static_cast<HRESULT>(E_NOTIMPL);
}

void ApplyDarkTitleBar(HWND hwnd) {
    const BOOL dark = g.theme.dark ? TRUE : FALSE;
    // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (barre de titre sombre/clair).
    SetDwmAttribute(hwnd, 20, &dark, sizeof(dark));
}

DWORD FindTrayPid() {
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!tray) {
        return 0;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(tray, &pid);
    return pid;
}

bool AgentRunning() {
    HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, kMutexName);
    if (mutex) {
        CloseHandle(mutex);
    }
    return mutex != nullptr;
}

bool RunEntryExists() {
    DWORD type = 0;
    DWORD size = 0;
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                        &type, nullptr, &size) == ERROR_SUCCESS;
}

bool RunCliWait(const wchar_t* args) {
    const std::wstring exe = ModulePath(L"SoundIconHider.exe");
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    const DWORD wait = WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 1;
    if (wait == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &code);
    }
    CloseHandle(pi.hProcess);
    return wait == WAIT_OBJECT_0 && code == 0;
}

bool SetAutostart(bool enable) {
    // Réutilise la commande CLI (même logique et même contrôle de l'agent).
    return RunCliWait(enable ? L"autostart on" : L"autostart off");
}

StatusInfo ReadStatus() {
    StatusInfo info;
    info.enabled = ReadDword(L"Enabled");
    info.pid = FindTrayPid();
    info.applied = ReadDword(L"AppliedPid");
    info.hookPid = ReadDword(L"HookPid");
    info.hookEarly = ReadDword(L"HookEarly");
    info.agent = AgentRunning();
    return info;
}

void ShowError(const wchar_t* text) {
    MessageBoxW(g.window, text, L"SoundIconHider", MB_ICONWARNING);
}

// ---------------------------------------------------------------------------
// Journaux : agent.log en UTF-8 (avec BOM), payload.log en UTF-16LE brut.
// Seule la fin du fichier (1 Mio max) est lue : coût borné quelle que soit la
// taille du journal, et les journaux de plus de 16 Mo restent affichables.
// ---------------------------------------------------------------------------
constexpr size_t kLogTailBytes = 1024 * 1024;

std::wstring TailLines(const std::wstring& in, size_t maxLines);

std::wstring ReadLog(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return L"";
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart <= 0) {
        CloseHandle(h);
        return L"";
    }

    // Encodage détecté sur les premiers octets (BOM ou motif UTF-16LE brut).
    unsigned char head[3]{};
    DWORD headRead = 0;
    ReadFile(h, head, sizeof(head), &headRead, nullptr);
    bool utf16 = false;
    bool utf8Bom = false;
    if (headRead >= 2 && head[0] == 0xFF && head[1] == 0xFE) {
        utf16 = true;
    } else if (headRead >= 3 && head[0] == 0xEF && head[1] == 0xBB &&
               head[2] == 0xBF) {
        utf8Bom = true;
    } else if (headRead >= 2 && head[0] != 0 && head[1] == 0) {
        utf16 = true;
    }

    const LONGLONG tail = static_cast<LONGLONG>(kLogTailBytes);
    LONGLONG start = size.QuadPart > tail ? size.QuadPart - tail : 0;
    if (utf16 && (start & 1)) {
        --start;
    }
    const size_t toRead = static_cast<size_t>(size.QuadPart - start);
    std::vector<char> data(toRead);
    LARGE_INTEGER pos{};
    pos.QuadPart = start;
    DWORD read = 0;
    if (!SetFilePointerEx(h, pos, nullptr, FILE_BEGIN) ||
        (toRead && (!ReadFile(h, data.data(), static_cast<DWORD>(toRead), &read,
                              nullptr) ||
                    read != toRead))) {
        CloseHandle(h);
        return L"";
    }
    CloseHandle(h);

    size_t offset = 0;
    if (start > 0) {
        // Bloc pris au milieu du fichier : ignorer la première ligne partielle.
        bool found = false;
        if (utf16) {
            for (size_t i = 0; i + 1 < data.size(); i += 2) {
                if (data[i] == '\n' && data[i + 1] == '\0') {
                    offset = i + 2;
                    found = true;
                    break;
                }
            }
        } else {
            for (size_t i = 0; i < data.size(); ++i) {
                if (data[i] == '\n') {
                    offset = i + 1;
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            return L"";
        }
    } else if (utf16) {
        if (headRead >= 2 && head[0] == 0xFF && head[1] == 0xFE) {
            offset = 2;
        }
    } else if (utf8Bom) {
        offset = 3;
    }
    if (offset >= data.size()) {
        return L"";
    }

    std::wstring text;
    if (utf16) {
        size_t bytes = data.size() - offset;
        bytes &= ~static_cast<size_t>(1);
        text.resize(bytes / sizeof(wchar_t));
        if (bytes) {
            memcpy(text.data(), data.data() + offset, bytes);
        }
    } else {
        const char* begin = data.data() + offset;
        const int bytes = static_cast<int>(data.size() - offset);
        const int n = MultiByteToWideChar(CP_UTF8, 0, begin, bytes, nullptr, 0);
        if (n > 0) {
            text.resize(static_cast<size_t>(n));
            MultiByteToWideChar(CP_UTF8, 0, begin, bytes, text.data(), n);
        }
    }
    return TailLines(text, kMaxLogLines);
}

std::wstring TailLines(const std::wstring& in, size_t maxLines) {
    std::wstring text;
    text.reserve(in.size() + in.size() / 16);
    for (wchar_t c : in) {
        if (c == L'\r') {
            continue;
        }
        if (c == L'\n') {
            text += L"\r\n";
        } else {
            text += c;
        }
    }
    size_t lines = 0;
    for (wchar_t c : text) {
        if (c == L'\n') {
            ++lines;
        }
    }
    if (lines <= maxLines) {
        return text;
    }
    size_t skip = lines - maxLines;
    size_t pos = 0;
    while (skip-- > 0) {
        pos = text.find(L'\n', pos);
        if (pos == std::wstring::npos) {
            return text;
        }
        ++pos;
    }
    return text.substr(pos);
}

std::wstring LogDir() {
    wchar_t base[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) {
        return L"";
    }
    return std::wstring(base) + L"\\SoundIconHider";
}

std::wstring BuildLogBody(const std::wstring& path) {
    std::wstring body = path.empty() ? L"" : ReadLog(path);
    if (body.empty()) {
        return T(L"(aucun journal)", L"(no log)");
    }
    if (body.size() < 2 || body.compare(body.size() - 2, 2, L"\r\n") != 0) {
        body += L"\r\n";
    }
    return body;
}

// Ne relit le fichier que si sa taille ou sa date de modification a changé.
bool LogFileChanged(const std::wstring& path, App::LogStamp& stamp) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool exists =
        GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != FALSE;
    const ULONGLONG size =
        exists ? (static_cast<ULONGLONG>(data.nFileSizeHigh) << 32) |
                     data.nFileSizeLow
               : 0;
    FILETIME time{};
    if (exists) {
        time = data.ftLastWriteTime;
    }
    if (stamp.valid && stamp.size == size &&
        stamp.time.dwLowDateTime == time.dwLowDateTime &&
        stamp.time.dwHighDateTime == time.dwHighDateTime) {
        return false;
    }
    stamp.valid = true;
    stamp.size = size;
    stamp.time = time;
    return true;
}

struct LogWindowUpdate {
    bool reuse = false;
    size_t dropLines = 0;
    size_t insertAt = 0;
};

// Détecte le cas courant où le nouveau texte est un suffixe de l'ancien
// (fenêtre glissante des 250 dernières lignes) suivi de nouvelles lignes.
LogWindowUpdate ComputeLogWindowUpdate(const std::wstring& oldText,
                                       const std::wstring& text) {
    LogWindowUpdate update;
    if (oldText.empty() || text == oldText) {
        return update;
    }
    size_t boundary = 0;
    while (boundary < oldText.size()) {
        const size_t remaining = oldText.size() - boundary;
        if (remaining <= text.size() &&
            text.compare(0, remaining, oldText, boundary, remaining) == 0) {
            update.reuse = true;
            for (size_t i = 0; i < boundary; ++i) {
                if (oldText[i] == L'\n') {
                    ++update.dropLines;
                }
            }
            update.insertAt = remaining;
            return update;
        }
        const size_t nl = oldText.find(L'\n', boundary);
        if (nl == std::wstring::npos) {
            break;
        }
        boundary = nl + 1;
    }
    return update;
}

// Les lignes en erreur sont en rouge gras sur fond rosé, les avertissements
// en orange foncé sur fond ambré (RichEdit 4.1, repli texte brut si absent).
void UpdateLogControl(HWND edit, const std::wstring& oldText,
                      const std::wstring& text, COLORREF baseBg) {
    SendMessageW(edit, WM_SETREDRAW, FALSE, 0);
    if (!g.richEdit) {
        SetWindowTextW(edit, text.c_str());
    } else {
        const LogWindowUpdate update = ComputeLogWindowUpdate(oldText, text);
        SendMessageW(edit, EM_SETREADONLY, FALSE, 0);
        bool reuse = update.reuse;
        if (reuse && update.dropLines > 0) {
            const LRESULT firstKept = SendMessageW(
                edit, EM_LINEINDEX, static_cast<WPARAM>(update.dropLines), 0);
            if (firstKept < 0) {
                reuse = false;
            } else if (firstKept > 0) {
                SendMessageW(edit, EM_SETSEL, 0, static_cast<LPARAM>(firstKept));
                SendMessageW(edit, EM_REPLACESEL, FALSE,
                             reinterpret_cast<LPARAM>(L""));
            }
        }
        size_t pos = 0;
        if (reuse) {
            pos = update.insertAt;
        } else {
            SetWindowTextW(edit, L"");
        }
        while (pos < text.size()) {
            size_t end = text.find(L'\n', pos);
            std::wstring line =
                end == std::wstring::npos ? text.substr(pos)
                                          : text.substr(pos, end - pos);
            if (!line.empty() && line.back() == L'\r') {
                line.pop_back();
            }
            const LogSeverity severity = ClassifyLogLine(line);
            CHARFORMAT2W cf{};
            cf.cbSize = sizeof(cf);
            cf.dwMask = CFM_COLOR | CFM_BOLD | CFM_BACKCOLOR;
            cf.crBackColor = baseBg;
            cf.crTextColor = g.theme.logText;
            cf.dwEffects = 0;
            if (severity == LogSeverity::Error) {
                cf.crTextColor = g.theme.errorText;
                cf.crBackColor = g.theme.errorBg;
                cf.dwEffects = CFE_BOLD;
            } else if (severity == LogSeverity::Warning) {
                cf.crTextColor = g.theme.warnText;
                cf.crBackColor = g.theme.warnBg;
                cf.dwEffects = CFE_BOLD;
            }
            const int len = GetWindowTextLengthW(edit);
            SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(len),
                         static_cast<LPARAM>(len));
            SendMessageW(edit, EM_SETCHARFORMAT, SCF_SELECTION,
                         reinterpret_cast<LPARAM>(&cf));
            const std::wstring out = line + L"\r\n";
            SendMessageW(edit, EM_REPLACESEL, FALSE,
                         reinterpret_cast<LPARAM>(out.c_str()));
            if (end == std::wstring::npos) {
                break;
            }
            pos = end + 1;
        }
        SendMessageW(edit, EM_SETREADONLY, TRUE, 0);
    }
    const int len = GetWindowTextLengthW(edit);
    SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(len),
                 static_cast<LPARAM>(len));
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    SendMessageW(edit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(edit, nullptr, TRUE);
}

// ---------------------------------------------------------------------------
// Dessin (GDI+ pour les formes, GDI pour le texte)
// ---------------------------------------------------------------------------
void AddRoundRect(GraphicsPath& path, REAL x, REAL y, REAL w, REAL h,
                  REAL radius) {
    if (radius * 2 > w) {
        radius = w / 2;
    }
    if (radius * 2 > h) {
        radius = h / 2;
    }
    REAL d = radius * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

void DrawCard(Graphics& graphics, const RECT& rect) {
    const REAL radius = static_cast<REAL>(Px(10));
    const REAL x = static_cast<REAL>(rect.left);
    const REAL y = static_cast<REAL>(rect.top);
    const REAL w = static_cast<REAL>(rect.right - rect.left - 1);
    const REAL h = static_cast<REAL>(rect.bottom - rect.top - 1);
    GraphicsPath path;
    AddRoundRect(path, x + 0.5f, y + 0.5f, w, h, radius);
    SolidBrush fill(GdiColor(g.theme.card));
    graphics.FillPath(&fill, &path);
    Pen border(GdiColor(g.theme.border), 1.0f);
    graphics.DrawPath(&border, &path);
}

void DrawSwitch(HDC dc, const RECT& rc, bool on, bool disabled, bool focus) {
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);

    SolidBrush card(GdiColor(g.theme.card));
    graphics.FillRectangle(&card, rc.left, rc.top, rc.right - rc.left,
                           rc.bottom - rc.top);

    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    const int trackW = Px(40);
    const int trackH = Px(22);
    const int tx = rc.left + (width - trackW) / 2;
    const int ty = rc.top + (height - trackH) / 2;

    GraphicsPath track;
    AddRoundRect(track, static_cast<REAL>(tx), static_cast<REAL>(ty),
                 static_cast<REAL>(trackW), static_cast<REAL>(trackH),
                 trackH / 2.0f);

    Color fillColor;
    if (disabled) {
        fillColor = on ? GdiColor(MixColor(g.theme.accent, g.theme.card, 55))
                       : GdiColor(MixColor(g.theme.switchOff, g.theme.card, 50));
    } else {
        fillColor = on ? GdiColor(g.theme.accent) : GdiColor(g.theme.switchOff);
    }
    SolidBrush fill(fillColor);
    graphics.FillPath(&fill, &track);
    if (!on) {
        Pen pen(disabled ? GdiColor(MixColor(g.theme.switchOffBorder,
                                             g.theme.card, 50))
                         : GdiColor(g.theme.switchOffBorder),
                1.5f);
        graphics.DrawPath(&pen, &track);
    }

    const int knobD = trackH - Px(6);
    const REAL kx = on ? static_cast<REAL>(tx + trackW - knobD - Px(3))
                       : static_cast<REAL>(tx + Px(3));
    const REAL ky = static_cast<REAL>(ty + (trackH - knobD) / 2);
    Color knobColor;
    if (on) {
        knobColor = Color(255, 255, 255, 255);
    } else if (disabled) {
        knobColor = GdiColor(MixColor(g.theme.switchKnob, g.theme.card, 50));
    } else {
        knobColor = GdiColor(g.theme.switchKnob);
    }
    SolidBrush knob(knobColor);
    graphics.FillEllipse(&knob, kx, ky, static_cast<REAL>(knobD),
                         static_cast<REAL>(knobD));

    if (focus) {
        RECT focusRect = rc;
        InflateRect(&focusRect, -Px(2), -Px(2));
        GraphicsPath ring;
        AddRoundRect(ring, static_cast<REAL>(focusRect.left),
                     static_cast<REAL>(focusRect.top),
                     static_cast<REAL>(focusRect.right - focusRect.left - 1),
                     static_cast<REAL>(focusRect.bottom - focusRect.top - 1),
                     static_cast<REAL>(Px(6)));
        Pen pen(GdiColor(g.theme.accent), 1.5f);
        graphics.DrawPath(&pen, &ring);
    }
}

void DrawThemeSegment(HDC dc, const RECT& rc, const wchar_t* text,
                      bool selected, bool focus) {
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    SolidBrush card(GdiColor(g.theme.card));
    graphics.FillRectangle(&card, rc.left, rc.top, rc.right - rc.left,
                           rc.bottom - rc.top);
    if (rc.right <= rc.left || rc.bottom <= rc.top) {
        return;
    }
    GraphicsPath path;
    AddRoundRect(path, static_cast<REAL>(rc.left) + 0.5f,
                 static_cast<REAL>(rc.top) + 0.5f,
                 static_cast<REAL>(rc.right - rc.left - 1),
                 static_cast<REAL>(rc.bottom - rc.top - 1),
                 static_cast<REAL>(Px(6)));
    if (selected) {
        SolidBrush fill(GdiColor(g.theme.accent));
        graphics.FillPath(&fill, &path);
    } else {
        SolidBrush fill(GdiColor(g.theme.card));
        graphics.FillPath(&fill, &path);
        Pen border(GdiColor(g.theme.border), 1.0f);
        graphics.DrawPath(&border, &path);
    }
    if (focus) {
        Pen ring(GdiColor(selected ? g.theme.onAccent : g.theme.accent), 1.5f);
        graphics.DrawPath(&ring, &path);
    }
    HGDIOBJ old = SelectObject(dc, g.fontLogTitle);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, selected ? g.theme.onAccent : g.theme.muted);
    RECT tr = rc;
    DrawTextW(dc, text, -1, &tr,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

void DrawLabel(HDC dc, const std::wstring& text, const RECT& rect, HFONT font,
               COLORREF color, UINT flags) {
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT r = rect;
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r,
              flags | DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER);
    SelectObject(dc, old);
}

LayoutRects ComputeLayout(int width, int height) {
    LayoutRects layout;
    const int margin = Px(10);
    const int gap = Px(5);
    const int cardW = width - 2 * margin;
    int y = margin;

    layout.main = {margin, y, margin + cardW, y + Px(84)};
    y = layout.main.bottom + gap;
    layout.autoStart = {margin, y, margin + cardW, y + Px(72)};
    y = layout.autoStart.bottom + gap;
    layout.theme = {margin, y, margin + cardW, y + Px(62)};
    y = layout.theme.bottom + gap;
    layout.lang = {margin, y, margin + cardW, y + Px(62)};
    y = layout.lang.bottom + gap;
    layout.status = {margin, y, margin + cardW, y + Px(100)};
    y = layout.status.bottom + gap;
    layout.logs = {margin, y, margin + cardW, height - margin};
    if (layout.logs.bottom < layout.logs.top + Px(160)) {
        layout.logs.bottom = layout.logs.top + Px(160);
    }

    const int buttonW = Px(48);
    const int buttonH = Px(32);
    layout.toggleButton = {
        layout.main.right - Px(10) - buttonW,
        layout.main.top + (layout.main.bottom - layout.main.top - buttonH) / 2,
        layout.main.right - Px(10),
        layout.main.top + (layout.main.bottom - layout.main.top - buttonH) / 2 +
            buttonH};
    layout.autoButton = {
        layout.autoStart.right - Px(10) - buttonW,
        layout.autoStart.top +
            (layout.autoStart.bottom - layout.autoStart.top - buttonH) / 2,
        layout.autoStart.right - Px(10),
        layout.autoStart.top +
            (layout.autoStart.bottom - layout.autoStart.top - buttonH) / 2 +
            buttonH};

    const int segW = Px(56);
    const int segH = Px(28);
    const int segGap = Px(4);
    const int segTotal = 3 * segW + 2 * segGap;
    const int segLeft = layout.theme.right - Px(10) - segTotal;
    const int segTop =
        layout.theme.top + ((layout.theme.bottom - layout.theme.top) - segH) / 2;
    layout.themeAutoButton = {segLeft, segTop, segLeft + segW, segTop + segH};
    layout.themeLightButton = {segLeft + segW + segGap, segTop,
                               segLeft + 2 * segW + segGap, segTop + segH};
    layout.themeDarkButton = {segLeft + 2 * (segW + segGap), segTop,
                              segLeft + segTotal, segTop + segH};

    const int langSegW = Px(44);
    const int langSegH = Px(28);
    const int langSegGap = Px(4);
    const int langSegTotal = 3 * langSegW + 2 * langSegGap;
    const int langSegLeft = layout.lang.right - Px(10) - langSegTotal;
    const int langSegTop =
        layout.lang.top + ((layout.lang.bottom - layout.lang.top) - langSegH) / 2;
    layout.langAutoButton = {langSegLeft, langSegTop,
                             langSegLeft + langSegW, langSegTop + langSegH};
    layout.langFrButton = {langSegLeft + langSegW + langSegGap, langSegTop,
                           langSegLeft + 2 * langSegW + langSegGap,
                           langSegTop + langSegH};
    layout.langEnButton = {langSegLeft + 2 * (langSegW + langSegGap), langSegTop,
                           langSegLeft + langSegTotal, langSegTop + langSegH};

    const int innerLeft = layout.logs.left + Px(10);
    const int innerRight = layout.logs.right - Px(10);
    const int labelH = Px(20);
    const int sectionGap = Px(8);
    int top = layout.logs.top + Px(34);
    const int bottom = layout.logs.bottom - Px(10);
    int editH = (bottom - top - 2 * labelH - sectionGap) / 2;
    if (editH < Px(40)) {
        editH = Px(40);
    }
    layout.logAgentLabel = {innerLeft, top, innerRight, top + labelH};
    layout.logAgent = {innerLeft, top + labelH, innerRight, top + labelH + editH};
    top = layout.logAgent.bottom + sectionGap;
    layout.logPayloadLabel = {innerLeft, top, innerRight, top + labelH};
    layout.logPayload = {innerLeft, top + labelH, innerRight,
                         top + labelH + editH};
    return layout;
}

void PaintWindow(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT client;
    GetClientRect(hwnd, &client);
    const int width = client.right;
    const int height = client.bottom;
    if (width <= 0 || height <= 0) {
        EndPaint(hwnd, &ps);
        return;
    }

    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    HGDIOBJ oldBitmap = SelectObject(mem, bitmap);

    const LayoutRects layout = ComputeLayout(width, height);
    const StatusInfo& status = g.status;

    {
        Graphics graphics(mem);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        SolidBrush background(GdiColor(g.theme.bg));
        graphics.FillRectangle(&background, 0, 0, width, height);
        DrawCard(graphics, layout.main);
        DrawCard(graphics, layout.autoStart);
        DrawCard(graphics, layout.theme);
        DrawCard(graphics, layout.lang);
        DrawCard(graphics, layout.status);
        DrawCard(graphics, layout.logs);
    }

    const UINT leftEllipsis =
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
    const int contentLeft = layout.main.left + Px(10);
    const int mainTextRight = layout.toggleButton.left - Px(8);
    RECT r = {contentLeft, layout.main.top + Px(14), mainTextRight,
         layout.main.top + Px(40)};
    DrawLabel(mem, T(L"Masquer l'icône Volume", L"Hide the Volume icon"), r,
              g.fontCardTitle, g.theme.text, leftEllipsis);
    const wchar_t* subtitle =
        T(L"L'icône est actuellement visible.", L"The icon is currently visible.");
    COLORREF subtitleColor = g.theme.muted;
    if (g.child) {
        subtitle = T(L"Opération en cours…", L"Operation in progress…");
        subtitleColor = g.theme.accent;
    } else if (status.masked()) {
        subtitle =
            T(L"L'icône est actuellement masquée.", L"The icon is currently hidden.");
    } else if (status.enabled) {
        subtitle = T(L"En attente de l'agent…", L"Waiting for the agent…");
    }
    r = {contentLeft, layout.main.top + Px(40), mainTextRight,
         layout.main.top + Px(62)};
    DrawLabel(mem, subtitle, r, g.fontSmall, subtitleColor, leftEllipsis);

    const int autoTextRight = layout.autoButton.left - Px(8);
    r = {contentLeft, layout.autoStart.top + Px(12), autoTextRight,
         layout.autoStart.top + Px(36)};
    DrawLabel(mem, T(L"Démarrer avec Windows", L"Start with Windows"), r,
              g.fontCardTitle, g.theme.text, leftEllipsis);
    r = {contentLeft, layout.autoStart.top + Px(36), autoTextRight,
         layout.autoStart.top + Px(58)};
    DrawLabel(mem,
              T(L"Lance l'agent à l'ouverture de session.",
                L"Starts the agent at sign-in."),
              r, g.fontSmall, g.theme.muted, leftEllipsis);

    const int themeTextRight = layout.themeAutoButton.left - Px(8);
    r = {contentLeft, layout.theme.top + Px(10), themeTextRight,
         layout.theme.top + Px(34)};
    DrawLabel(mem, T(L"Thème", L"Theme"), r, g.fontCardTitle, g.theme.text,
              leftEllipsis);
    const wchar_t* themeSubtitle =
        g.themeMode == 1   ? T(L"Clair (choix manuel)", L"Light (manual)")
        : g.themeMode == 2 ? T(L"Sombre (choix manuel)", L"Dark (manual)")
                           : T(L"Suit le réglage Windows",
                               L"Follows Windows setting");
    r = {contentLeft, layout.theme.top + Px(34), themeTextRight,
         layout.theme.top + Px(54)};
    DrawLabel(mem, themeSubtitle, r, g.fontSmall, g.theme.muted, leftEllipsis);

    const int langTextRight = layout.langAutoButton.left - Px(8);
    r = {contentLeft, layout.lang.top + Px(10), langTextRight,
         layout.lang.top + Px(34)};
    DrawLabel(mem, T(L"Langue", L"Language"), r, g.fontCardTitle, g.theme.text,
              leftEllipsis);
    const wchar_t* langSubtitle =
        g.langMode == 1   ? T(L"Français (choix manuel)", L"French (manual)")
        : g.langMode == 2 ? T(L"Anglais (choix manuel)", L"English (manual)")
                          : T(L"Suit le réglage Windows",
                              L"Follows Windows setting");
    r = {contentLeft, layout.lang.top + Px(34), langTextRight,
         layout.lang.top + Px(54)};
    DrawLabel(mem, langSubtitle, r, g.fontSmall, g.theme.muted, leftEllipsis);

    // Carte État : grille de 3 colonnes x 2 lignes.
    const int sx = layout.status.left + Px(12);
    const int rightEdge = layout.status.right - Px(12);
    const int colWidth = (rightEdge - sx) / 3;
    const int rowHeight = Px(38);
    const int sy = layout.status.top + Px(12);

    wchar_t pidText[64] = L"—";
    if (status.pid) {
        _snwprintf_s(pidText, _TRUNCATE, L"pid %lu", status.pid);
    }
    std::wstring hookText = T(L"Non", L"No");
    if (status.hookPid && status.hookPid == status.pid) {
        hookText = status.hookEarly ? T(L"Hooké (précoce)", L"Hooked (early)")
                                    : T(L"Hooké (tardif)", L"Hooked (late)");
    }
    struct Item {
        const wchar_t* label;
        std::wstring value;
        COLORREF color;
    };
    const Item items[6] = {
        {T(L"Réglage", L"Setting"),
         status.enabled ? T(L"Activé", L"Enabled") : T(L"Désactivé", L"Disabled"),
         g.theme.text},
        {L"Agent", status.agent ? T(L"En cours", L"Running")
                                : T(L"Arrêté", L"Stopped"),
         g.theme.text},
        {L"Explorer", pidText, g.theme.text},
        {L"Payload", hookText, g.theme.text},
        {T(L"Icône Volume", L"Volume icon"),
         status.masked() ? T(L"Masquée", L"Hidden") : T(L"Visible", L"Visible"),
         status.masked() ? g.theme.green : g.theme.muted},
        {T(L"Démarrage auto", L"Autostart"),
         g.autostartWanted ? T(L"Activé", L"Enabled")
                           : T(L"Désactivé", L"Disabled"),
         g.theme.text},
    };
    for (int i = 0; i < 6; ++i) {
        const int column = i % 3;
        const int row = i / 3;
        const int x = sx + column * colWidth;
        const int y = sy + row * rowHeight;
        r = {x, y, x + colWidth - Px(10), y + Px(17)};
        DrawLabel(mem, items[i].label, r, g.fontLabel, g.theme.muted,
                  leftEllipsis);
        r = {x, y + Px(17), x + colWidth - Px(10), y + Px(36)};
        DrawLabel(mem, items[i].value, r, g.fontValue, items[i].color,
                  leftEllipsis);
    }

    r = {layout.logs.left + Px(12), layout.logs.top + Px(8),
         layout.logs.right - Px(12), layout.logs.top + Px(32)};
    DrawLabel(mem, T(L"Journaux", L"Logs"), r, g.fontCardTitle, g.theme.text,
              leftEllipsis);
    if (ReadDword(L"Log") == 0) {
        RECT right = {layout.logs.left + Px(120), layout.logs.top + Px(8),
                      layout.logs.right - Px(12), layout.logs.top + Px(32)};
        DrawLabel(mem, T(L"Journaux désactivés (Log=0)", L"Logs disabled (Log=0)"),
                  right, g.fontSmall, g.theme.muted,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    {
        const int dot = Px(7);
        Graphics graphics(mem);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        SolidBrush agentDot(GdiColor(g.theme.agent));
        graphics.FillEllipse(&agentDot, static_cast<REAL>(layout.logAgentLabel.left),
                             static_cast<REAL>(layout.logAgentLabel.top +
                                               (Px(20) - dot) / 2),
                             static_cast<REAL>(dot), static_cast<REAL>(dot));
        SolidBrush payloadDot(GdiColor(g.theme.payload));
        graphics.FillEllipse(&payloadDot, static_cast<REAL>(layout.logPayloadLabel.left),
                             static_cast<REAL>(layout.logPayloadLabel.top +
                                               (Px(20) - dot) / 2),
                             static_cast<REAL>(dot), static_cast<REAL>(dot));
    }
    const int logTextX = layout.logAgentLabel.left + Px(12);
    r = {logTextX, layout.logAgentLabel.top, layout.logAgentLabel.right,
         layout.logAgentLabel.bottom};
    DrawLabel(mem, L"Agent (agent.log)", r, g.fontLogTitle, g.theme.agent,
              leftEllipsis);
    r = {logTextX, layout.logPayloadLabel.top, layout.logPayloadLabel.right,
         layout.logPayloadLabel.bottom};
    DrawLabel(mem, L"Payload (payload.log)", r, g.fontLogTitle,
              g.theme.payload, leftEllipsis);

    BitBlt(dc, 0, 0, width, height, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// ---------------------------------------------------------------------------
// État et actions
// ---------------------------------------------------------------------------
void SetButtonText(HWND button, const wchar_t* text) {
    wchar_t oldText[256];
    if (GetWindowTextW(button, oldText, 256) == 0 ||
        wcscmp(oldText, text) != 0) {
        SetWindowTextW(button, text);
    }
}

void Refresh() {
    if (!g.window) {
        return;
    }

    g.status = ReadStatus();
    const StatusInfo& status = g.status;

    // Répercute un changement de la clé Run fait par le CLI (autostart on/off)
    // quand aucune opération on/off de l'interface n'est en cours.
    if (!g.child) {
        const bool run = RunEntryExists();
        if (run != g.autostartWanted) {
            g.autostartWanted = run;
            InvalidateRect(g.autostart, nullptr, TRUE);
            InvalidateRect(g.window, nullptr, FALSE);
        }
    }

    SetButtonText(
        g.toggle,
        status.enabled
            ? T(L"Masquer l'icône Volume (activé)",
                L"Hide the Volume icon (enabled)")
            : T(L"Masquer l'icône Volume (désactivé)",
                L"Hide the Volume icon (disabled)"));
    SetButtonText(
        g.autostart,
        g.autostartWanted
            ? T(L"Démarrer avec Windows (activé)",
                L"Start with Windows (enabled)")
            : T(L"Démarrer avec Windows (désactivé)",
                L"Start with Windows (disabled)"));
    SetButtonText(g.themeAuto, T(L"Auto", L"Auto"));
    SetButtonText(g.themeLight, T(L"Clair", L"Light"));
    SetButtonText(g.themeDark, T(L"Sombre", L"Dark"));
    SetButtonText(g.langAuto, T(L"Auto", L"Auto"));
    SetButtonText(g.langFr, T(L"Français", L"French"));
    SetButtonText(g.langEn, T(L"Anglais", L"English"));

    if (g.enabled != (status.enabled != 0)) {
        g.enabled = status.enabled != 0;
        InvalidateRect(g.toggle, nullptr, TRUE);
    }

    wchar_t keyBuf[256];
    _snwprintf_s(keyBuf, _TRUNCATE, L"%lu|%lu|%lu|%lu|%lu|%d|%d|%lu",
                 status.enabled, status.pid, status.applied, status.hookPid,
                 status.hookEarly, status.agent ? 1 : 0, g.child ? 1 : 0,
                 ReadDword(L"Log"));
    std::wstring key = keyBuf;
    if (key != g.lastStatusKey) {
        g.lastStatusKey = key;
        InvalidateRect(g.window, nullptr, FALSE);
    }

    auto setLog = [](HWND edit, std::wstring& last, const std::wstring& text,
                     COLORREF baseBg) {
        if (text == last) {
            return;
        }
        UpdateLogControl(edit, last, text, baseBg);
        last = text;
    };
    const std::wstring dir = LogDir();
    const std::wstring agentPath = dir.empty() ? L"" : dir + L"\\agent.log";
    const std::wstring payloadPath =
        dir.empty() ? L"" : dir + L"\\payload.log";
    if (LogFileChanged(agentPath, g.agentStamp)) {
        g.agentLogText = BuildLogBody(agentPath);
    }
    if (LogFileChanged(payloadPath, g.payloadStamp)) {
        g.payloadLogText = BuildLogBody(payloadPath);
    }
    setLog(g.logAgent, g.lastAgentLog, g.agentLogText, g.theme.agentBg);
    setLog(g.logPayload, g.lastPayloadLog, g.payloadLogText,
           g.theme.payloadBg);
}

void RefreshTheme() {
    if (!ComputeTheme() || !g.window) {
        return;
    }
    CreateThemeBrushes();
    if (g.richEdit) {
        SendMessageW(g.logAgent, EM_SETBKGNDCOLOR, 0,
                     static_cast<LPARAM>(g.theme.agentBg));
        SendMessageW(g.logPayload, EM_SETBKGNDCOLOR, 0,
                     static_cast<LPARAM>(g.theme.payloadBg));
    }
    ApplyDarkLogScrollBars(g.logAgent);
    ApplyDarkLogScrollBars(g.logPayload);
    ApplyDarkTitleBar(g.window);
    // Force la reconstruction des journaux avec les nouvelles couleurs
    // (le Refresh qui suit repeint tout).
    g.lastAgentLog.clear();
    g.lastPayloadLog.clear();
    InvalidateRect(g.window, nullptr, TRUE);
    InvalidateRect(g.toggle, nullptr, TRUE);
    InvalidateRect(g.autostart, nullptr, TRUE);
    for (HWND button : {g.themeAuto, g.themeLight, g.themeDark, g.langAuto,
                        g.langFr, g.langEn}) {
        if (button) {
            InvalidateRect(button, nullptr, TRUE);
        }
    }
}

void RefreshLanguage() {
    if (!ComputeLanguage() || !g.window) {
        return;
    }
    SetWindowTextW(g.window,
                   T(L"SoundIconHider — icône Volume",
                     L"SoundIconHider — Volume icon"));
    // Le texte « aucun journal » et les noms des contrôles changent de langue.
    g.agentStamp.valid = false;
    g.payloadStamp.valid = false;
    g.lastAgentLog.clear();
    g.lastPayloadLog.clear();
    InvalidateRect(g.window, nullptr, TRUE);
    for (HWND button : {g.toggle, g.autostart, g.themeAuto, g.themeLight,
                        g.themeDark, g.langAuto, g.langFr, g.langEn}) {
        if (button) {
            InvalidateRect(button, nullptr, TRUE);
        }
    }
}

void RunCli(const wchar_t* args) {
    std::wstring exe = ModulePath(L"SoundIconHider.exe");
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        ShowError(T(L"SoundIconHider.exe est introuvable à côté de l'interface.",
                    L"SoundIconHider.exe was not found next to the interface."));
        return;
    }
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        ShowError(T(L"Impossible de lancer SoundIconHider.exe.",
                    L"Unable to start SoundIconHider.exe."));
        return;
    }
    CloseHandle(pi.hThread);
    g.child = pi.hProcess;
    EnableWindow(g.toggle, FALSE);
    InvalidateRect(g.toggle, nullptr, TRUE);
    Refresh();
}

void OnToggle() {
    if (g.child) {
        return;
    }
    bool enabled = ReadDword(L"Enabled") != 0;
    RunCli(enabled ? L"off" : L"on --log");
}

void OnTimer() {
    bool failed = false;
    DWORD code = 0;
    if (g.child && WaitForSingleObject(g.child, 0) == WAIT_OBJECT_0) {
        GetExitCodeProcess(g.child, &code);
        CloseHandle(g.child);
        g.child = nullptr;
        EnableWindow(g.toggle, TRUE);
        InvalidateRect(g.toggle, nullptr, TRUE);
        failed = code != 0;
        // on/off du CLI modifient la clé Run : rétablir le choix de la case.
        SetAutostart(g.autostartWanted);
        InvalidateRect(g.autostart, nullptr, TRUE);
    }
    if (failed) {
        ShowError(code == 1
                      ? T(L"L'opération n'a pas abouti (icône non masquée ou restauration non confirmée). Consultez les journaux.",
                          L"The operation did not complete (icon not hidden or restoration not confirmed). Check the logs.")
                      : T(L"Erreur : fichiers manquants ou clé de démarrage inaccessible. Consultez les journaux.",
                          L"Error: missing files or autostart key inaccessible. Check the logs."));
    }
    // Fenêtre minimisée : ne rafraîchit l'état que toutes les 2 s.
    if (!failed && IsIconic(g.window)) {
        if (++g.minimizedTicks % 4 != 0) {
            return;
        }
    } else {
        g.minimizedTicks = 0;
    }
    RefreshLanguage();
    RefreshTheme();
    Refresh();
}

void Layout(int width, int height) {
    if (!g.logAgent || !g.logPayload || !g.toggle || !g.autostart ||
        !g.themeAuto || !g.themeLight || !g.themeDark || !g.langAuto ||
        !g.langFr || !g.langEn) {
        return;
    }
    const LayoutRects layout = ComputeLayout(width, height);
    const HWND controls[10] = {g.toggle,      g.autostart,    g.themeAuto,
                               g.themeLight,  g.themeDark,    g.langAuto,
                               g.langFr,      g.langEn,       g.logAgent,
                               g.logPayload};
    const RECT rects[10] = {layout.toggleButton,     layout.autoButton,
                            layout.themeAutoButton,  layout.themeLightButton,
                            layout.themeDarkButton,  layout.langAutoButton,
                            layout.langFrButton,     layout.langEnButton,
                            layout.logAgent,         layout.logPayload};
    HDWP hdwp = BeginDeferWindowPos(10);
    for (int i = 0; i < 10; ++i) {
        const int w = rects[i].right - rects[i].left;
        const int h = rects[i].bottom - rects[i].top;
        if (hdwp) {
            hdwp = DeferWindowPos(hdwp, controls[i], nullptr, rects[i].left,
                                  rects[i].top, w, h,
                                  SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
        } else {
            SetWindowPos(controls[i], nullptr, rects[i].left, rects[i].top, w,
                         h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
        }
    }
    if (hdwp) {
        EndDeferWindowPos(hdwp);
    }
    // Un seul passage de peinture pour la fenêtre et tous ses contrôles :
    // évite de voir les contrôles repeindre un par un pendant le redimensionnement.
    RedrawWindow(g.window, nullptr, nullptr,
                 RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE);
}

HFONT MakeFont(int pixelHeight, int weight, const wchar_t* face) {
    return CreateFontW(-pixelHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

void CreateAppFonts() {
    g.fontCardTitle = MakeFont(Px(16), 600, L"Segoe UI");
    g.fontSmall = MakeFont(Px(13), 400, L"Segoe UI");
    g.fontLabel = MakeFont(Px(12), 400, L"Segoe UI");
    g.fontValue = MakeFont(Px(14), 600, L"Segoe UI");
    g.fontLogTitle = MakeFont(Px(13), 600, L"Segoe UI");
    g.fontLog = MakeFont(Px(12), 400, L"Consolas");
}

void DeleteAppFonts() {
    for (HFONT* font : {&g.fontCardTitle, &g.fontSmall, &g.fontLabel,
                        &g.fontValue, &g.fontLogTitle, &g.fontLog}) {
        if (*font) {
            DeleteObject(*font);
            *font = nullptr;
        }
    }
}

void ApplyLogFonts() {
    for (HWND edit : {g.logAgent, g.logPayload}) {
        if (g.fontLog && edit) {
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(g.fontLog),
                         TRUE);
        }
    }
}

void RecreateAppFonts() {
    const HFONT oldFonts[] = {g.fontCardTitle, g.fontSmall, g.fontLabel,
                              g.fontValue,     g.fontLogTitle, g.fontLog};
    g.fontCardTitle = g.fontSmall = g.fontLabel = g.fontValue =
        g.fontLogTitle = g.fontLog = nullptr;
    CreateAppFonts();
    ApplyLogFonts();
    for (HFONT font : oldFonts) {
        if (font) {
            DeleteObject(font);
        }
    }
    InvalidateRect(g.toggle, nullptr, TRUE);
    InvalidateRect(g.autostart, nullptr, TRUE);
    for (HWND button : {g.themeAuto, g.themeLight, g.themeDark, g.langAuto,
                        g.langFr, g.langEn}) {
        if (button) {
            InvalidateRect(button, nullptr, TRUE);
        }
    }
}

LRESULT CALLBACK ButtonSubclassProc(HWND hwnd, UINT msg, WPARAM wParam,
                                    LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (msg == WM_ERASEBKGND) {
        return 1;  // pas de fond système avant le dessin owner-draw
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g.window = hwnd;
        if (!g.langReady) {
            ComputeLanguage();
        }
        if (!g.themeReady) {
            ComputeTheme();
        }
        CreateThemeBrushes();

        CreateAppFonts();

        HINSTANCE inst = reinterpret_cast<HINSTANCE>(
            GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
        g.toggle = CreateWindowExW(
            0, L"BUTTON", T(L"Masquer l'icône Volume", L"Hide the Volume icon"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdToggle)), inst,
            nullptr);
        g.autostart = CreateWindowExW(
            0, L"BUTTON", T(L"Démarrer avec Windows", L"Start with Windows"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdAutostart)), inst,
            nullptr);
        g.autostartWanted = RunEntryExists();
        g.themeAuto = CreateWindowExW(
            0, L"BUTTON", T(L"Auto", L"Auto"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdThemeAuto)), inst,
            nullptr);
        g.themeLight = CreateWindowExW(
            0, L"BUTTON", T(L"Clair", L"Light"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdThemeLight)), inst,
            nullptr);
        g.themeDark = CreateWindowExW(
            0, L"BUTTON", T(L"Sombre", L"Dark"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdThemeDark)), inst,
            nullptr);
        g.langAuto = CreateWindowExW(
            0, L"BUTTON", T(L"Auto", L"Auto"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLangAuto)), inst,
            nullptr);
        g.langFr = CreateWindowExW(
            0, L"BUTTON", T(L"Français", L"French"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLangFr)), inst,
            nullptr);
        g.langEn = CreateWindowExW(
            0, L"BUTTON", T(L"Anglais", L"English"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLangEn)), inst,
            nullptr);
        for (HWND button : {g.toggle, g.autostart, g.themeAuto, g.themeLight,
                            g.themeDark, g.langAuto, g.langFr, g.langEn}) {
            SetWindowSubclass(button, ButtonSubclassProc, 1, 0);
        }
        const wchar_t* logClass = g.richEdit ? L"RICHEDIT50W" : L"EDIT";
        const DWORD logStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                               ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
                               ES_NOHIDESEL;
        g.logAgent = CreateWindowExW(
            0, logClass, L"", logStyle, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLogAgent)), inst,
            nullptr);
        g.logPayload = CreateWindowExW(
            0, logClass, L"", logStyle, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLogPayload)), inst,
            nullptr);
        if (g.richEdit) {
            SendMessageW(g.logAgent, EM_SETBKGNDCOLOR, 0,
                         static_cast<LPARAM>(g.theme.agentBg));
            SendMessageW(g.logPayload, EM_SETBKGNDCOLOR, 0,
                         static_cast<LPARAM>(g.theme.payloadBg));
            SendMessageW(g.logAgent, EM_EXLIMITTEXT, 0, 4 * 1024 * 1024);
            SendMessageW(g.logPayload, EM_EXLIMITTEXT, 0, 4 * 1024 * 1024);
        }
        ApplyLogFonts();

        ApplyDarkLogScrollBars(g.logAgent);
        ApplyDarkLogScrollBars(g.logPayload);

        RECT client;
        GetClientRect(hwnd, &client);
        Layout(client.right, client.bottom);
        Refresh();
        SetTimer(hwnd, kTimerId, 500, nullptr);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PaintWindow(hwnd);
        return 0;
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) {
            g.minimized = true;
        } else {
            const bool wasMinimized = g.minimized;
            g.minimized = false;
            g.minimizedTicks = 0;
            Layout(LOWORD(lParam), HIWORD(lParam));
            if (wasMinimized) {
                RefreshLanguage();
                RefreshTheme();
                Refresh();
            }
        }
        return 0;
    case WM_DPICHANGED: {
        const int newDpi = HIWORD(wParam);
        if (newDpi > 0 && newDpi != g.dpi) {
            g.dpi = newDpi;
            RecreateAppFonts();
            HINSTANCE inst = reinterpret_cast<HINSTANCE>(
                GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
            if (HICON bigIcon = reinterpret_cast<HICON>(LoadImageW(
                    inst, MAKEINTRESOURCEW(1), IMAGE_ICON, Px(32), Px(32),
                    LR_DEFAULTCOLOR))) {
                HICON old = reinterpret_cast<HICON>(SetClassLongPtrW(
                    hwnd, GCLP_HICON, reinterpret_cast<LONG_PTR>(bigIcon)));
                SendMessageW(hwnd, WM_SETICON, ICON_BIG,
                             reinterpret_cast<LPARAM>(bigIcon));
                g.iconBig = bigIcon;
                if (old) {
                    DestroyIcon(old);
                }
            }
            if (HICON smallIcon = reinterpret_cast<HICON>(LoadImageW(
                    inst, MAKEINTRESOURCEW(1), IMAGE_ICON, Px(16), Px(16),
                    LR_DEFAULTCOLOR))) {
                HICON old = reinterpret_cast<HICON>(SetClassLongPtrW(
                    hwnd, GCLP_HICONSM, reinterpret_cast<LONG_PTR>(smallIcon)));
                SendMessageW(hwnd, WM_SETICON, ICON_SMALL,
                             reinterpret_cast<LPARAM>(smallIcon));
                g.iconSmall = smallIcon;
                if (old) {
                    DestroyIcon(old);
                }
            }
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left,
                     suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        info->ptMinTrackSize.x = Px(kWindowWidth);
        info->ptMinTrackSize.y = Px(kMinHeight);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        HWND ctl = reinterpret_cast<HWND>(lParam);
        HBRUSH brush = g.cardBrush;
        COLORREF back = g.theme.card;
        if (ctl == g.logAgent) {
            brush = g.agentBrush;
            back = g.theme.agentBg;
        } else if (ctl == g.logPayload) {
            brush = g.payloadBrush;
            back = g.theme.payloadBg;
        }
        SetTextColor(dc, g.theme.logText);
        SetBkColor(dc, back);
        return reinterpret_cast<LRESULT>(brush);
    }
    case WM_DRAWITEM: {
        auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        const bool disabled = (item->itemState & ODS_DISABLED) != 0;
        const bool focus = (item->itemState & ODS_FOCUS) != 0;
        if (item->CtlID == kIdToggle) {
            DrawSwitch(item->hDC, item->rcItem, g.enabled, disabled, focus);
            return TRUE;
        }
        if (item->CtlID == kIdAutostart) {
            DrawSwitch(item->hDC, item->rcItem, g.autostartWanted, disabled,
                       focus);
            return TRUE;
        }
        if (item->CtlID == kIdThemeAuto || item->CtlID == kIdThemeLight ||
            item->CtlID == kIdThemeDark) {
            const int mode = static_cast<int>(item->CtlID) - kIdThemeAuto;
            const wchar_t* label =
                mode == 0   ? T(L"Auto", L"Auto")
                : mode == 1 ? T(L"Clair", L"Light")
                            : T(L"Sombre", L"Dark");
            DrawThemeSegment(item->hDC, item->rcItem, label,
                             g.themeMode == mode, focus);
            return TRUE;
        }
        if (item->CtlID == kIdLangAuto || item->CtlID == kIdLangFr ||
            item->CtlID == kIdLangEn) {
            const int mode = static_cast<int>(item->CtlID) - kIdLangAuto;
            const wchar_t* label =
                mode == 0 ? L"Auto" : mode == 1 ? L"FR" : L"EN";
            DrawThemeSegment(item->hDC, item->rcItem, label,
                             g.langMode == mode, focus);
            return TRUE;
        }
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == kIdToggle && HIWORD(wParam) == BN_CLICKED) {
            OnToggle();
        } else if (LOWORD(wParam) == kIdAutostart &&
                   HIWORD(wParam) == BN_CLICKED) {
            const bool wanted = !g.autostartWanted;
            if (SetAutostart(wanted)) {
                g.autostartWanted = wanted;
                InvalidateRect(g.autostart, nullptr, TRUE);
                InvalidateRect(hwnd, nullptr, FALSE);
                Refresh();
            } else {
                ShowError(T(L"Impossible de modifier la clé de démarrage automatique (agent introuvable ou accès refusé).",
                            L"Unable to modify the autostart key (agent not found or access denied)."));
            }
        } else if (HIWORD(wParam) == BN_CLICKED &&
                   LOWORD(wParam) >= kIdThemeAuto &&
                   LOWORD(wParam) <= kIdThemeDark) {
            const int mode = static_cast<int>(LOWORD(wParam)) - kIdThemeAuto;
            if (mode != g.themeMode) {
                WriteDword(L"GuiTheme", static_cast<DWORD>(mode));
                RefreshTheme();
                Refresh();
            }
        } else if (HIWORD(wParam) == BN_CLICKED &&
                   LOWORD(wParam) >= kIdLangAuto &&
                   LOWORD(wParam) <= kIdLangEn) {
            const int mode = static_cast<int>(LOWORD(wParam)) - kIdLangAuto;
            if (mode != g.langMode) {
                WriteDword(L"Lang", static_cast<DWORD>(mode));
                RefreshLanguage();
                Refresh();
            }
        }
        return 0;
    case WM_SETTINGCHANGE:
        if (lParam && wcscmp(reinterpret_cast<LPCWSTR>(lParam),
                              L"ImmersiveColorSet") == 0) {
            RefreshLanguage();
            RefreshTheme();
            Refresh();
        }
        return 0;
    case WM_TIMER:
        if (wParam == kTimerId) {
            OnTimer();
        }
        return 0;
    case WM_DESTROY: {
        KillTimer(hwnd, kTimerId);
        WINDOWPLACEMENT wp{};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(hwnd, &wp)) {
            const RECT normal = wp.rcNormalPosition;
            const LONG w = normal.right - normal.left;
            const LONG h = normal.bottom - normal.top;
            if (w > 0 && h > 0) {
                // Position en pixels physiques, taille en unités 96 DPI du moniteur.
                const int dpi =
                    MonitorDpi(MonitorFromRect(&normal, MONITOR_DEFAULTTONEAREST));
                WriteDword(L"GuiX", static_cast<DWORD>(normal.left));
                WriteDword(L"GuiY", static_cast<DWORD>(normal.top));
                WriteDword(L"GuiWidth", static_cast<DWORD>(MulDiv(w, 96, dpi)));
                WriteDword(L"GuiHeight", static_cast<DWORD>(MulDiv(h, 96, dpi)));
            }
        }
        if (g.child) {
            CloseHandle(g.child);
            g.child = nullptr;
        }
        if (g.cardBrush) {
            DeleteObject(g.cardBrush);
            g.cardBrush = nullptr;
        }
        if (g.agentBrush) {
            DeleteObject(g.agentBrush);
            g.agentBrush = nullptr;
        }
        if (g.payloadBrush) {
            DeleteObject(g.payloadBrush);
            g.payloadBrush = nullptr;
        }
        DeleteAppFonts();
        PostQuitMessage(0);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    // Conscience DPI par moniteur (v2) : l'interface s'adapte à chaque écran.
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
        SetProcessDPIAware();
    }

    // Valeurs mémorisées : position en pixels physiques, taille en unités 96 DPI.
    DWORD rawX = 0, rawY = 0, rawW = 0, rawH = 0, type = 0;
    DWORD cb = sizeof(DWORD);
    bool hasPos = RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, L"GuiX",
                               RRF_RT_REG_DWORD, &type, &rawX, &cb) == ERROR_SUCCESS;
    cb = sizeof(DWORD);
    if (hasPos) {
        hasPos = RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, L"GuiY",
                              RRF_RT_REG_DWORD, &type, &rawY, &cb) == ERROR_SUCCESS;
    }
    cb = sizeof(DWORD);
    bool hasSize = RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, L"GuiWidth",
                                RRF_RT_REG_DWORD, &type, &rawW, &cb) == ERROR_SUCCESS;
    cb = sizeof(DWORD);
    if (hasSize) {
        hasSize = RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, L"GuiHeight",
                               RRF_RT_REG_DWORD, &type, &rawH, &cb) == ERROR_SUCCESS;
    }

    HMONITOR targetMonitor = nullptr;
    if (hasPos) {
        const POINT pt = {static_cast<LONG>(rawX), static_cast<LONG>(rawY)};
        targetMonitor = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    } else {
        const POINT origin = {0, 0};
        targetMonitor = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
    }
    g.dpi = MonitorDpi(targetMonitor);
    RECT work{};
    if (!MonitorWorkArea(targetMonitor, work)) {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    }

    int windowW = kWindowWidth;
    int windowH = kDefaultHeight;
    if (hasSize && rawW && rawH) {
        const int workW96 = MulDiv(work.right - work.left, 96, g.dpi);
        const int workH96 = MulDiv(work.bottom - work.top, 96, g.dpi);
        windowW = rawW < static_cast<DWORD>(kWindowWidth)
                      ? kWindowWidth
                      : static_cast<int>(rawW);
        windowH = rawH < static_cast<DWORD>(kMinHeight)
                      ? kMinHeight
                      : static_cast<int>(rawH);
        if (workW96 > 0 && windowW > workW96) {
            windowW = workW96;
        }
        if (workH96 > 0 && windowH > workH96) {
            windowH = workH96;
        }
    }

    int windowX = CW_USEDEFAULT;
    int windowY = CW_USEDEFAULT;
    if (hasPos) {
        const int physW = Px(windowW);
        const int physH = Px(windowH);
        int x = static_cast<LONG>(rawX);
        int y = static_cast<LONG>(rawY);
        int maxX = work.right - physW;
        int maxY = work.bottom - physH;
        if (maxX < work.left) {
            maxX = work.left;
        }
        if (maxY < work.top) {
            maxY = work.top;
        }
        if (x < work.left) {
            x = work.left;
        } else if (x > maxX) {
            x = maxX;
        }
        if (y < work.top) {
            y = work.top;
        } else if (y > maxY) {
            y = maxY;
        }
        windowX = x;
        windowY = y;
    }

    ComputeLanguage();
    ComputeTheme();
    g.richEdit = LoadLibraryW(L"msftedit.dll") != nullptr;

    GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplusToken = 0;
    if (GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr) != Ok) {
        return 1;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClass;
    g.iconBig = reinterpret_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, Px(32), Px(32),
                   LR_DEFAULTCOLOR));
    g.iconSmall = reinterpret_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, Px(16), Px(16),
                   LR_DEFAULTCOLOR));
    wc.hIcon = g.iconBig;
    wc.hIconSm = g.iconSmall;
    if (!RegisterClassExW(&wc)) {
        GdiplusShutdown(gdiplusToken);
        return 1;
    }

    HWND hwnd = CreateWindowExW(
        0, kWindowClass,
        T(L"SoundIconHider — icône Volume", L"SoundIconHider — Volume icon"),
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, windowX, windowY,
        Px(windowW), Px(windowH), nullptr, nullptr, instance, nullptr);
    if (!hwnd) {
        GdiplusShutdown(gdiplusToken);
        return 1;
    }

    // Coins arrondis Windows 11 (attribut 33 = DWMWA_WINDOW_CORNER_PREFERENCE)
    // et barre de titre accordée au thème.
    DWORD corner = 2;  // DWMWCP_ROUND
    SetDwmAttribute(hwnd, 33, &corner, sizeof(corner));
    ApplyDarkTitleBar(hwnd);

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    GdiplusShutdown(gdiplusToken);
    return static_cast<int>(msg.wParam);
}
