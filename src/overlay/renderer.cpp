#include "overlay/renderer.h"

#include "overlay/hook_log.h"

#include <d3dcompiler.h>

#include <cstring>
#include <string>

namespace mirino {
namespace {

constexpr char kVertexShader[] = R"(
cbuffer Params : register(b0)
{
    float2 gCenter;
    float2 gSize;
    float2 gViewport;
    float2 gPadding;
};

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

VSOutput VSMain(uint vertexId : SV_VertexID)
{
    float2 corners[4] =
    {
        float2(-0.5, -0.5),
        float2( 0.5, -0.5),
        float2(-0.5,  0.5),
        float2( 0.5,  0.5)
    };
    float2 pixel = gCenter + corners[vertexId] * gSize;

    VSOutput output;
    output.position = float4(pixel.x / gViewport.x * 2.0 - 1.0,
                             1.0 - pixel.y / gViewport.y * 2.0,
                             0.0, 1.0);
    output.uv = corners[vertexId] + 0.5;
    return output;
}
)";

constexpr char kPixelShader[] = R"(
Texture2D gCrosshair : register(t0);
SamplerState gSampler : register(s0);

float4 PSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET
{
    return gCrosshair.Sample(gSampler, uv);
}
)";

struct ShaderParams {
    float centerX;
    float centerY;
    float width;
    float height;
    float viewportWidth;
    float viewportHeight;
    float padding0;
    float padding1;
};

using D3DCompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*,
                                      LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);

HMODULE LoadShaderCompiler() {
    wchar_t systemDirectory[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(systemDirectory, MAX_PATH);
    if (length == 0) {
        return nullptr;
    }
    std::wstring path(systemDirectory, length);
    path += L"\\d3dcompiler_47.dll";
    return LoadLibraryW(path.c_str());
}

bool CompileShader(const char* source, const char* entry, const char* target, ID3DBlob** blob) {
    HMODULE compiler = LoadShaderCompiler();
    if (!compiler) {
        HookLog("d3dcompiler_47.dll non disponibile.");
        return false;
    }
    auto compile = reinterpret_cast<D3DCompileFn>(
        reinterpret_cast<void*>(GetProcAddress(compiler, "D3DCompile")));
    if (!compile) {
        FreeLibrary(compiler);
        HookLog("D3DCompile non trovata.");
        return false;
    }

    ID3DBlob* errors = nullptr;
    // Il compilatore resta caricato: gli ID3DBlob hanno la vtable dentro questa DLL,
    // quindi scaricarla prima di usare i blob provoca un access violation.
    const HRESULT hr = compile(source, std::strlen(source), "mirino", nullptr, nullptr, entry, target,
                               D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, blob, &errors);

    if (FAILED(hr)) {
        if (errors) {
            HookLog("Compilazione shader fallita: %s",
                    static_cast<const char*>(errors->GetBufferPointer()));
            errors->Release();
        } else {
            HookLog("Compilazione shader fallita (0x%08lX).", static_cast<unsigned long>(hr));
        }
        return false;
    }
    if (errors) {
        errors->Release();
    }
    return true;
}

bool GetDeviceFromBackbuffer(ID3D11Texture2D* texture, ID3D11Device** device) {
    if (!texture || !device) {
        return false;
    }
    IDXGISurface* surface = nullptr;
    if (FAILED(texture->QueryInterface(IID_PPV_ARGS(&surface))) || !surface) {
        return false;
    }
    const HRESULT hr = surface->GetDevice(IID_PPV_ARGS(device));
    surface->Release();
    return SUCCEEDED(hr) && *device != nullptr;
}

struct SavedState {
    UINT viewportCount = 0;
    D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
    ID3D11RenderTargetView* renderTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* depthStencil = nullptr;
    ID3D11BlendState* blend = nullptr;
    FLOAT blendFactor[4] = {};
    UINT sampleMask = 0;
    ID3D11RasterizerState* rasterizer = nullptr;
    ID3D11InputLayout* inputLayout = nullptr;
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11Buffer* vertexBuffer = nullptr;
    UINT vertexStride = 0;
    UINT vertexOffset = 0;
    ID3D11Buffer* indexBuffer = nullptr;
    DXGI_FORMAT indexFormat = DXGI_FORMAT_UNKNOWN;
    UINT indexOffset = 0;
    ID3D11VertexShader* vertexShader = nullptr;
    ID3D11PixelShader* pixelShader = nullptr;
    ID3D11ShaderResourceView* resource = nullptr;
    ID3D11SamplerState* sampler = nullptr;
};

void SaveState(ID3D11DeviceContext* context, SavedState* state) {
    state->viewportCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    context->RSGetViewports(&state->viewportCount, state->viewports);
    context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, state->renderTargets,
                                &state->depthStencil);
    context->OMGetBlendState(&state->blend, state->blendFactor, &state->sampleMask);
    context->RSGetState(&state->rasterizer);
    context->IAGetInputLayout(&state->inputLayout);
    context->IAGetPrimitiveTopology(&state->topology);
    context->IAGetVertexBuffers(0, 1, &state->vertexBuffer, &state->vertexStride, &state->vertexOffset);
    context->IAGetIndexBuffer(&state->indexBuffer, &state->indexFormat, &state->indexOffset);
    context->VSGetShader(&state->vertexShader, nullptr, nullptr);
    context->PSGetShader(&state->pixelShader, nullptr, nullptr);
    context->PSGetShaderResources(0, 1, &state->resource);
    context->PSGetSamplers(0, 1, &state->sampler);
}

