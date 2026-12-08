#include "common/config.h"
#include "app/injector.h"

#include <cstdio>
#include <cwchar>
#include <tlhelp32.h>

namespace mirino {
namespace {

constexpr const wchar_t* kAntiCheatProcesses[] = {
    L"vgc.exe",           L"vgtray.exe",          L"easyanticheat.exe",
    L"easyanticheat_eos.exe", L"easyanticheat_launcher.exe", L"start_protected_game.exe",
    L"beservice.exe",     L"beservice_x64.exe",   L"battleye.exe",
    L"faceit.exe",        L"faceitclient.exe",    L"faceitac.exe",
    L"esea.exe",          L"eseaclient.exe",      L"pnkbstra.exe",
    L"pnkbstrb.exe",      L"gameguard.des",       L"gamemon.des",
    L"npggsvc.exe",       L"xigncode.exe",        L"xigncode3.exe",
    L"equ8.exe",          L"anticheatexpert.exe", L"neacsafe64.exe",
};

constexpr const wchar_t* kProtectedGames[] = {
    L"VALORANT-Win64-Shipping.exe", L"VALORANT.exe",
    L"cs2.exe",                     L"csgo.exe",
    L"FortniteClient-Win64-Shipping.exe",
    L"r5apex.exe",                  L"RainbowSix.exe",
    L"RainbowSix_DX11.exe",         L"destiny2.exe",
    L"RustClient.exe",              L"TslGame.exe",
    L"cod.exe",                     L"ModernWarfare.exe",
    L"Overwatch.exe",               L"League of Legends.exe",
    L"GenshinImpact.exe",           L"YuanShen.exe",
    L"EscapeFromTarkov.exe",        L"HuntGame.exe",
    L"DeadByDaylight-Win64-Shipping.exe",
    L"aces.exe",                    L"enlisted.exe",
    L"FallGuys_client_game.exe",    L"squadgame.exe",
    L"DayZ_x64.exe",                L"Arma3_x64.exe",
    L"scum.exe",
};

template <size_t N>
bool MatchesAny(const std::wstring& name, const wchar_t* const (&list)[N]) {
    for (const wchar_t* entry : list) {
        if (_wcsicmp(name.c_str(), entry) == 0) {
            return true;
        }
    }
    return false;
}

std::wstring BaseName(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

std::wstring Win32Error(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring message = length ? std::wstring(buffer, length) : L"errore sconosciuto";
    if (buffer) {
        LocalFree(buffer);
    }
    while (!message.empty() &&
           (message.back() == L'\r' || message.back() == L'\n' || message.back() == L' ')) {
        message.pop_back();
    }
    return message;
}

}  // namespace

bool FindRunningAntiCheat(std::wstring* name) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return false;
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            const std::wstring executable(entry.szExeFile);
            if (MatchesAny(executable, kAntiCheatProcesses)) {
                if (name) {
                    *name = executable;
                }
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

bool IsProtectedGameName(const std::wstring& processName) {
    return MatchesAny(BaseName(processName), kProtectedGames);
}

bool InjectDllIntoProcess(HANDLE process, const std::wstring& dllPath, std::wstring* error) {
    if (!process || dllPath.empty()) {
        if (error) {
            *error = L"Parametri di iniezione non validi.";
        }
        return false;
    }
    if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (error) {
            *error = L"ReCrosshairHook.dll non trovata accanto a ReCrosshair.exe.";
        }
        return false;
    }

    std::wstring antiCheat;
    if (FindRunningAntiCheat(&antiCheat)) {
        if (error) {
            *error = L"Anti-cheat rilevato (" + antiCheat +
                     L"): iniezione bloccata per sicurezza. Usa l'overlay esterno.";
        }
        return false;
    }

    wchar_t targetPath[1024] = {};
    DWORD targetSize = 1024;
    if (QueryFullProcessImageNameW(process, 0, targetPath, &targetSize)) {
        const std::wstring targetName = BaseName(targetPath);
        if (IsProtectedGameName(targetName)) {
            if (error) {
                *error = L"\"" + targetName +
                         L"\" è un gioco protetto da anti-cheat: iniezione bloccata. Usa l'overlay esterno.";
            }
            return false;
        }
    }

    const SIZE_T bytes = (dllPath.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        if (error) {
            *error = L"VirtualAllocEx fallita: " + Win32Error(GetLastError()) +
                     L" (avvia ReCrosshair come amministratore).";
        }
        return false;
    }

    if (!WriteProcessMemory(process, remote, dllPath.c_str(), bytes, nullptr)) {
        if (error) {
            *error = L"WriteProcessMemory fallita: " + Win32Error(GetLastError());
        }
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        return false;
    }

    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(
        GetProcAddress(kernel32, "LoadLibraryW"));
    if (!loadLibrary) {
        if (error) {
            *error = L"LoadLibraryW non trovata in kernel32.";
        }
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        return false;
    }

    HANDLE thread = CreateRemoteThread(process, nullptr, 0, loadLibrary, remote, 0, nullptr);
    if (!thread) {
        if (error) {
            *error = L"CreateRemoteThread fallita: " + Win32Error(GetLastError()) +
                     L" (anti-cheat o architettura diversa?).";
        }
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        return false;
    }

    WaitForSingleObject(thread, 10000);
    DWORD exitCode = 0;
    GetExitCodeThread(thread, &exitCode);
    CloseHandle(thread);
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);

    if (exitCode == 0) {
        if (error) {
            *error = L"LoadLibraryW nel processo remoto e' fallita. Se il gioco usa un anti-cheat "
                     L"kernel (Vanguard, VAC, EAC) l'iniezione viene bloccata: usa l'overlay esterno.";
        }
        return false;
    }
    return true;
}

bool LaunchAndInject(const std::wstring& exePath, const std::wstring& dllPath, DWORD* processId,
                     std::wstring* error) {
    if (exePath.empty() || GetFileAttributesW(exePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        if (error) {
            *error = L"Eseguibile non trovato.";
        }
        return false;
    }

    std::wstring antiCheat;
    if (FindRunningAntiCheat(&antiCheat)) {
        if (error) {
            *error = L"Anti-cheat rilevato (" + antiCheat +
                     L"): iniezione bloccata per sicurezza. Usa l'overlay esterno.";
        }
        return false;
    }
    const std::wstring targetName = BaseName(exePath);
    if (IsProtectedGameName(targetName)) {
        if (error) {
            *error = L"\"" + targetName +
                     L"\" è un gioco protetto da anti-cheat: iniezione bloccata. Usa l'overlay esterno.";
        }
        return false;
    }

    std::wstring directory = exePath;
    const size_t slash = directory.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        directory.resize(slash);
    } else {
        directory.clear();
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::wstring commandLine = L"\"" + exePath + L"\"";

    if (!CreateProcessW(exePath.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED, nullptr, directory.empty() ? nullptr : directory.c_str(),
                        &startup, &process)) {
        if (error) {
            *error = L"CreateProcess fallita: " + Win32Error(GetLastError());
        }
        return false;
    }

    std::wstring injectError;
    const bool injected = InjectDllIntoProcess(process.hProcess, dllPath, &injectError);
    ResumeThread(process.hThread);

    if (processId) {
        *processId = process.dwProcessId;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    if (!injected) {
        if (error) {
            *error = L"Il gioco e' partito ma l'iniezione e' fallita: " + injectError;
        }
        return false;
    }
    return true;
}

}  // namespace mirino
