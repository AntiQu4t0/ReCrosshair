#include "common/raster.h"

#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace mirino {
namespace {

constexpr int kSupersample = 3;
constexpr int kMaxCanvas = 4096;
constexpr float kImageBaseSize = 240.0f;  // lato massimo a 1080p con scala 1

struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

struct RectShape {
    float x0, y0, x1, y1;
    Color color;
};

struct RingShape {
    float cx, cy;
    float outer, inner;
    Color color;
};

struct ShapeSet {
    std::vector<RectShape> rects;
    std::vector<RingShape> rings;
};

Color FromArgb(uint32_t argb) {
    Color c;
    c.a = ColorA(argb) / 255.0f;
    c.r = ColorR(argb) / 255.0f;
    c.g = ColorG(argb) / 255.0f;
    c.b = ColorB(argb) / 255.0f;
    return c;
}

void MultiplyAlpha(Color* c, float factor) {
    c->a = std::clamp(c->a * factor, 0.0f, 1.0f);
}

void AddRect(ShapeSet& set, float x0, float y0, float x1, float y1, const Color& color) {
    RectShape r;
    r.x0 = std::min(x0, x1);
    r.y0 = std::min(y0, y1);
    r.x1 = std::max(x0, x1);
    r.y1 = std::max(y0, y1);
    r.color = color;
    if (r.x1 - r.x0 > 0.01f && r.y1 - r.y0 > 0.01f && r.color.a > 0.001f) {
        set.rects.push_back(r);
    }
}

void AddRing(ShapeSet& set, float cx, float cy, float outer, float inner, const Color& color) {
    RingShape r;
    r.cx = cx;
    r.cy = cy;
    r.outer = std::max(outer, 0.0f);
    r.inner = std::clamp(inner, 0.0f, r.outer);
    r.color = color;
    if (r.outer > 0.01f && r.color.a > 0.001f) {
        set.rings.push_back(r);
    }
}

void AddArmSet(ShapeSet& set, const ArmSet& arms, const Color& base, bool tStyle) {
    if (!arms.enabled || arms.opacity <= 0.001f) {
        return;
    }
    Color color = base;
    MultiplyAlpha(&color, arms.opacity);

    const float thickness = std::max(arms.thickness, 0.5f);
    const float half = thickness * 0.5f;
    const float gap = arms.gap;
    const float horizontal = arms.length;
    const float vertical = arms.lengthVertical > 0.01f ? arms.lengthVertical : arms.length;

    if (horizontal > 0.01f) {
        AddRect(set, gap, -half, gap + horizontal, half, color);           //destra
        AddRect(set, -gap - horizontal, -half, -gap, half, color);         //sinistra
    }
    if (vertical > 0.01f) {
        AddRect(set, -half, gap, half, gap + vertical, color);             //basso
        if (!tStyle) {
            AddRect(set, -half, -gap - vertical, half, -gap, color);       //alto (assente con stile T)
        }
    }
}

ShapeSet BuildShapes(const CrosshairConfig& config) {
    ShapeSet shapes;
    const Color base = FromArgb(config.color);

    if (config.shape == kShapeCross) {
        AddArmSet(shapes, config.inner, base, config.tStyle != 0);
        AddArmSet(shapes, config.outer, base, false);
    } else if (config.shape == kShapeCircle) {
        const ArmSet& arms = config.inner;
        const float gap = std::max(arms.gap, 1.0f);
        const float width = std::max(arms.thickness - 1.0f, 1.0f);
        const float outer = gap + std::max(arms.thickness, 1.0f);
        Color color = base;
        MultiplyAlpha(&color, arms.opacity);
        AddRing(shapes, 0.0f, 0.0f, outer, std::max(outer - width, 0.0f), color);
    } else if (config.shape == kShapeSquare) {
        const ArmSet& arms = config.inner;
        const float hole = std::max(arms.gap, 0.0f);
        const float thickness = std::max(arms.thickness, 1.0f);
        const float outer = hole + thickness;
        Color color = base;
        MultiplyAlpha(&color, arms.opacity);
        AddRect(shapes, -outer, -outer, outer, -hole, color);
        AddRect(shapes, -outer, hole, outer, outer, color);
        AddRect(shapes, -outer, -hole, -hole, hole, color);
        AddRect(shapes, hole, -hole, outer, hole, color);
    }

    const bool dot = config.dotEnabled != 0 || config.shape == kShapeDot;
    if (dot && config.dotSize > 0.01f) {
        Color color = base;
        MultiplyAlpha(&color, config.dotOpacity);
        const float half = config.dotSize * 0.5f;
        AddRect(shapes, -half, -half, half, half, color);
    }
    return shapes;
}

ShapeSet BuildOutlineShapes(const ShapeSet& fill, float outlineSize, const Color& color) {
    ShapeSet outline;
    if (outlineSize <= 0.01f) {
        return outline;
    }
    for (const RectShape& r : fill.rects) {
        AddRect(outline, r.x0 - outlineSize, r.y0 - outlineSize, r.x1 + outlineSize, r.y1 + outlineSize, color);
    }
    for (const RingShape& r : fill.rings) {
        AddRing(outline, r.cx, r.cy, r.outer + outlineSize, std::max(r.inner - outlineSize, 0.0f), color);
    }
    return outline;
}

void DrawRect(std::vector<uint32_t>& buffer, int width, int height, float center,
              const RectShape& shape, float scale) {
    const float x0 = center + shape.x0 * scale;
    const float y0 = center + shape.y0 * scale;
    const float x1 = center + shape.x1 * scale;
    const float y1 = center + shape.y1 * scale;

    const int ix0 = std::max(0, int(std::floor(x0)));
    const int iy0 = std::max(0, int(std::floor(y0)));
    const int ix1 = std::min(width - 1, int(std::ceil(x1)) - 1);
    const int iy1 = std::min(height - 1, int(std::ceil(y1)) - 1);
    if (ix0 > ix1 || iy0 > iy1) {
        return;
    }

    for (int y = iy0; y <= iy1; ++y) {
        const float py = y + 0.5f;
        if (py < y0 || py >= y1) {
            continue;
        }
        uint32_t* row = buffer.data() + size_t(y) * size_t(width);
        for (int x = ix0; x <= ix1; ++x) {
            const float px = x + 0.5f;
            if (px < x0 || px >= x1) {
                continue;
            }
            uint32_t& dst = row[x];
            const uint32_t a8 = uint8_t(std::lround(shape.color.a * 255.0f));
            if (a8 == 0) {
                continue;
            }
            const float a = a8 / 255.0f;
            const float inv = 1.0f - a;
            const float dr = ((dst >> 16) & 0xff) / 255.0f;
            const float dg = ((dst >> 8) & 0xff) / 255.0f;
            const float db = (dst & 0xff) / 255.0f;
            const float da = ((dst >> 24) & 0xff) / 255.0f;
            const float nr = shape.color.r * a + dr * inv;
            const float ng = shape.color.g * a + dg * inv;
            const float nb = shape.color.b * a + db * inv;
            const float na = a + da * inv;
            const auto pack = [](float v) {
                const int i = int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
                return uint32_t(i);
            };
            dst = (pack(na) << 24) | (pack(nr) << 16) | (pack(ng) << 8) | pack(nb);
        }
    }
}

void DrawRing(std::vector<uint32_t>& buffer, int width, int height, float center,
              const RingShape& shape, float scale) {
    const float cx = center + shape.cx * scale;
    const float cy = center + shape.cy * scale;
    const float outer = shape.outer * scale;
    const float inner = shape.inner * scale;
    const float outer2 = outer * outer;
    const float inner2 = inner * inner;

    const int x0 = std::max(0, int(std::floor(cx - outer)));
    const int x1 = std::min(width - 1, int(std::ceil(cx + outer)));
    const int y0 = std::max(0, int(std::floor(cy - outer)));
    const int y1 = std::min(height - 1, int(std::ceil(cy + outer)));
    if (x0 > x1 || y0 > y1) {
        return;
    }

    const uint32_t a8 = uint8_t(std::lround(shape.color.a * 255.0f));
    if (a8 == 0) {
        return;
    }
    const float a = a8 / 255.0f;
    const float inv = 1.0f - a;

    for (int y = y0; y <= y1; ++y) {
        const float dy = (y + 0.5f) - cy;
        uint32_t* row = buffer.data() + size_t(y) * size_t(width);
        for (int x = x0; x <= x1; ++x) {
            const float dx = (x + 0.5f) - cx;
            const float d2 = dx * dx + dy * dy;
            if (d2 > outer2 || d2 < inner2) {
                continue;
            }
            uint32_t& dst = row[x];
            const float dr = ((dst >> 16) & 0xff) / 255.0f;
            const float dg = ((dst >> 8) & 0xff) / 255.0f;
            const float db = (dst & 0xff) / 255.0f;
            const float da = ((dst >> 24) & 0xff) / 255.0f;
            const float nr = shape.color.r * a + dr * inv;
            const float ng = shape.color.g * a + dg * inv;
            const float nb = shape.color.b * a + db * inv;
            const float na = a + da * inv;
            const auto pack = [](float v) {
                const int i = int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
                return uint32_t(i);
            };
            dst = (pack(na) << 24) | (pack(nr) << 16) | (pack(ng) << 8) | pack(nb);
        }
    }
}

float ExtentOf(const ShapeSet& shapes) {
    float extent = 2.0f;
    for (const RectShape& r : shapes.rects) {
        extent = std::max(extent, std::max({std::fabs(r.x0), std::fabs(r.x1), std::fabs(r.y0), std::fabs(r.y1)}));
    }
    for (const RingShape& r : shapes.rings) {
        extent = std::max(extent, std::fabs(r.cx) + r.outer);
        extent = std::max(extent, std::fabs(r.cy) + r.outer);
    }
    return extent;
}

Bitmap RenderProcedural(const CrosshairConfig& config, int targetHeight) {
    float factor = config.scale > 0.01f ? config.scale : 1.0f;
    if (config.resolutionMode == kScaleWithHeight) {
        const float reference = config.referenceHeight > 1.0f ? config.referenceHeight : 1080.0f;
        factor *= std::max(targetHeight, 1) / reference;
    }
    factor = std::clamp(factor, 0.05f, 12.0f);

    const ShapeSet fill = BuildShapes(config);
    if (fill.rects.empty() && fill.rings.empty()) {
        return {};
    }
    const ShapeSet outline = (config.outline != 0 && config.outlineSize > 0.01f)
                                 ? BuildOutlineShapes(fill, config.outlineSize, FromArgb(config.outlineColor))
                                 : ShapeSet{};

    float extent = ExtentOf(fill);
    if (!outline.rects.empty() || !outline.rings.empty()) {
        extent = std::max(extent, ExtentOf(outline));
    }

    int canvas = int(std::ceil(extent * factor * kSupersample)) * 2 + kSupersample * 2;
    canvas = ((canvas + kSupersample - 1) / kSupersample) * kSupersample;
    canvas = std::clamp(canvas, kSupersample * 2, kMaxCanvas);

    const int outSize = canvas / kSupersample;
    if (outSize <= 0) {
        return {};
    }

    std::vector<uint32_t> hi(size_t(canvas) * size_t(canvas), 0u);
    const float center = canvas * 0.5f;
    const float scale = factor * kSupersample;

    for (const RectShape& r : outline.rects) {
        DrawRect(hi, canvas, canvas, center, r, scale);
    }
    for (const RingShape& r : outline.rings) {
        DrawRing(hi, canvas, canvas, center, r, scale);
    }
    for (const RectShape& r : fill.rects) {
        DrawRect(hi, canvas, canvas, center, r, scale);
    }
    for (const RingShape& r : fill.rings) {
        DrawRing(hi, canvas, canvas, center, r, scale);
    }

    Bitmap result;
    result.Reset(outSize, outSize);
    for (int y = 0; y < outSize; ++y) {
        uint32_t* dstRow = result.pixels.data() + size_t(y) * size_t(outSize);
        for (int x = 0; x < outSize; ++x) {
            uint32_t sumA = 0, sumR = 0, sumG = 0, sumB = 0;
            for (int sy = 0; sy < kSupersample; ++sy) {
                const uint32_t* srcRow = hi.data() + size_t(y * kSupersample + sy) * size_t(canvas);
                for (int sx = 0; sx < kSupersample; ++sx) {
                    const uint32_t p = srcRow[x * kSupersample + sx];
                    sumA += (p >> 24) & 0xff;
                    sumR += (p >> 16) & 0xff;
                    sumG += (p >> 8) & 0xff;
                    sumB += p & 0xff;
                }
            }
            constexpr uint32_t total = kSupersample * kSupersample;
            dstRow[x] = ((sumA / total) << 24) | ((sumR / total) << 16) | ((sumG / total) << 8) | (sumB / total);
        }
    }
    return result;
}

bool EnsureCom() {
    static thread_local bool ready = false;
    if (ready) {
        return true;
    }
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) {
        ready = true;
    }
    return ready;
}

}  // namespace

