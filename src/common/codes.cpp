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
        default: return L"Sconosciuto";
    }
}

int ShapeFromStyle(int style) {
    switch (style) {
        case 1:
        case 3:
        case 9:  // gli archi del quadrante sono approssimati con un anello
            return kShapeCircle;
        case 6:
            return kShapeDot;
        case 8:
            return kShapeSquare;
        default:
            return kShapeCross;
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
    result.source = L"Valorant";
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
        result.detail = L"Non sembra un codice Valorant: deve iniziare con 0;P;.";
        return result;
    }
    size_t section = tokens.size();
    for (size_t i = 1; i < tokens.size(); ++i) {
        if (tokens[i] == "P") {
            section = i;
            break;
        }
    }
    if (section == tokens.size()) {
        result.detail = L"Codice Valorant senza sezione primaria P.";
        return result;
    }

    std::map<std::string, std::string> values;
    size_t i = section + 1;
    while (i + 1 < tokens.size()) {
        const std::string& key = tokens[i];
        if (key == "A" || key == "S" || key == "P" || key.empty()) {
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
    if (code.Has("u") && ParseHexColor(code.Text("u", ""), &custom)) {
        color = custom;
    }
    config.color = color;

    config.outline = code.Integer("h", 1) != 0 ? 1 : 0;
    config.outlineSize = std::max(code.Number("t", 1.0f), 0.0f);
    const float outlineOpacity = std::clamp(code.Number("o", 0.5f), 0.0f, 1.0f);
    config.outlineColor = MakeColor(0, 0, 0, uint8_t(std::lround(outlineOpacity * 255.0f)));

    config.dotEnabled = code.Integer("d", 0) != 0 ? 1 : 0;
    config.dotSize = std::max(code.Number("z", 2.0f), 0.0f);
    config.dotOpacity = std::clamp(code.Number("a", 1.0f), 0.0f, 1.0f);

    config.inner.enabled = code.Integer("0b", 1) != 0 ? 1 : 0;
    config.inner.length = std::max(code.Number("0l", 6.0f), 0.0f);
    config.inner.lengthVertical = code.Integer("0g", 0) != 0 ? std::max(code.Number("0v", 6.0f), 0.0f) : 0.0f;
    config.inner.thickness = std::max(code.Number("0t", 2.0f), 0.5f);
    config.inner.gap = code.Number("0o", 3.0f);
    config.inner.opacity = std::clamp(code.Number("0a", 0.8f), 0.0f, 1.0f);
    config.inner.lengthVertical = config.inner.lengthVertical > 0.0f ? config.inner.lengthVertical : 0.0f;

    config.outer.enabled = code.Integer("1b", 0) != 0 ? 1 : 0;
    config.outer.length = std::max(code.Number("1l", 6.0f), 0.0f);
    config.outer.lengthVertical = code.Integer("1g", 0) != 0 ? std::max(code.Number("1v", 6.0f), 0.0f) : 0.0f;
    config.outer.thickness = std::max(code.Number("1t", 2.0f), 0.5f);
    config.outer.gap = code.Number("1o", 3.0f);
    config.outer.opacity = std::clamp(code.Number("1a", 0.8f), 0.0f, 1.0f);

    // In Valorant le misure sono pixel assoluti: non scalano con la risoluzione.
    config.resolutionMode = kAbsolutePixels;
    config.referenceHeight = 1080.0f;
    config.shape = kShapeCross;
    config.tStyle = 0;

    result.ok = true;
    result.detail = FormatDetail(L"Valorant · %s · linee %.1f×%.1f px · gap %.1f px",
                                 config.inner.enabled ? L"linee interne attive" : L"linee interne spente",
                                 config.inner.length, config.inner.thickness, config.inner.gap);
    return result;
}

// ---------------------------------------------------------------------------
// CS2 / CS:GO
// ---------------------------------------------------------------------------

void ApplyCommonStyle(CrosshairConfig* config, int style, bool dot, bool tStyle) {
    config->shape = ShapeFromStyle(style);
    config->tStyle = tStyle ? 1 : 0;
    config->dotEnabled = (dot || style == 6) ? 1 : 0;
    config->dotSize = std::max(config->inner.thickness, 0.5f);
    config->dotOpacity = 1.0f;
    if (style == 6) {
        config->dotEnabled = 1;
    }
}

ImportResult ImportLegacyV1(const std::vector<uint8_t>& b, const CrosshairConfig& base) {
    ImportResult result;
    result.source = L"CS2 (legacy v1)";
    result.config = ImportBase(base);
    CrosshairConfig& config = result.config;

    const uint8_t alphaEnabled = b[13] & 0x40;
    const uint8_t alpha = alphaEnabled ? b[7] : 255;
    config.color = MakeColor(b[4], b[5], b[6], alpha);

    const float legacyScale = 1080.0f / 480.0f;
    config.inner.length = std::max(float(b[14]) / 10.0f, 0.0f) * legacyScale;
    config.inner.thickness = std::max(float(b[12]) / 10.0f, 0.1f) * legacyScale;
    config.inner.gap = float(int8_t(b[2])) / 10.0f * legacyScale;
    config.inner.opacity = 1.0f;

    config.outline = (b[10] & 0x08) != 0 ? 1 : 0;
    config.outlineSize = std::max(float(b[3]) / 2.0f, 0.0f) * legacyScale;
    config.outlineColor = 0xFF000000u;

    const int style = (b[13] >> 1) & 0x07;
    ApplyCommonStyle(&config, style, (b[13] & 0x10) != 0, (b[13] & 0x80) != 0);
    config.dotEnabled = (b[13] & 0x10) != 0 ? 1 : 0;
    config.referenceHeight = 1080.0f;
    config.resolutionMode = kScaleWithHeight;

    result.ok = true;
    result.detail = FormatDetail(L"CS:GO legacy v1 · stile %s · gap %.1f px · linee %.1f×%.1f px",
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
        result.detail = L"Codice CS2 non valido: altezza schermo 0.";
        return result;
    }
    const float normalize = 1080.0f / float(std::max<int>(screenHeight, 240));
    const int style = b[2] & 0x0f;
    const bool dot = (b[2] & 0x40) != 0;
    const bool tStyle = (b[2] & 0x80) != 0;
    const int outlineMode = v4 ? int((bits >> 28) & 0x03) : ((b[2] & 0x20) != 0 ? 1 : 0);

    config.color = MakeColor(b[3], b[4], b[5], b[6]);
    config.inner.gap = float(b[7]) * normalize;
    config.inner.length = std::max(float(b[8]) * normalize, 0.0f);
    config.inner.thickness = std::max(float((bits >> 23) & 0x1f) * normalize, 0.1f);
    config.inner.opacity = 1.0f;

    config.outline = outlineMode != 0 ? 1 : 0;
    config.outlineSize = 1.0f * normalize;  // "one pixel all round" nel nuovo sistema
    config.outlineColor = 0xFF000000u;

    ApplyCommonStyle(&config, style, dot, tStyle);
    config.referenceHeight = 1080.0f;
    config.resolutionMode = kScaleWithHeight;

    result.ok = true;
    result.detail = FormatDetail(L"%s · stile %s · gap %.1f px · linee %.1f×%.1f px (da %upx)",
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

    const uint16_t screenHeight = uint16_t(b[2]) | (uint16_t(b[3]) << 8);
    if (screenHeight == 0) {
        result.detail = L"Codice CS2 non valido: altezza schermo 0.";
        return result;
    }
    const float normalize = 1080.0f / float(std::max<int>(screenHeight, 240));
    const int style = b[4] & 0x1f;
    const bool dot = (b[4] & 0x40) != 0;
    const bool tStyle = (b[4] & 0x80) != 0;
    const int outlineMode = std::clamp(int(b[13] >> 6), 0, 2);

    config.color = MakeColor(b[5], b[6], b[7], b[8]);
    config.outlineColor = MakeColor(b[9], b[10], b[11], b[12]);
    config.inner.thickness = std::max(float(b[13] & 0x3f) * normalize, 0.1f);
    const int16_t rawGap = int16_t(uint16_t(b[14]) | (uint16_t(b[15]) << 8));
    config.inner.gap = float(rawGap) * normalize;
    config.inner.length = std::max(float(b[16]) * normalize, 0.0f);
    config.inner.opacity = 1.0f;

    config.outline = outlineMode != 0 ? 1 : 0;
    config.outlineSize = 1.0f * normalize;
    if (outlineMode == 2) {
        // Contorno "half": qui viene disegnato pieno, ma più sottile.
        config.outlineSize = 0.75f * normalize;
    }

    ApplyCommonStyle(&config, style, dot, tStyle);
    config.referenceHeight = 1080.0f;
    config.resolutionMode = kScaleWithHeight;

    result.ok = true;
    result.detail = FormatDetail(L"CS2 2026 · stile %s · gap %.1f px · linee %.1f×%.1f px (da %upx)",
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
            result.detail = L"Codice CSGO non valido: servono 25 caratteri utili.";
            return result;
        }
        std::vector<uint8_t> bytes;
        if (!Base57ToBytes(digits, 18, &bytes)) {
            result.detail = L"Codice CSGO non valido: contiene caratteri non ammessi.";
            return result;
        }
        if (!ValidChecksum(bytes)) {
            result.detail = L"Codice CSGO non valido: checksum errato.";
            return result;
        }
        switch (bytes[1]) {
            case 1: return ImportLegacyV1(bytes, base);
            case 3: return ImportLegacyV34(bytes, false, base);
            case 4: return ImportLegacyV34(bytes, true, base);
            case 2: result.detail = L"La versione 2 dei codici CS2 non e' mai stata pubblicata."; return result;
            default:
                result.detail = L"Versione del codice CSGO non supportata.";
                return result;
        }
    }

    if (StartsWith(compact, "CS") && compact.size() == 46) {
        const std::string digits = compact.substr(2);
        std::vector<uint8_t> bytes;
        if (!Base57ToBytes(digits, 32, &bytes)) {
            result.detail = L"Codice CS2 non valido: contiene caratteri non ammessi.";
            return result;
        }
        if (!ValidChecksum(bytes)) {
            result.detail = L"Codice CS2 non valido: checksum errato.";
            return result;
        }
        if (bytes[1] != 1) {
            result.detail = L"Versione del nuovo codice CS2 non supportata.";
            return result;
        }
        return ImportCs2V1(bytes, base);
    }

    result.detail = L"Formato non riconosciuto. Incolla un codice Valorant (0;P;...), "
                    L"CS2 (CS...) o CSGO-XXXXX-XXXXX-XXXXX-XXXXX-XXXXX.";
    return result;
}

}  // namespace

ImportResult ImportCrosshairCode(const std::string& code, const CrosshairConfig& base) {
    const std::string trimmed = Trim(code);
    if (trimmed.empty()) {
        ImportResult empty;
        empty.detail = L"Nessun codice inserito.";
        return empty;
    }
    if (StartsWith(trimmed, "0;") || trimmed.find(";P;") != std::string::npos) {
        return ImportValorant(trimmed, base);
    }
    return ImportCs2(trimmed, base);
}

}  // namespace mirino
