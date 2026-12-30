#include "common/codes.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace mirino {
namespace {

constexpr char kDictionary[] = "ABCDEFGHJKLMNOPQRSTUVWXYZabcdefhijkmnopqrstuvwxyz23456789";
constexpr size_t kDictionarySize = 57;

std::string Trim(const std::string& value) {
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

bool StartsWith(const std::string& value, const char* prefix) {
    const size_t length = std::strlen(prefix);
    return value.size() >= length && value.compare(0, length, prefix) == 0;
}

int DictionaryIndex(char c) {
    const char* found = std::strchr(kDictionary, c);
    return found ? int(found - kDictionary) : -1;
}

// Il valore e' scritto con la cifra meno significativa per prima; i byte
// risultanti sono big-endian (byte 0 = piu' significativo).
bool Base57ToBytes(const std::string& digits, size_t byteCount, std::vector<uint8_t>* out) {
    if (!out || digits.empty()) {
        return false;
    }
    std::vector<uint8_t> little;  // accumulatore little-endian
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        const int digit = DictionaryIndex(*it);
        if (digit < 0) {
            return false;
        }
        uint32_t carry = uint32_t(digit);
        for (uint8_t& value : little) {
            const uint32_t current = uint32_t(value) * uint32_t(kDictionarySize) + carry;
            value = uint8_t(current & 0xff);
            carry = current >> 8;
        }
        while (carry != 0) {
            little.push_back(uint8_t(carry & 0xff));
            carry >>= 8;
        }
    }
    if (little.size() > byteCount) {
        return false;
    }
    out->assign(byteCount, 0);
    for (size_t i = 0; i < little.size(); ++i) {
        (*out)[byteCount - 1 - i] = little[i];
    }
    return true;
}

bool ValidChecksum(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 2) {
        return false;
    }
    uint32_t sum = 0;
    for (size_t i = 1; i < bytes.size(); ++i) {
        sum += bytes[i];
    }
    return (sum & 0xffu) == bytes[0];
}

const wchar_t* StyleName(int style) {
    switch (style) {
        case 0: return L"Dynamic Cross";
        case 1: return L"Dynamic Circle";
        case 2: return L"Dynamic Cross (Legacy)";
        case 3: return L"Static Circle";
        case 4: return L"Static Cross";
        case 5: return L"Static Cross (Shot Feedback)";
        case 6: return L"Dot Only";
        case 7: return L"Dynamic Quad";
        case 8: return L"Static Square";
        case 9: return L"Static Quad";
        default: return L"Unknown";
    }
}

CrosshairConfig ImportBase(const CrosshairConfig& base) {
    CrosshairConfig config = base;
    config.source = kSourceCode;
    config.scale = 1.0f;
    config.referenceHeight = 1080.0f;
    config.resolutionMode = kScaleWithHeight;
    config.tStyle = 0;
    config.outline = 0;
    config.outlineSize = 0.0f;
    config.outlineHalf = 0;
    config.outlineFixed = 0;
    config.splitRatio = 1.0f;
    config.outlineColor = 0xFF000000u;
    config.dotEnabled = 0;
    config.dotSize = 2.0f;
    config.dotOpacity = 1.0f;
    config.shape = kShapeCross;
    config.inner = ArmSet{};
    config.inner.enabled = 1;
    config.outer = ArmSet{};
    config.outer.enabled = 0;
    config.magic = kConfigMagic;
    config.version = kConfigVersion;
    return config;
}

