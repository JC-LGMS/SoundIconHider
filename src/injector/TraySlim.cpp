// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// TraySlim.cpp — CLI + agent qui injectent TraySlimPayload.dll
// dans explorer.exe (processus de la barre des tâches).
//
//   TraySlim.exe on [--log]              masque les icônes système choisies (installe le démarrage auto)
//   TraySlim.exe off                     restaure les icônes et retire le démarrage auto
//   TraySlim.exe status                  affiche l'état
//   TraySlim.exe autostart on|off        pilote le démarrage de l'agent avec Windows
//   TraySlim.exe log on|off              active/désactive les journaux de diagnostic
//   TraySlim.exe log path|open|clear     dossier, ouverture, vidage des journaux
//   TraySlim.exe theme auto|light|dark   règle le thème de l'interface
//   TraySlim.exe lang auto|fr|en         règle la langue (FR/EN)
//   TraySlim.exe icons [...]             choisit les icônes système à masquer
//   TraySlim.exe compact on|off          réduit les boutons de la barre des tâches jusqu'aux icônes
//   TraySlim.exe reorder on|off          réordonne les miniatures de la barre des tâches par glisser-déposer (Windows 11 24H2+)
//   TraySlim.exe restart-explorer        redémarre l'explorateur Windows (barre des tâches)
//   TraySlim.exe about                   informations sur l'application
//   TraySlim.exe update-check            vérifie les mises à jour (opt-in)
//   TraySlim.exe install|uninstall       installe dans LOCALAPPDATA/Programs ou désinstalle
//   TraySlim.exe version                 affiche la version (alias --version, -v)
//   TraySlimAgent.exe                    agent résident (démarrage auto / lancé par on)
//
// Tout se fait en tant qu'utilisateur normal (HKCU + processus du même
// utilisateur) : aucune élévation n'est nécessaire.

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <cstdarg>
#include <cwchar>
#include <string>
#include <utility>

#include "../common/Common.h"
#include "../common/UpdateCheck.h"
#include "../common/Version.h"
#include "AgentPolicy.h"

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

#ifdef AGENT
#define ENTRY_NAME AgentMain
#else
#define ENTRY_NAME ConMain
#endif

namespace {

using trayslim::kRegSubKey;
using trayslim::kRunKey;
using trayslim::kRunValue;
using trayslim::kMutexName;
using trayslim::kIconVolume;
using trayslim::kIconNetwork;
using trayslim::kIconBattery;
using trayslim::kIconsDefault;
using trayslim::ReadDword;
using trayslim::WriteDword;
using trayslim::ModuleDir;
using trayslim::PayloadPath;
using trayslim::AgentPath;
using trayslim::LogDir;
using trayslim::InstallDir;
using trayslim::StartMenuShortcutPath;
using trayslim::FindTrayPid;
using trayslim::RotateLogIfTooBig;
using trayslim::ClearLogFiles;
using trayslim::FormatIconList;

constexpr const wchar_t* kInstalledFiles[] = {
    L"TraySlim.exe", L"TraySlimAgent.exe", L"TraySlimGui.exe",
    L"TraySlimPayload.dll"};
constexpr int kInstalledFileCount =
    static_cast<int>(sizeof(kInstalledFiles) / sizeof(kInstalledFiles[0]));

const wchar_t* T(const wchar_t* fr, const wchar_t* en) {
    return trayslim::Tr(trayslim::ResolveLang(), fr, en);
}

// ---------------------------------------------------------------------------
// Utilitaires
// ---------------------------------------------------------------------------
bool CreateStartMenuShortcut(const std::wstring& target,
                             const std::wstring& workDir) {
    const std::wstring lnk = StartMenuShortcutPath();
    if (lnk.empty()) {
        return false;
    }
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW* shellLink = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr,
                                   CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                   reinterpret_cast<void**>(&shellLink)))) {
        shellLink->SetPath(target.c_str());
        shellLink->SetWorkingDirectory(workDir.c_str());
        shellLink->SetDescription(L"TraySlim");
        shellLink->SetIconLocation(target.c_str(), 0);
        IPersistFile* file = nullptr;
        if (SUCCEEDED(shellLink->QueryInterface(
                IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
            ok = SUCCEEDED(file->Save(lnk.c_str(), TRUE));
            file->Release();
        }
        shellLink->Release();
    }
    if (SUCCEEDED(init)) {
        CoUninitialize();
    }
    return ok;
}

DWORD CurrentHideIcons() {
    return ReadDword(L"HideIcons", kIconsDefault) & 7;
}

std::wstring IconsText(DWORD bits) {
    return FormatIconList(bits, trayslim::ResolveLang(), false);
}

bool IsPayloadLoaded(DWORD pid) {
    HANDLE snapshot =
        CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return false;
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Module32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szModule, L"TraySlimPayload.dll") == 0) {
                found = true;
                break;
            }
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

bool ProcessAlive(DWORD pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) {
        return false;
    }
    DWORD wait = WaitForSingleObject(h, 0);
    CloseHandle(h);
    return wait == WAIT_TIMEOUT;
}

enum class ProcessAge { Recent, Old, Unknown };

// Âge du processus pid par rapport à maxAgeMs (pour ne pas tuer un explorer
// déjà utilisé par l'utilisateur). Unknown si l'information est inaccessible.
ProcessAge ProcessAgeOf(DWORD pid, ULONGLONG maxAgeMs) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) {
        return ProcessAge::Unknown;
    }
    FILETIME creation{}, exitTime{}, kernel{}, user{};
    ProcessAge age = ProcessAge::Unknown;
    if (GetProcessTimes(h, &creation, &exitTime, &kernel, &user)) {
        FILETIME now{};
        GetSystemTimeAsFileTime(&now);
        ULARGE_INTEGER c{}, n{};
        c.LowPart = creation.dwLowDateTime;
        c.HighPart = creation.dwHighDateTime;
        n.LowPart = now.dwLowDateTime;
        n.HighPart = now.dwHighDateTime;
        if (n.QuadPart > c.QuadPart) {
            age = (n.QuadPart - c.QuadPart) / 10000ULL < maxAgeMs
                      ? ProcessAge::Recent
                      : ProcessAge::Old;
        }
    }
    CloseHandle(h);
    return age;
}

ULONGLONG NowMs() {
    return GetTickCount64();
}

void AgentLog(const wchar_t* fmt, ...) {
    if (ReadDword(L"Log") == 0) {
        return;
    }
    wchar_t msg[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, _TRUNCATE, fmt, ap);
    va_end(ap);

    wchar_t base[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) {
        return;
    }
    std::wstring dir = std::wstring(base) + L"\\TraySlim";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring file = dir + L"\\agent.log";
    RotateLogIfTooBig(file);

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[640];
    _snwprintf_s(line, _TRUNCATE, L"%02u:%02u:%02u.%03u %s\n", st.wHour,
                 st.wMinute, st.wSecond, st.wMilliseconds, msg);
    FILE* f = nullptr;
    if (_wfopen_s(&f, file.c_str(), L"a, ccs=UTF-8") == 0 && f) {
        fputws(line, f);
        fclose(f);
    }
}

