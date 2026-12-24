// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Classement des lignes de journal (erreur / avertissement / normal), FR et EN.
#pragma once

#include <windows.h>

#include <string>

namespace trayslim {

enum class LogSeverity { Normal, Warning, Error };

inline LogSeverity ClassifyLogLine(const std::wstring& line) {
    std::wstring lower = line;
    if (!lower.empty()) {
        CharLowerW(lower.data());
    }
    auto has = [&lower](const wchar_t* needle) {
        return lower.find(needle) != std::wstring::npos;
    };
    // Échecs d'injection / de hook, versions non prises en charge, éléments
    // XAML introuvables : erreur (rouge). Redémarrages d'explorer et replis de
    // mise en page : avertissement (orange), sauf noHook/timeout = échec.
    if (has(L"restart explorer")) {
        return (has(L"nohook=1") || has(L"timeout=1")) ? LogSeverity::Error
                                                       : LogSeverity::Warning;
    }
    if (has(L"echec") || has(L"\u00e9chec") || has(L"\u00e9chou") ||
        has(L"failed") || has(L"failure") || has(L"non prise en charge") ||
        has(L"not supported") || has(L"prologue inattendu") ||
        has(L"unexpected prologue") || has(L"introuvable") ||
        has(L"not found") || has(L"abandon") || has(L"giving up") ||
        has(L"incomplet") || has(L"incomplete") ||
        has(L"non pris en charge")) {
        return LogSeverity::Error;
    }
    if (has(L"non g\u00e9r\u00e9") || has(L"not handled") ||
        has(L"unsupported child") || has(L"pas d'itemscontrol") ||
        has(L"no itemscontrol")) {
        return LogSeverity::Warning;
    }
    return LogSeverity::Normal;
}

}  // namespace trayslim