// Applica lo stile CS2 (0-9) partendo dai valori grezzi del codice. rawGap e'
// gia' limitato ai range del gioco; unit converte i pixel del codice nei pixel
// di riferimento di CrosshairConfig (1080 / screenHeight).
void ApplyCs2Style(CrosshairConfig* config, int style, bool dotFlag, bool tStyle, float splitRatio,
                   int rawGap, int rawThickness, float unit) {
    style = std::clamp(style, 0, 9);
    config->shape = kShapeCross;
    config->tStyle = 0;
    config->dotEnabled = 0;
    config->dotSize = 0.0f;
    config->dotOpacity = 1.0f;
    config->splitRatio = 1.0f;

    const float gap = float(rawGap) * unit;
    const float thickness = std::max(float(rawThickness), 0.0f) * unit;
    config->inner.thickness = thickness;
    const bool dot = (dotFlag || style == 6) && rawThickness > 0;
    if (dot) {
        config->dotEnabled = 1;
        config->dotSize = thickness;
    }
    config->inner.gap = gap;

    switch (style) {
        case 0:  // Dynamic Cross: a riposo si chiude (lasciando spazio al dot)
            config->shape = kShapeCross;
            config->tStyle = tStyle ? 1 : 0;
            config->inner.gap = dot ? thickness : 0.0f;
            break;
        case 1:  // Dynamic Circle: a riposo raggio 0 (o thickness con dot)
            config->shape = kShapeCircle;
            config->inner.gap = dot ? thickness : 0.0f;
            break;
        case 2:  // Dynamic Cross (legacy)
            config->shape = kShapeCross;
            config->tStyle = tStyle ? 1 : 0;
            config->inner.gap = std::max(0.0f, gap);
            break;
        case 3:  // Static Circle: raggio minimo 1 px nel codice
            config->shape = kShapeCircle;
            config->inner.gap = std::max(1.0f, float(rawGap)) * unit;
            break;
        case 4:  // Static Cross
        case 5:  // Static Cross (shot feedback)
        case 7:  // Dynamic Quad: a riposo e' il cross normale
            config->shape = kShapeCross;
            config->tStyle = tStyle ? 1 : 0;
            config->inner.gap = std::max(0.0f, gap);
            break;
        case 6:  // Dot Only
            config->shape = kShapeDot;
            config->inner.gap = 0.0f;
            break;
        case 8:  // Static Square
            config->shape = kShapeSquare;
            config->inner.gap = std::max(0.0f, gap);
            break;
        case 9:  // Static Quad: quattro archi centrati sulle diagonali
            config->shape = kShapeQuad;
            config->inner.gap = std::max(1.0f, float(rawGap)) * unit;
            config->splitRatio = std::clamp(splitRatio, 0.0f, 1.0f);
            break;
        default:
            break;
    }
}

std::wstring FormatDetail(const wchar_t* format, ...) {
    wchar_t buffer[512];
    va_list args;
    va_start(args, format);
    vswprintf_s(buffer, format, args);
    va_end(args);
    return std::wstring(buffer);
}

// ---------------------------------------------------------------------------
// Valorant
// ---------------------------------------------------------------------------

uint32_t ValorantPalette(int index) {
    switch (index) {
        case 0: return 0xFFFFFFFFu;  // bianco
        case 1: return 0xFF00FF00u;  // verde
        case 2: return 0xFF7FFF00u;  // giallo-verde
        case 3: return 0xFFDFFF00u;  // verde-giallo
        case 4: return 0xFFFFFF00u;  // giallo
        case 5: return 0xFF00FFFFu;  // ciano
        case 6: return 0xFFFF00FFu;  // rosa
        case 7: return 0xFFFF0000u;  // rosso
        default: return 0xFFFFFFFFu;
    }
}

bool ParseHexColor(const std::string& text, uint32_t* color) {
    std::string hex = text;
    if (!hex.empty() && hex[0] == '#') {
        hex.erase(hex.begin());
    }
    if (hex.size() != 6 && hex.size() != 8) {
        return false;
    }
    for (char c : hex) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    const auto byteAt = [&](size_t offset) {
        return uint8_t(std::strtoul(hex.substr(offset, 2).c_str(), nullptr, 16));
    };
    const uint8_t r = byteAt(0);
    const uint8_t g = byteAt(2);
    const uint8_t b = byteAt(4);
    const uint8_t a = hex.size() == 8 ? byteAt(6) : 255;
    *color = MakeColor(r, g, b, a);
    return true;
}

class ValorantCode {
public:
    explicit ValorantCode(std::map<std::string, std::string> values) : values_(std::move(values)) {}

