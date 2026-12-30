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

std::string FormatCs2Code(const std::vector<unsigned char>& bytes) {
    std::string digits = Base57Encode(bytes);
    while (digits.size() < 44) {
        digits.push_back(kDictionary[0]);
    }
    return "CS" + digits;
}

std::vector<unsigned char> MakeCs2V1(int style, bool dot, bool tStyle, int outlineMode,
                                     int thickness, int gap, int length, int splitPercent) {
    std::vector<unsigned char> b(32, 0);
    b[1] = 1;
    b[2] = 0x38; b[3] = 0x04;  // 1080
    b[4] = uint8_t(style | (dot ? 0x40 : 0) | (tStyle ? 0x80 : 0));
    b[5] = 255; b[6] = 255; b[7] = 255; b[8] = 255;
    b[9] = 0; b[10] = 0; b[11] = 0; b[12] = 255;
    b[13] = uint8_t((thickness & 0x3f) | ((outlineMode & 0x03) << 6));
    const uint16_t rawGap = uint16_t(int16_t(gap));
    b[14] = uint8_t(rawGap & 0xff);
    b[15] = uint8_t(rawGap >> 8);
    b[16] = uint8_t(length);
    b[17] = 255;
    const uint32_t packed = uint32_t(splitPercent & 0x7f) << 21;
    for (int i = 0; i < 4; ++i) {
        b[18 + i] = uint8_t((packed >> (8 * i)) & 0xff);
    }
    b[22] = 90;  // scope dot scale 1.0
    uint32_t sum = 0;
    for (size_t i = 1; i < b.size(); ++i) {
        sum += b[i];
    }
    b[0] = uint8_t(sum & 0xff);
    return b;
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
    CheckNear(defaults.config.inner.opacity, 0.8f, 0.001f, "Valorant: default inner opacity 0.8");
    Check(defaults.config.outline == 1, "Valorant: default outline attivo");
    CheckNear(defaults.config.outlineSize, 1.0f, 0.001f, "Valorant: default outline 1px");
    Check(((defaults.config.outlineColor >> 24) & 0xff) == 128, "Valorant: default outline alpha 0.5");
    CheckNear(defaults.config.dotOpacity, 1.0f, 0.001f, "Valorant: default dot opacity 1");
    Check(defaults.config.outer.enabled == 1, "Valorant: default outer attive");
    CheckNear(defaults.config.outer.length, 2.0f, 0.001f, "Valorant: default outer length 2");
    CheckNear(defaults.config.outer.thickness, 2.0f, 0.001f, "Valorant: default outer spessore 2");
    CheckNear(defaults.config.outer.gap, 10.0f, 0.001f, "Valorant: default outer gap 10");
    CheckNear(defaults.config.outer.opacity, 0.35f, 0.001f, "Valorant: default outer opacity 0.35");
    CheckNear(defaults.config.inner.lengthVertical, 0.0f, 0.001f, "Valorant: verticale legato di default");

    auto zero = mirino::ImportCrosshairCode("0", base);
    Check(zero.ok && zero.config.color == 0xFFFFFFFFu, "Valorant: codice 0 = default");
    auto noP = mirino::ImportCrosshairCode("0;NAME;\"Test\"", base);
    Check(noP.ok, "Valorant: codice senza sezione P accettato");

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

    auto complex = mirino::ImportCrosshairCode(
        "0;p;0;s;1;P;c;8;u;11223344;h;1;t;2;o;0.4;d;1;z;4;a;0.6;0b;1;0t;3;0l;5;0g;1;0v;9;0o;4;0a;0.7;"
        "1b;1;1t;1;1l;3;1g;1;1v;7;1o;12;1a;0.25;f;0;m;1",
        base);
    Check(complex.ok, "Valorant: codice complesso valido");
    Check(complex.config.color == 0x44112233u, "Valorant: colore custom con alpha");
    CheckNear(complex.config.outlineSize, 2.0f, 0.001f, "Valorant: outline thickness 2");
    Check(((complex.config.outlineColor >> 24) & 0xff) == 102, "Valorant: outline opacity 0.4");
    Check(complex.config.dotEnabled == 1, "Valorant: dot attivo (complesso)");
    CheckNear(complex.config.dotSize, 4.0f, 0.001f, "Valorant: dot z=4");
    CheckNear(complex.config.dotOpacity, 0.6f, 0.001f, "Valorant: dot opacity 0.6");
    CheckNear(complex.config.inner.thickness, 3.0f, 0.001f, "Valorant: inner thickness 3");
    CheckNear(complex.config.inner.length, 5.0f, 0.001f, "Valorant: inner length 5");
    CheckNear(complex.config.inner.lengthVertical, 9.0f, 0.001f, "Valorant: inner verticale 9 (0g=1)");
    CheckNear(complex.config.inner.gap, 4.0f, 0.001f, "Valorant: inner offset 4");
    CheckNear(complex.config.inner.opacity, 0.7f, 0.001f, "Valorant: inner opacity 0.7");
    CheckNear(complex.config.outer.thickness, 1.0f, 0.001f, "Valorant: outer thickness 1");
    CheckNear(complex.config.outer.length, 3.0f, 0.001f, "Valorant: outer length 3");
    CheckNear(complex.config.outer.lengthVertical, 7.0f, 0.001f, "Valorant: outer verticale 7");
    CheckNear(complex.config.outer.gap, 12.0f, 0.001f, "Valorant: outer offset 12");
    CheckNear(complex.config.outer.opacity, 0.25f, 0.001f, "Valorant: outer opacity 0.25");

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

    // Vettori dalla suite della specifica cs2-v1 (valori grezzi e colori RGBA).
    auto staticCross = mirino::ImportCrosshairCode("CSyAqUtN69wWNvDFi89hfa9qHCnj5JURoPsvD99oC8V6wL", base);
    Check(staticCross.ok, "CS2 2026: vettore Static Cross valido");
    if (staticCross.ok) {
        Check(staticCross.config.shape == mirino::kShapeCross, "CS2 2026: stile 4 cross");
        Check(staticCross.config.color == 0xFF00FF87u, "CS2 2026: colore RGBA esatto");
        CheckNear(staticCross.config.inner.gap, 3.0f, 0.001f, "CS2 2026: gap 3");
        CheckNear(staticCross.config.inner.thickness, 3.0f, 0.001f, "CS2 2026: spessore 3");
        CheckNear(staticCross.config.inner.length, 8.0f, 0.001f, "CS2 2026: lunghezza 8");
        Check(staticCross.config.outline == 0, "CS2 2026: outline 0");
        Check(staticCross.config.dotEnabled == 0, "CS2 2026: dot spento");
    }
    auto stretched = mirino::ImportCrosshairCode("CSCTWJSVydL9ecJ292AFNuNd7tj4qfJTDzV34iQqryCjhj", base);
    Check(stretched.ok, "CS2 2026: vettore 960px valido");
    if (stretched.ok) {
        Check(stretched.config.shape == mirino::kShapeCross, "CS2 2026: stile 5 cross");
        Check(stretched.config.dotEnabled == 1, "CS2 2026: dot attivo");
        Check(stretched.config.color == 0xFF00E5FFu, "CS2 2026: colore 960px");
        CheckNear(stretched.config.inner.length, 3.0f * 1080.0f / 960.0f, 0.01f, "CS2 2026: normalizzazione 960px");
        CheckNear(stretched.config.inner.thickness, 1.0f * 1080.0f / 960.0f, 0.01f, "CS2 2026: spessore 960px scalato");
    }
    auto smallScreen = mirino::ImportCrosshairCode("CSqvLJtn4UrvzStpGJP9PjwVCYhsA44tkbwDWbeiLZKGhF", base);
    Check(smallScreen.ok, "CS2 2026: vettore 960px (2)");
    if (smallScreen.ok) {
        CheckNear(smallScreen.config.inner.gap, 1.0f * 1080.0f / 960.0f, 0.01f, "CS2 2026: gap 1 da 960px");
        CheckNear(smallScreen.config.inner.thickness, 2.0f * 1080.0f / 960.0f, 0.01f, "CS2 2026: spessore 2 da 960px");
        CheckNear(smallScreen.config.inner.length, 2.0f * 1080.0f / 960.0f, 0.01f, "CS2 2026: lunghezza 2 da 960px");
    }
    auto quad = mirino::ImportCrosshairCode("CSAB6Oby2JUDOrBRy4jRcsR6JOQdhbszKF9GuKQGhKVwAc", base);
    Check(quad.ok, "CS2 2026: vettore Static Quad valido");
    if (quad.ok) {
        Check(quad.config.shape == mirino::kShapeQuad, "CS2 2026: stile 9 quad");
        Check(quad.config.color == 0xC80A141Eu, "CS2 2026: colore con alpha");
        Check(quad.config.outlineColor == 0x8028323Cu, "CS2 2026: outline color RGBA");
        Check(quad.config.outline == 1, "CS2 2026: outline attivo");
        Check(quad.config.outlineHalf == 1, "CS2 2026: outline mode 2 = half");
        Check(quad.config.outlineFixed == 1, "CS2 2026: outline fisso 1px");
        CheckNear(quad.config.outlineSize, 1.0f, 0.001f, "CS2 2026: outline 1px");
        CheckNear(quad.config.splitRatio, 0.63f, 0.001f, "CS2 2026: split ratio 0.63");
        CheckNear(quad.config.inner.gap, 0.75f, 0.001f, "CS2 2026: quad gap minimo 1px sorgente");
        CheckNear(quad.config.inner.thickness, 9.0f, 0.001f, "CS2 2026: spessore normalizzato 1440px");
        CheckNear(quad.config.inner.length, 255.0f * 0.75f, 0.01f, "CS2 2026: lunghezza 255");
    }

    // Stili dinamici e forme costruite secondo i bit del formato cs2-v1.
    auto style0 = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(0, true, false, 1, 4, 9, 8, 100)), base);
    Check(style0.ok && style0.config.shape == mirino::kShapeCross, "CS2 2026: stile 0 cross");
    CheckNear(style0.config.inner.gap, 4.0f, 0.001f, "CS2 2026: stile 0 a riposo gap=spessore con dot");
    Check(style0.config.dotEnabled == 1, "CS2 2026: stile 0 dot");
    CheckNear(style0.config.dotSize, 4.0f, 0.001f, "CS2 2026: dot = spessore");
    auto style0NoDot = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(0, false, false, 1, 4, 9, 8, 100)), base);
    CheckNear(style0NoDot.config.inner.gap, 0.0f, 0.001f, "CS2 2026: stile 0 senza dot gap 0");
    auto style1 = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(1, false, false, 1, 3, 7, 8, 100)), base);
    Check(style1.ok && style1.config.shape == mirino::kShapeCircle, "CS2 2026: stile 1 cerchio");
    CheckNear(style1.config.inner.gap, 0.0f, 0.001f, "CS2 2026: stile 1 raggio a riposo 0");
    auto style1Dot = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(1, true, false, 1, 3, 7, 8, 100)), base);
    CheckNear(style1Dot.config.inner.gap, 3.0f, 0.001f, "CS2 2026: stile 1 con dot raggio=spessore");
    auto style3 = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(3, false, false, 1, 3, -5, 8, 100)), base);
    Check(style3.ok && style3.config.shape == mirino::kShapeCircle, "CS2 2026: stile 3 cerchio");
    CheckNear(style3.config.inner.gap, 1.0f, 0.001f, "CS2 2026: stile 3 raggio minimo 1px");
    auto style6 = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(6, false, false, 0, 3, 0, 0, 0)), base);
    Check(style6.ok && style6.config.shape == mirino::kShapeDot, "CS2 2026: stile 6 solo dot");
    Check(style6.config.dotEnabled == 1, "CS2 2026: stile 6 dot attivo");
    CheckNear(style6.config.dotSize, 3.0f, 0.001f, "CS2 2026: stile 6 dot = spessore");
    auto style7 = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(7, false, false, 1, 2, 5, 8, 100)), base);
    Check(style7.ok && style7.config.shape == mirino::kShapeCross, "CS2 2026: stile 7 cross a riposo");
    CheckNear(style7.config.inner.gap, 5.0f, 0.001f, "CS2 2026: stile 7 gap 5");
    auto style8 = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(8, false, false, 1, 2, 4, 8, 100)), base);
    Check(style8.ok && style8.config.shape == mirino::kShapeSquare, "CS2 2026: stile 8 quadrato");
    CheckNear(style8.config.inner.gap, 4.0f, 0.001f, "CS2 2026: stile 8 gap 4");
    auto style9 = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(9, false, false, 2, 2, 5, 8, 50)), base);
    Check(style9.ok && style9.config.shape == mirino::kShapeQuad, "CS2 2026: stile 9 quad");
    CheckNear(style9.config.splitRatio, 0.5f, 0.001f, "CS2 2026: stile 9 split 0.5");
    Check(style9.config.outline == 1 && style9.config.outlineHalf == 1, "CS2 2026: outline half");
    Check(style9.config.outlineFixed == 1 && style9.config.outlineHalf == 1, "CS2 2026: outline fisso e half");
    auto style9Full = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(9, false, false, 1, 2, 5, 8, 127)), base);
    CheckNear(style9Full.config.splitRatio, 1.0f, 0.001f, "CS2 2026: split ratio limitato a 1");
    auto thickClamp = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(4, false, false, 0, 63, 0, 8, 100)), base);
    CheckNear(thickClamp.config.inner.thickness, 32.0f, 0.001f, "CS2 2026: spessore limitato a 32");
    auto negClamp = mirino::ImportCrosshairCode(FormatCs2Code(MakeCs2V1(4, false, false, 0, 2, -5000, 8, 100)), base);
    CheckNear(negClamp.config.inner.gap, 0.0f, 0.001f, "CS2 2026: gap negativo clampato a 0 nel cross");

    // Legacy v4 costruito secondo la specifica dei byte.
    const std::string v4code = FormatLegacyCode(MakeLegacyV4());
    auto v4 = mirino::ImportCrosshairCode(v4code, base);
    Check(v4.ok, "CS2 legacy v4: codice valido");
    if (v4.ok) {
        CheckNear(v4.config.inner.gap, 5.0f, 0.01f, "CS2 v4: gap 5");
        CheckNear(v4.config.inner.length, 7.0f, 0.01f, "CS2 v4: lunghezza 7");
        CheckNear(v4.config.inner.thickness, 2.0f, 0.01f, "CS2 v4: spessore 2");
        Check(v4.config.outline == 1, "CS2 v4: outline attivo");
        Check(v4.config.outlineFixed == 1 && v4.config.outlineHalf == 0, "CS2 v4: outline 1px pieno");
        Check(v4.config.shape == mirino::kShapeCross, "CS2 v4: stile cross");
    }

    // Vettore legacy v3 "dot only" (stile 6) dalla suite della specifica.
    auto v3dot = mirino::ImportCrosshairCode("CSGO-MnUCC-89iG7-2cVar-wy7Yn-amCpF", base);
    Check(v3dot.ok, "CS2 legacy v3: codice valido");
    if (v3dot.ok) {
        Check(v3dot.config.shape == mirino::kShapeDot, "CS2 legacy v3: stile 6 dot");
        Check(v3dot.config.dotEnabled == 1, "CS2 legacy v3: dot attivo");
        CheckNear(v3dot.config.dotSize, 3.0f, 0.01f, "CS2 legacy v3: dot = spessore");
    }
    // Vettore legacy v4 stile 8 (Static Square) con dot e outline pieno.
    auto v4square = mirino::ImportCrosshairCode("CSGO-G8oAC-RyvWc-Hi3CZ-voSwn-QJbfE", base);
    Check(v4square.ok, "CS2 legacy v4: codice Static Square valido");
    if (v4square.ok) {
        Check(v4square.config.shape == mirino::kShapeSquare, "CS2 legacy v4: stile 8 quadrato");
        Check(v4square.config.dotEnabled == 1, "CS2 legacy v4: dot attivo");
        CheckNear(v4square.config.inner.gap, 25.0f * 1080.0f / 768.0f, 0.02f, "CS2 legacy v4: gap scalato");
        CheckNear(v4square.config.inner.thickness, 20.0f * 1080.0f / 768.0f, 0.02f, "CS2 legacy v4: spessore scalato");
        Check(v4square.config.outline == 1 && v4square.config.outlineHalf == 0, "CS2 legacy v4: outline pieno");
    }

    const std::string v1code = FormatLegacyCode(MakeLegacyV1());
    auto v1 = mirino::ImportCrosshairCode(v1code, base);
    Check(v1.ok, "CS:GO legacy v1: codice valido");
    if (v1.ok) {
        CheckNear(v1.config.inner.length, 3.0f * 2.25f, 0.01f, "CS:GO v1: lunghezza 3 unita'");
        CheckNear(v1.config.inner.gap, -3.5f * 2.25f, 0.01f, "CS:GO v1: gap negativo");
        CheckNear(v1.config.inner.thickness, 0.5f * 2.25f, 0.01f, "CS:GO v1: spessore 0.5");
        Check(v1.config.tStyle == 1, "CS:GO v1: stile T");
        Check(v1.config.shape == mirino::kShapeCross, "CS:GO v1: stile 4 = cross (non cerchio)");
        Check(v1.config.dotEnabled == 1, "CS:GO v1: dot attivo");
        CheckNear(v1.config.dotSize, 0.5f * 2.25f, 0.01f, "CS:GO v1: dot = spessore");
        Check(v1.config.outline == 1, "CS:GO v1: outline attivo");
        Check(v1.config.outlineFixed == 0 && v1.config.outlineHalf == 0, "CS:GO v1: outline scalato pieno");
    }
    auto v1style3 = mirino::ImportCrosshairCode("CSGO-LibdP-VCVEd-ESayK-rSivi-2UBtG", base);
    Check(v1style3.ok, "CS:GO legend v1 stile 3 valido");
    if (v1style3.ok) {
        Check(v1style3.config.shape == mirino::kShapeCross, "CS:GO v1: stile 3 = cross");
        Check(v1style3.config.color == 0xFF32FA32u, "CS:GO v1: alpha disattivato => opaco");
        Check(v1style3.config.outline == 0, "CS:GO v1: outline spento");
        Check(v1style3.config.dotEnabled == 0, "CS:GO v1: dot spento");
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

int CountVisible(const mirino::Bitmap& bitmap) {
    int count = 0;
    for (uint32_t pixel : bitmap.pixels) {
        if (((pixel >> 24) & 0xff) > 0) {
            ++count;
        }
    }
    return count;
}

void TestComplexRendering() {
    mirino::CrosshairConfig quad;
    mirino::DefaultConfig(&quad);
    quad.source = mirino::kSourceCode;
    quad.resolutionMode = mirino::kAbsolutePixels;
    quad.scale = 1.0f;
    quad.shape = mirino::kShapeQuad;
    quad.inner.gap = 10.0f;
    quad.inner.thickness = 2.0f;
    quad.inner.length = 0.0f;
    quad.inner.opacity = 1.0f;
    quad.dotEnabled = 0;
    quad.outer.enabled = 0;
    quad.outline = 0;
    quad.splitRatio = 1.0f;
    const mirino::Bitmap full = mirino::RenderOverlay(quad, 1080);
    quad.splitRatio = 0.5f;
    const mirino::Bitmap half = mirino::RenderOverlay(quad, 1080);
    Check(!full.Empty() && !half.Empty(), "Raster: archi quad disegnati");
    const int fullCount = CountVisible(full);
    const int halfCount = CountVisible(half);
    Check(fullCount > 0 && halfCount > fullCount * 3 / 10 && halfCount < fullCount * 7 / 10,
          "Raster: split ratio 0.5 dimezza gli archi");

    // Il contorno half copre solo sopra e a sinistra: il suo ingombro e' asimmetrico.
    mirino::CrosshairConfig dot;
    mirino::DefaultConfig(&dot);
    dot.source = mirino::kSourceCode;
    dot.resolutionMode = mirino::kAbsolutePixels;
    dot.scale = 1.0f;
    dot.shape = mirino::kShapeDot;
    dot.inner.enabled = 0;
    dot.outer.enabled = 0;
    dot.dotEnabled = 1;
    dot.dotSize = 10.0f;
    dot.dotOpacity = 1.0f;
    dot.color = 0xFFFFFFFFu;
    dot.outline = 1;
    dot.outlineSize = 2.0f;
    dot.outlineColor = 0xFF000000u;
    dot.outlineHalf = 1;
    const mirino::Bitmap halfOutline = mirino::RenderOverlay(dot, 1080);
    dot.outlineHalf = 0;
    const mirino::Bitmap fullOutline = mirino::RenderOverlay(dot, 1080);
    Check(!halfOutline.Empty() && !fullOutline.Empty(), "Raster: half outline generato");
    if (!halfOutline.Empty() && !fullOutline.Empty()) {
        struct Bounds {
            int minX, maxX, minY, maxY;
        };
        const auto boundsOf = [](const mirino::Bitmap& bitmap) {
            Bounds b{bitmap.width, -1, bitmap.height, -1};
            for (int y = 0; y < bitmap.height; ++y) {
                for (int x = 0; x < bitmap.width; ++x) {
                    const uint32_t p = bitmap.pixels[size_t(y) * size_t(bitmap.width) + size_t(x)];
                    if (((p >> 24) & 0xff) > 0) {
                        b.minX = std::min(b.minX, x);
                        b.maxX = std::max(b.maxX, x);
                        b.minY = std::min(b.minY, y);
                        b.maxY = std::max(b.maxY, y);
                    }
                }
            }
            return b;
        };
        const Bounds halfBounds = boundsOf(halfOutline);
        const Bounds fullBounds = boundsOf(fullOutline);
        // Stesso bordo sinistro/alto, ma niente contorno a destra e in basso.
        Check(halfBounds.minX == fullBounds.minX && halfBounds.minY == fullBounds.minY &&
                  halfBounds.maxX < fullBounds.maxX && halfBounds.maxY < fullBounds.maxY,
              "Raster: half outline solo sopra/sinistra");
    }

    // Outline fisso: a 2160p resta 1 px a schermo invece di scalare con la geometria.
    mirino::CrosshairConfig fixed;
    mirino::DefaultConfig(&fixed);
    fixed.source = mirino::kSourceCode;
    fixed.shape = mirino::kShapeDot;
    fixed.resolutionMode = mirino::kScaleWithHeight;
    fixed.referenceHeight = 1080.0f;
    fixed.inner.enabled = 0;
    fixed.outer.enabled = 0;
    fixed.dotEnabled = 1;
    fixed.dotSize = 20.0f;
    fixed.dotOpacity = 1.0f;
    fixed.color = 0xFFFFFFFFu;
    fixed.outline = 1;
    fixed.outlineSize = 1.0f;
    fixed.outlineFixed = 1;
    fixed.outlineColor = 0xFF000000u;
    const mirino::Bitmap fixed2160 = mirino::RenderOverlay(fixed, 2160);
    fixed.outlineFixed = 0;
    const mirino::Bitmap scaled2160 = mirino::RenderOverlay(fixed, 2160);
    Check(!fixed2160.Empty() && !scaled2160.Empty(), "Raster: outline fisso generato");
    if (!fixed2160.Empty() && !scaled2160.Empty()) {
        const auto visibleWidth = [](const mirino::Bitmap& bitmap) {
            int minX = bitmap.width, maxX = -1;
            for (int y = 0; y < bitmap.height; ++y) {
                for (int x = 0; x < bitmap.width; ++x) {
                    const uint32_t p = bitmap.pixels[size_t(y) * size_t(bitmap.width) + size_t(x)];
                    if (((p >> 24) & 0xff) > 0) {
                        minX = std::min(minX, x);
                        maxX = std::max(maxX, x);
                    }
                }
            }
            return std::max(0, maxX - minX + 1);
        };
        const int fixedWidth = visibleWidth(fixed2160);
        const int scaledWidth = visibleWidth(scaled2160);
        Check(scaledWidth - fixedWidth >= 1 && scaledWidth - fixedWidth <= 3,
              "Raster: outline fisso non scala con la risoluzione");
    }

    // Un colore semitrasparente non viene scurito dove i contorni si sovrappongono.
    mirino::CrosshairConfig alpha;
    mirino::DefaultConfig(&alpha);
    alpha.source = mirino::kSourceCode;
    alpha.resolutionMode = mirino::kAbsolutePixels;
    alpha.inner.gap = 0.0f;
    alpha.inner.length = 6.0f;
    alpha.inner.thickness = 2.0f;
    alpha.dotEnabled = 1;
    alpha.dotSize = 6.0f;
    alpha.outline = 0;
    alpha.color = 0x80FFFFFFu;
    const mirino::Bitmap blended = mirino::RenderOverlay(alpha, 1080);
    bool alphaOk = !blended.Empty();
    if (alphaOk) {
        int maxAlpha = 0;
        for (uint32_t pixel : blended.pixels) {
            maxAlpha = std::max(maxAlpha, int((pixel >> 24) & 0xff));
        }
        alphaOk = maxAlpha <= 129;
    }
    Check(alphaOk, "Raster: layer uniti senza doppio alpha");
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
    std::printf("\n-- Raster complesso --\n");
    TestComplexRendering();
    std::printf("\n%d test falliti\n", g_failures);
    CoUninitialize();
    return g_failures == 0 ? 0 : 1;
}