// ---------------------------------------------------------------------------
// Injection (CreateRemoteThread + LoadLibraryW, même utilisateur)
// ---------------------------------------------------------------------------
bool InjectDll(DWORD pid, const std::wstring& dllPath) {
    if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }

    HANDLE process = OpenProcess(
        PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
            PROCESS_VM_WRITE | PROCESS_VM_READ | SYNCHRONIZE,
        FALSE, pid);
    if (!process) {
        WriteDword(L"LastInjectStep", 1);
        WriteDword(L"LastInjectError", GetLastError());
        return false;
    }

    bool ok = false;
    bool freeRemote = true;
    SIZE_T bytes = (dllPath.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, bytes,
                                  MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        WriteDword(L"LastInjectStep", 2);
        WriteDword(L"LastInjectError", GetLastError());
    }
    if (remote) {
        bool written =
            WriteProcessMemory(process, remote, dllPath.c_str(), bytes, nullptr) != FALSE;
        if (!written) {
            WriteDword(L"LastInjectStep", 3);
            WriteDword(L"LastInjectError", GetLastError());
        }
        if (written) {
            auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(
                GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
            if (loadLibrary) {
                HANDLE thread = CreateRemoteThread(process, nullptr, 0,
                                                   loadLibrary, remote, 0, nullptr);
                if (!thread) {
                    WriteDword(L"LastInjectStep", 4);
                    WriteDword(L"LastInjectError", GetLastError());
                }
                if (thread) {
                    DWORD wait = WaitForSingleObject(thread, 5000);
                    DWORD moduleBase = 0;
                    GetExitCodeThread(thread, &moduleBase);
                    CloseHandle(thread);
                    if (wait != WAIT_OBJECT_0) {
                        // Le thread distant peut encore lire le chemin dans
                        // remote : ne pas libérer ce bloc (fuite bornée).
                        freeRemote = false;
                    }
                    if (wait != WAIT_OBJECT_0 || moduleBase == 0) {
                        WriteDword(L"LastInjectStep", 5);
                        WriteDword(L"LastInjectError",
                                   wait == WAIT_OBJECT_0 ? moduleBase : wait);
                    } else {
                        ok = true;
                        WriteDword(L"LastInjectStep", 0);
                        WriteDword(L"LastInjectError", 0);
                    }
                }
            }
        }
        if (freeRemote) {
            VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        }
    }
    CloseHandle(process);
    return ok;
}

// Tue le processus de la barre des tâches ; Windows (AutoRestartShell) le
// relance seul, sinon on lance explorer.exe après un délai d'attente.
bool RestartShell() {
    DWORD oldPid = FindTrayPid();
    if (oldPid) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, oldPid);
        if (h) {
            TerminateProcess(h, 1);
            WaitForSingleObject(h, 3000);
            CloseHandle(h);
        }
    }

    // Laisser une chance à un éventuel redémarrage automatique, puis lancer
    // explorer nous-mêmes (observé : TerminateProcess n'est pas relancé tout seul).
    ULONGLONG start = NowMs();
    while (NowMs() - start < 1200) {
        Sleep(25);
        DWORD pid = FindTrayPid();
        if (pid && pid != oldPid) {
            return true;
        }
    }

    wchar_t cmd[] = L"explorer.exe";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, 0, nullptr,
                       nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    start = NowMs();
    while (NowMs() - start < 8000) {
        Sleep(25);
        if (FindTrayPid()) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Notification d'échec (bulle système, sans élévation)
// ---------------------------------------------------------------------------
struct FailureNotice {
    wchar_t text[512];
};

DWORD WINAPI FailureNoticeThread(LPVOID param) {
    FailureNotice* notice = static_cast<FailureNotice*>(param);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"TraySlimNotify";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0,
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (hwnd) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd;
        nid.uID = 1;
        nid.uFlags = NIF_ICON | NIF_TIP;
        nid.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        if (!nid.hIcon) {
            nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        }
        wcscpy_s(nid.szTip, L"TraySlim");
        if (Shell_NotifyIconW(NIM_ADD, &nid)) {
            nid.uFlags = NIF_INFO;
            wcscpy_s(nid.szInfoTitle, L"TraySlim");
            wcscpy_s(nid.szInfo, notice->text);
            nid.dwInfoFlags = NIIF_WARNING;
            nid.uTimeout = 10000;
            Shell_NotifyIconW(NIM_MODIFY, &nid);
            Sleep(6000);
            Shell_NotifyIconW(NIM_DELETE, &nid);
        }
        DestroyWindow(hwnd);
    }
    delete notice;
    return 0;
}

void ShowFailureNotification(const wchar_t* text) {
    auto* notice = new FailureNotice{};
    wcscpy_s(notice->text, text);
    HANDLE thread =
        CreateThread(nullptr, 0, FailureNoticeThread, notice, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
        AgentLog(T(L"notification d'echec envoyee",
                   L"failure notification sent"));
    } else {
        delete notice;
        AgentLog(T(L"notification d'echec impossible",
                   L"failure notification failed"));
    }
}