void Bitmap::Reset(int w, int h) {
    width = std::max(w, 0);
    height = std::max(h, 0);
    pixels.assign(size_t(width) * size_t(height), 0u);
}

Bitmap LoadImageFile(const std::wstring& path) {
    Bitmap result;
    if (path.empty() || !EnsureCom()) {
        return result;
    }

    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) {
        hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                WICDecodeMetadataCacheOnLoad, &decoder);
    }
    if (SUCCEEDED(hr)) {
        hr = decoder->GetFrame(0, &frame);
    }
    if (SUCCEEDED(hr)) {
        hr = factory->CreateFormatConverter(&converter);
    }
    if (SUCCEEDED(hr)) {
        hr = converter->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                   nullptr, 0.0, WICBitmapPaletteTypeCustom);
    }

    UINT width = 0, height = 0;
    if (SUCCEEDED(hr)) {
        hr = converter->GetSize(&width, &height);
    }
    if (SUCCEEDED(hr) && width > 0 && height > 0 && width <= 16384 && height <= 16384) {
        result.Reset(int(width), int(height));
        hr = converter->CopyPixels(nullptr, width * 4, UINT(result.pixels.size() * 4),
                                   reinterpret_cast<BYTE*>(result.pixels.data()));
        if (FAILED(hr)) {
            result = Bitmap{};
        }
    }

    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (factory) factory->Release();
    return result;
}

