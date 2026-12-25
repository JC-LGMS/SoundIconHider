// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// TraySlimGui.cpp — interface Win32 moderne (GDI+) : activer/désactiver,
// démarrage avec Windows, état et journaux.
// Réutilise TraySlim.exe (on --log / off) pour la logique d'activation.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>
#include <gdiplus.h>
#include <richedit.h>

#include "../common/Common.h"
#include "../common/UpdateCheck.h"
#include "../common/Version.h"
#include "LogClassifier.h"
#include "LogIo.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")

namespace {

using namespace Gdiplus;
using trayslim::ClassifyLogLine;
using trayslim::ComputeLogWindowUpdate;
using trayslim::LogSeverity;
using trayslim::LogWindowUpdate;
using trayslim::ReadLog;

using trayslim::kRegSubKey;
using trayslim::kRunKey;
using trayslim::kRunValue;
using trayslim::kMutexName;
using trayslim::kIconVolume;
using trayslim::kIconNetwork;
using trayslim::kIconBattery;
using trayslim::ReadDword;
using trayslim::WriteDword;
using trayslim::QueryThumbnailReorderStatus;
using trayslim::ThumbnailReorderStatus;
using trayslim::ModuleDir;
using trayslim::ModulePath;
using trayslim::InstallDir;
using trayslim::LogDir;
using trayslim::FindTrayPid;
using trayslim::ClearLogFiles;
constexpr wchar_t kWindowClass[] = L"TraySlimGuiWindow";
constexpr UINT_PTR kTimerId = 1;
constexpr int kIdAutostart = 102;
constexpr int kIdLogAgent = 103;
constexpr int kIdLogPayload = 104;
constexpr int kIdThemeAuto = 105;
constexpr int kIdThemeLight = 106;
constexpr int kIdThemeDark = 107;
constexpr int kIdLangAuto = 108;
constexpr int kIdLangFr = 109;
constexpr int kIdLangEn = 110;
constexpr int kIdIconVolume = 111;
constexpr int kIdIconNetwork = 112;
constexpr int kIdIconBattery = 113;
constexpr int kIdAbout = 114;
constexpr int kIdInstall = 115;
constexpr int kIdLogClear = 116;
constexpr int kIdInstallHelp = 118;
constexpr int kIdCompact = 119;
constexpr int kIdReorder = 120;
constexpr int kIdRestartExplorer = 121;
constexpr wchar_t kRepoUrl[] = L"https://github.com/JC-LGMS/TraySlim";
constexpr wchar_t kAboutClass[] = L"TraySlimAbout";
constexpr size_t kMaxLogLines = 250;
constexpr int kWindowWidth = 600;
constexpr int kMinHeight = 866;
constexpr int kDefaultHeight = 916;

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
    HWND autostart = nullptr;
    HWND themeAuto = nullptr;
    HWND themeLight = nullptr;
    HWND themeDark = nullptr;
    HWND langAuto = nullptr;
    HWND langFr = nullptr;
    HWND langEn = nullptr;
    HWND iconVolume = nullptr;
    HWND iconNetwork = nullptr;
    HWND iconBattery = nullptr;
    HWND compact = nullptr;
    HWND reorder = nullptr;
    HWND restartExplorer = nullptr;
    HWND about = nullptr;
    HWND install = nullptr;
    HWND installHelp = nullptr;
    HWND tooltip = nullptr;
    HWND logClear = nullptr;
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
    trayslim::Lang lang = trayslim::Lang::Fr;
    int langMode = 0;
    bool langReady = false;
    HANDLE child = nullptr;
    int dpi = 96;
    bool autostartWanted = false;
    bool taskbarCompactWanted = false;
    bool thumbnailReorderWanted = false;
    bool thumbnailReorderSupported = false;
    bool enabled = false;
    DWORD hideIcons = 1;
    bool minimized = false;
    unsigned minimizedTicks = 0;
    RECT logAgentHit{};
    RECT logPayloadHit{};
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
HWND g_aboutWindow = nullptr;
RECT g_aboutLink{};
RECT g_aboutRelease{};
RECT g_aboutClose{};
RECT g_aboutUpdate{};
std::wstring g_aboutUpdateStatus;
std::wstring g_aboutReleaseUrl;
bool g_aboutUpdateBusy = false;

enum AboutFocus {
    kAboutFocusRepo = 0,
    kAboutFocusRelease,
    kAboutFocusUpdate,
    kAboutFocusClose
};
int g_aboutFocus = kAboutFocusClose;
constexpr UINT kMsgUpdateDone = WM_APP + 1;

struct UpdateResult {
    unsigned generation = 0;
    bool ok = false;
    std::wstring latest;
    std::wstring error;
};

struct UpdateContext {
    unsigned generation = 0;
};

std::mutex g_aboutUpdateMutex;
UpdateResult g_aboutUpdateResult;
std::atomic<bool> g_aboutUpdateInFlight{false};
std::atomic<unsigned> g_aboutUpdateGeneration{0};
std::atomic<HWND> g_aboutUpdateTarget{nullptr};

DWORD WINAPI UpdateCheckThread(LPVOID param) {
    const unsigned generation =
        static_cast<UpdateContext*>(param)->generation;
    delete static_cast<UpdateContext*>(param);
    UpdateResult result;
    result.generation = generation;
    result.ok = CheckForUpdate(L"TraySlim", L"TraySlim", result.latest,
                               result.error);
    {
        std::lock_guard<std::mutex> lock(g_aboutUpdateMutex);
        g_aboutUpdateResult = std::move(result);
    }
    g_aboutUpdateInFlight.store(false);
    if (HWND target = g_aboutUpdateTarget.load()) {
        PostMessageW(target, kMsgUpdateDone, static_cast<WPARAM>(generation),
                     0);
    }
    return 0;
}

const wchar_t* T(const wchar_t* fr, const wchar_t* en) {
    return trayslim::Tr(g.lang, fr, en);
}

std::wstring WindowTitle() {
    return std::wstring(L"TraySlim") +
           T(L" — icônes système", L" — system icons");
}

struct LayoutRects {
    RECT main{};
    RECT startup{};
    RECT appearance{};
    RECT status{};
    RECT logs{};
    RECT autoButton{};
    RECT themeAutoButton{};
    RECT themeLightButton{};
    RECT themeDarkButton{};
    RECT langAutoButton{};
    RECT langFrButton{};
    RECT langEnButton{};
    RECT iconVolumeButton{};
    RECT iconNetworkButton{};
    RECT iconBatteryButton{};
    RECT compactButton{};
    RECT reorderButton{};
    RECT restartButton{};
    RECT aboutButton{};
    RECT installButton{};
    RECT installHelpButton{};
    RECT footer{};
    RECT logClearButton{};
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

bool IsInstalled() {
    const std::wstring dir = InstallDir();
    return !dir.empty() &&
           GetFileAttributesW((dir + L"\\TraySlimAgent.exe").c_str()) !=
               INVALID_FILE_ATTRIBUTES;
}

bool RunningFromInstallDir() {
    const std::wstring install = InstallDir();
    const std::wstring dir = ModuleDir();
    return !install.empty() && !dir.empty() &&
           _wcsicmp(dir.c_str(), (install + L"\\").c_str()) == 0;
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
    const int mode = static_cast<int>(trayslim::ReadLangValue());
    const trayslim::Lang next = mode == 1   ? trayslim::Lang::Fr
                           : mode == 2 ? trayslim::Lang::En
                                       : trayslim::SystemLang();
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

bool LaunchCli(const std::wstring& exe, const wchar_t* args,
               PROCESS_INFORMATION& pi) {
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    return CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                          CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != FALSE;
}

int RunCliWaitCode(const wchar_t* args) {
    const std::wstring exe = ModulePath(L"TraySlim.exe");
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return -1;
    }
    PROCESS_INFORMATION pi{};
    if (!LaunchCli(exe, args, pi)) {
        return -1;
    }
    CloseHandle(pi.hThread);
    const DWORD wait = WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 1;
    if (wait == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &code);
    } else {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 1000);
    }
    CloseHandle(pi.hProcess);
    return wait == WAIT_OBJECT_0 ? static_cast<int>(code) : -1;
}

bool RunCliWait(const wchar_t* args) {
    return RunCliWaitCode(args) == 0;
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
    MessageBoxW(g.window, text, L"TraySlim", MB_ICONWARNING);
}

std::wstring InstallHelpText() {
    return T(
        L"Installer copie TraySlim dans %LOCALAPPDATA%\\Programs\\TraySlim, crée un raccourci dans le menu Démarrer et active le démarrage avec Windows, sans droits administrateur. Une fois installé, le même bouton permet de désinstaller (masquage désactivé, démarrage auto et raccourci retirés, journaux conservés).",
        L"Install copies TraySlim to %LOCALAPPDATA%\\Programs\\TraySlim, creates a Start Menu shortcut and enables startup with Windows, without administrator rights. Once installed, the same button uninstalls it (masking disabled, autostart and shortcut removed, logs kept).");
}

