#pragma once

#include "common/config.h"
#include "common/raster.h"

#include <d3d11.h>
#include <dxgi.h>
#include <cstdint>

namespace mirino {

// Disegna il mirino nel backbuffer del gioco usando il device D3D11 del gioco.
// Non funziona con giochi solo D3D12/Vulkan: in quel caso il renderer si disattiva.
class OverlayRenderer {
public:
    void Render(IDXGISwapChain* swapChain, const CrosshairConfig& config, uint32_t revision);

private:
    bool EnsureDevice(ID3D11Device* device);
    bool CreatePipeline();
    void ReleasePipeline();
    bool UploadBitmap(const Bitmap& bitmap);
    void Draw(ID3D11RenderTargetView* rtv, const D3D11_TEXTURE2D_DESC& desc,
              const CrosshairConfig& config);

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    ID3D11VertexShader* vertexShader_ = nullptr;
    ID3D11PixelShader* pixelShader_ = nullptr;
    ID3D11Buffer* constants_ = nullptr;
    ID3D11SamplerState* sampler_ = nullptr;
    ID3D11BlendState* blend_ = nullptr;
    ID3D11RasterizerState* rasterizer_ = nullptr;
    ID3D11Texture2D* texture_ = nullptr;
    ID3D11ShaderResourceView* textureView_ = nullptr;

    int textureWidth_ = 0;
    int textureHeight_ = 0;
    uint32_t lastRevision_ = 0xFFFFFFFFu;
    int lastHeight_ = 0;
    bool pipelineReady_ = false;
    bool d3d12Logged_ = false;
};

}  // namespace mirino
