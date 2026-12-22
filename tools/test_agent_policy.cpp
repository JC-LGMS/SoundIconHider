// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Auto-test hors ligne des décisions de l'agent (injecter, kicker, redémarrer).
#include "../src/injector/AgentPolicy.h"

#include <cstdio>

namespace {

using trayslim::AgentAction;
using trayslim::AgentState;

int g_failures = 0;
int g_cases = 0;

void Expect(const AgentState& state, AgentAction expected, const char* name) {
    ++g_cases;
    if (trayslim::DecideAgentAction(state) != expected) {
        std::printf("FAIL %s\n", name);
        ++g_failures;
    }
}

}  // namespace

int wmain() {
    const AgentAction Wait = AgentAction::Wait;
    const AgentAction Inject = AgentAction::Inject;
    const AgentAction Kick = AgentAction::Kick;
    const AgentAction Restart = AgentAction::RestartCandidate;
    const AgentAction GiveUpRestarts = AgentAction::GiveUpAfterRestarts;
    const AgentAction GiveUpUnsupported = AgentAction::GiveUpUnsupported;

    AgentState s;
    s.pid = 100;

    s.appliedPid = 100;
    Expect(s, Wait, "applied -> wait");

    // Bascule rapide off -> on : payload hooké tôt, AppliedPid remis à 0.
    s = {};
    s.pid = 100;
    s.hookPid = 100;
    s.hookEarly = 1;
    s.elapsedMs = 3600000;
    Expect(s, Kick, "early hook without AppliedPid -> kick");

    s.sinceKickMs = 500;
    Expect(s, Wait, "after kick -> wait for republish");

    s.sinceKickMs = trayslim::kTimeoutMs + 1;
    s.sinceRestartMs = 100000;
    Expect(s, Restart, "kick timed out -> restart candidate");

    s.restarts = 2;
    Expect(s, GiveUpRestarts, "kick timed out after 2 restarts -> give up");

    s.gaveUp = true;
    Expect(s, Wait, "already gave up -> wait");

    // Hook installé mais plus jamais de republication.
    s = {};
    s.pid = 100;
    s.hookPid = 100;
    s.hookEarly = 1;
    s.sinceKickMs = trayslim::kTimeoutMs + 1;
    s.sinceRestartMs = trayslim::kRestartCooldownMs + 1;
    Expect(s, Restart, "early hook stuck -> restart candidate");

    // Signature non prise en charge : abandon immédiat, sans redémarrage.
    s = {};
    s.pid = 100;
    s.unsupportedPid = 100;
    Expect(s, GiveUpUnsupported, "unsupported -> give up");
    s.gaveUp = true;
    Expect(s, Wait, "unsupported already gave up -> wait");
    s.elapsedMs = 999999;
    Expect(s, Wait, "unsupported never restarts");

    // Injection : nouvelle tentative toutes les 1,5 s, 4 essais maximum.
    s = {};
    s.pid = 100;
    s.injectAttempts = 1;
    s.sinceInjectMs = 2000;
    Expect(s, Inject, "retry inject");
    s.injectAttempts = 4;
    s.elapsedMs = 6000;
    Expect(s, Wait, "no hook before 7 s");
    s.elapsedMs = trayslim::kNoHookMs + 1;
    s.sinceRestartMs = 100000;
    Expect(s, Restart, "no hook after 7 s -> restart candidate");

    // Hook tardif (SystemTray déjà chargé).
    s = {};
    s.pid = 100;
    s.hookPid = 100;
    s.hookEarly = 0;
    s.elapsedMs = 400;
    Expect(s, Wait, "late hook before 500 ms");
    s.elapsedMs = 600;
    s.sinceRestartMs = 100000;
    Expect(s, Restart, "late hook -> restart candidate");

    // Délai entre deux redémarrages.
    s = {};
    s.pid = 100;
    s.hookPid = 100;
    s.hookEarly = 0;
    s.elapsedMs = 600;
    s.sinceRestartMs = 1000;
    Expect(s, Wait, "restart cooldown");

    // Première injection saine : hook précoce pas encore appliqué.
    s = {};
    s.pid = 100;
    s.hookPid = 100;
    s.hookEarly = 1;
    s.elapsedMs = 500;
    Expect(s, Kick, "fresh early hook -> kick");

    s.sinceKickMs = 100;
    s.hookPid = 0;
    s.injectAttempts = 0;
    Expect(s, Wait, "no hook before retry delay");

    s = {};
    s.pid = 100;
    s.injectAttempts = 0;
    s.sinceInjectMs = 0;
    Expect(s, Wait, "no inject immediately");

    if (g_failures == 0) {
        std::printf("OK agent policy (%d cas)\n", g_cases);
        return 0;
    }
    std::printf("%d test(s) en echec\n", g_failures);
    return 1;
}
