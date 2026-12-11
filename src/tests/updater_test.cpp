#include "app/updater.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool condition, const char* name) {
    if (condition) {
        std::printf("ok   %s\n", name);
    } else {
        std::printf("FAIL %s\n", name);
        ++g_failures;
    }
}

}  // namespace

int main() {
    using updater::CompareVersions;

    Check(CompareVersions(L"1.1.0", L"1.0.2") > 0, "1.1.0 > 1.0.2");
    Check(CompareVersions(L"1.0.2", L"1.1.0") < 0, "1.0.2 < 1.1.0");
    Check(CompareVersions(L"1.1.0", L"1.1.0") == 0, "1.1.0 == 1.1.0");
    Check(CompareVersions(L"v1.2", L"1.1.9") > 0, "v1.2 > 1.1.9");
    Check(CompareVersions(L"1.10.0", L"1.9.9") > 0, "confronto numerico, non lessicografico");
    Check(CompareVersions(L"1.0.0-beta", L"1.0.0") == 0, "suffisso -beta ignorato");
    Check(CompareVersions(L"2", L"1.9.9") > 0, "versione corta");
    Check(CompareVersions(L"1.1", L"1.1.0") == 0, "zero impliciti");

    Check(!updater::UpdateDirectory().empty(), "cartella degli aggiornamenti");
    Check(updater::UpdateDirectory().find(L"ReCrosshair") != std::wstring::npos,
          "cartella con nome ReCrosshair");

    if (g_failures == 0) {
        std::printf("\nTutti i test dell'updater sono passati.\n");
        return 0;
    }
    std::printf("\n%d test falliti.\n", g_failures);
    return 1;
}