void ReleaseSavedState(SavedState* state) {
    for (ID3D11RenderTargetView*& view : state->renderTargets) {
        if (view) {
            view->Release();
            view = nullptr;
        }
    }
    if (state->depthStencil) { state->depthStencil->Release(); state->depthStencil = nullptr; }
    if (state->blend) { state->blend->Release(); state->blend = nullptr; }
    if (state->rasterizer) { state->rasterizer->Release(); state->rasterizer = nullptr; }
    if (state->inputLayout) { state->inputLayout->Release(); state->inputLayout = nullptr; }
    if (state->vertexBuffer) { state->vertexBuffer->Release(); state->vertexBuffer = nullptr; }
    if (state->indexBuffer) { state->indexBuffer->Release(); state->indexBuffer = nullptr; }
    if (state->vertexShader) { state->vertexShader->Release(); state->vertexShader = nullptr; }
    if (state->pixelShader) { state->pixelShader->Release(); state->pixelShader = nullptr; }
    if (state->resource) { state->resource->Release(); state->resource = nullptr; }
    if (state->sampler) { state->sampler->Release(); state->sampler = nullptr; }
}

void RestoreState(ID3D11DeviceContext* context, SavedState* state) {
    if (state->viewportCount > 0) {
        context->RSSetViewports(state->viewportCount, state->viewports);
    }
    context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, state->renderTargets,
                                state->depthStencil);
    context->OMSetBlendState(state->blend, state->blendFactor, state->sampleMask);
    context->RSSetState(state->rasterizer);
    context->IASetInputLayout(state->inputLayout);
    context->IASetPrimitiveTopology(state->topology);
    context->IASetVertexBuffers(0, 1, &state->vertexBuffer, &state->vertexStride, &state->vertexOffset);
    context->IASetIndexBuffer(state->indexBuffer, state->indexFormat, state->indexOffset);
    context->VSSetShader(state->vertexShader, nullptr, 0);
    context->PSSetShader(state->pixelShader, nullptr, 0);
    context->PSSetShaderResources(0, 1, &state->resource);
    context->PSSetSamplers(0, 1, &state->sampler);
    ReleaseSavedState(state);
}

}  // namespace