Bitmap ScaleBitmap(const Bitmap& source, int width, int height) {
    Bitmap result;
    if (source.Empty() || width <= 0 || height <= 0) {
        return result;
    }
    if (width == source.width && height == source.height) {
        return source;
    }
    result.Reset(width, height);

    const int sw = source.width;
    const int sh = source.height;
    for (int y = 0; y < height; ++y) {
        const float fy = (y + 0.5f) * float(sh) / float(height) - 0.5f;
        int y0 = int(std::floor(fy));
        float wy = fy - float(y0);
        int y1 = y0 + 1;
        if (y0 < 0) { y0 = 0; y1 = 0; wy = 0.0f; }
        if (y1 > sh - 1) { y1 = sh - 1; y0 = std::min(y0, sh - 1); wy = 0.0f; }

        uint32_t* dstRow = result.pixels.data() + size_t(y) * size_t(width);
        const uint32_t* row0 = source.pixels.data() + size_t(y0) * size_t(sw);
        const uint32_t* row1 = source.pixels.data() + size_t(y1) * size_t(sw);
        for (int x = 0; x < width; ++x) {
            const float fx = (x + 0.5f) * float(sw) / float(width) - 0.5f;
            int x0 = int(std::floor(fx));
            float wx = fx - float(x0);
            int x1 = x0 + 1;
            if (x0 < 0) { x0 = 0; x1 = 0; wx = 0.0f; }
            if (x1 > sw - 1) { x1 = sw - 1; x0 = std::min(x0, sw - 1); wx = 0.0f; }

            const uint32_t p00 = row0[x0], p10 = row0[x1], p01 = row1[x0], p11 = row1[x1];
            const float w00 = (1.0f - wx) * (1.0f - wy);
            const float w10 = wx * (1.0f - wy);
            const float w01 = (1.0f - wx) * wy;
            const float w11 = wx * wy;
            const auto mix = [&](int shift) {
                const float v = float((p00 >> shift) & 0xff) * w00 + float((p10 >> shift) & 0xff) * w10 +
                                float((p01 >> shift) & 0xff) * w01 + float((p11 >> shift) & 0xff) * w11;
                const int i = int(std::lround(std::clamp(v, 0.0f, 255.0f)));
                return uint32_t(i);
            };
            dstRow[x] = (mix(24) << 24) | (mix(16) << 16) | (mix(8) << 8) | mix(0);
        }
    }
    return result;
}

Bitmap RenderImageOverlay(const Bitmap& image, const CrosshairConfig& config, int targetHeight) {
    if (image.Empty() || targetHeight <= 0) {
        return {};
    }
    const float factor = std::max(config.scale, 0.01f) * float(targetHeight) / 1080.0f;
    int maxDimension = int(std::lround(kImageBaseSize * factor));
    maxDimension = std::clamp(maxDimension, 16, 4096);
    const int longest = std::max(image.width, image.height);
    const float scale = float(maxDimension) / float(longest);
    const int w = std::max(1, int(std::lround(image.width * scale)));
    const int h = std::max(1, int(std::lround(image.height * scale)));
    return ScaleBitmap(image, w, h);
}

Bitmap RenderOverlay(const CrosshairConfig& config, int targetHeight) {
    if (targetHeight <= 0) {
        targetHeight = 1080;
    }
    if (config.source == kSourceImage) {
        return RenderImageOverlay(LoadImageFile(GetImagePath(config)), config, targetHeight);
    }
    return RenderProcedural(config, targetHeight);
}

}  // namespace mirino
