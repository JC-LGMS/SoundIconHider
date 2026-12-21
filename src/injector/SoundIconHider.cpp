// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// SoundIconHider.cpp — CLI + agent qui injectent SoundIconHiderPayload.dll
// dans explorer.exe (processus de la barre des tâches).
//
//   SoundIconHider.exe on [--log]              masque l'icône Volume (installe le démarrage auto)
//   SoundIconHider.exe off                     restaure l'icône et retire le démarrage auto
//   SoundIconHider.exe status                  affiche l'état
//   SoundIconHider.exe autostart on|off        pilote le démarrage de l'agent avec Windows
//   SoundIconHider.exe log on|off              active/désactive les journaux de diagnostic
//   SoundIconHider.exe theme auto|light|dark   règle le thème de l'interface
//   SoundIconHider.exe lang auto|fr|en         règle la langue (FR/EN)
//   SoundIconHider.exe version                 affiche la version (alias --version, -v)
//   SoundIconHiderAgent.exe                    agent résident (démarrage auto / lancé par on)
//
// Tout se fait en tant qu'utilisateur normal (HKCU + processus du même
// utilisateur) : aucune élévation n'est nécessaire.

#include <windows.h>
#include <tlhelp32.h>
#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <cstdarg>
#include <cwchar>
#include <string>

#include "../common/Lang.h"
#include "../common/Version.h"

#ifdef AGENT
#define ENTRY_NAME AgentMain
#else
#define ENTRY_NAME ConMain
#endif