    bool Has(const std::string& key) const { return values_.find(key) != values_.end(); }

    // Le chiavi della sezione primaria che non conosciamo (errori di mira,
    // movimento, moltiplicatori, ecc.) non cambiano il mirino a riposo.

    const std::string& Text(const std::string& key, const std::string& fallback) const {
        const auto it = values_.find(key);
        return it != values_.end() ? it->second : fallback;
    }

    float Number(const std::string& key, float fallback) const {
        const auto it = values_.find(key);
        if (it == values_.end()) {
            return fallback;
        }
        char* end = nullptr;
        const float value = std::strtof(it->second.c_str(), &end);
        return (end && end != it->second.c_str() && std::isfinite(value)) ? value : fallback;
    }

    int Integer(const std::string& key, int fallback) const {
        return int(std::lround(Number(key, float(fallback))));
    }

private:
    std::map<std::string, std::string> values_;
};

ImportResult ImportValorant(const std::string& rawCode, const CrosshairConfig& base) {
    ImportResult result;
    result.source = L"VALORANT";
    result.config = ImportBase(base);

    std::vector<std::string> tokens;
    size_t start = 0;
    while (start <= rawCode.size()) {
        const size_t end = rawCode.find(';', start);
        const std::string piece = end == std::string::npos ? rawCode.substr(start) : rawCode.substr(start, end - start);
        tokens.push_back(Trim(piece));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    if (tokens.empty() || tokens[0] != "0") {
        result.detail = L"This does not look like a VALORANT code: it must start with 0.";
        return result;
    }
    // La sezione primaria P puo' mancare (es. "0" o "0;NAME;..." per il mirino
    // di default, oppure "0;p;0;s;1;P;..."); in tal caso si usano i default.
    size_t section = tokens.size();
    for (size_t t = 1; t < tokens.size(); ++t) {
        if (tokens[t] == "P") {
            section = t;
            break;
        }
    }
    size_t sectionStart = 1;
    if (section != tokens.size()) {
        sectionStart = section + 1;
    } else {
        while (sectionStart + 1 < tokens.size() &&
               (tokens[sectionStart] == "s" || tokens[sectionStart] == "p" || tokens[sectionStart] == "S")) {
            sectionStart += 2;  // opzioni avanzate prima della sezione primaria
        }
    }

    std::map<std::string, std::string> values;
    size_t i = sectionStart;
    while (i + 1 < tokens.size()) {
        const std::string& key = tokens[i];
        if (key == "A" || key == "S" || key == "P" || key == "NAME" || key.empty()) {
            break;
        }
        values[key] = tokens[i + 1];
        i += 2;
    }
    ValorantCode code(std::move(values));

    CrosshairConfig& config = result.config;
    const int colorIndex = std::clamp(code.Integer("c", 0), 0, 8);
    uint32_t color = ValorantPalette(colorIndex);
    uint32_t custom = 0;
    if (colorIndex == 8 && code.Has("u") && ParseHexColor(code.Text("u", ""), &custom)) {
        color = custom;
    }
    config.color = color;

    // Default del gioco: outline attivo 1 px, opacita' 0.5; dot spento 2 px.
    config.outline = code.Integer("h", 1) != 0 ? 1 : 0;
    config.outlineSize = std::clamp(code.Number("t", 1.0f), 0.0f, 20.0f);
    const float outlineOpacity = std::clamp(code.Number("o", 0.5f), 0.0f, 1.0f);
    config.outlineColor = MakeColor(0, 0, 0, uint8_t(std::lround(outlineOpacity * 255.0f)));
    config.outlineHalf = 0;
    config.outlineFixed = 0;

    config.dotEnabled = code.Integer("d", 0) != 0 ? 1 : 0;
    config.dotSize = std::clamp(code.Number("z", 2.0f), 0.0f, 100.0f);
    config.dotOpacity = std::clamp(code.Number("a", 1.0f), 0.0f, 1.0f);

    // Default interni: on, opacita' 0.8, lunghezza 6, spessore 2, offset 3.
    config.inner.enabled = code.Integer("0b", 1) != 0 ? 1 : 0;
    config.inner.length = std::max(code.Number("0l", 6.0f), 0.0f);
    config.inner.lengthVertical = code.Integer("0g", 0) != 0 ? std::max(code.Number("0v", 6.0f), 0.0f) : 0.0f;
    config.inner.thickness = std::clamp(code.Number("0t", 2.0f), 0.0f, 100.0f);
    config.inner.gap = code.Number("0o", 3.0f);
    config.inner.opacity = std::clamp(code.Number("0a", 0.8f), 0.0f, 1.0f);

    // Default esterni: attivi, opacita' 0.35, lunghezza 2, spessore 2, offset 10.
    config.outer.enabled = code.Integer("1b", 1) != 0 ? 1 : 0;
    config.outer.length = std::max(code.Number("1l", 2.0f), 0.0f);
    config.outer.lengthVertical = code.Integer("1g", 0) != 0 ? std::max(code.Number("1v", 2.0f), 0.0f) : 0.0f;
    config.outer.thickness = std::clamp(code.Number("1t", 2.0f), 0.0f, 100.0f);
    config.outer.gap = code.Number("1o", 10.0f);
    config.outer.opacity = std::clamp(code.Number("1a", 0.35f), 0.0f, 1.0f);

    // In Valorant le misure sono pixel assoluti: non scalano con la risoluzione.
    config.resolutionMode = kAbsolutePixels;
    config.referenceHeight = 1080.0f;
    config.shape = kShapeCross;
    config.tStyle = 0;
    config.splitRatio = 1.0f;

    result.ok = true;
    result.detail = FormatDetail(L"VALORANT · %s · lines %.1f×%.1f px · gap %.1f px",
                                 config.inner.enabled ? L"inner lines on" : L"inner lines off",
                                 config.inner.length, config.inner.thickness, config.inner.gap);
    return result;
}

// ---------------------------------------------------------------------------
// CS2 / CS:GO
// ---------------------------------------------------------------------------

ImportResult ImportLegacyV1(const std::vector<uint8_t>& b, const CrosshairConfig& base) {
    ImportResult result;
    result.source = L"CS2 (legacy v1)";
    result.config = ImportBase(base);
    CrosshairConfig& config = result.config;

    const uint8_t alphaEnabled = b[13] & 0x40;
    const uint8_t alpha = alphaEnabled ? b[7] : 255;
    config.color = MakeColor(b[4], b[5], b[6], alpha);

    const float legacyScale = 1080.0f / 480.0f;
    const float thickness = std::max(float(b[12]) / 10.0f, 0.0f) * legacyScale;
    config.inner.length = std::max(float(b[14]) / 10.0f, 0.0f) * legacyScale;
    config.inner.thickness = thickness;
    config.inner.gap = float(int8_t(b[2])) / 10.0f * legacyScale;
    config.inner.opacity = 1.0f;

    config.outline = (b[10] & 0x08) != 0 ? 1 : 0;
    config.outlineSize = std::max(float(b[3]) / 2.0f, 0.0f) * legacyScale;
    config.outlineHalf = 0;
    config.outlineFixed = 0;
    config.outlineColor = 0xFF000000u;

    // In CS:GO tutti gli stili 0-5 sono a croce: 0 default, 1 default statico,
    // 2 classic, 3 classic dinamico, 4 classic statico, 5 legacy.
    const int style = (b[13] >> 1) & 0x07;
    const bool tStyle = (b[13] & 0x80) != 0;
    const bool dot = (b[13] & 0x10) != 0 && thickness > 0.01f;
    config.shape = kShapeCross;
    config.splitRatio = 1.0f;
    config.tStyle = tStyle ? 1 : 0;
    config.dotEnabled = dot ? 1 : 0;
    config.dotSize = thickness;
    config.dotOpacity = 1.0f;
    config.referenceHeight = 1080.0f;
    config.resolutionMode = kScaleWithHeight;

    result.ok = true;
    result.detail = FormatDetail(L"CS:GO legacy v1 · style %s · gap %.1f px · lines %.1f×%.1f px",
                                 StyleName(style), config.inner.gap, config.inner.length,
                                 config.inner.thickness);
    return result;
}

ImportResult ImportLegacyV34(const std::vector<uint8_t>& b, bool v4, const CrosshairConfig& base) {
    ImportResult result;
    result.source = v4 ? L"CS2 (legacy v4)" : L"CS2 (legacy v3)";
    result.config = ImportBase(base);
    CrosshairConfig& config = result.config;

    const uint32_t bits = uint32_t(b[10]) | (uint32_t(b[11]) << 8) | (uint32_t(b[12]) << 16) |
                          (uint32_t(b[13]) << 24);
    const uint16_t screenHeight = uint16_t(b[14]) | (uint16_t(b[15]) << 8);
    if (screenHeight == 0) {
        result.detail = L"Invalid CS2 code: screen height 0.";
        return result;
    }
    const float normalize = 1080.0f / float(std::max<int>(screenHeight, 240));
    const int style = std::min(9, int(b[2] & 0x0f));
    const bool dot = (b[2] & 0x40) != 0;
    const bool tStyle = (b[2] & 0x80) != 0;
    const int outlineMode = v4 ? std::clamp(int((bits >> 28) & 0x03), 0, 2)
                               : ((b[2] & 0x20) != 0 ? 1 : 0);
    const float splitRatio = std::clamp(float((bits >> 16) & 0x7f) / 100.0f, 0.0f, 1.0f);

    config.color = MakeColor(b[3], b[4], b[5], b[6]);
    config.inner.length = std::max(float(b[8]) * normalize, 0.0f);
    config.inner.opacity = 1.0f;
    config.outlineColor = 0xFF000000u;

    ApplyCs2Style(&config, style, dot, tStyle, splitRatio, int(b[7]), int((bits >> 23) & 0x1f), normalize);

    config.outline = outlineMode != 0 ? 1 : 0;
    config.outlineHalf = outlineMode == 2 ? 1 : 0;
    config.outlineFixed = 1;
    config.outlineSize = 1.0f;
    config.referenceHeight = 1080.0f;
    config.resolutionMode = kScaleWithHeight;

    result.ok = true;
    result.detail = FormatDetail(L"%s · style %s · gap %.1f px · lines %.1f×%.1f px (from %upx)",
                                 v4 ? L"CS2 legacy v4" : L"CS2 legacy v3", StyleName(style),
                                 config.inner.gap, config.inner.length, config.inner.thickness,
                                 unsigned(screenHeight));
    return result;
}

ImportResult ImportCs2V1(const std::vector<uint8_t>& b, const CrosshairConfig& base) {
    ImportResult result;
    result.source = L"CS2 (2026)";
    result.config = ImportBase(base);
    CrosshairConfig& config = result.config;

    const uint16_t authoredHeight = uint16_t(b[2]) | (uint16_t(b[3]) << 8);
    if (authoredHeight == 0) {
        result.detail = L"Invalid CS2 code: screen height 0.";
        return result;
    }
    const uint16_t screenHeight = std::max<uint16_t>(authoredHeight, 240);
    const float normalize = 1080.0f / float(screenHeight);
    const int style = std::min(9, int(b[4] & 0x1f));
    const bool dot = (b[4] & 0x40) != 0;
    const bool tStyle = (b[4] & 0x80) != 0;
    const int outlineMode = std::clamp(int(b[13] >> 6), 0, 2);

    const uint32_t packed = uint32_t(b[18]) | (uint32_t(b[19]) << 8) | (uint32_t(b[20]) << 16) |
                            (uint32_t(b[21]) << 24);
    const float splitRatio = std::clamp(float((packed >> 21) & 0x7f) / 100.0f, 0.0f, 1.0f);
    const int rawThickness = std::min(32, int(b[13] & 0x3f));
    const int rawGap = std::clamp(int(int16_t(uint16_t(b[14]) | (uint16_t(b[15]) << 8))), -3840, 3840);
    const int rawLength = int(b[16]);

    config.color = MakeColor(b[5], b[6], b[7], b[8]);
    config.outlineColor = MakeColor(b[9], b[10], b[11], b[12]);
    config.inner.length = std::max(float(rawLength) * normalize, 0.0f);
    config.inner.opacity = 1.0f;

    ApplyCs2Style(&config, style, dot, tStyle, splitRatio, rawGap, rawThickness, normalize);

    // Contorno CS2: 1 px a schermo, indipendente dalla risoluzione; la modalita'
    // 2 e' il "half outline" (solo sopra e a sinistra).
    config.outline = outlineMode != 0 ? 1 : 0;
    config.outlineHalf = outlineMode == 2 ? 1 : 0;
    config.outlineFixed = 1;
    config.outlineSize = 1.0f;
    config.referenceHeight = 1080.0f;
    config.resolutionMode = kScaleWithHeight;

    result.ok = true;
    result.detail = FormatDetail(L"CS2 2026 · style %s · gap %.1f px · lines %.1f×%.1f px (from %upx)",
                                 StyleName(style), config.inner.gap, config.inner.length,
                                 config.inner.thickness, unsigned(screenHeight));
    return result;
}

ImportResult ImportCs2(const std::string& rawCode, const CrosshairConfig& base) {
    ImportResult result;
    std::string compact;
    compact.reserve(rawCode.size());
    for (char c : rawCode) {
        if (!std::isspace(static_cast<unsigned char>(c)) && c != '-') {
            compact.push_back(c);
        }
    }

    if (StartsWith(compact, "CSGO")) {
        const std::string digits = compact.substr(4);
        if (digits.size() != 25) {
            result.detail = L"Invalid CSGO code: 25 data characters needed.";
            return result;
        }
        std::vector<uint8_t> bytes;
        if (!Base57ToBytes(digits, 18, &bytes)) {
            result.detail = L"Invalid CSGO code: it contains characters that are not allowed.";
            return result;
        }
        if (!ValidChecksum(bytes)) {
            result.detail = L"Invalid CSGO code: wrong checksum.";
            return result;
        }
        switch (bytes[1]) {
            case 1: return ImportLegacyV1(bytes, base);
            case 3: return ImportLegacyV34(bytes, false, base);
            case 4: return ImportLegacyV34(bytes, true, base);
            case 2: result.detail = L"Version 2 of CS2 codes was never released."; return result;
            default:
                result.detail = L"Unsupported CSGO code version.";
                return result;
        }
    }

    if (StartsWith(compact, "CS") && compact.size() == 46) {
        const std::string digits = compact.substr(2);
        std::vector<uint8_t> bytes;
        if (!Base57ToBytes(digits, 32, &bytes)) {
            result.detail = L"Invalid CS2 code: it contains characters that are not allowed.";
            return result;
        }
        if (!ValidChecksum(bytes)) {
            result.detail = L"Invalid CS2 code: wrong checksum.";
            return result;
        }
        if (bytes[1] != 1) {
            result.detail = L"Unsupported new CS2 code version.";
            return result;
        }
        return ImportCs2V1(bytes, base);
    }

    result.detail = L"Unrecognized format. Paste a VALORANT code (0;P;...), "
                    L"a CS2 code (CS...) or CSGO-XXXXX-XXXXX-XXXXX-XXXXX-XXXXX.";
    return result;
}

}  // namespace

ImportResult ImportCrosshairCode(const std::string& code, const CrosshairConfig& base) {
    const std::string trimmed = Trim(code);
    if (trimmed.empty()) {
        ImportResult empty;
        empty.detail = L"No code entered.";
        return empty;
    }
    if (trimmed == "0" || StartsWith(trimmed, "0;") || trimmed.find(";P;") != std::string::npos) {
        return ImportValorant(trimmed, base);
    }
    return ImportCs2(trimmed, base);
}

}  // namespace mirino
