// Loader di compatibilita': gli updater delle versioni 1.1.x rifiutano i file oltre 8 MB.
// Questo exe e' piccolo: scarica l'app completa (ReCrosshair-win64.exe) e la installa.

#include "app/updater.h"

#include <windows.h>

#include <string>

namespace {

constexpr wchar_t kFullAppUrl[] =
    L"https://github.com/AntiQu4t0/ReCrosshair/releases/latest/download/ReCrosshair-win64.exe";

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const std::wstring downloaded = updater::UpdateDirectory() + L"\\ReCrosshair-win64.exe";
    std::wstring error;
    if (updater::DownloadAsset(kFullAppUrl, downloaded, &error) &&
        updater::ApplyUpdateAndRestart(downloaded, &error)) {
        return 0;
    }

    std::wstring message = L"ReCrosshair could not install the new version.\n\n";
    message += error;
    message += L"\n\nDownload it from https://github.com/AntiQu4t0/ReCrosshair/releases/latest";
    MessageBoxW(nullptr, message.c_str(), L"ReCrosshair - update", MB_OK | MB_ICONWARNING);
    return 1;
}
