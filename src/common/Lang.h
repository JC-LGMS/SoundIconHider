// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Lang.h — réglage de langue partagé CLI / agent / payload / GUI.
// HKCU\Software\SoundIconHider\Lang : 0 = auto (Windows), 1 = français, 2 = anglais.
#pragma once

#include <windows.h>

namespace sih {

constexpr wchar_t kLangRegSubKey[] = L"Software\\SoundIconHider";

enum class Lang { Fr, En };

inline DWORD ReadLangValue() {
    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kLangRegSubKey, L"Lang",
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

}  // namespace sih