void OverlayRenderer::Render(IDXGISwapChain* swapChain, const CrosshairConfig& config,
                             uint32_t revision) {
    if (!swapChain) {
        return;
    }
    ID3D11Texture2D* backbuffer = nullptr;
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backbuffer))) || !backbuffer) {
        return;
    }

    D3D11_TEXTURE2D_DESC desc{};
    backbuffer->GetDesc(&desc);
    if (desc.Width < 2 || desc.Height < 2 || desc.Width > 16384 || desc.Height > 16384) {
        backbuffer->Release();
        return;
    }

    ID3D11Device* device = nullptr;
    if (!GetDeviceFromBackbuffer(backbuffer, &device)) {
        if (!d3d12Logged_) {
            HookLog("Backbuffer non compatibile con D3D11 (gioco D3D12/Vulkan): overlay iniettato non disponibile.");
            d3d12Logged_ = true;
        }
        backbuffer->Release();
        return;
    }

    const bool ready = EnsureDevice(device);
    device->Release();
    if (!ready) {
        backbuffer->Release();
        return;
    }

    if (revision != lastRevision_ || int(desc.Height) != lastHeight_) {
        lastRevision_ = revision;
        lastHeight_ = int(desc.Height);
        const Bitmap bitmap = RenderOverlay(config, int(desc.Height));
        if (!UploadBitmap(bitmap)) {
            HookLog("Caricamento della texture del mirino fallito.");
        }
    }
    if (!textureView_) {
        backbuffer->Release();
        return;
    }

    ID3D11RenderTargetView* renderTarget = nullptr;
    if (FAILED(device_->CreateRenderTargetView(backbuffer, nullptr, &renderTarget))) {
        backbuffer->Release();
        return;
    }

    Draw(renderTarget, desc, config);
    renderTarget->Release();
    backbuffer->Release();
}

bool OverlayRenderer::EnsureDevice(ID3D11Device* device) {
    if (device_ == device) {
        return pipelineReady_;
    }
    ReleasePipeline();
    device_ = device;
    device_->AddRef();
    device_->GetImmediateContext(&context_);
    if (!context_) {
        HookLog("Immediate context D3D11 non disponibile.");
        device_->Release();
        device_ = nullptr;
        return false;
    }
    pipelineReady_ = CreatePipeline();
    if (!pipelineReady_) {
        HookLog("Creazione della pipeline D3D11 fallita.");
        ReleasePipeline();
        return false;
    }
    return true;
}

bool OverlayRenderer::CreatePipeline() {
    if (!device_) {
        return false;
    }
    ID3DBlob* vertexBlob = nullptr;
    ID3DBlob* pixelBlob = nullptr;
    if (!CompileShader(kVertexShader, "VSMain", "vs_5_0", &vertexBlob) ||
        !CompileShader(kPixelShader, "PSMain", "ps_5_0", &pixelBlob)) {
        if (vertexBlob) vertexBlob->Release();
        if (pixelBlob) pixelBlob->Release();
        return false;
    }
    HRESULT hr = device_->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(),
                                             nullptr, &vertexShader_);
    if (SUCCEEDED(hr)) {
        hr = device_->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(),
                                        nullptr, &pixelShader_);
    }
    vertexBlob->Release();
    pixelBlob->Release();
    if (FAILED(hr)) {
        HookLog("Creazione shader fallita (0x%08lX).", static_cast<unsigned long>(hr));
        return false;
    }
    D3D11_BUFFER_DESC bufferDesc{};
    bufferDesc.ByteWidth = sizeof(ShaderParams);
    bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&bufferDesc, nullptr, &constants_))) {
        return false;
    }
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device_->CreateSamplerState(&samplerDesc, &sampler_))) {
        return false;
    }
    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;          // texture premultiplied
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device_->CreateBlendState(&blendDesc, &blend_))) {
        return false;
    }
    D3D11_RASTERIZER_DESC rasterizerDesc{};
    rasterizerDesc.FillMode = D3D11_FILL_SOLID;
    rasterizerDesc.CullMode = D3D11_CULL_NONE;
    rasterizerDesc.ScissorEnable = FALSE;
    rasterizerDesc.DepthClipEnable = TRUE;
    if (FAILED(device_->CreateRasterizerState(&rasterizerDesc, &rasterizer_))) {
        return false;
    }
    HookLog("Pipeline D3D11 pronta.");
    return true;
}

