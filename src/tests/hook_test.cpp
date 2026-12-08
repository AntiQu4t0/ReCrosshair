// Test end-to-end dell'overlay iniettato: crea una vera swapchain D3D11,
// carica ReCrosshairHook.dll nel processo e verifica i pixel disegnati nel frame.

#include "common/config.h"

#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>

#include <cstdio>
#include <cstring>

namespace {

constexpr int kWidth = 800;
constexpr int kHeight = 600;

uint32_t ReadPixel(const D3D11_MAPPED_SUBRESOURCE& mapped, int x, int y) {
    const auto* row = reinterpret_cast<const uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch;
    return *reinterpret_cast<const uint32_t*>(row + size_t(x) * 4);
}

bool ReadCenterFromBackbuffer(ID3D11Device* device, ID3D11DeviceContext* context,
                              IDXGISwapChain* swap, uint32_t* center, uint32_t* corner) {
    ID3D11Texture2D* backbuffer = nullptr;
    if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&backbuffer))) || !backbuffer) {
        return false;
    }
    D3D11_TEXTURE2D_DESC desc{};
    backbuffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    ID3D11Texture2D* staging = nullptr;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging)) || !staging) {
        backbuffer->Release();
        return false;
    }
    context->CopyResource(staging, backbuffer);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    bool ok = false;
    if (SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        *center = ReadPixel(mapped, kWidth / 2, kHeight / 2);
        *corner = ReadPixel(mapped, 100, 100);
        context->Unmap(staging, 0);
        ok = true;
    }
    staging->Release();
    backbuffer->Release();
    return ok;
}

bool CaptureWindowCenter(HWND hwnd, uint32_t* center) {
    HDC windowDc = GetDC(hwnd);
    if (!windowDc) {
        return false;
    }
    HDC memory = CreateCompatibleDC(windowDc);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = kWidth;
    info.bmiHeader.biHeight = -kHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        DeleteDC(memory);
        ReleaseDC(hwnd, windowDc);
        return false;
    }
    HGDIOBJ previous = SelectObject(memory, dib);

    bool ok = PrintWindow(hwnd, memory, PW_RENDERFULLCONTENT) != FALSE;
    if (!ok) {
        ok = BitBlt(memory, 0, 0, kWidth, kHeight, windowDc, 0, 0, SRCCOPY) != FALSE;
    }
    if (ok) {
        auto* bytes = static_cast<uint8_t*>(bits);
        *center = *reinterpret_cast<uint32_t*>(bytes + size_t(kHeight / 2) * kWidth * 4 +
                                               size_t(kWidth / 2) * 4);
    }

    SelectObject(memory, previous);
    DeleteObject(dib);
    DeleteDC(memory);
    ReleaseDC(hwnd, windowDc);
    return ok;
}

bool IsCrosshairColor(uint32_t pixel) {
    const uint32_t b = pixel & 0xff;
    const uint32_t g = (pixel >> 8) & 0xff;
    const uint32_t r = (pixel >> 16) & 0xff;
    return g > 150 && b > 150 && r < 120;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    const wchar_t* dllPath = argc > 1 ? argv[1] : L"ReCrosshairHook.dll";

    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                        sizeof(mirino::SharedState), mirino::kSharedName);
    auto* shared = mapping ? static_cast<mirino::SharedState*>(
                                  MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0,
                                                sizeof(mirino::SharedState)))
                            : nullptr;
    if (!shared) {
        std::printf("FAIL: memoria condivisa non creata (errore %lu).\n", GetLastError());
        return 1;
    }
    ZeroMemory(shared, sizeof(mirino::SharedState));

    mirino::CrosshairConfig config;
    mirino::DefaultConfig(&config);
    config.inner.length = 20.0f;
    config.inner.thickness = 6.0f;
    config.inner.gap = 0.0f;
    config.inner.opacity = 1.0f;
    config.dotEnabled = 1;
    config.dotSize = 24.0f;
    config.outline = 1;
    config.outlineSize = 2.0f;
    config.color = 0xFF00FFFFu;
    config.scale = 1.0f;
    config.referenceHeight = 1080.0f;
    config.resolutionMode = mirino::kScaleWithHeight;
    mirino::PublishConfig(shared, config, true);

    HMODULE hook = LoadLibraryW(dllPath);
    if (!hook) {
        std::printf("FAIL: LoadLibraryW(%ls) errore %lu.\n", dllPath, GetLastError());
        return 1;
    }

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = DefWindowProcW;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"ReCrosshairHookTestWindow";
    RegisterClassExW(&windowClass);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, windowClass.lpszClassName, L"ReCrosshair hook test",
                                WS_POPUP | WS_VISIBLE, 80, 80, kWidth, kHeight, nullptr, nullptr,
                                windowClass.hInstance, nullptr);
    if (!hwnd) {
        std::printf("FAIL: finestra non creata.\n");
        return 1;
    }
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);

    DXGI_SWAP_CHAIN_DESC swapDesc{};
    swapDesc.BufferCount = 1;
    swapDesc.BufferDesc.Width = kWidth;
    swapDesc.BufferDesc.Height = kHeight;
    swapDesc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapDesc.OutputWindow = hwnd;
    swapDesc.SampleDesc.Count = 1;
    swapDesc.Windowed = TRUE;
    swapDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swap = nullptr;
    const HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &swapDesc,
        &swap, &device, nullptr, &context);
    if (FAILED(hr) || !swap || !device || !context) {
        std::printf("FAIL: D3D11CreateDeviceAndSwapChain 0x%08lX.\n", static_cast<unsigned long>(hr));
        return 1;
    }

    ID3D11Texture2D* backbuffer = nullptr;
    ID3D11RenderTargetView* renderTarget = nullptr;
    if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(&backbuffer))) || !backbuffer ||
        FAILED(device->CreateRenderTargetView(backbuffer, nullptr, &renderTarget))) {
        std::printf("FAIL: render target non creato.\n");
        return 1;
    }

    Sleep(800);  // lascia al thread della DLL il tempo di agganciare la vtable

    const float clear[4] = {0.07f, 0.08f, 0.10f, 1.0f};
    bool drawn = false;
    for (int frame = 0; frame < 6; ++frame) {
        context->ClearRenderTargetView(renderTarget, clear);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        swap->Present(0, 0);

        uint32_t center = 0;
        uint32_t corner = 0;
        if (ReadCenterFromBackbuffer(device, context, swap, &center, &corner)) {
            std::printf("frame %d: backbuffer center=%08X corner=%08X\n", frame, center, corner);
            if (IsCrosshairColor(center)) {
                drawn = true;
            }
        }

        uint32_t captured = 0;
        if (CaptureWindowCenter(hwnd, &captured)) {
            std::printf("frame %d: capture center=%08X\n", frame, captured);
            if (IsCrosshairColor(captured)) {
                drawn = true;
            }
        }
        Sleep(30);
    }

    std::printf("\nRisultato: %s\n", drawn ? "PASS - il mirino e' stato disegnato nel frame"
                                          : "FAIL - mirino non rilevato");
    std::printf("Log DLL: %%TEMP%%\\ReCrosshairHook.log\n");
    return drawn ? 0 : 2;
}
