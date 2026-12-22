// SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
// Auto-test hors reseau du module UpdateCheck (comparaison de versions et
// extraction du tag d'une reponse JSON GitHub Releases).
#include <cstdio>
#include <string>

#include "../src/common/UpdateCheck.h"

namespace {

int g_failures = 0;

void Check(bool ok, const char* label) {
    wprintf(L"  [%s] %hs\n", ok ? L"OK" : L"ECHEC", label);
    if (!ok) {
        g_failures++;
    }
}

}  // namespace

int wmain() {
    Check(IsNewerVersion(L"1.0.10", L"1.0.9"), "1.0.10 > 1.0.9");
    Check(IsNewerVersion(L"1.1.0", L"1.0.9"), "1.1.0 > 1.0.9");
    Check(!IsNewerVersion(L"1.0.9", L"1.0.9"), "1.0.9 == 1.0.9");
    Check(!IsNewerVersion(L"1.0.2", L"1.0.3"), "1.0.2 < 1.0.3");
    Check(IsNewerVersion(L"1.0.0", L"1.0.0-dev"), "version dev ignoree");
    Check(!IsNewerVersion(L"1.0.0-dev", L"1.0.0"), "version dev jamais plus recente");

    std::wstring tag;
    Check(ExtractReleaseTag("{\"tag_name\":\"v1.2.3\"}", tag) && tag == L"1.2.3",
          "tag avec prefixe v");
    Check(!ExtractReleaseTag("{\"body\":\"test\"}", tag), "tag_name absent");
    Check(!ExtractReleaseTag("{\"tag_name\":\"v1.2.x\"}", tag), "tag invalide");
    Check(!ExtractReleaseTag("{\"tag_name\":\"v\"}", tag), "tag vide");

    if (g_failures == 0) {
        wprintf(L"test_update_check OK\n");
        return 0;
    }
    wprintf(L"test_update_check en echec : %d\n", g_failures);
    return 1;
}
