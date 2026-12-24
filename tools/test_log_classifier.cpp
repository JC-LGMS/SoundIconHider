// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Auto-test du classement des lignes de journal (français et anglais).
#include "../src/gui/LogClassifier.h"

#include <cstdio>

namespace {

int g_failures = 0;
int g_cases = 0;

void Expect(const wchar_t* line, trayslim::LogSeverity expected, const char* name) {
    ++g_cases;
    const trayslim::LogSeverity got = trayslim::ClassifyLogLine(line);
    if (got != expected) {
        std::printf("FAIL %s\n", name);
        ++g_failures;
    }
}

}  // namespace

int wmain() {
    const trayslim::LogSeverity Error = trayslim::LogSeverity::Error;
    const trayslim::LogSeverity Normal = trayslim::LogSeverity::Normal;
    const trayslim::LogSeverity Warning = trayslim::LogSeverity::Warning;

    // Erreurs françaises (dont la majuscule accentuée « Échec »).
    Expect(L"12:00:00.000 injection pid=123 -> echec (step=2 err=5)", Error,
           "fr injection echec");
    Expect(L"12:00:00.000 MH_CreateHook a échoué: 5", Error,
           "fr MH_CreateHook");
    Expect(L"12:00:00.000 Échec d'écriture registre AppliedPid (err=5)", Error,
           "fr Echec registre accentue");
    Expect(L"12:00:00.000 SystemTray.dll non prise en charge (timestamp 0, taille 0)",
           Error, "fr systemtray non pris en charge");
    Expect(L"12:00:00.000 Prologue inattendu à RVA 3AE28", Error,
           "fr prologue inattendu");
    Expect(L"12:00:00.000 Apply: InnerTextBlock introuvable", Error,
           "fr introuvable");
    Expect(L"12:00:00.000 abandon apres 2 redemarrages : icone non masquee",
           Error, "fr abandon");
    Expect(L"12:00:00.000 Hook du payload non pris en charge pid=1 : abandon sans redemarrage",
           Error, "fr hook non pris en charge");
    Expect(L"12:00:00.000 Payload hook not supported pid=1: giving up without restart",
           Error, "en hook not supported");
    Expect(L"12:00:00.000 restart explorer pid=1 (lateHook=0 noHook=1 timeout=0)",
           Error, "fr/EN restart noHook");
    Expect(L"12:00:00.000 restart explorer pid=1 (lateHook=0 noHook=0 timeout=1)",
           Error, "fr/EN restart timeout");

    // Erreurs anglaises.
    Expect(L"12:00:00.000 injection pid=123 -> failed (step=2 err=5)", Error,
           "en injection failed");
    Expect(L"12:00:00.000 MH_EnableHook failed: 5", Error, "en MH_EnableHook");
    Expect(L"12:00:00.000 Registry write failed AppliedPid (err=5)", Error,
           "en Registry write failed");
    Expect(L"12:00:00.000 SystemTray.dll not supported (timestamp 0, size 0)",
           Error, "en systemtray not supported");
    Expect(L"12:00:00.000 Unexpected prologue at RVA 3AE28", Error,
           "en unexpected prologue");
    Expect(L"12:00:00.000 Apply: InnerTextBlock not found", Error,
           "en not found");
    Expect(L"12:00:00.000 giving up after 2 restarts: icon not hidden", Error,
           "en giving up");

    // Avertissements.
    Expect(L"12:00:00.000 restart explorer pid=1 (lateHook=1 noHook=0 timeout=0)",
           Warning, "restart lateHook");
    Expect(L"12:00:00.000 restart explorer ignore (explorer actif depuis plus de 120 s)",
           Warning, "fr restart ignore");
    Expect(L"12:00:00.000 restart explorer ignored (explorer running for over 120 s)",
           Warning, "en restart ignored");
    Expect(L"12:00:00.000 UpdateWrapGridHiddenItems: WrapGrid non géré", Warning,
           "fr wrapgrid non gere");
    Expect(L"12:00:00.000 UpdateWrapGridHiddenItems: WrapGrid not handled",
           Warning, "en wrapgrid not handled");
    Expect(L"12:00:00.000 StackPanel: enfant non géré Foo", Warning,
           "fr stackpanel");
    Expect(L"12:00:00.000 StackPanel: unsupported child Foo", Warning,
           "en stackpanel");
    Expect(L"12:00:00.000 UpdateWrapGridHiddenItems: pas d'ItemsControl", Warning,
           "fr pas d'itemscontrol");
    Expect(L"12:00:00.000 UpdateWrapGridHiddenItems: no ItemsControl", Warning,
           "en no itemscontrol");

    // Lignes normales.
    Expect(L"12:00:00.000 agent start pid=1", Normal, "agent start");
    Expect(L"12:00:00.000 Enabled -> 1", Normal, "enabled");
    Expect(L"12:00:00.000 Hooks de réordonnancement Taskbar.dll incomplets",
           Error, "fr hooks incomplets");
    Expect(L"12:00:00.000 Taskbar.View.dll reorder hooks incomplete", Error,
           "en hooks incomplete");
    Expect(L"12:00:00.000 Hook IconView::IconView installé (00007FF9)", Normal,
           "hook installed fr");
    Expect(L"12:00:00.000 Hook IconView::IconView installed (00007FF9)", Normal,
           "hook installed en");
    Expect(L"12:00:00.000 Hiding the volume icon", Normal, "hiding icon");
    Expect(L"12:00:00.000 tray pid=1 (last=0) AppliedPid=1", Normal, "tray");

    if (g_failures == 0) {
        std::printf("OK log classifier (%d cas)\n", g_cases);
        return 0;
    }
    std::printf("%d test(s) en echec\n", g_failures);
    return 1;
}
