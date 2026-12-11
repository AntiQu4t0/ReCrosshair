#pragma once

#include <string>

namespace updater {

// Dati della release più recente pubblicata su GitHub.
struct ReleaseInfo {
    bool available = false;   // true se la versione online è newer di quella installata
    std::wstring version;     // "1.1.0" (senza la "v")
    std::wstring name;        // titolo della release
    std::wstring url;         // URL diretto di ReCrosshair.exe
    std::wstring notes;       // note della release
};

struct CheckResult {
    bool ok = false;
    std::wstring error;
    ReleaseInfo info;
};

// Chiede l'ultima release a api.github.com. Bloccante: chiamare da un thread.
CheckResult CheckLatest(const std::wstring& currentVersion);

// Scarica l'exe della release nel percorso indicato. Bloccante.
bool DownloadAsset(const std::wstring& url, const std::wstring& targetPath, std::wstring* error);

// Rinomina l'exe in esecuzione, copia la nuova versione e la avvia.
bool ApplyUpdateAndRestart(const std::wstring& downloadedExe, std::wstring* error);

// Cancella il backup della versione precedente e i download vecchi.
void CleanupPreviousVersion();

// Confronta due versioni "1.2.3": valore <0, 0, >0.
int CompareVersions(const std::wstring& left, const std::wstring& right);

// %LOCALAPPDATA%\ReCrosshair\updates
std::wstring UpdateDirectory();

}  // namespace updater