void OverlayRenderer::ReleasePipeline() {
    if (textureView_) { textureView_->Release(); textureView_ = nullptr; }
    if (texture_) { texture_->Release(); texture_ = nullptr; }
    if (rasterizer_) { rasterizer_->Release(); rasterizer_ = nullptr; }
    if (blend_) { blend_->Release(); blend_ = nullptr; }
    if (sampler_) { sampler_->Release(); sampler_ = nullptr; }
    if (constants_) { constants_->Release(); constants_ = nullptr; }
    if (pixelShader_) { pixelShader_->Release(); pixelShader_ = nullptr; }
    if (vertexShader_) { vertexShader_->Release(); vertexShader_ = nullptr; }
    if (context_) { context_->Release(); context_ = nullptr; }
    if (device_) { device_->Release(); device_ = nullptr; }
    pipelineReady_ = false;
    textureWidth_ = 0;
    textureHeight_ = 0;
    lastRevision_ = 0xFFFFFFFFu;
    lastHeight_ = 0;
}

bool OverlayRenderer::UploadBitmap(const Bitmap& bitmap) {
    if (textureView_) { textureView_->Release(); textureView_ = nullptr; }
    if (texture_) { texture_->Release(); texture_ = nullptr; }
    textureWidth_ = 0;
    textureHeight_ = 0;

    if (bitmap.Empty() || !device_) {
        return true;
    }
    if (bitmap.width > 4096 || bitmap.height > 4096) {
        return false;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = UINT(bitmap.width);
    desc.Height = UINT(bitmap.height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = bitmap.pixels.data();
    data.SysMemPitch = UINT(bitmap.width) * 4;

    if (FAILED(device_->CreateTexture2D(&desc, &data, &texture_))) {
        return false;
    }
    if (FAILED(device_->CreateShaderResourceView(texture_, nullptr, &textureView_))) {
        return false;
    }
    textureWidth_ = bitmap.width;
    textureHeight_ = bitmap.height;
    return true;
}

void OverlayRenderer::Draw(ID3D11RenderTargetView* renderTarget, const D3D11_TEXTURE2D_DESC& desc,
                           const CrosshairConfig& config) {
    if (!context_ || !renderTarget || !textureView_) {
        return;
    }

    SavedState saved;
    SaveState(context_, &saved);

    D3D11_VIEWPORT viewport{};
    viewport.Width = float(desc.Width);
    viewport.Height = float(desc.Height);
    viewport.MaxDepth = 1.0f;
    context_->RSSetViewports(1, &viewport);
    context_->OMSetRenderTargets(1, &renderTarget, nullptr);
    context_->OMSetBlendState(blend_, nullptr, 0xFFFFFFFF);
    context_->RSSetState(rasterizer_);
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    ID3D11Buffer* nullBuffer = nullptr;
    UINT zero = 0;
    context_->IASetVertexBuffers(0, 1, &nullBuffer, &zero, &zero);
    context_->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
    context_->VSSetShader(vertexShader_, nullptr, 0);
    context_->PSSetShader(pixelShader_, nullptr, 0);
    context_->PSSetShaderResources(0, 1, &textureView_);
    context_->PSSetSamplers(0, 1, &sampler_);

    float factor = 1.0f;
    if (config.resolutionMode == kScaleWithHeight && config.referenceHeight > 1.0f) {
        factor = float(desc.Height) / config.referenceHeight;
    }

    ShaderParams params{};
    params.centerX = float(desc.Width) * 0.5f + config.offsetX * factor;
    params.centerY = float(desc.Height) * 0.5f + config.offsetY * factor;
    params.width = float(textureWidth_);
    params.height = float(textureHeight_);
    params.viewportWidth = float(desc.Width);
    params.viewportHeight = float(desc.Height);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context_->Map(constants_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &params, sizeof(params));
        context_->Unmap(constants_, 0);
    }
    context_->VSSetConstantBuffers(0, 1, &constants_);
    context_->Draw(4, 0);

    RestoreState(context_, &saved);
}

}  // namespace mirino
