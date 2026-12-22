// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// AgentPolicy.h — décision pure de l'agent (sans effet de bord), testable hors ligne.
#pragma once

#include <windows.h>

namespace trayslim {

enum class AgentAction {
    Wait,
    Inject,
    Kick,
    RestartCandidate,
    GiveUpAfterRestarts,
    GiveUpUnsupported,
};

struct AgentState {
    DWORD pid = 0;
    DWORD appliedPid = 0;
    DWORD hookPid = 0;
    DWORD hookEarly = 0;
    DWORD unsupportedPid = 0;
    ULONGLONG elapsedMs = 0;
    ULONGLONG sinceInjectMs = 0;
    ULONGLONG sinceRestartMs = 0;
    ULONGLONG sinceKickMs = 0;  // 0 = aucun Kick demandé depuis ce pid
    int injectAttempts = 0;
    int restarts = 0;
    bool gaveUp = false;
};

constexpr ULONGLONG kInjectRetryMs = 1500;
constexpr ULONGLONG kNoHookMs = 7000;
constexpr ULONGLONG kTimeoutMs = 15000;
constexpr ULONGLONG kRestartCooldownMs = 8000;

// Décide quoi faire quand le pid de la barre des tâches n'a pas changé.
inline AgentAction DecideAgentAction(const AgentState& s) {
    if (s.appliedPid == s.pid) {
        return AgentAction::Wait;
    }
    if (s.unsupportedPid == s.pid) {
        return s.gaveUp ? AgentAction::Wait : AgentAction::GiveUpUnsupported;
    }
    if (s.hookPid != s.pid && s.injectAttempts < 4 &&
        s.sinceInjectMs > kInjectRetryMs) {
        return AgentAction::Inject;
    }
    const bool earlyHooked = s.hookPid == s.pid && s.hookEarly != 0;
    if (earlyHooked) {
        // Payload déjà hooké (ex. off puis on rapide) : lui demander de
        // republier AppliedPid au lieu de conclure à un échec.
        if (s.sinceKickMs == 0) {
            return AgentAction::Kick;
        }
        if (s.sinceKickMs < kTimeoutMs) {
            return AgentAction::Wait;
        }
    }
    const bool lateHook =
        s.hookPid == s.pid && s.hookEarly == 0 && s.elapsedMs > 500;
    const bool noHook = s.hookPid != s.pid && s.elapsedMs > kNoHookMs;
    const bool timeout = earlyHooked ? (s.sinceKickMs >= kTimeoutMs)
                                     : (s.elapsedMs > kTimeoutMs);
    if (!(lateHook || noHook || timeout)) {
        return AgentAction::Wait;
    }
    if (s.restarts < 2 && s.sinceRestartMs > kRestartCooldownMs) {
        return AgentAction::RestartCandidate;
    }
    if (s.restarts >= 2 && !s.gaveUp) {
        return AgentAction::GiveUpAfterRestarts;
    }
    return AgentAction::Wait;
}

}  // namespace trayslim