// ---------------------------------------------------------------------------
// Agent résident : injecte le payload dans chaque nouveau explorer et
// vérifie que l'icône a bien été masquée (sinon redémarre explorer pour
// injecter avant la création des icônes).
// ---------------------------------------------------------------------------
int AgentMain() {
    // Si un ancien agent est en train de s'arrêter (off puis on rapide), lui
    // laisser le temps de libérer le mutex avant de renoncer.
    HANDLE mutex = nullptr;
    for (int attempt = 0; attempt < 20; ++attempt) {
        mutex = CreateMutexW(nullptr, FALSE, kMutexName);
        if (!mutex) {
            return 1;
        }
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            break;
        }
        CloseHandle(mutex);
        mutex = nullptr;
        Sleep(100);
    }
    if (!mutex) {
        return 0;
    }

    AgentLog(L"agent start pid=%lu", GetCurrentProcessId());
    const std::wstring dll = PayloadPath();
    DWORD lastPid = 0;
    ULONGLONG injectTime = 0;
    ULONGLONG lastInjectAttempt = 0;
    ULONGLONG kickTime = 0;
    int injectAttempts = 0;
    int restarts = 0;
    ULONGLONG lastRestart = 0;
    bool gaveUp = false;

    for (;;) {
        if (ReadDword(L"Enabled") == 0) {
            AgentLog(T(L"Enabled=0, arret", L"Enabled=0, stopping"));
            break;
        }

        DWORD pid = FindTrayPid();
        if (!pid) {
            lastPid = 0;
            Sleep(100);
            continue;
        }

        if (pid != lastPid) {
            AgentLog(T(L"tray pid=%lu (dernier=%lu) AppliedPid=%lu",
                       L"tray pid=%lu (last=%lu) AppliedPid=%lu"),
                     pid, lastPid, ReadDword(L"AppliedPid"));
            lastPid = pid;
            injectTime = NowMs();
            kickTime = 0;
            injectAttempts = 0;
            gaveUp = false;
            const bool loaded = IsPayloadLoaded(pid);
            const bool claimed = ReadDword(L"AppliedPid") == pid;
            if (!loaded || !claimed) {
                if (loaded) {
                    // Payload déjà actif et icône déjà masquée (ex. on relancé
                    // alors que le payload tourne encore dans explorer) : on
                    // lui demande juste de republier son état.
                    AgentLog(T(L"payload deja charge pid=%lu, kick",
                               L"payload already loaded pid=%lu, kick"),
                             pid);
                    WriteDword(L"Kick", GetTickCount());
                    kickTime = NowMs();
                } else {
                    // AppliedPid peut être périmé (pid réutilisé) : seul le
                    // chargement réel de la DLL fait foi.
                    WriteDword(L"AppliedPid", 0);
                    WriteDword(L"HookPid", 0);
                    WriteDword(L"HookEarly", 0);
                    WriteDword(L"HookUnsupported", 0);
                    bool injected = InjectDll(pid, dll);
                    AgentLog(L"injection pid=%lu -> %s (step=%lu err=%lu)",
                             pid,
                             injected ? L"ok" : T(L"echec", L"failed"),
                             ReadDword(L"LastInjectStep"),
                             ReadDword(L"LastInjectError"));
                    lastInjectAttempt = NowMs();
                    injectAttempts = 1;
                }
            }
            continue;
        }

        if (ReadDword(L"AppliedPid") == pid) {
            restarts = 0;
            gaveUp = false;
            kickTime = 0;
            Sleep(500);
            continue;
        }

        const ULONGLONG now = NowMs();
        const ULONGLONG elapsed = now - injectTime;
        const DWORD hookPid = ReadDword(L"HookPid");
        const DWORD hookEarly = ReadDword(L"HookEarly");

        trayslim::AgentState state;
        state.pid = pid;
        state.appliedPid = 0;
        state.hookPid = hookPid;
        state.hookEarly = hookEarly;
        state.unsupportedPid = ReadDword(L"HookUnsupported");
        state.elapsedMs = elapsed;
        state.sinceInjectMs = now - lastInjectAttempt;
        state.sinceRestartMs = now - lastRestart;
        state.sinceKickMs = kickTime ? now - kickTime : 0;
        state.injectAttempts = injectAttempts;
        state.restarts = restarts;
        state.gaveUp = gaveUp;

        const trayslim::AgentAction action =
            trayslim::DecideAgentAction(state);
        if (action == trayslim::AgentAction::Inject) {
            // SystemTray.dll met ~2 s à se charger après le lancement
            // d'explorer : ne pas conclure trop tôt à un échec d'injection.
            InjectDll(pid, dll);
            lastInjectAttempt = NowMs();
            injectAttempts++;
            continue;
        }
        if (action == trayslim::AgentAction::Kick) {
            WriteDword(L"Kick", GetTickCount());
            kickTime = NowMs();
            continue;
        }
        if (action == trayslim::AgentAction::GiveUpUnsupported) {
            gaveUp = true;
            AgentLog(T(L"Hook du payload non pris en charge pid=%lu : abandon sans redemarrage",
                       L"Payload hook not supported pid=%lu: giving up without restart"),
                     pid);
            ShowFailureNotification(
                T(L"Le masquage des icônes n'est pas compatible avec cette version de Windows : aucune action automatique n'a été tentée.",
                  L"Masking system icons is not supported by this Windows version: no automatic action was attempted."));
        } else if (action == trayslim::AgentAction::GiveUpAfterRestarts) {
            gaveUp = true;
            AgentLog(T(L"abandon apres 2 redemarrages : icone non masquee (hookPid=%lu hookEarly=%lu)",
                       L"giving up after 2 restarts: icon not hidden (hookPid=%lu hookEarly=%lu)"),
                     hookPid, hookEarly);
            ShowFailureNotification(
                T(L"Le masquage des icônes a échoué après deux redémarrages de l'explorateur Windows.",
                  L"Masking system icons failed after two Windows Explorer restarts."));
        } else if (action == trayslim::AgentAction::RestartCandidate) {
            const ProcessAge age = ProcessAgeOf(pid, 120000);
            if (age == ProcessAge::Recent) {
                // Hook posé alors que SystemTray.dll était déjà chargé, ou
                // payload muet après un Kick : les icônes existantes ne
                // passeront pas par le constructeur hooké.
                const bool lateHook =
                    hookPid == pid && hookEarly == 0 && elapsed > 500;
                const bool noHook = hookPid != pid && elapsed > 7000;
                const bool timeout = !(lateHook || noHook);
                restarts++;
                lastRestart = NowMs();
                AgentLog(L"restart explorer pid=%lu (lateHook=%d noHook=%d timeout=%d elapsed=%llu hookPid=%lu hookEarly=%lu)",
                         pid, lateHook ? 1 : 0, noHook ? 1 : 0,
                         timeout ? 1 : 0, elapsed, hookPid, hookEarly);
                RestartShell();
                lastPid = 0;
                kickTime = 0;
                continue;
            }
            if (!gaveUp) {
                gaveUp = true;
                if (age == ProcessAge::Old) {
                    AgentLog(T(L"restart explorer ignore (explorer actif depuis plus de 120 s) : relancez explorer pour masquer l'icone",
                               L"restart explorer ignored (explorer running for over 120 s): restart explorer to hide the icon"));
                } else {
                    AgentLog(T(L"restart explorer ignore (age de l'explorer inconnu) : relancez explorer pour masquer l'icone",
                               L"restart explorer ignored (unknown explorer age): restart explorer to hide the icon"));
                }
                ShowFailureNotification(
                    T(L"Le masquage des icônes a échoué : relancez l'explorateur Windows (ou la session) pour réessayer.",
                      L"Masking system icons failed: restart Windows Explorer (or sign out) to try again."));
            }
        }
        Sleep(gaveUp ? 1000 : 100);
    }

    CloseHandle(mutex);
    return 0;
}

// ---------------------------------------------------------------------------
// CLI
// ---------------------------------------------------------------------------
bool LaunchAgent() {
    std::wstring exe = AgentPath();
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    std::wstring cmd = L"\"" + exe + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                             CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si,
                             &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return ok == TRUE;
}

bool WriteRunEntryFor(const std::wstring& agentPath) {
    const std::wstring cmd = L"\"" + agentPath + L"\"";
    const DWORD bytes =
        static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ,
                           cmd.c_str(), bytes) == ERROR_SUCCESS;
}

bool WriteRunEntry() {
    return WriteRunEntryFor(AgentPath());
}

bool DeleteRunEntry() {
    LONG res = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
    return res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND;
}

struct RunEntryBackup {
    bool exists = false;
    DWORD type = REG_SZ;
    std::wstring value;
};

bool ReadRunEntryBackup(RunEntryBackup& backup) {
    backup = {};
    DWORD type = 0;
    DWORD size = 0;
    const DWORD flags = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, flags, &type,
                     nullptr, &size) != ERROR_SUCCESS) {
        return true;  // absente
    }
    std::wstring data(size / sizeof(wchar_t), L'\0');
    if (data.empty() ||
        RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, flags, &type,
                     data.data(), &size) != ERROR_SUCCESS) {
        return true;
    }
    data.resize(wcslen(data.c_str()));
    backup.exists = true;
    backup.type = type;
    backup.value = std::move(data);
    return true;
}

bool RestoreRunEntry(const RunEntryBackup& backup) {
    if (!backup.exists) {
        return DeleteRunEntry();
    }
    const DWORD bytes =
        static_cast<DWORD>((backup.value.size() + 1) * sizeof(wchar_t));
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, backup.type,
                           backup.value.c_str(), bytes) == ERROR_SUCCESS;
}

bool HasRunEntry() {
    DWORD type = 0;
    DWORD size = 0;
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                        &type, nullptr, &size) == ERROR_SUCCESS;
}

