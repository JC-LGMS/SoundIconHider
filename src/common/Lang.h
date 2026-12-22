// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Lang.h — réglage de langue partagé CLI / agent / payload / GUI.
// HKCU\Software\TraySlim\Lang : 0 = auto (Windows), 1 = français, 2 = anglais.
#pragma once

#include <windows.h>

#include <string>

namespace trayslim {

constexpr wchar_t kRegSubKey[] = L"Software\\TraySlim";

enum class Lang { Fr, En };

// Migre une seule fois les réglages de l'ancien nom (SoundIconHider) vers
// TraySlim : valeurs HKCU, ancienne valeur Run, dossier de journaux et
// raccourci du menu Démarrer.
inline void MigrateLegacySettings() {
    constexpr wchar_t kLegacyRegSubKey[] = L"Software\\SoundIconHider";
    HKEY legacy = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kLegacyRegSubKey, 0, KEY_READ,
                      &legacy) == ERROR_SUCCESS) {
        HKEY key = nullptr;
        bool migrated = false;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegSubKey, 0, nullptr, 0,
                            KEY_READ | KEY_WRITE, nullptr, &key, nullptr) ==
            ERROR_SUCCESS) {
            DWORD values = 0;
            RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr,
                             nullptr, &values, nullptr, nullptr, nullptr,
                             nullptr);
            if (values == 0) {
                wchar_t name[256];
                BYTE data[8192];
                for (DWORD i = 0;; ++i) {
                    DWORD nameLen = 256;
                    DWORD dataSize = sizeof(data);
                    DWORD type = 0;
                    const LONG r = RegEnumValueW(legacy, i, name, &nameLen,
                                                 nullptr, &type, data,
                                                 &dataSize);
                    if (r == ERROR_NO_MORE_ITEMS) {
                        break;
                    }
                    if (r == ERROR_SUCCESS) {
                        RegSetValueExW(key, name, 0, type, data, dataSize);
                    }
                }
                migrated = true;
            }
            RegCloseKey(key);
        }
        RegCloseKey(legacy);
        if (migrated) {
            RegDeleteTreeW(HKEY_CURRENT_USER, kLegacyRegSubKey);
        }
    }
    RegDeleteKeyValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        L"SoundIconHider");

    wchar_t localAppData[MAX_PATH];
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH)) {
        const std::wstring oldDir =
            std::wstring(localAppData) + L"\\SoundIconHider";
        const std::wstring newDir = std::wstring(localAppData) + L"\\TraySlim";
        if (GetFileAttributesW(oldDir.c_str()) != INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW(newDir.c_str()) == INVALID_FILE_ATTRIBUTES) {
            MoveFileW(oldDir.c_str(), newDir.c_str());
        }
    }
    wchar_t appData[MAX_PATH];
    if (GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH)) {
        const std::wstring oldShortcut =
            std::wstring(appData) +
            L"\\Microsoft\\Windows\\Start Menu\\Programs\\SoundIconHider.lnk";
        DeleteFileW(oldShortcut.c_str());
    }
}

inline DWORD ReadLangValue() {
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRegSubKey, L"Lang",
                     RRF_RT_REG_DWORD, &type, &value, &size) != ERROR_SUCCESS ||
        value > 2) {
        return 0;
    }
    return value;
}

inline Lang SystemLang() {
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? Lang::Fr
                                                                    : Lang::En;
}

inline Lang ResolveLang() {
    const DWORD value = ReadLangValue();
    if (value == 1) {
        return Lang::Fr;
    }
    if (value == 2) {
        return Lang::En;
    }
    return SystemLang();
}

inline const wchar_t* Tr(Lang lang, const wchar_t* fr, const wchar_t* en) {
    return lang == Lang::En ? en : fr;
}

}  // namespace trayslim
