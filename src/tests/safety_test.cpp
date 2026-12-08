#include "app/injector.h"

#include <cstdio>
#include <string>

namespace {

int g_failures = 0;

void Check(bool condition, const char* label) {
    if (condition) {
        std::printf("ok: %s\n", label);
    } else {
        std::printf("FAIL: %s\n", label);
        ++g_failures;
    }
}

}  // namespace

int main() {
    std::printf("Test ReCrosshair — sicurezza anti-cheat\n");

    Check(mirino::IsProtectedGameName(L"cs2.exe"), "CS2");
    Check(mirino::IsProtectedGameName(L"csgo.exe"), "CS:GO");
    Check(mirino::IsProtectedGameName(L"C:\\Games\\VALORANT-Win64-Shipping.exe"), "Valorant");
    Check(mirino::IsProtectedGameName(L"FortniteClient-Win64-Shipping.exe"), "Fortnite");
    Check(mirino::IsProtectedGameName(L"r5apex.exe"), "Apex Legends");
    Check(mirino::IsProtectedGameName(L"League of Legends.exe"), "League of Legends");
    Check(mirino::IsProtectedGameName(L"notepad.exe") == false, "Notepad non è protetto");
    Check(mirino::IsProtectedGameName(L"mycs2.exe") == false, "Nome simile non è protetto");
    Check(mirino::IsProtectedGameName(L"cs2mod.exe") == false, "Mod non è protetta");

    std::wstring antiCheat;
    const bool running = mirino::FindRunningAntiCheat(&antiCheat);
    std::printf("Anti-cheat in esecuzione: %ls\n",
                running ? antiCheat.c_str() : L"nessuno");

    if (g_failures == 0) {
        std::printf("PASS\n");
        return 0;
    }
    std::printf("FAIL: %d controlli\n", g_failures);
    return 1;
}