int CmdOn(bool enableLog, bool keepAutostart) {
    if (GetFileAttributesW(PayloadPath().c_str()) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(AgentPath().c_str()) == INVALID_FILE_ATTRIBUTES) {
        wprintf(T(L"Fichiers manquants dans %s (Payload.dll / Agent.exe).\n",
                  L"Missing files in %s (Payload.dll / Agent.exe).\n"),
                ModuleDir().c_str());
        return 2;
    }

    const DWORD previousEnabled = ReadDword(L"Enabled", 0);
    const DWORD previousLog = ReadDword(L"Log", 0);
    RunEntryBackup previousRun;
    if (!keepAutostart) {
        ReadRunEntryBackup(previousRun);
    }
    if (!WriteDword(L"Enabled", 1)) {
        wprintf(T(L"Impossible d'écrire le réglage Enabled.\n",
                  L"Unable to write the Enabled setting.\n"));
        return 2;
    }
    if (enableLog) {
        WriteDword(L"Log", 1);
    }
    if (!keepAutostart && !WriteRunEntry()) {
        wprintf(T(L"Impossible d'écrire la clé Run.\n",
                  L"Unable to write the Run key.\n"));
        WriteDword(L"Enabled", previousEnabled);
        if (enableLog) {
            WriteDword(L"Log", previousLog);
        }
        RestoreRunEntry(previousRun);
        return 2;
    }
    if (!LaunchAgent()) {
        wprintf(T(L"Impossible de lancer l'agent.\n",
                  L"Unable to start the agent.\n"));
        WriteDword(L"Enabled", previousEnabled);
        if (enableLog) {
            WriteDword(L"Log", previousLog);
        }
        if (!keepAutostart) {
            RestoreRunEntry(previousRun);
        }
        return 2;
    }

    for (int i = 0; i < 250; i++) {
        Sleep(100);
        DWORD pid = FindTrayPid();
        if (pid && ReadDword(L"AppliedPid") == pid) {
            wprintf(T(L"OK : masquage actif (explorer pid %lu).\n",
                      L"OK: masking active (explorer pid %lu).\n"),
                    pid);
            return 0;
        }
    }
    wprintf(T(L"Échec : le masquage n'a pas été confirmé dans le délai imparti.\n",
              L"Failed: masking was not confirmed in time.\n"));
    return 1;
}

int CmdOff(bool keepAutostart) {
    WriteDword(L"Enabled", 0);
    if (!keepAutostart) {
        DeleteRunEntry();
    }

    DWORD tray = FindTrayPid();
    for (int i = 0; i < 50; i++) {
        Sleep(100);
        DWORD applied = ReadDword(L"AppliedPid");
        if (applied == 0 || applied != tray || !ProcessAlive(applied)) {
            wprintf(T(L"OK : icônes restaurées, démarrage auto retiré.\n",
                      L"OK: icons restored, autostart removed.\n"));
            return 0;
        }
    }
    wprintf(T(L"Avertissement : la restauration n'a pas été confirmée "
              L"(redémarrez explorer ou la session).\n",
              L"Warning: restoration was not confirmed "
              L"(restart explorer or sign out).\n"));
    return 1;
}

int CmdRestartExplorer() {
    if (!FindTrayPid()) {
        wprintf(T(L"Explorateur Windows introuvable.\n",
                  L"Windows Explorer not found.\n"));
        return 2;
    }
    if (!RestartShell()) {
        wprintf(T(L"Impossible de redémarrer l'explorateur Windows.\n",
                  L"Unable to restart Windows Explorer.\n"));
        return 1;
    }
    if (ReadDword(L"Enabled", 0) != 0) {
        if (!LaunchAgent()) {
            wprintf(T(L"Avertissement : explorateur redémarré, mais impossible de relancer l'agent (lancez TraySlim.exe on).\n",
                      L"Warning: Explorer restarted, but unable to start the agent (run TraySlim.exe on).\n"));
            return 1;
        }
    }
    const DWORD pid = FindTrayPid();
    wprintf(T(L"OK : explorateur Windows redémarré (pid %lu).\n",
              L"OK: Windows Explorer restarted (pid %lu).\n"),
            pid);
    return 0;
}

int CmdStatus() {
    DWORD enabled = ReadDword(L"Enabled");
    DWORD pid = FindTrayPid();
    DWORD applied = ReadDword(L"AppliedPid");
    DWORD hookPid = ReadDword(L"HookPid");
    DWORD hookEarly = ReadDword(L"HookEarly");
    HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, kMutexName);
    bool agentRunning = mutex != nullptr;
    if (mutex) {
        CloseHandle(mutex);
    }

    wprintf(T(L"Réglage        : %s\n", L"Setting        : %s\n"),
            enabled ? T(L"activé (on)", L"enabled (on)")
                    : T(L"désactivé (off)", L"disabled (off)"));
    wprintf(T(L"Agent          : %s\n", L"Agent          : %s\n"),
            agentRunning ? T(L"en cours", L"running")
                         : T(L"arrêté", L"stopped"));
    wprintf(T(L"Explorer (tray): pid %lu\n", L"Explorer (tray): pid %lu\n"),
            pid);
    const wchar_t* hookText =
        hookPid && hookPid == pid
            ? (hookEarly ? T(L"oui (précoce)", L"yes (early)")
                         : T(L"oui (tardif)", L"yes (late)"))
            : T(L"non", L"no");
    wprintf(T(L"Payload hooké  : %s\n", L"Payload hooked : %s\n"), hookText);
    const DWORD hideIcons = CurrentHideIcons();
    wprintf(T(L"Masquage actif : %s\n", L"Masking active : %s\n"),
            pid && applied == pid && hideIcons != 0 ? T(L"oui", L"yes")
                                                    : T(L"non", L"no"));
    wprintf(T(L"Icônes masquées: %s\n", L"Hidden icons   : %s\n"),
            IconsText(hideIcons).c_str());
    wprintf(T(L"Démarrage auto : %s\n", L"Autostart      : %s\n"),
            HasRunEntry() ? T(L"activé (on)", L"enabled (on)")
                          : T(L"désactivé (off)", L"disabled (off)"));
    wprintf(T(L"Journaux       : %s\n", L"Logs           : %s\n"),
            ReadDword(L"Log") ? T(L"activés (Log=1)", L"enabled (Log=1)")
                              : T(L"désactivés (Log=0)", L"disabled (Log=0)"));
    wprintf(T(L"Barre des tâches: %s\n", L"Taskbar        : %s\n"),
            ReadDword(L"TaskbarCompact", 0)
                ? T(L"réduction auto jusqu'aux icônes",
                    L"auto-shrink down to icons")
                : T(L"boutons par défaut", L"default buttons"));
    const auto reorderStatus = trayslim::QueryThumbnailReorderStatus();
    const wchar_t* reorderText =
        reorderStatus == trayslim::ThumbnailReorderStatus::UnsupportedOs
            ? T(L"non pris en charge (Windows 11 24H2+ requis)",
                L"not supported (Windows 11 24H2+ required)")
        : reorderStatus ==
                  trayslim::ThumbnailReorderStatus::UnsupportedSignatures
            ? T(L"non pris en charge par cette version de Windows (signatures des hooks introuvables)",
                L"not supported by this Windows version (hook signatures not found)")
        : ReadDword(L"ThumbnailReorder", 0)
            ? T(L"réordonnancement par glisser-déposer (adjacentes)",
                L"drag-and-drop reordering (adjacent)")
            : T(L"ordre par défaut", L"default order");
    wprintf(T(L"Miniatures     : %s\n", L"Thumbnails     : %s\n"), reorderText);
    const DWORD theme = ReadDword(L"GuiTheme", 0);
    const wchar_t* themeText =
        theme == 1   ? T(L"clair (choix manuel)", L"light (manual)")
        : theme == 2 ? T(L"sombre (choix manuel)", L"dark (manual)")
                     : T(L"auto (suit Windows)", L"auto (follows Windows)");
    wprintf(T(L"Thème          : %s\n", L"Theme          : %s\n"), themeText);
    const DWORD langSetting = trayslim::ReadLangValue();
    const wchar_t* langText =
        langSetting == 1 ? T(L"français (choix manuel)", L"French (manual)")
        : langSetting == 2 ? T(L"anglais (choix manuel)", L"English (manual)")
                           : T(L"auto (suit Windows)", L"auto (follows Windows)");
    wprintf(T(L"Langue         : %s\n", L"Language       : %s\n"), langText);
    wprintf(T(L"Version        : %s\n", L"Version        : %s\n"),
            TRAYSLIM_VERSION_WSTRING);
    return 0;
}

int CmdVersion() {
    wprintf(L"TraySlim %s\n", TRAYSLIM_VERSION_WSTRING);
    return 0;
}