namespace {

using sih::kRegSubKey;
constexpr wchar_t kRunKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"SoundIconHider";
constexpr wchar_t kMutexName[] = L"Local\\SoundIconHiderAgent";
constexpr ULONGLONG kMaxLogFileBytes = 2ULL << 20;

const wchar_t* T(const wchar_t* fr, const wchar_t* en) {
    return sih::Tr(sih::ResolveLang(), fr, en);
}

// ---------------------------------------------------------------------------
// Utilitaires
// ---------------------------------------------------------------------------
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

std::wstring PayloadPath() {
    return ModuleDir() + L"SoundIconHiderPayload.dll";
}

std::wstring AgentPath() {
    return ModuleDir() + L"SoundIconHiderAgent.exe";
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

DWORD FindTrayPid() {
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!tray) {
        return 0;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(tray, &pid);
    return pid;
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
            if (_wcsicmp(entry.szModule, L"SoundIconHiderPayload.dll") == 0) {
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
    std::wstring dir = std::wstring(base) + L"\\SoundIconHider";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring file = dir + L"\\agent.log";
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &attr)) {
        const ULONGLONG fileSize =
            (static_cast<ULONGLONG>(attr.nFileSizeHigh) << 32) |
            attr.nFileSizeLow;
        if (fileSize > kMaxLogFileBytes) {
            std::wstring oldFile = file + L".old";
            MoveFileExW(file.c_str(), oldFile.c_str(),
                        MOVEFILE_REPLACE_EXISTING);
        }
    }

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
// Agent résident : injecte le payload dans chaque nouveau explorer et
// vérifie que l'icône a bien été masquée (sinon redémarre explorer pour
// injecter avant la création des icônes).
// ---------------------------------------------------------------------------
int AgentMain() {
    HANDLE mutex = CreateMutexW(nullptr, FALSE, kMutexName);
    if (!mutex) {
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    AgentLog(L"agent start pid=%lu", GetCurrentProcessId());
    const std::wstring dll = PayloadPath();
    DWORD lastPid = 0;
    ULONGLONG injectTime = 0;
    ULONGLONG lastInjectAttempt = 0;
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
            gaveUp = false;
            // Payload déjà actif et icône déjà masquée (ex. on relancé alors
            // que le payload tourne encore dans explorer) : on lui demande
            // juste de republier son état, sans toucher aux valeurs partagées.
            if (ReadDword(L"AppliedPid") != pid) {
                if (IsPayloadLoaded(pid)) {
                    AgentLog(T(L"payload deja charge pid=%lu, kick",
                               L"payload already loaded pid=%lu, kick"),
                             pid);
                    WriteDword(L"Kick", GetTickCount());
                } else {
                    WriteDword(L"AppliedPid", 0);
                    WriteDword(L"HookPid", 0);
                    WriteDword(L"HookEarly", 0);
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
            Sleep(500);
            continue;
        }

        ULONGLONG elapsed = NowMs() - injectTime;
        DWORD hookPid = ReadDword(L"HookPid");
        DWORD hookEarly = ReadDword(L"HookEarly");

        // SystemTray.dll met ~2 s à se charger après le lancement d'explorer :
        // ne pas conclure trop tôt à un échec d'injection.
        if (hookPid != pid && injectAttempts < 4 &&
            NowMs() - lastInjectAttempt > 1500) {
            InjectDll(pid, dll);
            lastInjectAttempt = NowMs();
            injectAttempts++;
            continue;
        }

        // Hook posé alors que SystemTray.dll était déjà chargé : les icônes
        // existantes ne passeront pas par le constructeur hooké.
        bool lateHook = hookPid == pid && hookEarly == 0 && elapsed > 500;
        bool noHook = hookPid != pid && elapsed > 7000;
        bool timeout = elapsed > 15000;
        bool shouldRestart = lateHook || noHook || timeout;

        if (shouldRestart && restarts < 2 && NowMs() - lastRestart > 8000) {
            const ProcessAge age = ProcessAgeOf(pid, 120000);
            if (age == ProcessAge::Recent) {
                restarts++;
                lastRestart = NowMs();
                AgentLog(L"restart explorer pid=%lu (lateHook=%d noHook=%d timeout=%d elapsed=%llu hookPid=%lu hookEarly=%lu)",
                         pid, lateHook ? 1 : 0, noHook ? 1 : 0, timeout ? 1 : 0,
                         elapsed, hookPid, hookEarly);
                RestartShell();
                lastPid = 0;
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
            }
        } else if (shouldRestart && restarts >= 2 && !gaveUp) {
            gaveUp = true;
            AgentLog(T(L"abandon apres 2 redemarrages : icone non masquee (hookPid=%lu hookEarly=%lu)",
                       L"giving up after 2 restarts: icon not hidden (hookPid=%lu hookEarly=%lu)"),
                     hookPid, hookEarly);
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

bool WriteRunEntry() {
    const std::wstring cmd = L"\"" + AgentPath() + L"\"";
    const DWORD bytes =
        static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ,
                           cmd.c_str(), bytes) == ERROR_SUCCESS;
}

bool DeleteRunEntry() {
    LONG res = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
    return res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND;
}

bool HasRunEntry() {
    DWORD type = 0;
    DWORD size = 0;
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                        &type, nullptr, &size) == ERROR_SUCCESS;
}

int CmdOn(bool enableLog) {
    if (GetFileAttributesW(PayloadPath().c_str()) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(AgentPath().c_str()) == INVALID_FILE_ATTRIBUTES) {
        wprintf(T(L"Fichiers manquants dans %s (Payload.dll / Agent.exe).\n",
                  L"Missing files in %s (Payload.dll / Agent.exe).\n"),
                ModuleDir().c_str());
        return 2;
    }

    const DWORD previousEnabled = ReadDword(L"Enabled", 0);
    const DWORD previousLog = ReadDword(L"Log", 0);
    const bool hadRunEntry = HasRunEntry();
    if (!WriteDword(L"Enabled", 1)) {
        wprintf(T(L"Impossible d'écrire le réglage Enabled.\n",
                  L"Unable to write the Enabled setting.\n"));
        return 2;
    }
    if (enableLog) {
        WriteDword(L"Log", 1);
    }
    if (!WriteRunEntry()) {
        wprintf(T(L"Impossible d'écrire la clé Run.\n",
                  L"Unable to write the Run key.\n"));
        WriteDword(L"Enabled", previousEnabled);
        if (enableLog) {
            WriteDword(L"Log", previousLog);
        }
        return 2;
    }
    if (!LaunchAgent()) {
        wprintf(T(L"Impossible de lancer l'agent.\n",
                  L"Unable to start the agent.\n"));
        WriteDword(L"Enabled", previousEnabled);
        if (enableLog) {
            WriteDword(L"Log", previousLog);
        }
        if (!hadRunEntry) {
            DeleteRunEntry();
        }
        return 2;
    }

    for (int i = 0; i < 250; i++) {
        Sleep(100);
        DWORD pid = FindTrayPid();
        if (pid && ReadDword(L"AppliedPid") == pid) {
            wprintf(T(L"OK : icône Volume masquée (explorer pid %lu).\n",
                      L"OK: Volume icon hidden (explorer pid %lu).\n"),
                    pid);
            return 0;
        }
    }
    wprintf(T(L"Échec : l'icône Volume n'a pas été masquée dans le délai imparti.\n",
              L"Failed: the Volume icon was not hidden in time.\n"));
    return 1;
}

int CmdOff() {
    WriteDword(L"Enabled", 0);
    DeleteRunEntry();

    DWORD tray = FindTrayPid();
    for (int i = 0; i < 50; i++) {
        Sleep(100);
        DWORD applied = ReadDword(L"AppliedPid");
        if (applied == 0 || applied != tray || !ProcessAlive(applied)) {
            wprintf(T(L"OK : icône Volume restaurée, démarrage auto retiré.\n",
                      L"OK: Volume icon restored, autostart removed.\n"));
            return 0;
        }
    }
    wprintf(T(L"Avertissement : la restauration n'a pas été confirmée "
              L"(redémarrez explorer ou la session).\n",
              L"Warning: restoration was not confirmed "
              L"(restart explorer or sign out).\n"));
    return 1;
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
    wprintf(T(L"Icône masquée  : %s\n", L"Icon hidden    : %s\n"),
            pid && applied == pid ? T(L"oui", L"yes") : T(L"non", L"no"));
    wprintf(T(L"Démarrage auto : %s\n", L"Autostart      : %s\n"),
            HasRunEntry() ? T(L"activé (on)", L"enabled (on)")
                          : T(L"désactivé (off)", L"disabled (off)"));
    wprintf(T(L"Journaux       : %s\n", L"Logs           : %s\n"),
            ReadDword(L"Log") ? T(L"activés (Log=1)", L"enabled (Log=1)")
                              : T(L"désactivés (Log=0)", L"disabled (Log=0)"));
    const DWORD theme = ReadDword(L"GuiTheme", 0);
    const wchar_t* themeText =
        theme == 1   ? T(L"clair (choix manuel)", L"light (manual)")
        : theme == 2 ? T(L"sombre (choix manuel)", L"dark (manual)")
                     : T(L"auto (suit Windows)", L"auto (follows Windows)");
    wprintf(T(L"Thème          : %s\n", L"Theme          : %s\n"), themeText);
    const DWORD langSetting = sih::ReadLangValue();
    const wchar_t* langText =
        langSetting == 1 ? T(L"français (choix manuel)", L"French (manual)")
        : langSetting == 2 ? T(L"anglais (choix manuel)", L"English (manual)")
                           : T(L"auto (suit Windows)", L"auto (follows Windows)");
    wprintf(T(L"Langue         : %s\n", L"Language       : %s\n"), langText);
    wprintf(T(L"Version        : %s\n", L"Version        : %s\n"),
            SIH_VERSION_WSTRING);
    return 0;
}

int CmdVersion() {
    wprintf(L"SoundIconHider %s\n", SIH_VERSION_WSTRING);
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

void PrintUsage() {
    wprintf(T(
        L"Utilisation :\n"
        L"  SoundIconHider.exe on [--log]             masque l'icône Volume et active le démarrage auto\n"
        L"                                            (--log active en plus les journaux de diagnostic)\n"
        L"  SoundIconHider.exe off                    restaure l'icône et retire le démarrage auto\n"
        L"  SoundIconHider.exe status                 affiche l'état complet\n"
        L"  SoundIconHider.exe autostart on|off       active/retire le démarrage de l'agent avec Windows\n"
        L"  SoundIconHider.exe log on|off             active/désactive les journaux de diagnostic (à chaud)\n"
        L"  SoundIconHider.exe theme auto|light|dark  règle le thème de l'interface (alias : clair, sombre)\n"
        L"  SoundIconHider.exe lang auto|fr|en        règle la langue (alias : francais, english)\n"
        L"  SoundIconHider.exe version                affiche la version (alias : --version, -v)\n",
        L"Usage:\n"
        L"  SoundIconHider.exe on [--log]             hides the Volume icon and enables autostart\n"
        L"                                            (--log also enables diagnostic logs)\n"
        L"  SoundIconHider.exe off                    restores the icon and removes autostart\n"
        L"  SoundIconHider.exe status                 shows full status\n"
        L"  SoundIconHider.exe autostart on|off       enables/removes starting the agent with Windows\n"
        L"  SoundIconHider.exe log on|off             enables/disables diagnostic logs (hot)\n"
        L"  SoundIconHider.exe theme auto|light|dark  sets the interface theme (aliases: clair, sombre)\n"
        L"  SoundIconHider.exe lang auto|fr|en        sets the language (aliases: francais, english)\n"
        L"  SoundIconHider.exe version                shows the version (aliases: --version, -v)\n"));
}

int ConMain(int argc, wchar_t** argv) {
    if (argc < 2) {
        PrintUsage();
        return 2;
    }
    std::wstring cmd = argv[1];
    if (cmd == L"on") {
        if (argc == 2) {
            return CmdOn(false);
        }
        if (argc == 3 && std::wstring(argv[2]) == L"--log") {
            return CmdOn(true);
        }
        PrintUsage();
        return 2;
    }
    if (cmd == L"off" && argc == 2) {
        return CmdOff();
    }
    if (cmd == L"status" && argc == 2) {
        return CmdStatus();
    }
    if ((cmd == L"version" || cmd == L"--version" || cmd == L"-v") &&
        argc == 2) {
        return CmdVersion();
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
    if (cmd == L"log" && argc == 3) {
        std::wstring value = argv[2];
        if (value == L"on") {
            return CmdLog(true);
        }
        if (value == L"off") {
            return CmdLog(false);
        }
    }
    if (cmd == L"theme" && argc == 3) {
        return CmdTheme(argv[2]);
    }
    if (cmd == L"lang" && argc == 3) {
        return CmdLang(argv[2]);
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
