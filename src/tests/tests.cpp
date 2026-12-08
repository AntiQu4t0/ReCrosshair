#include "common/codes.h"
#include "common/raster.h"

#include <objbase.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool condition, const char* name) {
    if (condition) {
        std::printf("ok   %s\n", name);
    } else {
        std::printf("FAIL %s\n", name);
        ++g_failures;
    }
}

void CheckNear(float actual, float expected, float tolerance, const char* name) {
    const bool ok = std::fabs(actual - expected) <= tolerance;
    if (!ok) {
        std::printf("FAIL %s (atteso %.3f, ottenuto %.3f)\n", name, expected, actual);
        ++g_failures;
    } else {
        std::printf("ok   %s\n", name);
    }
}

constexpr char kDictionary[] = "ABCDEFGHJKLMNOPQRSTUVWXYZabcdefhijkmnopqrstuvwxyz23456789";

std::string Base57Encode(const std::vector<unsigned char>& bytes) {
    std::vector<unsigned char> number = bytes;
    std::string digits;
    bool any = true;
    while (any) {
        any = false;
        int remainder = 0;
        for (unsigned char& value : number) {
            const int current = remainder * 256 + value;
            value = static_cast<unsigned char>(current / 57);
            remainder = current % 57;
            if (value != 0) {
                any = true;
            }
        }
        digits.push_back(kDictionary[remainder]);
    }
    while (digits.size() < 25) {
        digits.push_back(kDictionary[0]);
    }
    return digits;
}

std::string FormatLegacyCode(const std::vector<unsigned char>& bytes) {
    const std::string digits = Base57Encode(bytes);
    std::string code = "CSGO-";
    for (int group = 0; group < 5; ++group) {
        if (group != 0) {
            code.push_back('-');
        }
        code.append(digits.substr(size_t(group) * 5, 5));
    }
    return code;
}

std::vector<unsigned char> MakeLegacyV4() {
    std::vector<unsigned char> b(18, 0);
    b[1] = 4;
    b[2] = 4;                 // stile Static Cross
    b[3] = 255; b[4] = 0; b[5] = 0; b[6] = 255;
    b[7] = 5;                 // gap px
    b[8] = 7;                 // lunghezza px
    b[9] = 181;
    b[14] = 0x38; b[15] = 0x04;  // 1080
    const uint32_t bits = 3u | (20u << 7) | (5u << 12) | (0u << 16) | (2u << 23) | (1u << 28);
    b[10] = uint8_t(bits & 0xff);
    b[11] = uint8_t((bits >> 8) & 0xff);
    b[12] = uint8_t((bits >> 16) & 0xff);
    b[13] = uint8_t((bits >> 24) & 0xff);
    uint32_t sum = 0;
    for (size_t i = 1; i < b.size(); ++i) {
        sum += b[i];
    }
    b[0] = uint8_t(sum & 0xff);
    return b;
}

std::vector<unsigned char> MakeLegacyV1() {
    std::vector<unsigned char> b(18, 0);
    b[1] = 1;
    b[2] = 0xDD;              // gap -3.5 unita' (0.1)
    b[3] = 2;                 // outline 1.0 unita' (0.5)
    b[4] = 0; b[5] = 255; b[6] = 0; b[7] = 255;
    b[8] = 1;
    b[9] = 0;
    b[10] = 0x0C;             // colore 4 + outline abilitato (bit 3)
    b[11] = 0;
    b[12] = 5;                // spessore 0.5
    b[13] = 0x80 | 0x10 | (4 << 1);  // T, dot, stile 4
    b[14] = 30;               // lunghezza 3.0
    uint32_t sum = 0;
    for (size_t i = 1; i < b.size(); ++i) {
        sum += b[i];
    }
    b[0] = uint8_t(sum & 0xff);
    return b;
}