int CmdUpdateCheck() {
    std::wstring latest;
    std::wstring error;
    if (!CheckForUpdate(L"TraySlim", L"TraySlim", latest, error)) {
        wprintf(T(L"Impossible de vérifier les mises à jour : %ls\n",
                  L"Cannot check for updates: %ls\n"),
                error.c_str());
        return 1;
    }
    if (IsNewerVersion(latest, TRAYSLIM_VERSION_WSTRING)) {
        wprintf(T(L"Nouvelle version disponible : %ls (actuelle : %ls)\n"
                  L"Lien : https://github.com/JC-LGMS/TraySlim/releases/tag/v%ls\n",
                  L"Update available: %ls (current: %ls)\n"
                  L"Link: https://github.com/JC-LGMS/TraySlim/releases/tag/v%ls\n"),
                latest.c_str(), TRAYSLIM_VERSION_WSTRING, latest.c_str());
    } else {
        wprintf(T(L"Dernière version : %ls (à jour)\n",
                  L"Latest version: %ls (up to date)\n"),
                TRAYSLIM_VERSION_WSTRING);
    }
    return 0;
}

int CmdAutostart(bool enable) {
    if (enable &&
        GetFileAttributesW(AgentPath().c_str()) == INVALID_FILE_ATTRIBUTES) {
        wprintf(T(L"Agent introuvable dans %s.\n",
                  L"Agent not found in %s.\n"),
                ModuleDir().c_str());
        return 2;
    }
    if (!(enable ? WriteRunEntry() : DeleteRunEntry())) {
        wprintf(T(L"Impossible de modifier la clé Run.\n",
                  L"Unable to modify the Run key.\n"));
        return 2;
    }
    wprintf(T(L"OK : démarrage automatique avec Windows %s.\n",
              L"OK: start with Windows %s.\n"),
            enable ? T(L"activé", L"enabled") : T(L"désactivé", L"disabled"));
    return 0;
}

int CmdLog(bool enable) {
    if (!WriteDword(L"Log", enable ? 1 : 0)) {
        wprintf(T(L"Impossible d'écrire le réglage Log.\n",
                  L"Unable to write the Log setting.\n"));
        return 2;
    }
    wprintf(T(L"OK : journaux de diagnostic %s.\n",
              L"OK: diagnostic logs %s.\n"),
            enable ? T(L"activés (Log=1)", L"enabled (Log=1)")
                   : T(L"désactivés (Log=0)", L"disabled (Log=0)"));
    return 0;
}

int CmdCompact(bool enable) {
    if (!WriteDword(L"TaskbarCompact", enable ? 1 : 0)) {
        wprintf(T(L"Impossible d'écrire le réglage TaskbarCompact.\n",
                  L"Unable to write the TaskbarCompact setting.\n"));
        return 2;
    }
    wprintf(T(L"OK : réduction automatique des boutons de la barre des tâches jusqu'aux icônes %s.\n",
              L"OK: automatic shrinking of taskbar buttons down to icons %s.\n"),
            enable ? T(L"activée (agit quand le masquage est activé)",
                       L"enabled (acts while masking is enabled)")
                   : T(L"désactivée (boutons par défaut)",
                       L"disabled (default buttons)"));
    return 0;
}

int CmdReorder(bool enable) {
    if (enable) {
        const auto status = trayslim::QueryThumbnailReorderStatus();
        if (status != trayslim::ThumbnailReorderStatus::Supported) {
            wprintf(T(L"Non pris en charge : %s ; réglage ThumbnailReorder inchangé.\n",
                      L"Not supported: %s; ThumbnailReorder setting unchanged.\n"),
                    status == trayslim::ThumbnailReorderStatus::UnsupportedOs
                        ? T(L"Windows 11 24H2+ requis",
                            L"Windows 11 24H2+ required")
                        : T(L"signatures des hooks introuvables dans cette version de Windows",
                            L"hook signatures not found in this Windows version"));
            return 2;
        }
    }
    if (!WriteDword(L"ThumbnailReorder", enable ? 1 : 0)) {
        wprintf(T(L"Impossible d'écrire le réglage ThumbnailReorder.\n",
                  L"Unable to write the ThumbnailReorder setting.\n"));
        return 2;
    }
    wprintf(T(L"OK : réordonnancement des miniatures par glisser-déposer %s (Windows 11 24H2+, miniatures adjacentes uniquement).\n",
              L"OK: thumbnail drag-and-drop reordering %s (Windows 11 24H2+, adjacent thumbnails only).\n"),
            enable ? T(L"activé", L"enabled") : T(L"désactivé", L"disabled"));
    return 0;
}

int CmdTheme(const std::wstring& value) {
    DWORD theme = 0;
    if (value == L"auto") {
        theme = 0;
    } else if (value == L"light" || value == L"clair") {
        theme = 1;
    } else if (value == L"dark" || value == L"sombre") {
        theme = 2;
    } else {
        wprintf(T(L"Thème invalide : %s (attendu : auto, light ou dark).\n",
                  L"Invalid theme: %s (expected: auto, light or dark).\n"),
                value.c_str());
        return 2;
    }
    if (!WriteDword(L"GuiTheme", theme)) {
        wprintf(T(L"Impossible d'écrire le réglage GuiTheme.\n",
                  L"Unable to write the GuiTheme setting.\n"));
        return 2;
    }
    wprintf(T(L"OK : thème de l'interface réglé sur %s.\n",
              L"OK: interface theme set to %s.\n"),
            theme == 1   ? T(L"clair", L"light")
            : theme == 2 ? T(L"sombre", L"dark")
                         : T(L"auto (suit Windows)", L"auto (follows Windows)"));
    return 0;
}

int CmdLang(const std::wstring& value) {
    DWORD lang = 0;
    if (value == L"auto") {
        lang = 0;
    } else if (value == L"fr" || value == L"francais" ||
               value == L"français" || value == L"french") {
        lang = 1;
    } else if (value == L"en" || value == L"english" || value == L"anglais") {
        lang = 2;
    } else {
        wprintf(T(L"Langue invalide : %s (attendu : auto, fr ou en).\n",
                  L"Invalid language: %s (expected: auto, fr or en).\n"),
                value.c_str());
        return 2;
    }
    if (!WriteDword(L"Lang", lang)) {
        wprintf(T(L"Impossible d'écrire le réglage Lang.\n",
                  L"Unable to write the Lang setting.\n"));
        return 2;
    }
    wprintf(T(L"OK : langue réglée sur %s.\n", L"OK: language set to %s.\n"),
            lang == 1   ? T(L"français", L"French")
            : lang == 2 ? T(L"anglais", L"English")
                        : T(L"auto (suit Windows)", L"auto (follows Windows)"));
    return 0;
}

void PrintUsage();