void UpdateInstallTooltip() {
    if (!g.tooltip || !g.installHelp) {
        return;
    }
    std::wstring text = InstallHelpText();
    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND;
    ti.hwnd = g.window;
    ti.uId = reinterpret_cast<UINT_PTR>(g.installHelp);
    ti.lpszText = text.data();
    SendMessageW(g.tooltip, TTM_UPDATETIPTEXTW, 0,
                 reinterpret_cast<LPARAM>(&ti));
}

void InitInstallTooltip() {
    g.tooltip = CreateWindowExW(
        WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
        CW_USEDEFAULT, CW_USEDEFAULT, g.window, nullptr,
        reinterpret_cast<HINSTANCE>(
            GetWindowLongPtrW(g.window, GWLP_HINSTANCE)),
        nullptr);
    if (!g.tooltip) {
        return;
    }
    std::wstring text = InstallHelpText();
    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = g.window;
    ti.uId = reinterpret_cast<UINT_PTR>(g.installHelp);
    ti.lpszText = text.data();
    SendMessageW(g.tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    SendMessageW(g.tooltip, TTM_SETMAXTIPWIDTH, 0, Px(340));
    SendMessageW(g.tooltip, TTM_SETDELAYTIME, TTDT_INITIAL,
                 MAKELPARAM(350, 0));
}

// Journaux : agent.log en UTF-8 (avec BOM), payload.log en UTF-16LE brut
// (lecture de queue et fenêtre glissante dans LogIo.h).
void OpenLogInExplorer(const wchar_t* fileName) {
    const std::wstring dir = LogDir();
    if (dir.empty()) {
        return;
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring full = dir + L"\\" + fileName;
    if (GetFileAttributesW(full.c_str()) == INVALID_FILE_ATTRIBUTES) {
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
    } else {
        std::wstring params = L"/select,\"" + full + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr,
                      SW_SHOWNORMAL);
    }
}

std::wstring BuildLogBody(const std::wstring& path) {
    std::wstring body = path.empty() ? L"" : ReadLog(path, kMaxLogLines);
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
    graphics.FillRectangle(&card, static_cast<INT>(rc.left), static_cast<INT>(rc.top), static_cast<INT>(rc.right - rc.left), static_cast<INT>(rc.bottom - rc.top));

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

void DrawTrayIconGlyph(Graphics& graphics, DWORD iconBit, REAL cx, REAL cy,
                       REAL size, COLORREF color) {
    const REAL left = cx - size / 2.0f;
    const REAL top = cy - size / 2.0f;
    if (iconBit == kIconVolume) {
        SolidBrush fill(GdiColor(color));
        PointF cone[] = {
            {left + size * 0.08f, top + size * 0.36f},
            {left + size * 0.28f, top + size * 0.36f},
            {left + size * 0.54f, top + size * 0.14f},
            {left + size * 0.54f, top + size * 0.86f},
            {left + size * 0.28f, top + size * 0.64f},
            {left + size * 0.08f, top + size * 0.64f},
        };
        graphics.FillPolygon(&fill, cone, 6);
        Pen pen(GdiColor(color), 1.4f);
        graphics.DrawArc(&pen, left + size * 0.42f, top + size * 0.28f,
                         size * 0.30f, size * 0.44f, -55.0f, 110.0f);
        graphics.DrawArc(&pen, left + size * 0.36f, top + size * 0.10f,
                         size * 0.58f, size * 0.80f, -55.0f, 110.0f);
    } else if (iconBit == kIconNetwork) {
        Pen pen(GdiColor(color), 1.5f);
        const REAL r = size * 0.42f;
        graphics.DrawEllipse(&pen, cx - r, cy - r, r * 2, r * 2);
        graphics.DrawLine(&pen, cx - r, cy, cx + r, cy);
        graphics.DrawEllipse(&pen, cx - r * 0.48f, cy - r, r * 0.96f, r * 2);
    } else if (iconBit == kIconBattery) {
        Pen pen(GdiColor(color), 1.5f);
        const REAL w = size * 0.72f;
        const REAL h = size * 0.48f;
        const REAL x = left + size * 0.04f;
        const REAL y = cy - h / 2.0f;
        GraphicsPath body;
        AddRoundRect(body, x, y, w, h, size * 0.10f);
        graphics.DrawPath(&pen, &body);
        SolidBrush fill(GdiColor(color));
        graphics.FillRectangle(&fill, x + w + 1, cy - h * 0.22f, size * 0.10f,
                               h * 0.44f);
        graphics.FillRectangle(&fill, x + w * 0.18f, y + h * 0.26f,
                               w * 0.44f, h * 0.48f);
    }
}

void DrawThemeSegment(HDC dc, const RECT& rc, const wchar_t* text,
                      bool selected, bool focus, DWORD iconBit = 0) {
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    SolidBrush card(GdiColor(g.theme.card));
    graphics.FillRectangle(&card, static_cast<INT>(rc.left), static_cast<INT>(rc.top), static_cast<INT>(rc.right - rc.left), static_cast<INT>(rc.bottom - rc.top));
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
    const COLORREF color = selected ? g.theme.onAccent : g.theme.muted;
    if (iconBit != 0) {
        HGDIOBJ old = SelectObject(dc, g.fontLogTitle);
        SIZE textSize{};
        GetTextExtentPoint32W(dc, text, lstrlenW(text), &textSize);
        const int iconD = Px(15);
        const int gap = Px(4);
        const int total = iconD + gap + textSize.cx;
        const int startX = rc.left + ((rc.right - rc.left) - total) / 2;
        DrawTrayIconGlyph(graphics, iconBit, startX + iconD / 2.0f,
                          (rc.top + rc.bottom) / 2.0f,
                          static_cast<REAL>(iconD), color);
        graphics.Flush();
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, color);
        RECT tr = {startX + iconD + gap, rc.top, rc.right - Px(3), rc.bottom};
        DrawTextW(dc, text, -1, &tr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);
        return;
    }
    HGDIOBJ old = SelectObject(dc, g.fontLogTitle);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, selected ? g.theme.onAccent : g.theme.muted);
    RECT tr = rc;
    DrawTextW(dc, text, -1, &tr,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

void DrawHelpIcon(HDC dc, const RECT& rc, bool focus) {
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    SolidBrush card(GdiColor(g.theme.card));
    graphics.FillRectangle(&card, static_cast<INT>(rc.left), static_cast<INT>(rc.top), static_cast<INT>(rc.right - rc.left), static_cast<INT>(rc.bottom - rc.top));
    if (rc.right <= rc.left || rc.bottom <= rc.top) {
        return;
    }
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    const int side = w < h ? w : h;
    const REAL d = static_cast<REAL>(side - Px(3));
    const REAL x = rc.left + (w - d) / 2.0f;
    const REAL y = rc.top + (h - d) / 2.0f;
    const COLORREF color = focus ? g.theme.accent : g.theme.muted;
    Pen pen(GdiColor(color), 1.4f);
    graphics.DrawEllipse(&pen, x, y, d, d);
    graphics.Flush();
    HGDIOBJ old = SelectObject(dc, g.fontLogTitle);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT tr = rc;
    DrawTextW(dc, L"?", 1, &tr,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

void DrawCardSeparator(HDC dc, const RECT& card, int y) {
    HPEN pen = CreatePen(PS_SOLID, 1, g.theme.border);
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, card.left + Px(10), y, nullptr);
    LineTo(dc, card.right - Px(10), y);
    SelectObject(dc, old);
    DeleteObject(pen);
}

void DrawActionButton(HDC dc, const RECT& rc, const wchar_t* text, bool accent,
                      bool focus, bool disabled) {
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    SolidBrush card(GdiColor(g.theme.card));
    graphics.FillRectangle(&card, static_cast<INT>(rc.left), static_cast<INT>(rc.top), static_cast<INT>(rc.right - rc.left), static_cast<INT>(rc.bottom - rc.top));
    if (rc.right <= rc.left || rc.bottom <= rc.top) {
        return;
    }
    GraphicsPath path;
    AddRoundRect(path, static_cast<REAL>(rc.left) + 0.5f,
                 static_cast<REAL>(rc.top) + 0.5f,
                 static_cast<REAL>(rc.right - rc.left - 1),
                 static_cast<REAL>(rc.bottom - rc.top - 1),
                 static_cast<REAL>(Px(6)));
    COLORREF fillColor = accent ? g.theme.accent : g.theme.card;
    COLORREF textColor = accent ? g.theme.onAccent : g.theme.text;
    if (disabled) {
        fillColor = MixColor(fillColor, g.theme.card, 55);
        textColor = g.theme.muted;
    }
    {
        SolidBrush fill(GdiColor(fillColor));
        graphics.FillPath(&fill, &path);
    }
    if (!accent || disabled) {
        Pen border(GdiColor(g.theme.border), 1.0f);
        graphics.DrawPath(&border, &path);
    }
    if (focus) {
        Pen ring(GdiColor(accent ? g.theme.onAccent : g.theme.accent), 1.5f);
        graphics.DrawPath(&ring, &path);
    }
    HGDIOBJ old = SelectObject(dc, g.fontLogTitle);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? textColor : textColor);
    RECT tr = rc;
    DrawTextW(dc, text, -1, &tr,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

void DrawTrashIcon(HDC dc, const RECT& rc, bool focus) {
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    SolidBrush card(GdiColor(g.theme.card));
    graphics.FillRectangle(&card, static_cast<INT>(rc.left), static_cast<INT>(rc.top), static_cast<INT>(rc.right - rc.left), static_cast<INT>(rc.bottom - rc.top));
    if (rc.right <= rc.left || rc.bottom <= rc.top) {
        return;
    }
    GraphicsPath path;
    AddRoundRect(path, static_cast<REAL>(rc.left) + 0.5f,
                 static_cast<REAL>(rc.top) + 0.5f,
                 static_cast<REAL>(rc.right - rc.left - 1),
                 static_cast<REAL>(rc.bottom - rc.top - 1),
                 static_cast<REAL>(Px(6)));
    Pen border(GdiColor(focus ? g.theme.accent : g.theme.border),
               focus ? 1.5f : 1.0f);
    graphics.DrawPath(&border, &path);

    const REAL cx = (rc.left + rc.right) / 2.0f;
    const REAL cy = (rc.top + rc.bottom) / 2.0f;
    const REAL w = static_cast<REAL>(Px(14));
    const REAL h = static_cast<REAL>(Px(15));
    const REAL left = cx - w / 2;
    const REAL top = cy - h / 2;
    Pen pen(GdiColor(g.theme.muted), static_cast<REAL>(Px(1)) + 0.5f);
    graphics.DrawLine(&pen, left - 1, top + 4, left + w + 1, top + 4);
    graphics.DrawLine(&pen, cx - 3, top + 1, cx + 3, top + 1);
    graphics.DrawLine(&pen, cx - 2, top + 1, cx - 2, top + 4);
    graphics.DrawLine(&pen, cx + 2, top + 1, cx + 2, top + 4);
    graphics.DrawLine(&pen, left + 2, top + 4, left + 3, top + h);
    graphics.DrawLine(&pen, left + w - 2, top + 4, left + w - 3, top + h);
    graphics.DrawLine(&pen, left + 3, top + h, left + w - 3, top + h);
    graphics.DrawLine(&pen, cx - 2, top + 7, cx - 2, top + h - 3);
    graphics.DrawLine(&pen, cx + 2, top + 7, cx + 2, top + h - 3);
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
    const int gap = Px(12);
    const int cardW = width - 2 * margin;
    int y = margin;

    const int optionRowH = Px(56);
    // Carte Masquage : choix des icônes + réduction de la barre des tâches +
    // réordonnancement des miniatures.
    const int mainRowH = Px(74);
    layout.main = {margin, y, margin + cardW,
                   y + mainRowH + 2 * optionRowH};
    y = layout.main.bottom + gap;
    // Carte Démarrage : démarrage avec Windows + redémarrage d'explorer.
    layout.startup = {margin, y, margin + cardW, y + 2 * optionRowH};
    y = layout.startup.bottom + gap;
    // Carte Apparence : thème + langue.
    layout.appearance = {margin, y, margin + cardW, y + 2 * optionRowH};
    y = layout.appearance.bottom + gap;
    layout.status = {margin, y, margin + cardW, y + Px(100)};
    y = layout.status.bottom + gap;
    const int footerTop = height - margin - Px(22);
    layout.footer = {margin, footerTop, margin + cardW, footerTop + Px(22)};
    layout.logs = {margin, y, margin + cardW, footerTop - gap};
    if (layout.logs.bottom < layout.logs.top + Px(120)) {
        layout.logs.bottom = layout.logs.top + Px(120);
    }
    layout.aboutButton = {margin, footerTop, margin + Px(76),
                          footerTop + Px(22)};
    layout.installButton = {layout.footer.right - Px(86), footerTop,
                            layout.footer.right, footerTop + Px(22)};
    layout.installHelpButton = {layout.installButton.left - Px(8) - Px(22),
                                footerTop, layout.installButton.left - Px(8),
                                footerTop + Px(22)};

    const int buttonW = Px(48);
    const int buttonH = Px(32);
    layout.autoButton = {
        layout.startup.right - Px(10) - buttonW,
        layout.startup.top + (optionRowH - buttonH) / 2,
        layout.startup.right - Px(10),
        layout.startup.top + (optionRowH - buttonH) / 2 + buttonH};
    const int restartButtonW = Px(150);
    layout.restartButton = {
        layout.startup.right - Px(10) - restartButtonW,
        layout.startup.top + optionRowH + (optionRowH - buttonH) / 2,
        layout.startup.right - Px(10),
        layout.startup.top + optionRowH + (optionRowH - buttonH) / 2 +
            buttonH};
    layout.compactButton = {
        layout.main.right - Px(10) - buttonW,
        layout.main.top + mainRowH + (optionRowH - buttonH) / 2,
        layout.main.right - Px(10),
        layout.main.top + mainRowH + (optionRowH - buttonH) / 2 + buttonH};
    layout.reorderButton = {
        layout.main.right - Px(10) - buttonW,
        layout.main.top + mainRowH + optionRowH +
            (optionRowH - buttonH) / 2,
        layout.main.right - Px(10),
        layout.main.top + mainRowH + optionRowH +
            (optionRowH - buttonH) / 2 + buttonH};

    const int segW = Px(56);
    const int segH = Px(28);
    const int segGap = Px(4);
    const int segTotal = 3 * segW + 2 * segGap;
    const int segLeft = layout.appearance.right - Px(10) - segTotal;
    const int segTop =
        layout.appearance.top + (optionRowH - segH) / 2;
    layout.themeAutoButton = {segLeft, segTop, segLeft + segW, segTop + segH};
    layout.themeLightButton = {segLeft + segW + segGap, segTop,
                               segLeft + 2 * segW + segGap, segTop + segH};
    layout.themeDarkButton = {segLeft + 2 * (segW + segGap), segTop,
                              segLeft + segTotal, segTop + segH};

    const int langSegW = Px(44);
    const int langSegH = Px(28);
    const int langSegGap = Px(4);
    const int langSegTotal = 3 * langSegW + 2 * langSegGap;
    const int langSegLeft = layout.appearance.right - Px(10) - langSegTotal;
    const int langSegTop = layout.appearance.top + optionRowH +
                           (optionRowH - langSegH) / 2;
    layout.langAutoButton = {langSegLeft, langSegTop,
                             langSegLeft + langSegW, langSegTop + langSegH};
    layout.langFrButton = {langSegLeft + langSegW + langSegGap, langSegTop,
                           langSegLeft + 2 * langSegW + langSegGap,
                           langSegTop + langSegH};
    layout.langEnButton = {langSegLeft + 2 * (langSegW + langSegGap), langSegTop,
                           langSegLeft + langSegTotal, langSegTop + langSegH};

    // Boutons d'icônes système, avec pictogramme : largeur suffisante pour
    // « Réseau »/« Network » + icône.
    const int iconSegW = Px(88);
    const int iconSegH = Px(28);
    const int iconSegGap = Px(4);
    const int iconSegTotal = 3 * iconSegW + 2 * iconSegGap;
    const int iconSegLeft = layout.main.right - Px(10) - iconSegTotal;
    // Boutons alignés sur la ligne de sous-titre de la première ligne.
    const int iconSegTop = layout.main.top + Px(37);
    layout.iconVolumeButton = {iconSegLeft, iconSegTop,
                               iconSegLeft + iconSegW, iconSegTop + iconSegH};
    layout.iconNetworkButton = {iconSegLeft + iconSegW + iconSegGap, iconSegTop,
                                iconSegLeft + 2 * iconSegW + iconSegGap,
                                iconSegTop + iconSegH};
    layout.iconBatteryButton = {iconSegLeft + 2 * (iconSegW + iconSegGap),
                                iconSegTop, iconSegLeft + iconSegTotal,
                                iconSegTop + iconSegH};

    layout.logClearButton = {layout.logs.right - Px(10) - Px(26),
                             layout.logs.top + Px(7), layout.logs.right - Px(10),
                             layout.logs.top + Px(29)};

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
        DrawCard(graphics, layout.startup);
        DrawCard(graphics, layout.appearance);
        DrawCard(graphics, layout.status);
        DrawCard(graphics, layout.logs);
    }
    DrawCardSeparator(mem, layout.main, layout.main.top + Px(74));
    DrawCardSeparator(mem, layout.main, layout.main.top + Px(74) + Px(56));
    DrawCardSeparator(mem, layout.startup, layout.startup.top + Px(56));
    DrawCardSeparator(mem, layout.appearance, layout.appearance.top + Px(56));

    const UINT leftEllipsis =
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
    const int contentLeft = layout.main.left + Px(10);
    RECT r = {};

    // Première ligne de la carte Masquage : choix des icônes système.
    const int iconsTop = layout.main.top;
    const int iconsTextRight = layout.iconVolumeButton.left - Px(8);
    r = {contentLeft, iconsTop + Px(8), layout.main.right - Px(10),
         iconsTop + Px(34)};
    DrawLabel(mem,
              T(L"Icônes à masquer dans la zone de notification",
                L"Icons to hide in the notification area"),
              r, g.fontCardTitle, g.theme.text, leftEllipsis);
    r = {contentLeft, iconsTop + Px(40), iconsTextRight, iconsTop + Px(62)};
    DrawLabel(mem,
              T(L"Icônes système en bas à droite.",
                L"System icons at the bottom right."),
              r, g.fontSmall, g.theme.muted, leftEllipsis);

    // Seconde ligne de la carte Masquage : réduction de la barre des tâches.
    const int compactTop = layout.main.top + Px(74);
    const int compactTextRight = layout.compactButton.left - Px(8);
    r = {contentLeft, compactTop + Px(6), compactTextRight,
         compactTop + Px(29)};
    DrawLabel(mem,
              T(L"Réduire la largeur dans la barre des tâches",
                L"Reduce width in the taskbar"),
              r, g.fontCardTitle, g.theme.text, leftEllipsis);
    r = {contentLeft, compactTop + Px(28), compactTextRight,
         compactTop + Px(48)};
    DrawLabel(mem,
              T(L"Réduit les applications jusqu'aux icônes si la barre est pleine.",
                L"Shrinks applications to icons when the taskbar is full."),
              r, g.fontSmall, g.theme.muted, leftEllipsis);

    // Troisième ligne de la carte Masquage : réordonnancement des miniatures.
    const int reorderTop = layout.main.top + Px(74) + Px(56);
    const int reorderTextRight = layout.reorderButton.left - Px(8);
    r = {contentLeft, reorderTop + Px(6), reorderTextRight,
         reorderTop + Px(29)};
    DrawLabel(mem,
              T(L"Déplacer l'ordre des fenêtres dans la barre des tâches",
                L"Reorder windows in the taskbar"),
              r, g.fontCardTitle, g.theme.text, leftEllipsis);
    r = {contentLeft, reorderTop + Px(28), reorderTextRight,
         reorderTop + Px(48)};
    const auto reorderStatus = QueryThumbnailReorderStatus();
    DrawLabel(mem,
              reorderStatus == ThumbnailReorderStatus::UnsupportedOs
                  ? T(L"Non pris en charge (Windows 11 24H2+ requis).",
                      L"Not supported (Windows 11 24H2+ required).")
              : reorderStatus ==
                        ThumbnailReorderStatus::UnsupportedSignatures
                  ? T(L"Non pris en charge (signatures des hooks introuvables).",
                      L"Not supported (hook signatures not found).")
                  : T(L"Glisser-déposer entre miniatures adjacentes (24H2+).",
                      L"Drag and drop between adjacent thumbnails (24H2+)."),
              r, g.fontSmall, g.theme.muted, leftEllipsis);

    // Carte Démarrage : démarrage avec Windows + redémarrage d'explorer.
    const int optionRowH = Px(56);
    const int startupTop1 = layout.startup.top;
    const int autoTextRight = layout.autoButton.left - Px(8);
    r = {contentLeft, startupTop1 + Px(6), autoTextRight,
         startupTop1 + Px(29)};
    DrawLabel(mem, T(L"Démarrer avec Windows", L"Start with Windows"), r,
              g.fontCardTitle, g.theme.text, leftEllipsis);
    r = {contentLeft, startupTop1 + Px(28), autoTextRight,
         startupTop1 + Px(48)};
    DrawLabel(mem,
              T(L"Lance l'agent à l'ouverture de session.",
                L"Starts the agent at sign-in."),
              r, g.fontSmall, g.theme.muted, leftEllipsis);

    const int startupTop2 = layout.startup.top + optionRowH;
    const int restartTextRight = layout.restartButton.left - Px(8);
    r = {contentLeft, startupTop2 + Px(6), restartTextRight,
         startupTop2 + Px(29)};
    DrawLabel(mem,
              T(L"Redémarrer l'explorateur Windows",
                L"Restart Windows Explorer"),
              r, g.fontCardTitle, g.theme.text, leftEllipsis);
    r = {contentLeft, startupTop2 + Px(28), restartTextRight,
         startupTop2 + Px(48)};
    DrawLabel(mem,
              T(L"En cas de problème d'injection ou d'icône non masquée.",
                L"If injection fails or the icon is not hidden."),
              r, g.fontSmall, g.theme.muted, leftEllipsis);

    // Carte Apparence : thème puis langue.
    const int appearanceTop1 = layout.appearance.top;
    const int themeTextRight = layout.themeAutoButton.left - Px(8);
    r = {contentLeft, appearanceTop1 + Px(6), themeTextRight,
         appearanceTop1 + Px(29)};
    DrawLabel(mem, T(L"Thème", L"Theme"), r, g.fontCardTitle, g.theme.text,
              leftEllipsis);
    const wchar_t* themeSubtitle =
        g.themeMode == 1   ? T(L"Clair (choix manuel)", L"Light (manual)")
        : g.themeMode == 2 ? T(L"Sombre (choix manuel)", L"Dark (manual)")
                           : T(L"Suit le réglage Windows",
                               L"Follows Windows setting");
    r = {contentLeft, appearanceTop1 + Px(28), themeTextRight,
         appearanceTop1 + Px(48)};
    DrawLabel(mem, themeSubtitle, r, g.fontSmall, g.theme.muted, leftEllipsis);

    const int appearanceTop2 = layout.appearance.top + optionRowH;
    const int langTextRight = layout.langAutoButton.left - Px(8);
    r = {contentLeft, appearanceTop2 + Px(6), langTextRight,
         appearanceTop2 + Px(29)};
    DrawLabel(mem, T(L"Langue", L"Language"), r, g.fontCardTitle, g.theme.text,
              leftEllipsis);
    const wchar_t* langSubtitle =
        g.langMode == 1   ? T(L"Français (choix manuel)", L"French (manual)")
        : g.langMode == 2 ? T(L"Anglais (choix manuel)", L"English (manual)")
                          : T(L"Suit le réglage Windows",
                              L"Follows Windows setting");
    r = {contentLeft, appearanceTop2 + Px(28), langTextRight,
         appearanceTop2 + Px(48)};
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
        {T(L"Icônes", L"Icons"),
         status.masked() && g.hideIcons != 0 ? T(L"Masquées", L"Hidden")
                                             : T(L"Visibles", L"Visible"),
         status.masked() && g.hideIcons != 0 ? g.theme.green : g.theme.muted},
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
         layout.logClearButton.left - Px(8), layout.logs.top + Px(32)};
    DrawLabel(mem, T(L"Journaux", L"Logs"), r, g.fontCardTitle, g.theme.text,
              leftEllipsis);
    if (ReadDword(L"Log") == 0) {
        RECT right = {layout.logs.left + Px(120), layout.logs.top + Px(8),
                      layout.logClearButton.left - Px(8),
                      layout.logs.top + Px(32)};
        DrawLabel(mem, T(L"Journaux désactivés (Log=0)", L"Logs disabled (Log=0)"),
                  right, g.fontSmall, g.theme.muted,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    // Numéro de version centré en pied de fenêtre.
    {
        RECT versionRect = layout.footer;
        DrawLabel(mem, L"v" TRAYSLIM_VERSION_WSTRING, versionRect, g.fontSmall,
                  g.theme.muted,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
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
    auto drawLogTitle = [&](const wchar_t* title, const RECT& label,
                            COLORREF color, RECT& hit) {
        HGDIOBJ oldFont = SelectObject(mem, g.fontLogTitle);
        RECT calc = {0, 0, 0, 0};
        DrawTextW(mem, title, -1, &calc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, oldFont);
        const int textW = calc.right - calc.left;
        RECT textRect = {logTextX, label.top, logTextX + textW, label.bottom};
        hit = {logTextX, label.top - Px(2), logTextX + textW,
               label.bottom + Px(2)};
        DrawLabel(mem, title, textRect, g.fontLogTitle, color,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        const int lineY = (label.top + label.bottom) / 2 + Px(8);
        HPEN pen = CreatePen(PS_SOLID, 1, color);
        HGDIOBJ oldPen = SelectObject(mem, pen);
        MoveToEx(mem, logTextX, lineY, nullptr);
        LineTo(mem, logTextX + textW, lineY);
        SelectObject(mem, oldPen);
        DeleteObject(pen);
    };
    drawLogTitle(L"Agent (agent.log)", layout.logAgentLabel, g.theme.agent,
                 g.logAgentHit);
    drawLogTitle(L"Payload (payload.log)", layout.logPayloadLabel,
                 g.theme.payload, g.logPayloadHit);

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
    const bool enabledNow = status.enabled != 0;
    if (g.enabled != enabledNow) {
        g.enabled = enabledNow;
        for (HWND button : {g.iconVolume, g.iconNetwork, g.iconBattery}) {
            if (button) {
                InvalidateRect(button, nullptr, TRUE);
            }
        }
    }

    // Répercute un changement de la clé Run fait par le CLI (autostart on/off)
    // quand aucune opération on/off de l'interface n'est en cours.
    if (!g.child) {
        const bool run = RunEntryExists();
        if (run != g.autostartWanted) {
            g.autostartWanted = run;
            InvalidateRect(g.autostart, nullptr, TRUE);
            InvalidateRect(g.window, nullptr, FALSE);
        }
        const DWORD icons = ReadDword(L"HideIcons", 1) & 7;
        if (icons != g.hideIcons) {
            g.hideIcons = icons;
            for (HWND button : {g.iconVolume, g.iconNetwork, g.iconBattery}) {
                if (button) {
                    InvalidateRect(button, nullptr, TRUE);
                }
            }
        }
        const bool compact = ReadDword(L"TaskbarCompact", 0) != 0;
        if (compact != g.taskbarCompactWanted) {
            g.taskbarCompactWanted = compact;
            InvalidateRect(g.compact, nullptr, TRUE);
            InvalidateRect(g.window, nullptr, FALSE);
        }
        const bool reorder = ReadDword(L"ThumbnailReorder", 0) != 0;
        if (reorder != g.thumbnailReorderWanted) {
            g.thumbnailReorderWanted = reorder;
            InvalidateRect(g.reorder, nullptr, TRUE);
            InvalidateRect(g.window, nullptr, FALSE);
        }
        const bool reorderSupported =
            QueryThumbnailReorderStatus() == ThumbnailReorderStatus::Supported;
        if (reorderSupported != g.thumbnailReorderSupported) {
            g.thumbnailReorderSupported = reorderSupported;
            EnableWindow(g.reorder, reorderSupported ? TRUE : FALSE);
            InvalidateRect(g.reorder, nullptr, TRUE);
            InvalidateRect(g.window, nullptr, FALSE);
        }
    }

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
    SetButtonText(g.iconVolume, T(L"Volume", L"Volume"));
    SetButtonText(g.iconNetwork, T(L"Réseau", L"Network"));
    SetButtonText(g.iconBattery, T(L"Batterie", L"Battery"));
    SetButtonText(g.about, T(L"À propos", L"About"));
    SetButtonText(g.install,
                  IsInstalled() ? T(L"Désinstaller", L"Uninstall")
                                : T(L"Installer", L"Install"));
    SetButtonText(g.installHelp,
                  T(L"Aide sur l'installation", L"Install help"));
    const auto reorderStatus = QueryThumbnailReorderStatus();
    SetButtonText(
        g.compact,
        g.taskbarCompactWanted
            ? T(L"Réduire la largeur dans la barre des tâches (activé)",
                L"Reduce width in the taskbar (enabled)")
            : T(L"Réduire la largeur dans la barre des tâches (désactivé)",
                L"Reduce width in the taskbar (disabled)"));
    SetButtonText(
        g.reorder,
        reorderStatus == ThumbnailReorderStatus::UnsupportedOs
            ? T(L"Déplacer l'ordre des fenêtres : non pris en charge (Windows 11 24H2+ requis)",
                L"Reorder windows: not supported (Windows 11 24H2+ required)")
        : reorderStatus == ThumbnailReorderStatus::UnsupportedSignatures
            ? T(L"Déplacer l'ordre des fenêtres : non pris en charge (signatures introuvables)",
                L"Reorder windows: not supported (signatures not found)")
        : g.thumbnailReorderWanted
            ? T(L"Déplacer l'ordre des fenêtres dans la barre des tâches (activé)",
                L"Reorder windows in the taskbar (enabled)")
            : T(L"Déplacer l'ordre des fenêtres dans la barre des tâches (désactivé)",
                L"Reorder windows in the taskbar (disabled)"));
    SetButtonText(g.restartExplorer,
                  T(L"Redémarrer Explorer", L"Restart Explorer"));
    SetButtonText(g.logClear,
                  T(L"Vider les journaux", L"Clear logs"));

    wchar_t keyBuf[256];
    _snwprintf_s(keyBuf, _TRUNCATE,
                 L"%lu|%lu|%lu|%lu|%lu|%d|%d|%lu|%lu|%d|%d",
                 status.enabled, status.pid, status.applied, status.hookPid,
                 status.hookEarly, status.agent ? 1 : 0, g.child ? 1 : 0,
                 ReadDword(L"Log"), g.hideIcons,
                 g.taskbarCompactWanted ? 1 : 0,
                 g.thumbnailReorderWanted ? 1 : 0);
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

void InvalidateAllButtons() {
    for (HWND button : {g.autostart, g.themeAuto, g.themeLight,
                        g.themeDark, g.langAuto, g.langFr, g.langEn,
                        g.iconVolume, g.iconNetwork, g.iconBattery,
                        g.compact, g.reorder, g.restartExplorer, g.about,
                        g.install, g.installHelp, g.logClear}) {
        if (button) {
            InvalidateRect(button, nullptr, TRUE);
        }
    }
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
    InvalidateAllButtons();
}

void RefreshLanguage() {
    if (!ComputeLanguage() || !g.window) {
        return;
    }
    SetWindowTextW(g.window, WindowTitle().c_str());
    UpdateInstallTooltip();
    // Le texte « aucun journal » et les noms des contrôles changent de langue.
    g.agentStamp.valid = false;
    g.payloadStamp.valid = false;
    g.lastAgentLog.clear();
    g.lastPayloadLog.clear();
    InvalidateRect(g.window, nullptr, TRUE);
    InvalidateAllButtons();
}

void RunCli(const wchar_t* args) {
    const std::wstring exe = ModulePath(L"TraySlim.exe");
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        ShowError(T(L"TraySlim.exe est introuvable à côté de l'interface.",
                    L"TraySlim.exe was not found next to the interface."));
        return;
    }
    PROCESS_INFORMATION pi{};
    if (!LaunchCli(exe, args, pi)) {
        ShowError(T(L"Impossible de lancer TraySlim.exe.",
                    L"Unable to start TraySlim.exe."));
        return;
    }
    CloseHandle(pi.hThread);
    g.child = pi.hProcess;
    for (HWND button : {g.iconVolume, g.iconNetwork, g.iconBattery}) {
        if (button) {
            EnableWindow(button, FALSE);
        }
    }
    Refresh();
}

void OnTimer() {
    bool failed = false;
    DWORD code = 0;
    if (g.child && WaitForSingleObject(g.child, 0) == WAIT_OBJECT_0) {
        GetExitCodeProcess(g.child, &code);
        CloseHandle(g.child);
        g.child = nullptr;
        for (HWND button : {g.iconVolume, g.iconNetwork, g.iconBattery}) {
            if (button) {
                EnableWindow(button, TRUE);
                InvalidateRect(button, nullptr, TRUE);
            }
        }
        failed = code != 0;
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
    if (!g.logAgent || !g.logPayload || !g.autostart ||
        !g.themeAuto || !g.themeLight || !g.themeDark || !g.langAuto ||
        !g.langFr || !g.langEn || !g.iconVolume || !g.iconNetwork ||
        !g.iconBattery || !g.compact || !g.reorder || !g.restartExplorer ||
        !g.about || !g.install || !g.installHelp || !g.logClear) {
        return;
    }
    const LayoutRects layout = ComputeLayout(width, height);
    const HWND controls[] = {g.autostart,    g.themeAuto,    g.themeLight,
                             g.themeDark,    g.langAuto,     g.langFr,
                             g.langEn,       g.iconVolume,   g.iconNetwork,
                             g.iconBattery,  g.compact,      g.reorder,
                             g.restartExplorer, g.about,      g.install,
                             g.installHelp,  g.logClear,     g.logAgent,
                             g.logPayload};
    const RECT rects[] = {layout.autoButton,        layout.themeAutoButton,
                          layout.themeLightButton,  layout.themeDarkButton,
                          layout.langAutoButton,    layout.langFrButton,
                          layout.langEnButton,      layout.iconVolumeButton,
                          layout.iconNetworkButton, layout.iconBatteryButton,
                          layout.compactButton,     layout.reorderButton,
                          layout.restartButton,     layout.aboutButton,
                          layout.installButton,     layout.installHelpButton,
                          layout.logClearButton,    layout.logAgent,
                          layout.logPayload};
    const int controlCount = static_cast<int>(sizeof(controls) / sizeof(controls[0]));
    HDWP hdwp = BeginDeferWindowPos(controlCount);
    for (int i = 0; i < controlCount; ++i) {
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
    InvalidateAllButtons();
}

// ---------------------------------------------------------------------------
// Panneau « À propos »
// ---------------------------------------------------------------------------
int DrawAboutWrapped(HDC dc, const std::wstring& text, int x, int y, int width,
                     HFONT font, COLORREF color) {
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT r = {x, y, x + width, y};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r,
              DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    const int h = r.bottom - r.top;
    r = {x, y, x + width, y + h};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r,
              DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, oldFont);
    return h;
}

void DrawAboutLink(HDC dc, const std::wstring& url, int x, int y,
                   RECT& hit) {
    HGDIOBJ oldFont = SelectObject(dc, g.fontSmall);
    RECT measure = {0, 0, 0, 0};
    DrawTextW(dc, url.c_str(), static_cast<int>(url.size()), &measure,
              DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, oldFont);
    const int linkW = measure.right - measure.left;
    hit = {x, y - Px(2), x + linkW, y + Px(20)};
    RECT r = {x, y, x + linkW, y + Px(20)};
    DrawLabel(dc, url, r, g.fontSmall, g.theme.accent,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    HPEN pen = CreatePen(PS_SOLID, 1, g.theme.accent);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    MoveToEx(dc, x, y + Px(16), nullptr);
    LineTo(dc, x + linkW, y + Px(16));
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawAboutFocusRing(HDC dc, const RECT& rc) {
    Graphics graphics(dc);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
    GraphicsPath path;
    AddRoundRect(path, static_cast<REAL>(rc.left) + 0.5f,
                 static_cast<REAL>(rc.top) + 0.5f,
                 static_cast<REAL>(rc.right - rc.left - 1),
                 static_cast<REAL>(rc.bottom - rc.top - 1),
                 static_cast<REAL>(Px(4)));
    Pen ring(GdiColor(g.theme.accent), 1.5f);
    graphics.DrawPath(&ring, &path);
}

void PaintAbout(HWND hwnd) {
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
    {
        Graphics graphics(mem);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        SolidBrush background(GdiColor(g.theme.bg));
        graphics.FillRectangle(&background, 0, 0, width, height);
        DrawCard(graphics, client);
    }
    const int pad = Px(18);
    const int textLeft = pad;
    const int textWidth = width - 2 * pad;
    int y = pad;
    g_aboutLink = {};
    g_aboutRelease = {};

    HFONT titleFont = MakeFont(Px(22), 700, L"Segoe UI");
    RECT r = {textLeft, y, width - pad, y + Px(32)};
    DrawLabel(mem, L"TraySlim", r, titleFont, g.theme.text,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DeleteObject(titleFont);
    y += Px(32);

    r = {textLeft, y, width - pad, y + Px(20)};
    DrawLabel(mem, std::wstring(L"Version ") + TRAYSLIM_VERSION_WSTRING, r,
              g.fontSmall, g.theme.muted,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    y += Px(26);

    y += DrawAboutWrapped(
             mem,
             T(L"Masque les icônes système (Volume, Réseau, Batterie) de la zone "
               L"de notification de Windows 11.",
               L"Hides system icons (Volume, Network, Battery) from the Windows "
               L"11 notification area."),
             textLeft, y, textWidth, g.fontSmall, g.theme.text) +
         Px(12);

    r = {textLeft, y, width - pad, y + Px(20)};
    DrawLabel(mem, T(L"Licence : GPL-3.0-or-later", L"License: GPL-3.0-or-later"),
              r, g.fontSmall, g.theme.text,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    y += Px(20);
    r = {textLeft, y, width - pad, y + Px(20)};
    DrawLabel(mem, L"Copyright (C) 2026 Jean-Cyril Poiraud <jclgms@gmail.com>",
              r, g.fontSmall, g.theme.text,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    y += Px(24);

    DrawAboutLink(mem, kRepoUrl, textLeft, y, g_aboutLink);
    if (g_aboutFocus == kAboutFocusRepo) {
        DrawAboutFocusRing(mem, g_aboutLink);
    }
    y += Px(28);

    y += DrawAboutWrapped(
        mem,
        T(L"Remerciements : m417z (mods Windhawk « Taskbar tray system icon "
          L"tweaks » et « Taskbar Thumbnail Reorder », GPL-3.0), MinHook de "
          L"Tsuda Kageyu (BSD 2-Clause), Pillow.",
          L"Acknowledgements: m417z (Windhawk mods \"Taskbar tray system icon "
          L"tweaks\" and \"Taskbar Thumbnail Reorder\", GPL-3.0), MinHook by "
          L"Tsuda Kageyu (BSD 2-Clause), Pillow."),
        textLeft, y, textWidth, g.fontLabel, g.theme.muted);

    if (!g_aboutUpdateStatus.empty()) {
        y += Px(14);
        y += DrawAboutWrapped(mem, g_aboutUpdateStatus, textLeft, y, textWidth,
                              g.fontSmall, g.theme.text);
        if (!g_aboutReleaseUrl.empty()) {
            y += Px(8);
            DrawAboutLink(mem, g_aboutReleaseUrl, textLeft, y, g_aboutRelease);
            if (g_aboutFocus == kAboutFocusRelease) {
                DrawAboutFocusRing(mem, g_aboutRelease);
            }
            y += Px(20);
        }
    }

    const int closeW = Px(92);
    const int closeH = Px(30);
    g_aboutUpdate = {pad, height - pad - closeH, pad + Px(210),
                     height - pad};
    DrawActionButton(mem, g_aboutUpdate,
                     T(L"Vérifier les mises à jour", L"Check for updates"),
                     false, g_aboutFocus == kAboutFocusUpdate,
                     g_aboutUpdateBusy);
    g_aboutClose = {width - pad - closeW, height - pad - closeH, width - pad,
                    height - pad};
    DrawActionButton(mem, g_aboutClose, T(L"Fermer", L"Close"), true,
                     g_aboutFocus == kAboutFocusClose, false);

    BitBlt(dc, 0, 0, width, height, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

bool AboutFocusable(int control) {
    if (control == kAboutFocusRelease) {
        return !g_aboutReleaseUrl.empty();
    }
    if (control == kAboutFocusUpdate) {
        return !g_aboutUpdateBusy;
    }
    return true;
}

void SetAboutFocus(HWND hwnd, int control) {
    g_aboutFocus = control;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MoveAboutFocus(HWND hwnd, int direction) {
    const int order[] = {kAboutFocusRepo, kAboutFocusRelease, kAboutFocusUpdate,
                         kAboutFocusClose};
    const int count = static_cast<int>(sizeof(order) / sizeof(order[0]));
    int index = 0;
    for (int i = 0; i < count; ++i) {
        if (order[i] == g_aboutFocus) {
            index = i;
            break;
        }
    }
    for (int i = 0; i < count; ++i) {
        index = (index + direction + count) % count;
        if (AboutFocusable(order[index])) {
            SetAboutFocus(hwnd, order[index]);
            return;
        }
    }
}

void StartAboutUpdateCheck(HWND hwnd) {
    if (g_aboutUpdateBusy) {
        return;
    }
    g_aboutUpdateBusy = true;
    if (g_aboutFocus == kAboutFocusUpdate ||
        g_aboutFocus == kAboutFocusRelease) {
        g_aboutFocus = kAboutFocusClose;
    }
    g_aboutUpdateStatus =
        T(L"Vérification en cours…", L"Checking for updates…");
    g_aboutReleaseUrl.clear();
    g_aboutUpdateTarget.store(hwnd);
    if (g_aboutUpdateInFlight.exchange(true)) {
        // Une vérification précédente (fenêtre fermée puis rouverte) est
        // encore en cours : son résultat sera livré à cette fenêtre.
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    const unsigned generation = g_aboutUpdateGeneration.fetch_add(1) + 1;
    auto* context = new UpdateContext{generation};
    HANDLE thread = CreateThread(nullptr, 0, UpdateCheckThread, context, 0,
                                 nullptr);
    if (thread) {
        CloseHandle(thread);
    } else {
        delete context;
        g_aboutUpdateInFlight.store(false);
        g_aboutUpdateBusy = false;
        g_aboutUpdateStatus =
            T(L"Impossible de lancer la vérification.",
              L"Unable to start the update check.");
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

void ActivateAboutControl(HWND hwnd, int control) {
    switch (control) {
    case kAboutFocusClose:
        DestroyWindow(hwnd);
        break;
    case kAboutFocusRepo:
        ShellExecuteW(nullptr, L"open", kRepoUrl, nullptr, nullptr,
                      SW_SHOWNORMAL);
        break;
    case kAboutFocusRelease:
        if (!g_aboutReleaseUrl.empty()) {
            ShellExecuteW(nullptr, L"open", g_aboutReleaseUrl.c_str(), nullptr,
                          nullptr, SW_SHOWNORMAL);
        }
        break;
    case kAboutFocusUpdate:
        StartAboutUpdateCheck(hwnd);
        break;
    default:
        break;
    }
}

LRESULT CALLBACK AboutWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                              LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PaintAbout(hwnd);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (PtInRect(&g_aboutClose, pt)) {
            DestroyWindow(hwnd);
        } else if (PtInRect(&g_aboutLink, pt)) {
            g_aboutFocus = kAboutFocusRepo;
            InvalidateRect(hwnd, nullptr, FALSE);
            ActivateAboutControl(hwnd, kAboutFocusRepo);
        } else if (!g_aboutReleaseUrl.empty() &&
                   PtInRect(&g_aboutRelease, pt)) {
            g_aboutFocus = kAboutFocusRelease;
            InvalidateRect(hwnd, nullptr, FALSE);
            ActivateAboutControl(hwnd, kAboutFocusRelease);
        } else if (PtInRect(&g_aboutUpdate, pt) && !g_aboutUpdateBusy) {
            g_aboutFocus = kAboutFocusUpdate;
            ActivateAboutControl(hwnd, kAboutFocusUpdate);
        }
        return 0;
    }
    case kMsgUpdateDone: {
        UpdateResult result;
        {
            std::lock_guard<std::mutex> lock(g_aboutUpdateMutex);
            if (g_aboutUpdateResult.generation !=
                static_cast<unsigned>(wParam)) {
                return 0;
            }
            result = g_aboutUpdateResult;
        }
        if (!result.ok) {
            g_aboutUpdateStatus =
                std::wstring(T(L"Impossible de vérifier les mises à jour : ",
                               L"Cannot check for updates: ")) +
                result.error;
            g_aboutReleaseUrl.clear();
        } else if (IsNewerVersion(result.latest,
                                  TRAYSLIM_VERSION_WSTRING)) {
            g_aboutUpdateStatus =
                std::wstring(T(L"Nouvelle version disponible : ",
                               L"Update available: ")) +
                result.latest + T(L" (actuelle : ", L" (current: ") +
                TRAYSLIM_VERSION_WSTRING + L")";
            g_aboutReleaseUrl = std::wstring(kRepoUrl) +
                                L"/releases/tag/v" + result.latest;
        } else {
            g_aboutUpdateStatus =
                std::wstring(T(L"Vous utilisez déjà la dernière version (",
                               L"You are already using the latest version (")) +
                TRAYSLIM_VERSION_WSTRING + L").";
            g_aboutReleaseUrl.clear();
        }
        g_aboutUpdateBusy = false;
        if (g_aboutFocus == kAboutFocusRelease &&
            g_aboutReleaseUrl.empty()) {
            g_aboutFocus = kAboutFocusClose;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            if (PtInRect(&g_aboutClose, pt) || PtInRect(&g_aboutLink, pt) ||
                (!g_aboutReleaseUrl.empty() && PtInRect(&g_aboutRelease, pt)) ||
                (!g_aboutUpdateBusy && PtInRect(&g_aboutUpdate, pt))) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (wParam == VK_TAB) {
            MoveAboutFocus(hwnd,
                           (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
            return 0;
        }
        if (wParam == VK_RETURN || wParam == VK_SPACE) {
            ActivateAboutControl(hwnd, g_aboutFocus);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY: {
        HWND expected = hwnd;
        g_aboutUpdateTarget.compare_exchange_strong(expected, nullptr);
        g_aboutWindow = nullptr;
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ShowAbout() {
    if (g_aboutWindow) {
        SetForegroundWindow(g_aboutWindow);
        return;
    }
    HINSTANCE inst = reinterpret_cast<HINSTANCE>(
        GetWindowLongPtrW(g.window, GWLP_HINSTANCE));
    RECT parent{};
    GetWindowRect(g.window, &parent);
    const int w = Px(480);
    const int h = Px(470);
    g_aboutUpdateStatus.clear();
    g_aboutReleaseUrl.clear();
    g_aboutLink = {};
    g_aboutRelease = {};
    g_aboutClose = {};
    g_aboutUpdate = {};
    g_aboutFocus = kAboutFocusClose;
    g_aboutUpdateBusy = g_aboutUpdateInFlight.load();
    if (g_aboutUpdateBusy) {
        g_aboutUpdateStatus =
            T(L"Vérification en cours…", L"Checking for updates…");
    }
    int x = parent.left + ((parent.right - parent.left) - w) / 2;
    int y = parent.top + ((parent.bottom - parent.top) - h) / 2;
    RECT work{};
    if (MonitorWorkArea(MonitorFromWindow(g.window, MONITOR_DEFAULTTONEAREST),
                        work)) {
        if (x + w > work.right) {
            x = work.right - w;
        }
        if (y + h > work.bottom) {
            y = work.bottom - h;
        }
        if (x < work.left) {
            x = work.left;
        }
        if (y < work.top) {
            y = work.top;
        }
    }
    EnableWindow(g.window, FALSE);
    g_aboutWindow = CreateWindowExW(
        WS_EX_DLGMODALFRAME, kAboutClass,
        T(L"À propos de TraySlim", L"About TraySlim"),
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, w, h, g.window,
        nullptr, inst, nullptr);
    if (!g_aboutWindow) {
        EnableWindow(g.window, TRUE);
        return;
    }
    DWORD corner = 2;  // DWMWCP_ROUND
    SetDwmAttribute(g_aboutWindow, 33, &corner, sizeof(corner));
    ApplyDarkTitleBar(g_aboutWindow);
    g_aboutUpdateTarget.store(g_aboutWindow);
    if (g_aboutUpdateBusy && !g_aboutUpdateInFlight.load()) {
        const unsigned generation = g_aboutUpdateGeneration.load();
        bool haveResult = false;
        {
            std::lock_guard<std::mutex> lock(g_aboutUpdateMutex);
            haveResult = g_aboutUpdateResult.generation == generation;
        }
        if (haveResult) {
            PostMessageW(g_aboutWindow, kMsgUpdateDone,
                         static_cast<WPARAM>(generation), 0);
        } else {
            g_aboutUpdateBusy = false;
            g_aboutUpdateStatus.clear();
        }
    }
    SetForegroundWindow(g_aboutWindow);
    SetFocus(g_aboutWindow);
    MSG msg{};
    while (g_aboutWindow && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_aboutWindow) {
        DestroyWindow(g_aboutWindow);
    }
    if (msg.message == WM_QUIT) {
        PostQuitMessage(static_cast<int>(msg.wParam));
    }
    EnableWindow(g.window, TRUE);
    SetForegroundWindow(g.window);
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
        g.iconVolume = CreateWindowExW(
            0, L"BUTTON", T(L"Volume", L"Volume"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdIconVolume)), inst,
            nullptr);
        g.iconNetwork = CreateWindowExW(
            0, L"BUTTON", T(L"Réseau", L"Network"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdIconNetwork)), inst,
            nullptr);
        g.iconBattery = CreateWindowExW(
            0, L"BUTTON", T(L"Batterie", L"Battery"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdIconBattery)), inst,
            nullptr);
        g.taskbarCompactWanted = ReadDword(L"TaskbarCompact", 0) != 0;
        g.compact = CreateWindowExW(
            0, L"BUTTON",
            T(L"Réduire la largeur dans la barre des tâches",
              L"Reduce width in the taskbar"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdCompact)), inst,
            nullptr);
        g.thumbnailReorderWanted = ReadDword(L"ThumbnailReorder", 0) != 0;
        g.thumbnailReorderSupported =
            QueryThumbnailReorderStatus() == ThumbnailReorderStatus::Supported;
        g.reorder = CreateWindowExW(
            0, L"BUTTON",
            T(L"Déplacer l'ordre des fenêtres dans la barre des tâches",
              L"Reorder windows in the taskbar"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdReorder)), inst,
            nullptr);
        EnableWindow(g.reorder, g.thumbnailReorderSupported ? TRUE : FALSE);
        g.restartExplorer = CreateWindowExW(
            0, L"BUTTON", T(L"Redémarrer Explorer", L"Restart Explorer"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdRestartExplorer)),
            inst, nullptr);
        g.about = CreateWindowExW(
            0, L"BUTTON", T(L"À propos", L"About"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdAbout)), inst,
            nullptr);
        g.install = CreateWindowExW(
            0, L"BUTTON", T(L"Installer", L"Install"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdInstall)), inst,
            nullptr);
        g.installHelp = CreateWindowExW(
            0, L"BUTTON", T(L"Aide sur l'installation", L"Install help"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdInstallHelp)), inst,
            nullptr);
        g.logClear = CreateWindowExW(
            0, L"BUTTON", T(L"Vider les journaux", L"Clear logs"),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLogClear)), inst,
            nullptr);
        for (HWND button : {g.autostart, g.themeAuto, g.themeLight,
                            g.themeDark, g.langAuto, g.langFr, g.langEn,
                            g.iconVolume, g.iconNetwork, g.iconBattery,
                            g.compact, g.reorder, g.restartExplorer, g.about,
                            g.install, g.installHelp, g.logClear}) {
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
        InitInstallTooltip();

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
        if (item->CtlID == kIdIconVolume || item->CtlID == kIdIconNetwork ||
            item->CtlID == kIdIconBattery) {
            const DWORD bit = item->CtlID == kIdIconVolume    ? kIconVolume
                              : item->CtlID == kIdIconNetwork ? kIconNetwork
                                                              : kIconBattery;
            const wchar_t* label =
                item->CtlID == kIdIconVolume    ? T(L"Volume", L"Volume")
                : item->CtlID == kIdIconNetwork ? T(L"Réseau", L"Network")
                                                : T(L"Batterie", L"Battery");
            DrawThemeSegment(item->hDC, item->rcItem, label,
                             (g.hideIcons & bit) != 0 && g.enabled, focus,
                             bit);
            return TRUE;
        }
        if (item->CtlID == kIdCompact) {
            DrawSwitch(item->hDC, item->rcItem, g.taskbarCompactWanted,
                       disabled, focus);
            return TRUE;
        }
        if (item->CtlID == kIdReorder) {
            DrawSwitch(item->hDC, item->rcItem, g.thumbnailReorderWanted,
                       disabled, focus);
            return TRUE;
        }
        if (item->CtlID == kIdRestartExplorer) {
            DrawActionButton(item->hDC, item->rcItem,
                             T(L"Redémarrer Explorer", L"Restart Explorer"),
                             false, focus, disabled);
            return TRUE;
        }
        if (item->CtlID == kIdAbout) {
            DrawActionButton(item->hDC, item->rcItem, T(L"À propos", L"About"),
                             false, focus, disabled);
            return TRUE;
        }
        if (item->CtlID == kIdInstall) {
            const wchar_t* label =
                IsInstalled() ? T(L"Désinstaller", L"Uninstall")
                              : T(L"Installer", L"Install");
            DrawActionButton(item->hDC, item->rcItem, label, false, focus,
                             disabled);
            return TRUE;
        }
        if (item->CtlID == kIdInstallHelp) {
            DrawHelpIcon(item->hDC, item->rcItem, focus);
            return TRUE;
        }
        if (item->CtlID == kIdLogClear) {
            DrawTrashIcon(item->hDC, item->rcItem, focus);
            return TRUE;
        }
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == kIdAutostart &&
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
        } else if (HIWORD(wParam) == BN_CLICKED &&
                   (LOWORD(wParam) == kIdIconVolume ||
                    LOWORD(wParam) == kIdIconNetwork ||
                    LOWORD(wParam) == kIdIconBattery)) {
            if (g.child) {
                return 0;
            }
            const DWORD bit = LOWORD(wParam) == kIdIconVolume    ? kIconVolume
                              : LOWORD(wParam) == kIdIconNetwork ? kIconNetwork
                                                                 : kIconBattery;
            const bool enabled = ReadDword(L"Enabled", 0) != 0;
            const DWORD newIcons =
                enabled ? ((g.hideIcons ^ bit) & 7) : bit;
            if (!WriteDword(L"HideIcons", newIcons)) {
                Refresh();
                return 0;
            }
            g.hideIcons = ReadDword(L"HideIcons", 1) & 7;
            for (HWND button : {g.iconVolume, g.iconNetwork, g.iconBattery}) {
                if (button) {
                    InvalidateRect(button, nullptr, TRUE);
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            // Les boutons d'icônes activent le masquage : au moins une icône
            // sélectionnée lance l'agent, aucune ne l'arrête. L'interface ne
            // modifie pas la clé Run (choix « Démarrer avec Windows »).
            if (g.hideIcons != 0 && !enabled) {
                RunCli(L"on --log --keep-autostart");
            } else if (g.hideIcons == 0 && enabled) {
                RunCli(L"off --keep-autostart");
            } else {
                Refresh();
            }
        } else if (LOWORD(wParam) == kIdRestartExplorer &&
                   HIWORD(wParam) == BN_CLICKED) {
            if (g.child) {
                return 0;
            }
            if (MessageBoxW(
                    hwnd,
                    T(L"Redémarrer l'explorateur Windows ?\nLa barre des tâches et les fenêtres de l'explorateur seront fermées puis rouvertes.",
                      L"Restart Windows Explorer?\nThe taskbar and Explorer windows will be closed and reopened."),
                    L"TraySlim",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
                return 0;
            }
            const int code = RunCliWaitCode(L"restart-explorer");
            if (code == 0) {
                Refresh();
            } else {
                ShowError(T(L"Impossible de redémarrer l'explorateur Windows ou de relancer l'agent. Consultez les journaux.",
                            L"Unable to restart Windows Explorer or restart the agent. Check the logs."));
            }
        } else if (LOWORD(wParam) == kIdCompact &&
                   HIWORD(wParam) == BN_CLICKED) {
            g.taskbarCompactWanted = !g.taskbarCompactWanted;
            WriteDword(L"TaskbarCompact", g.taskbarCompactWanted ? 1 : 0);
            InvalidateRect(g.compact, nullptr, TRUE);
            InvalidateRect(hwnd, nullptr, FALSE);
            Refresh();
        } else if (LOWORD(wParam) == kIdReorder &&
                   HIWORD(wParam) == BN_CLICKED &&
                   g.thumbnailReorderSupported) {
            g.thumbnailReorderWanted = !g.thumbnailReorderWanted;
            WriteDword(L"ThumbnailReorder",
                       g.thumbnailReorderWanted ? 1 : 0);
            InvalidateRect(g.reorder, nullptr, TRUE);
            InvalidateRect(hwnd, nullptr, FALSE);
            Refresh();
        } else if (LOWORD(wParam) == kIdAbout &&
                   HIWORD(wParam) == BN_CLICKED) {
            ShowAbout();
        } else if (LOWORD(wParam) == kIdInstall &&
                   HIWORD(wParam) == BN_CLICKED) {
            const bool installed = IsInstalled();
            if (installed &&
                MessageBoxW(
                    hwnd,
                    T(L"Désinstaller TraySlim ?\nLe masquage sera désactivé, le démarrage automatique et le raccourci du menu Démarrer retirés, et les fichiers installés supprimés. Les journaux sont conservés.",
                      L"Uninstall TraySlim?\nMasking will be disabled, autostart and the Start menu shortcut removed, and installed files deleted. Logs are kept."),
                    L"TraySlim",
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
                return 0;
            }
            const int code =
                RunCliWaitCode(installed ? L"uninstall" : L"install");
            if (code != 0) {
                if (installed) {
                    ShowError(T(L"Désinstallation incomplète : le masquage et le démarrage automatique ont été retirés, mais certains fichiers installés sont utilisés. Fermez TraySlim puis supprimez %LOCALAPPDATA%\\Programs\\TraySlim.",
                                L"Uninstall incomplete: masking and autostart were removed, but some installed files are in use. Close TraySlim then delete %LOCALAPPDATA%\\Programs\\TraySlim."));
                } else {
                    ShowError(T(L"Installation impossible : vérifiez que les fichiers de TraySlim sont présents et que TraySlim.exe peut être lancé.",
                                L"Installation failed: check that TraySlim files are present and TraySlim.exe can run."));
                }
            }
            if (installed && code == 0 && RunningFromInstallDir()) {
                Refresh();
                MessageBoxW(
                    hwnd,
                    T(L"Désinstallation terminée. TraySlim va se fermer pour supprimer les fichiers restants.",
                      L"Uninstall complete. TraySlim will close to remove the remaining files."),
                    L"TraySlim", MB_OK | MB_ICONINFORMATION);
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            Refresh();
            InvalidateAllButtons();
            InvalidateRect(hwnd, nullptr, FALSE);
        } else if (LOWORD(wParam) == kIdLogClear &&
                   HIWORD(wParam) == BN_CLICKED) {
            if (MessageBoxW(
                    hwnd,
                    T(L"Vider les journaux de diagnostic de TraySlim ?\nLes fichiers agent.log, payload.log et leurs archives .old seront supprimés.",
                      L"Clear TraySlim diagnostic logs?\nThe agent.log, payload.log files and their .old archives will be deleted."),
                    L"TraySlim",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
                if (!ClearLogFiles(LogDir())) {
                    ShowError(T(L"Impossible de supprimer certains journaux (fichiers utilisés). Fermez l'agent et l'interface puis réessayez.",
                                L"Unable to delete some logs (files in use). Stop the agent and interface then try again."));
                }
                g.agentStamp.valid = false;
                g.payloadStamp.valid = false;
                g.lastAgentLog.clear();
                g.lastPayloadLog.clear();
                Refresh();
            }
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (PtInRect(&g.logAgentHit, pt)) {
            OpenLogInExplorer(L"agent.log");
            return 0;
        }
        if (PtInRect(&g.logPayloadHit, pt)) {
            OpenLogInExplorer(L"payload.log");
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            if (PtInRect(&g.logAgentHit, pt) || PtInRect(&g.logPayloadHit, pt)) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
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
        if (g.tooltip) {
            DestroyWindow(g.tooltip);
            g.tooltip = nullptr;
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
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);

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

    WNDCLASSEXW aboutWc{};
    aboutWc.cbSize = sizeof(aboutWc);
    aboutWc.lpfnWndProc = AboutWndProc;
    aboutWc.hInstance = instance;
    aboutWc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    aboutWc.lpszClassName = kAboutClass;
    aboutWc.hIcon = g.iconBig;
    aboutWc.hIconSm = g.iconSmall;
    RegisterClassExW(&aboutWc);

    HWND hwnd = CreateWindowExW(
        0, kWindowClass, WindowTitle().c_str(),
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
