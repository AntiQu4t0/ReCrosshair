#include "common/config.h"
#include "overlay/hook_log.h"
#include "overlay/renderer.h"

#include <windows.h>
#include <dxgi1_2.h>

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <string>

namespace {

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT,
                                               const DXGI_PRESENT_PARAMETERS*);

struct VtablePatch {
    void** vtable = nullptr;
    PresentFn present = nullptr;
    Present1Fn present1 = nullptr;
};

constexpr int kMaxPatches = 4;
VtablePatch g_patches[kMaxPatches];
volatile LONG g_patchCount = 0;
mirino::SharedState* g_shared = nullptr;
mirino::OverlayRenderer* g_renderer = nullptr;
IDXGISwapChain* g_legacySwap = nullptr;
IDXGISwapChain* g_flipSwap = nullptr;
ID3D11Device* g_legacyDevice = nullptr;
ID3D11Device* g_flipDevice = nullptr;
ID3D11DeviceContext* g_legacyContext = nullptr;
ID3D11DeviceContext* g_flipContext = nullptr;

PresentFn FindPresent(IDXGISwapChain* swap) {
    void** vtable = *reinterpret_cast<void***>(swap);
    const LONG count = g_patchCount;
    for (LONG i = 0; i < count; ++i) {
        if (g_patches[i].vtable == vtable) {
            return g_patches[i].present;
        }
    }
    return nullptr;
}

Present1Fn FindPresent1(IDXGISwapChain* swap) {
    void** vtable = *reinterpret_cast<void***>(swap);
    const LONG count = g_patchCount;
    for (LONG i = 0; i < count; ++i) {
        if (g_patches[i].vtable == vtable) {
            return g_patches[i].present1;
        }
    }
    return nullptr;
}

void RenderNow(IDXGISwapChain* swap) {
    if (!g_shared || !g_renderer) {
        return;
    }
    mirino::CrosshairConfig config{};
    bool visible = false;
    const LONG revision = g_shared->revision;
    if (!mirino::ReadConfig(g_shared, &config, &visible)) {
        return;
    }
    if (!visible || config.magic != mirino::kConfigMagic) {
        return;
    }
    g_renderer->Render(swap, config, uint32_t(revision));
}

void RenderSafely(IDXGISwapChain* swap) {
    __try {
        RenderNow(swap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static volatile LONG failures = 0;
        if (InterlockedIncrement(&failures) <= 3) {
            mirino::HookLog("Eccezione 0x%08lX durante il rendering dell'overlay (gioco: %lu).",
                            static_cast<unsigned long>(GetExceptionCode()), GetCurrentProcessId());
        }
    }
}

HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain* swap, UINT syncInterval, UINT flags) {
    const PresentFn original = FindPresent(swap);
    if (!original) {
        return E_FAIL;
    }
    RenderSafely(swap);
    return original(swap, syncInterval, flags);
}

HRESULT STDMETHODCALLTYPE HookPresent1(IDXGISwapChain1* swap, UINT syncInterval, UINT flags,
                                       const DXGI_PRESENT_PARAMETERS* parameters) {
    const Present1Fn original = FindPresent1(swap);
    if (!original) {
        return E_FAIL;
    }
    RenderSafely(swap);
    return original(swap, syncInterval, flags, parameters);
}

bool PatchSlot(void** slot, void* replacement, void** original) {
    DWORD previousProtection = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &previousProtection)) {
        return false;
    }
    if (original) {
        *original = *slot;
    }
    *slot = replacement;
    VirtualProtect(slot, sizeof(void*), previousProtection, &previousProtection);
    return true;
}

void HookSwapChain(IDXGISwapChain* swap) {
    if (!swap) {
        return;
    }
    IDXGISwapChain1* swap1 = nullptr;
    if (FAILED(swap->QueryInterface(IID_PPV_ARGS(&swap1))) || !swap1) {
        return;
    }
    swap1->Release();

    void** vtable = *reinterpret_cast<void***>(swap);
    const LONG count = g_patchCount;
    for (LONG i = 0; i < count; ++i) {
        if (g_patches[i].vtable == vtable) {
            return;  // gia' agganciata
        }
    }
    if (count >= kMaxPatches) {
        mirino::HookLog("Troppe vtable DXGI distinte: hook ignorato.");
        return;
    }

    VtablePatch patch{};
    patch.vtable = vtable;

    // Present1 prima: se il secondo patch fallisce, ripristiniamo il primo.
    if (!PatchSlot(&vtable[22], reinterpret_cast<void*>(&HookPresent1),
                   reinterpret_cast<void**>(&patch.present1))) {
        mirino::HookLog("Patch di Present1 fallito (errore %lu).", GetLastError());
        return;
    }
    if (!PatchSlot(&vtable[8], reinterpret_cast<void*>(&HookPresent),
                   reinterpret_cast<void**>(&patch.present))) {
        PatchSlot(&vtable[22], reinterpret_cast<void*>(patch.present1), nullptr);
        mirino::HookLog("Patch di Present fallito (errore %lu).", GetLastError());
        return;
    }

    g_patches[count] = patch;
    MemoryBarrier();
    InterlockedIncrement(&g_patchCount);
    mirino::HookLog("Hook DXGI attivo sulla vtable %p (Present + Present1).", vtable);
}