void TestValorant() {
    mirino::CrosshairConfig base;
    mirino::DefaultConfig(&base);
    base.offsetX = 12.0f;

    auto result = mirino::ImportCrosshairCode(
        "0;P;c;5;h;0;0t;1;0l;4;0o;2;0a;1;0f;0;1b;0", base);
    Check(result.ok, "Valorant: codice valido");
    Check(result.config.color == 0xFF00FFFFu, "Valorant: colore ciano");
    Check(result.config.outline == 0, "Valorant: contorni spenti (h;0)");
    CheckNear(result.config.inner.length, 4.0f, 0.001f, "Valorant: lunghezza 4");
    CheckNear(result.config.inner.thickness, 1.0f, 0.001f, "Valorant: spessore 1");
    CheckNear(result.config.inner.gap, 2.0f, 0.001f, "Valorant: gap 2");
    Check(result.config.outer.enabled == 0, "Valorant: outer spente");
    Check(result.config.resolutionMode == mirino::kAbsolutePixels, "Valorant: pixel assoluti");
    CheckNear(result.config.offsetX, 12.0f, 0.001f, "Valorant: offset preservato");

    auto defaults = mirino::ImportCrosshairCode("0;P;", base);
    Check(defaults.ok, "Valorant: codice minimo valido");
    CheckNear(defaults.config.inner.length, 6.0f, 0.001f, "Valorant: default lunghezza 6");
    CheckNear(defaults.config.inner.thickness, 2.0f, 0.001f, "Valorant: default spessore 2");
    CheckNear(defaults.config.inner.gap, 3.0f, 0.001f, "Valorant: default gap 3");
    Check(defaults.config.outline == 1, "Valorant: default outline attivo");
    CheckNear(defaults.config.dotOpacity, 1.0f, 0.001f, "Valorant: default dot opacity 1");

    auto custom = mirino::ImportCrosshairCode(
        "0;P;c;8;u;FF8000FF;0b;0;d;1;z;3;a;0.5;1b;1;1l;5;1t;2;1o;1", base);
    Check(custom.ok, "Valorant: colore custom + outer");
    Check(custom.config.color == 0xFFFF8000u, "Valorant: colore custom RGBA");
    Check(custom.config.inner.enabled == 0, "Valorant: inner spente");
    Check(custom.config.dotEnabled == 1, "Valorant: dot attivo");
    CheckNear(custom.config.dotSize, 3.0f, 0.001f, "Valorant: dot z=3");
    CheckNear(custom.config.dotOpacity, 0.5f, 0.001f, "Valorant: dot opacity 0.5");
    Check(custom.config.outer.enabled == 1, "Valorant: outer attive");
    CheckNear(custom.config.outer.length, 5.0f, 0.001f, "Valorant: outer length 5");

    auto invalid = mirino::ImportCrosshairCode("ciao", base);
    Check(!invalid.ok, "Valorant/CS2: codice sconosciuto rifiutato");
}

void TestCs2() {
    mirino::CrosshairConfig base;
    mirino::DefaultConfig(&base);

    // Vettore ufficiale del nuovo formato (cs2-v1).
    auto result = mirino::ImportCrosshairCode("CSvbPubOq37zTGqtsPTP5QTrp5CB4xFXiKRLfzJsm49ZRe", base);
    Check(result.ok, "CS2 2026: codice valido");
    if (!result.ok) {
        std::wprintf(L"     dettaglio: %s\n", result.detail.c_str());
        return;
    }
    Check(result.config.shape == mirino::kShapeCross, "CS2 2026: stile cross (2)");
    Check(result.config.dotEnabled == 1, "CS2 2026: center dot attivo");
    Check(result.config.color == 0xFFFF0000u, "CS2 2026: colore rosso opaco");
    Check(result.config.outline == 0, "CS2 2026: outline spento");
    CheckNear(result.config.inner.length, 5.0f * 1080.0f / 768.0f, 0.01f, "CS2 2026: lunghezza scalata");
    CheckNear(result.config.inner.thickness, 1.0f * 1080.0f / 768.0f, 0.01f, "CS2 2026: spessore scalato");
    CheckNear(result.config.inner.gap, 0.0f, 0.01f, "CS2 2026: gap 0");

    std::string broken = "CSvbPubOq37zTGqtsPTP5QTrp5CB4xFXiKRLfzJsm49ZRe";
    broken.back() = broken.back() == 'A' ? 'B' : 'A';
    auto checksum = mirino::ImportCrosshairCode(broken, base);
    Check(!checksum.ok, "CS2 2026: checksum errato rifiutato");

    // Legacy v4 costruito secondo la specifica dei byte.
    const std::string v4code = FormatLegacyCode(MakeLegacyV4());
    auto v4 = mirino::ImportCrosshairCode(v4code, base);
    Check(v4.ok, "CS2 legacy v4: codice valido");
    if (v4.ok) {
        CheckNear(v4.config.inner.gap, 5.0f, 0.01f, "CS2 v4: gap 5");
        CheckNear(v4.config.inner.length, 7.0f, 0.01f, "CS2 v4: lunghezza 7");
        CheckNear(v4.config.inner.thickness, 2.0f, 0.01f, "CS2 v4: spessore 2");
        Check(v4.config.outline == 1, "CS2 v4: outline attivo");
        Check(v4.config.shape == mirino::kShapeCross, "CS2 v4: stile cross");
    }

    const std::string v1code = FormatLegacyCode(MakeLegacyV1());
    auto v1 = mirino::ImportCrosshairCode(v1code, base);
    Check(v1.ok, "CS:GO legacy v1: codice valido");
    if (v1.ok) {
        CheckNear(v1.config.inner.length, 3.0f * 2.25f, 0.01f, "CS:GO v1: lunghezza 3 unita'");
        CheckNear(v1.config.inner.gap, -3.5f * 2.25f, 0.01f, "CS:GO v1: gap negativo");
        CheckNear(v1.config.inner.thickness, 0.5f * 2.25f, 0.01f, "CS:GO v1: spessore 0.5");
        Check(v1.config.tStyle == 1, "CS:GO v1: stile T");
        Check(v1.config.dotEnabled == 1, "CS:GO v1: dot attivo");
        Check(v1.config.outline == 1, "CS:GO v1: outline attivo");
    }
}