int CmdIcons(int argc, wchar_t** argv) {
    if (argc == 2) {
        wprintf(T(L"Icônes masquées : %s\n", L"Hidden icons: %s\n"),
                IconsText(CurrentHideIcons()).c_str());
        return 0;
    }
    DWORD bits = 0;
    bool any = false;
    std::wstring token;
    auto flushToken = [&bits, &token]() -> bool {
        if (token.empty()) {
            return true;
        }
        bool ok = true;
        if (_wcsicmp(token.c_str(), L"all") == 0 ||
            _wcsicmp(token.c_str(), L"tous") == 0) {
            bits |= 7;
        } else if (_wcsicmp(token.c_str(), L"none") == 0 ||
                   _wcsicmp(token.c_str(), L"aucune") == 0) {
            bits = 0;
        } else if (_wcsicmp(token.c_str(), L"volume") == 0) {
            bits |= kIconVolume;
        } else if (_wcsicmp(token.c_str(), L"network") == 0 ||
                   _wcsicmp(token.c_str(), L"reseau") == 0 ||
                   _wcsicmp(token.c_str(), L"r\u00e9seau") == 0) {
            bits |= kIconNetwork;
        } else if (_wcsicmp(token.c_str(), L"battery") == 0 ||
                   _wcsicmp(token.c_str(), L"batterie") == 0) {
            bits |= kIconBattery;
        } else {
            ok = false;
        }
        token.clear();
        return ok;
    };
    for (int i = 2; i < argc; ++i) {
        for (const wchar_t* p = argv[i]; *p; ++p) {
            const wchar_t c = *p;
            if (c == L',' || c == L'+' || c == L' ' || c == L'\t') {
                if (!flushToken()) {
                    PrintUsage();
                    return 2;
                }
            } else {
                token += c;
            }
        }
        if (!flushToken()) {
            PrintUsage();
            return 2;
        }
        any = true;
    }
    if (!any) {
        PrintUsage();
        return 2;
    }
    if (!WriteDword(L"HideIcons", bits)) {
        wprintf(T(L"Impossible d'écrire le réglage HideIcons.\n",
                  L"Unable to write the HideIcons setting.\n"));
        return 2;
    }
    wprintf(T(L"OK : icônes système masquées : %s\n",
              L"OK: hidden system icons: %s\n"),
            IconsText(bits).c_str());
    return 0;
}

int CmdAbout() {
    wprintf(
        T(L"TraySlim %s\n"
          L"Masque les icônes système (Volume, Réseau, Batterie) de la zone de "
          L"notification Windows 11.\n"
          L"Licence : GPL-3.0-or-later\n"
          L"Copyright (C) 2026 Jean-Cyril Poiraud <jclgms@gmail.com>\n"
          L"Dépôt : https://github.com/JC-LGMS/TraySlim\n"
          L"Remerciements : m417z (mods Windhawk « Taskbar tray system icon "
          L"tweaks » et « Taskbar Thumbnail Reorder », GPL-3.0), MinHook de "
          L"Tsuda Kageyu (BSD 2-Clause), Pillow.\n",
          L"TraySlim %s\n"
          L"Hides system icons (Volume, Network, Battery) from the Windows 11 "
          L"notification area.\n"
          L"License: GPL-3.0-or-later\n"
          L"Copyright (C) 2026 Jean-Cyril Poiraud <jclgms@gmail.com>\n"
          L"Repository: https://github.com/JC-LGMS/TraySlim\n"
          L"Acknowledgements: m417z (Windhawk mods \"Taskbar tray system icon "
          L"tweaks\" and \"Taskbar Thumbnail Reorder\", GPL-3.0), MinHook by "
          L"Tsuda Kageyu (BSD 2-Clause), Pillow.\n"),
        TRAYSLIM_VERSION_WSTRING);
    return 0;
}

int CmdLogPath() {
    const std::wstring dir = LogDir();
    if (dir.empty()) {
        wprintf(T(L"Impossible de trouver le dossier des journaux.\n",
                  L"Unable to find the logs folder.\n"));
        return 2;
    }
    wprintf(L"%s\n", dir.c_str());
    return 0;
}

int CmdLogOpen() {
    const std::wstring dir = LogDir();
    if (dir.empty()) {
        wprintf(T(L"Impossible de trouver le dossier des journaux.\n",
                  L"Unable to find the logs folder.\n"));
        return 2;
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    const HINSTANCE result =
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        wprintf(T(L"Impossible d'ouvrir l'explorateur.\n",
                  L"Unable to open Explorer.\n"));
        return 2;
    }
    return 0;
}

int CmdLogClear(bool confirmed) {
    if (!confirmed) {
        wprintf(T(L"Pour confirmer la suppression des journaux de "
                  L"TraySlim, utilisez : TraySlim.exe log clear "
                  L"--yes\n",
                  L"To confirm deleting the TraySlim logs, use: "
                  L"TraySlim.exe log clear --yes\n"));
        return 2;
    }
    const std::wstring dir = LogDir();
    if (dir.empty()) {
        wprintf(T(L"Impossible de trouver le dossier des journaux.\n",
                  L"Unable to find the logs folder.\n"));
        return 2;
    }
    const bool failed = !ClearLogFiles(dir);
    if (failed) {
        wprintf(T(L"Impossible de supprimer certains journaux (fichier utilisé ?).\n",
                  L"Unable to delete some logs (file in use?).\n"));
        return 1;
    }
    wprintf(T(L"OK : journaux de diagnostic vidés.\n",
              L"OK: diagnostic logs cleared.\n"));
    return 0;
}

bool SamePath(const std::wstring& a, const std::wstring& b) {
    wchar_t fa[MAX_PATH];
    wchar_t fb[MAX_PATH];
    if (!GetFullPathNameW(a.c_str(), MAX_PATH, fa, nullptr) ||
        !GetFullPathNameW(b.c_str(), MAX_PATH, fb, nullptr)) {
        return _wcsicmp(a.c_str(), b.c_str()) == 0;
    }
    return _wcsicmp(fa, fb) == 0;
}

