#pragma once

#include <windows.h>
#include <string>

namespace mirino {

// Inietta la DLL nel processo indicato tramite CreateRemoteThread + LoadLibraryW.
bool InjectDllIntoProcess(HANDLE process, const std::wstring& dllPath, std::wstring* error);

// Avvia l'eseguibile sospeso, inietta la DLL e poi lo fa partire.
bool LaunchAndInject(const std::wstring& exePath, const std::wstring& dllPath, DWORD* processId,
                     std::wstring* error);

// Sicurezza anti-cheat: elenchi best-effort, non esaustivi.
// Cerca un processo anti-cheat noto tra quelli in esecuzione.
bool FindRunningAntiCheat(std::wstring* name);
// True per i giochi protetti più comuni; accetta anche un percorso completo.
bool IsProtectedGameName(const std::wstring& processName);

}  // namespace mirino