bool CreateDummyWindow(HWND* window) {
    static bool registered = false;
    const wchar_t* className = L"ReCrosshairHookDummyWindow";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = className;
        RegisterClassExW(&wc);
        registered = true;
    }
    *window = CreateWindowExW(0, className, L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr,
                              GetModuleHandleW(nullptr), nullptr);
    return *window != nullptr;
}

void CreateAndHookSwapChain(bool flip) {
    HWND window = nullptr;
    if (!CreateDummyWindow(&window)) {
        mirino::HookLog("Creazione finestra dummy fallita (errore %lu).", GetLastError());
        return;
    }

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swap = nullptr;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                  D3D_FEATURE_LEVEL_10_0};
    UINT createFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

    const auto tryCreate = [&](D3D_DRIVER_TYPE driver) -> HRESULT {
        if (flip) {
            HRESULT hr = D3D11CreateDevice(nullptr, driver, nullptr, createFlags, levels,
                                           _countof(levels), D3D11_SDK_VERSION, &device, nullptr,
                                           &context);
            if (FAILED(hr)) {
                return hr;
            }
            IDXGIDevice* dxgiDevice = nullptr;
            IDXGIAdapter* adapter = nullptr;
            IDXGIFactory2* factory = nullptr;
            hr = device->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
            if (SUCCEEDED(hr)) {
                hr = dxgiDevice->GetAdapter(&adapter);
            }
            if (SUCCEEDED(hr)) {
                hr = adapter->GetParent(IID_PPV_ARGS(&factory));
            }
            if (SUCCEEDED(hr)) {
                DXGI_SWAP_CHAIN_DESC1 desc{};
                desc.Width = 8;
                desc.Height = 8;
                desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
                desc.BufferCount = 2;
                desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
                desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
                IDXGISwapChain1* swap1 = nullptr;
                hr = factory->CreateSwapChainForHwnd(device, window, &desc, nullptr, nullptr, &swap1);
                if (SUCCEEDED(hr) && swap1) {
                    hr = swap1->QueryInterface(IID_PPV_ARGS(&swap));
                    swap1->Release();
                }
            }
            if (factory) factory->Release();
            if (adapter) adapter->Release();
            if (dxgiDevice) dxgiDevice->Release();
            return hr;
        }

        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 1;
        desc.BufferDesc.Width = 8;
        desc.BufferDesc.Height = 8;
        desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = window;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        return D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, createFlags, levels,
                                             _countof(levels), D3D11_SDK_VERSION, &desc, &swap,
                                             &device, nullptr, &context);
    };

    HRESULT hr = tryCreate(D3D_DRIVER_TYPE_HARDWARE);
    if (FAILED(hr)) {
        mirino::HookLog("Device hardware non disponibile (0x%08lX), provo WARP.",
                        static_cast<unsigned long>(hr));
        if (device) { device->Release(); device = nullptr; }
        if (context) { context->Release(); context = nullptr; }
        if (swap) { swap->Release(); swap = nullptr; }
        hr = tryCreate(D3D_DRIVER_TYPE_WARP);
    }

    if (FAILED(hr) || !swap) {
        mirino::HookLog("Creazione swapchain dummy fallita (0x%08lX).",
                        static_cast<unsigned long>(hr));
        if (context) context->Release();
        if (device) device->Release();
        if (swap) swap->Release();
        if (window) DestroyWindow(window);
        return;
    }

    if (flip) {
        g_flipSwap = swap;
        g_flipDevice = device;
        g_flipContext = context;
    } else {
        g_legacySwap = swap;
        g_legacyDevice = device;
        g_legacyContext = context;
    }
    HookSwapChain(swap);
    DestroyWindow(window);
}

void OpenSharedMapping() {
    for (int attempt = 0; attempt < 40 && !g_shared; ++attempt) {
        HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, mirino::kSharedName);
        if (mapping) {
            void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(mirino::SharedState));
            if (view) {
                g_shared = static_cast<mirino::SharedState*>(view);
            } else {
                CloseHandle(mapping);
            }
        }
        if (!g_shared) {
            Sleep(100);
        }
    }
    if (!g_shared) {
        mirino::HookLog("Memoria condivisa non trovata: uso i valori di default.");
    }
}

DWORD WINAPI InitThread(LPVOID) {
    mirino::HookLog("DLL caricata nel processo %lu.", GetCurrentProcessId());
    OpenSharedMapping();
    g_renderer = new mirino::OverlayRenderer();
    CreateAndHookSwapChain(false);
    CreateAndHookSwapChain(true);
    mirino::HookLog("Inizializzazione completata (%ld vtable agganciate).", g_patchCount);
    return 0;
}

}  // namespace

namespace mirino {

void HookLog(const char* format, ...) {
    wchar_t tempDirectory[MAX_PATH] = {};
    const DWORD length = GetTempPathW(MAX_PATH, tempDirectory);
    if (length == 0) {
        return;
    }
    std::wstring path(tempDirectory, length);
    path += L"ReCrosshairHook.log";

    FILE* file = _wfopen(path.c_str(), L"a, ccs=UTF-8");
    if (!file) {
        return;
    }
    SYSTEMTIME time{};
    GetLocalTime(&time);
    std::fwprintf(file, L"[%02d:%02d:%02d] ", time.wHour, time.wMinute, time.wSecond);

    char buffer[1024] = {};
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    std::fwprintf(file, L"%hs\n", buffer);
    std::fclose(file);
}

}  // namespace mirino

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
        if (thread) {
            CloseHandle(thread);
        }
    }
    return TRUE;
}
