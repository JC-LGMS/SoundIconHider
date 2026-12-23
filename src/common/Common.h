// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Common.h — constantes, chemins et utilitaires partagés CLI / agent / GUI / payload.
#pragma once

#include <windows.h>

#include <string>

#include "Lang.h"

namespace trayslim {

constexpr wchar_t kRunKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"TraySlim";
constexpr wchar_t kMutexName[] = L"Local\\TraySlimAgent";
constexpr DWORD kIconVolume = 1;
constexpr DWORD kIconNetwork = 2;
constexpr DWORD kIconBattery = 4;
constexpr DWORD kIconsDefault = kIconVolume;
constexpr ULONGLONG kMaxLogFileBytes = 2ULL << 20;
constexpr const wchar_t* kLogFileNames[] = {L"agent.log", L"payload.log",
                                             L"agent.log.old",
                                             L"payload.log.old"};

// Réordonnancement des miniatures : voie XAML Windows 11 24H2+ uniquement.
inline bool IsWindows11_24H2OrGreater() {
    using RtlGetVersion_t = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    static const bool supported = []() {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        auto rtlGetVersion =
            ntdll ? reinterpret_cast<RtlGetVersion_t>(
                        GetProcAddress(ntdll, "RtlGetVersion"))
                  : nullptr;
        RTL_OSVERSIONINFOW info{};
        info.dwOSVersionInfoSize = sizeof(info);
        return rtlGetVersion && rtlGetVersion(&info) == 0 &&
               info.dwMajorVersion == 10 && info.dwBuildNumber >= 26100;
    }();
    return supported;
}

enum class ThumbnailReorderStatus {
    Supported,
    UnsupportedOs,
    UnsupportedSignatures,
};

inline DWORD ReadDword(const wchar_t* name, DWORD defaultValue = 0) {
    DWORD value = defaultValue;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, name, RRF_RT_REG_DWORD,
                     &type, &value, &size) != ERROR_SUCCESS) {
        return defaultValue;
    }
    return value;
}

inline bool WriteDword(const wchar_t* name, DWORD value) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRegSubKey, name, REG_DWORD,
                           &value, sizeof(value)) == ERROR_SUCCESS;
}

// Valeur registre ThumbnailReorderSupport = 2 : hooks introuvables dans cette
// version de Windows (écrite par le payload).
inline ThumbnailReorderStatus QueryThumbnailReorderStatus() {
    if (!IsWindows11_24H2OrGreater()) {
        return ThumbnailReorderStatus::UnsupportedOs;
    }
    if (ReadDword(L"ThumbnailReorderSupport", 0) == 2) {
        return ThumbnailReorderStatus::UnsupportedSignatures;
    }
    return ThumbnailReorderStatus::Supported;
}

inline std::wstring EnvPath(const wchar_t* variable, const wchar_t* suffix) {
    wchar_t base[MAX_PATH];
    if (!GetEnvironmentVariableW(variable, base, MAX_PATH)) {
        return L"";
    }
    return std::wstring(base) + suffix;
}

inline std::wstring ModuleDir() {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        return L"";
    }
    std::wstring s(path, n);
    size_t slash = s.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : s.substr(0, slash + 1);
}

inline std::wstring ModulePath(const wchar_t* name) {
    return ModuleDir() + name;
}

inline std::wstring AgentPath() { return ModulePath(L"TraySlimAgent.exe"); }
inline std::wstring PayloadPath() { return ModulePath(L"TraySlimPayload.dll"); }
inline std::wstring LogDir() { return EnvPath(L"LOCALAPPDATA", L"\\TraySlim"); }
inline std::wstring InstallDir() {
    return EnvPath(L"LOCALAPPDATA", L"\\Programs\\TraySlim");
}
inline std::wstring StartMenuShortcutPath() {
    return EnvPath(L"APPDATA",
                   L"\\Microsoft\\Windows\\Start Menu\\Programs\\TraySlim.lnk");
}

inline DWORD FindTrayPid() {
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!tray) {
        return 0;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(tray, &pid);
    return pid;
}

inline void RotateLogIfTooBig(const std::wstring& file) {
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &attr)) {
        const ULONGLONG fileSize =
            (static_cast<ULONGLONG>(attr.nFileSizeHigh) << 32) |
            attr.nFileSizeLow;
        if (fileSize > kMaxLogFileBytes) {
            MoveFileExW(file.c_str(), (file + L".old").c_str(),
                        MOVEFILE_REPLACE_EXISTING);
        }
    }
}

// Supprime les journaux connus du dossier donné ; réessaie un peu si un
// fichier est encore ouvert par l'agent ou le payload.
inline bool ClearLogFiles(const std::wstring& dir) {
    if (dir.empty()) {
        return false;
    }
    bool failed = false;
    for (const wchar_t* name : kLogFileNames) {
        const std::wstring path = dir + L"\\" + name;
        bool deleted = false;
        for (int attempt = 0; attempt < 10; ++attempt) {
            if (DeleteFileW(path.c_str())) {
                deleted = true;
                break;
            }
            const DWORD err = GetLastError();
            if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
                deleted = true;
                break;
            }
            Sleep(30);
        }
        if (!deleted) {
            failed = true;
        }
    }
    return !failed;
}

inline std::wstring FormatIconList(DWORD bits, Lang lang, bool capitalize) {
    std::wstring text;
    auto add = [&](const wchar_t* fr, const wchar_t* en) {
        if (!text.empty()) {
            text += L", ";
        }
        text += Tr(lang, fr, en);
    };
    if (bits & kIconVolume) {
        add(L"volume", L"volume");
    }
    if (bits & kIconNetwork) {
        add(L"réseau", L"network");
    }
    if (bits & kIconBattery) {
        add(L"batterie", L"battery");
    }
    if (text.empty()) {
        if (capitalize) {
            return std::wstring(Tr(lang, L"Aucune icône", L"No icons"));
        }
        return std::wstring(Tr(lang, L"aucune", L"none"));
    }
    if (capitalize && !text.empty()) {
        CharUpperBuffW(text.data(), 1);
    }
    return text;
}

}  // namespace trayslim