void TestImageLoading() {
    wchar_t tempDirectory[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempDirectory);
    const std::wstring path = std::wstring(tempDirectory) + L"mirino_test_image.bmp";

    constexpr int width = 16;
    constexpr int height = 16;
    const uint32_t pixelBytes = uint32_t(width * height * 3);
    unsigned char header[54] = {};
    header[0] = 'B';
    header[1] = 'M';
    const uint32_t fileSize = 54 + pixelBytes;
    const uint32_t offset = 54;
    const uint32_t infoSize = 40;
    const int32_t w = width;
    const int32_t h = height;
    const uint16_t planes = 1;
    const uint16_t bpp = 24;
    std::memcpy(header + 2, &fileSize, 4);
    std::memcpy(header + 10, &offset, 4);
    std::memcpy(header + 14, &infoSize, 4);
    std::memcpy(header + 18, &w, 4);
    std::memcpy(header + 22, &h, 4);
    std::memcpy(header + 26, &planes, 2);
    std::memcpy(header + 28, &bpp, 2);
    std::memcpy(header + 34, &pixelBytes, 4);

    std::vector<unsigned char> file(header, header + 54);
    file.reserve(54 + pixelBytes);
    for (int i = 0; i < width * height; ++i) {
        file.push_back(0);    // B
        file.push_back(0);    // G
        file.push_back(255);  // R
    }

    FILE* out = nullptr;
    _wfopen_s(&out, path.c_str(), L"wb");
    if (!out) {
        Check(false, "Immagine: file di test scritto");
        return;
    }
    std::fwrite(file.data(), 1, file.size(), out);
    std::fclose(out);

    const mirino::Bitmap image = mirino::LoadImageFile(path);
    Check(!image.Empty(), "Immagine: caricamento BMP");
    Check(image.width == width && image.height == height, "Immagine: dimensioni corrette");

    mirino::CrosshairConfig config;
    mirino::DefaultConfig(&config);
    config.source = mirino::kSourceImage;
    mirino::SetImagePath(&config, path);
    const mirino::Bitmap overlay = mirino::RenderImageOverlay(image, config, 1080);
    Check(!overlay.Empty(), "Immagine: overlay composto");
    Check(std::max(overlay.width, overlay.height) == 240, "Immagine: scala 240px @1080p");

    const mirino::Bitmap missing = mirino::LoadImageFile(std::wstring(tempDirectory) +
                                                        L"mirino_missing_file.png");
    Check(missing.Empty(), "Immagine: file inesistente rifiutato");

    DeleteFileW(path.c_str());
}

void TestRaster() {
    mirino::CrosshairConfig config;
    mirino::DefaultConfig(&config);
    config.inner.gap = 0.0f;
    config.dotEnabled = 1;
    config.dotSize = 4.0f;
    config.outline = 1;
    config.outlineSize = 1.0f;

    const mirino::Bitmap bitmap = mirino::RenderOverlay(config, 1080);
    Check(!bitmap.Empty(), "Raster: bitmap generata");
    Check(bitmap.width == bitmap.height, "Raster: bitmap quadrata");
    Check(bitmap.width >= 8 && bitmap.width <= 512, "Raster: dimensioni ragionevoli");

    if (!bitmap.Empty()) {
        const uint32_t center = bitmap.pixels[size_t(bitmap.height / 2) * size_t(bitmap.width) + size_t(bitmap.width / 2)];
        Check(((center >> 24) & 0xff) > 0, "Raster: centro opaco con dot");
        // Premultiplied: nessun canale puo' superare l'alfa.
        bool valid = true;
        for (uint32_t pixel : bitmap.pixels) {
            const uint32_t a = (pixel >> 24) & 0xff;
            if (((pixel >> 16) & 0xff) > a || ((pixel >> 8) & 0xff) > a || (pixel & 0xff) > a) {
                valid = false;
                break;
            }
        }
        Check(valid, "Raster: pixel premultiplied validi");

        const mirino::Bitmap scaled = mirino::RenderOverlay(config, 2160);
        Check(!scaled.Empty() && scaled.width > bitmap.width, "Raster: scala con la risoluzione");

        config.resolutionMode = mirino::kAbsolutePixels;
        const mirino::Bitmap absolute = mirino::RenderOverlay(config, 2160);
        Check(!absolute.Empty() && absolute.width == bitmap.width, "Raster: modalita' pixel assoluti");
    }

    mirino::CrosshairConfig empty;
    mirino::DefaultConfig(&empty);
    empty.inner.enabled = 0;
    empty.dotEnabled = 0;
    const mirino::Bitmap none = mirino::RenderOverlay(empty, 1080);
    Check(none.Empty(), "Raster: nessuna forma => bitmap vuota");
}

}  // namespace

int main() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::printf("== Test ReCrosshair ==\n");
    TestValorant();
    std::printf("\n-- CS2 --\n");
    TestCs2();
    std::printf("\n-- Immagini --\n");
    TestImageLoading();
    std::printf("\n-- Raster --\n");
    TestRaster();
    std::printf("\n%d test falliti\n", g_failures);
    CoUninitialize();
    return g_failures == 0 ? 0 : 1;
}