int CmdInstall() {
    const std::wstring src = ModuleDir();
    const std::wstring dst = InstallDir();
    if (src.empty() || dst.empty()) {
        wprintf(T(L"Impossible de déterminer le dossier d'installation.\n",
                  L"Unable to determine the install folder.\n"));
        return 2;
    }
    const std::wstring parent = dst.substr(0, dst.find_last_of(L'\\'));
    CreateDirectoryW(parent.c_str(), nullptr);
    if (!CreateDirectoryW(dst.c_str(), nullptr) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        wprintf(T(L"Impossible de créer %s.\n", L"Unable to create %s.\n"),
                dst.c_str());
        return 2;
    }
    std::wstring from[kInstalledFileCount];
    std::wstring to[kInstalledFileCount];
    std::wstring tmp[kInstalledFileCount];
    std::wstring bak[kInstalledFileCount];
    bool same[kInstalledFileCount]{};
    bool staged[kInstalledFileCount]{};
    bool backedUp[kInstalledFileCount]{};
    bool replaced[kInstalledFileCount]{};

    auto rollback = [&]() {
        for (int j = kInstalledFileCount - 1; j >= 0; --j) {
            if (staged[j]) {
                DeleteFileW(tmp[j].c_str());
                staged[j] = false;
            }
            if (replaced[j]) {
                DeleteFileW(to[j].c_str());
                replaced[j] = false;
            }
            if (backedUp[j]) {
                MoveFileExW(bak[j].c_str(), to[j].c_str(),
                            MOVEFILE_REPLACE_EXISTING);
                backedUp[j] = false;
            }
        }
    };

    // Vérifie toutes les sources et remplaçabilité des cibles avant toute copie.
    for (int i = 0; i < kInstalledFileCount; ++i) {
        from[i] = src + kInstalledFiles[i];
        to[i] = dst + L"\\" + kInstalledFiles[i];
        same[i] = SamePath(from[i], to[i]);
        if (same[i]) {
            continue;
        }
        if (GetFileAttributesW(from[i].c_str()) == INVALID_FILE_ATTRIBUTES) {
            wprintf(T(L"Fichier manquant : %s\n", L"Missing file: %s\n"),
                    from[i].c_str());
            return 2;
        }
        if (GetFileAttributesW(to[i].c_str()) != INVALID_FILE_ATTRIBUTES) {
            HANDLE h = CreateFileW(to[i].c_str(), GENERIC_WRITE, 0, nullptr,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                   nullptr);
            if (h == INVALID_HANDLE_VALUE) {
                wprintf(T(L"Impossible de remplacer %s (fichier utilisé ou protégé ?).\n",
                          L"Unable to replace %s (file in use or protected?).\n"),
                        to[i].c_str());
                return 2;
            }
            CloseHandle(h);
        }
    }

    // Copies temporaires, puis sauvegarde des cibles et remplacement atomique
    // par fichier avec rollback complet en cas d'échec.
    for (int i = 0; i < kInstalledFileCount; ++i) {
        if (same[i]) {
            continue;
        }
        tmp[i] = to[i] + L".new";
        DeleteFileW(tmp[i].c_str());
        if (!CopyFileW(from[i].c_str(), tmp[i].c_str(), FALSE)) {
            wprintf(T(L"Impossible de copier %s (fichier utilisé ?).\n",
                      L"Unable to copy %s (file in use?).\n"),
                    to[i].c_str());
            rollback();
            return 2;
        }
        staged[i] = true;
    }
    for (int i = 0; i < kInstalledFileCount; ++i) {
        if (!staged[i]) {
            continue;
        }
        if (GetFileAttributesW(to[i].c_str()) != INVALID_FILE_ATTRIBUTES) {
            bak[i] = to[i] + L".bak";
            DeleteFileW(bak[i].c_str());
            if (!MoveFileExW(to[i].c_str(), bak[i].c_str(),
                             MOVEFILE_REPLACE_EXISTING)) {
                wprintf(T(L"Impossible de sauvegarder %s.\n",
                          L"Unable to back up %s.\n"),
                        to[i].c_str());
                rollback();
                return 2;
            }
            backedUp[i] = true;
        }
        if (!MoveFileExW(tmp[i].c_str(), to[i].c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            wprintf(T(L"Impossible de remplacer %s (fichier utilisé ?).\n",
                      L"Unable to replace %s (file in use?).\n"),
                    to[i].c_str());
            rollback();
            return 2;
        }
        staged[i] = false;
        replaced[i] = true;
    }
    if (!WriteRunEntryFor(dst + L"\\TraySlimAgent.exe")) {
        wprintf(T(L"Impossible d'écrire la clé Run.\n",
                  L"Unable to write the Run key.\n"));
        rollback();
        return 2;
    }
    for (int i = 0; i < kInstalledFileCount; ++i) {
        if (backedUp[i]) {
            DeleteFileW(bak[i].c_str());
            backedUp[i] = false;
        }
    }
    if (!CreateStartMenuShortcut(dst + L"\\TraySlimGui.exe", dst)) {
        wprintf(T(L"Avertissement : raccourci du menu Démarrer non créé.\n",
                  L"Warning: Start menu shortcut not created.\n"));
    }
    wprintf(T(L"OK : installé dans %s (démarrage avec Windows activé).\n",
              L"OK: installed in %s (start with Windows enabled).\n"),
            dst.c_str());
    return 0;
}

// Supprime plus tard les fichiers restés verrouillés (interface ou agent
// encore ouverts) : PowerShell détaché sans fenêtre, sans droits administrateur.
std::wstring Base64Wide(const std::wstring& text) {
    static const wchar_t kTable[] =
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const BYTE* data = reinterpret_cast<const BYTE*>(text.data());
    const size_t size = text.size() * sizeof(wchar_t);
    std::wstring out;
    out.reserve(((size + 2) / 3) * 4);
    for (size_t i = 0; i < size; i += 3) {
        unsigned value = static_cast<unsigned>(data[i]) << 16;
        int count = 1;
        if (i + 1 < size) {
            value |= static_cast<unsigned>(data[i + 1]) << 8;
            ++count;
        }
        if (i + 2 < size) {
            value |= static_cast<unsigned>(data[i + 2]);
            ++count;
        }
        out.push_back(kTable[(value >> 18) & 63]);
        out.push_back(kTable[(value >> 12) & 63]);
        out.push_back(count > 1 ? kTable[(value >> 6) & 63] : L'=');
        out.push_back(count > 2 ? kTable[value & 63] : L'=');
    }
    return out;
}

bool ScheduleDeferredRemoval(const std::wstring& dst) {
    const std::wstring encodedPath = Base64Wide(dst);
    std::wstring fileList;
    for (int i = 0; i < kInstalledFileCount; ++i) {
        if (i != 0) {
            fileList += L",";
        }
        fileList += L"'";
        fileList += kInstalledFiles[i];
        fileList += L"'";
    }
    const std::wstring script =
        L"$ErrorActionPreference='SilentlyContinue';"
        L"$d=[Text.Encoding]::Unicode.GetString([Convert]::FromBase64String('" +
        encodedPath + L"'));" + L"$n=@(" + fileList + L");" +
        L"for($i=0;$i -lt 86400;$i++){"
        L"$left=$false;"
        L"foreach($f in $n){"
        L"$p=Join-Path $d $f;"
        L"if(Test-Path -LiteralPath $p){"
        L"Remove-Item -LiteralPath $p -Force -ErrorAction SilentlyContinue;"
        L"if(Test-Path -LiteralPath $p){$left=$true}"
        L"}"
        L"}"
        L"if(-not $left){"
        L"Remove-Item -LiteralPath $d -Force -ErrorAction SilentlyContinue;"
        L"break"
        L"}"
        L"Start-Sleep -Milliseconds 500"
        L"}";
    wchar_t systemDir[MAX_PATH];
    if (!GetSystemDirectoryW(systemDir, MAX_PATH)) {
        return false;
    }
    const std::wstring powershell =
        std::wstring(systemDir) +
        L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    if (GetFileAttributesW(powershell.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    const std::wstring cmd = L"\"" + powershell +
                             L"\" -NoProfile -NonInteractive -WindowStyle Hidden "
                             L"-EncodedCommand " +
                             Base64Wide(script);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmd;
    const BOOL ok = CreateProcessW(powershell.c_str(), mutableCmd.data(), nullptr,
                                   nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                                   nullptr, &si, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return ok == TRUE;
}

int CmdUninstall() {
    const std::wstring dst = InstallDir();
    if (dst.empty()) {
        wprintf(T(L"Impossible de déterminer le dossier d'installation.\n",
                  L"Unable to determine the install folder.\n"));
        return 2;
    }
    WriteDword(L"Enabled", 0);
    DeleteRunEntry();
    bool failed = false;
    for (int i = 0; i < kInstalledFileCount; ++i) {
        const std::wstring path = dst + L"\\" + kInstalledFiles[i];
        if (!DeleteFileW(path.c_str())) {
            const DWORD err = GetLastError();
            if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND) {
                failed = true;
            }
        }
    }
    bool directoryKept = false;
    if (!failed) {
        if (!RemoveDirectoryW(dst.c_str())) {
            const DWORD err = GetLastError();
            directoryKept = err != ERROR_FILE_NOT_FOUND &&
                            err != ERROR_PATH_NOT_FOUND;
        }
    }
    const std::wstring lnk = StartMenuShortcutPath();
    if (!lnk.empty()) {
        DeleteFileW(lnk.c_str());
    }
    if (failed) {
        if (!ScheduleDeferredRemoval(dst)) {
            wprintf(T(L"Avertissement : démarrage auto retiré, mais certains "
                      L"fichiers de %s sont utilisés ; fermez TraySlim puis "
                      L"supprimez ce dossier.\n",
                      L"Warning: autostart removed, but some files in %s are in "
                      L"use; close TraySlim then delete this folder.\n"),
                    dst.c_str());
            return 1;
        }
        wprintf(T(L"OK : désinstallation terminée ; les fichiers encore utilisés de %s seront supprimés à la fermeture de TraySlim.\n",
                  L"OK: uninstall complete; files still in use in %s will be removed when TraySlim closes.\n"),
                dst.c_str());
        return 0;
    }
    if (directoryKept) {
        wprintf(T(L"OK : fichiers de TraySlim supprimés ; le dossier %s est conservé car il contient d'autres fichiers.\n",
                  L"OK: TraySlim files removed; folder %s kept because it contains other files.\n"),
                dst.c_str());
        return 0;
    }
    wprintf(T(L"OK : désinstallation terminée (%s supprimé).\n",
              L"OK: uninstall complete (%s removed).\n"),
            dst.c_str());
    return 0;
}

void PrintUsage() {
    wprintf(T(
        L"Utilisation :\n"
        L"  TraySlim.exe on [--log] [--keep-autostart]\n"
        L"                                            masque les icônes choisies et active le démarrage auto\n"
        L"                                            (--log active les journaux ; --keep-autostart ne modifie pas la clé Run)\n"
        L"  TraySlim.exe off [--keep-autostart] restaure les icônes et retire le démarrage auto\n"
        L"                                            (--keep-autostart conserve la clé Run)\n"
        L"  TraySlim.exe status                 affiche l'état complet\n"
        L"  TraySlim.exe restart-explorer       redémarre l'explorateur Windows (barre des tâches)\n"
        L"  TraySlim.exe autostart on|off       active/retire le démarrage de l'agent avec Windows\n"
        L"  TraySlim.exe log on|off             active/désactive les journaux de diagnostic (à chaud)\n"
        L"  TraySlim.exe log path|open|clear    dossier des journaux, l'ouvrir, le vider (--yes)\n"
        L"  TraySlim.exe theme auto|light|dark  règle le thème de l'interface (alias : clair, sombre)\n"
        L"  TraySlim.exe lang auto|fr|en        règle la langue (alias : francais, english)\n"
        L"  TraySlim.exe icons [all|none|volume,network,battery]\n"
        L"                                            choisit les icônes système à masquer\n"
        L"  TraySlim.exe compact on|off         réduit les boutons d'applications jusqu'aux icônes quand la barre est pleine\n"
        L"  TraySlim.exe reorder on|off         réordonne les miniatures de la barre des tâches par glisser-déposer (Windows 11 24H2+)\n"
        L"  TraySlim.exe about                  informations sur l'application\n"
        L"  TraySlim.exe update-check           vérifie si une nouvelle version est publiée (opt-in)\n"
        L"  TraySlim.exe install|uninstall      installe dans LOCALAPPDATA/Programs (raccourci + clé Run) ou désinstalle\n"
        L"  TraySlim.exe version                affiche la version (alias : --version, -v)\n",
        L"Usage:\n"
        L"  TraySlim.exe on [--log] [--keep-autostart]\n"
        L"                                            hides the chosen icons and enables autostart\n"
        L"                                            (--log enables logs; --keep-autostart leaves the Run value unchanged)\n"
        L"  TraySlim.exe off [--keep-autostart] restores the icons and removes autostart\n"
        L"                                            (--keep-autostart keeps the Run value)\n"
        L"  TraySlim.exe status                 shows full status\n"
        L"  TraySlim.exe restart-explorer       restarts Windows Explorer (taskbar)\n"
        L"  TraySlim.exe autostart on|off       enables/removes starting the agent with Windows\n"
        L"  TraySlim.exe log on|off             enables/disables diagnostic logs (hot)\n"
        L"  TraySlim.exe log path|open|clear    logs folder, open it, clear it (--yes)\n"
        L"  TraySlim.exe theme auto|light|dark  sets the interface theme (aliases: clair, sombre)\n"
        L"  TraySlim.exe lang auto|fr|en        sets the language (aliases: francais, english)\n"
        L"  TraySlim.exe icons [all|none|volume,network,battery]\n"
        L"                                            chooses which system icons to hide\n"
        L"  TraySlim.exe compact on|off         shrinks application buttons down to icons as the taskbar fills\n"
        L"  TraySlim.exe reorder on|off         reorders taskbar thumbnails by drag and drop (Windows 11 24H2+)\n"
        L"  TraySlim.exe about                  application information\n"
        L"  TraySlim.exe update-check           checks for a newer published version (opt-in)\n"
        L"  TraySlim.exe install|uninstall      installs to LOCALAPPDATA/Programs (shortcut + Run value) or uninstalls\n"
        L"  TraySlim.exe version                shows the version (aliases: --version, -v)\n"));
}

int ConMain(int argc, wchar_t** argv) {
    if (argc < 2) {
        PrintUsage();
        return 2;
    }
    std::wstring cmd = argv[1];
    if (cmd == L"on") {
        bool enableLog = false;
        bool keepAutostart = false;
        for (int i = 2; i < argc; ++i) {
            const std::wstring arg = argv[i];
            if (arg == L"--log" && !enableLog) {
                enableLog = true;
            } else if (arg == L"--keep-autostart" && !keepAutostart) {
                keepAutostart = true;
            } else {
                PrintUsage();
                return 2;
            }
        }
        return CmdOn(enableLog, keepAutostart);
    }
    if (cmd == L"off") {
        if (argc == 2) {
            return CmdOff(false);
        }
        if (argc == 3 && std::wstring(argv[2]) == L"--keep-autostart") {
            return CmdOff(true);
        }
        PrintUsage();
        return 2;
    }
    if (cmd == L"restart-explorer" && argc == 2) {
        return CmdRestartExplorer();
    }
    if (cmd == L"status" && argc == 2) {
        return CmdStatus();
    }
    if ((cmd == L"version" || cmd == L"--version" || cmd == L"-v") &&
        argc == 2) {
        return CmdVersion();
    }
    if (cmd == L"icons") {
        return CmdIcons(argc, argv);
    }
    if (cmd == L"about" && argc == 2) {
        return CmdAbout();
    }
    if (cmd == L"update-check" && argc == 2) {
        return CmdUpdateCheck();
    }
    if (cmd == L"install" && argc == 2) {
        return CmdInstall();
    }
    if (cmd == L"uninstall" && argc == 2) {
        return CmdUninstall();
    }
    if (cmd == L"autostart" && argc == 3) {
        std::wstring value = argv[2];
        if (value == L"on") {
            return CmdAutostart(true);
        }
        if (value == L"off") {
            return CmdAutostart(false);
        }
    }
    if (cmd == L"log") {
        if (argc == 3) {
            std::wstring value = argv[2];
            if (value == L"on") {
                return CmdLog(true);
            }
            if (value == L"off") {
                return CmdLog(false);
            }
            if (value == L"path") {
                return CmdLogPath();
            }
            if (value == L"open") {
                return CmdLogOpen();
            }
            if (value == L"clear") {
                return CmdLogClear(false);
            }
        } else if (argc == 4 && std::wstring(argv[2]) == L"clear" &&
                   std::wstring(argv[3]) == L"--yes") {
            return CmdLogClear(true);
        }
    }
    if (cmd == L"theme" && argc == 3) {
        return CmdTheme(argv[2]);
    }
    if (cmd == L"lang" && argc == 3) {
        return CmdLang(argv[2]);
    }
    if (cmd == L"compact" && argc == 3) {
        std::wstring value = argv[2];
        if (value == L"on") {
            return CmdCompact(true);
        }
        if (value == L"off") {
            return CmdCompact(false);
        }
    }
    if (cmd == L"reorder" && argc == 3) {
        std::wstring value = argv[2];
        if (value == L"on") {
            return CmdReorder(true);
        }
        if (value == L"off") {
            return CmdReorder(false);
        }
    }
    PrintUsage();
    return 2;
}

}  // namespace

#ifdef AGENT
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return AgentMain();
}
#else
int wmain(int argc, wchar_t** argv) {
    _setmode(_fileno(stdout), _O_U8TEXT);
    _setmode(_fileno(stderr), _O_U8TEXT);
    return ConMain(argc, argv);
}
#endif
