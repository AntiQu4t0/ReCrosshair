#include "common/config.h"

#include <cwchar>

namespace mirino {

void DefaultConfig(CrosshairConfig* config) {
    if (!config) {
        return;
    }
    *config = CrosshairConfig{};
    config->inner.enabled = 1;
    config->inner.length = 8.0f;
    config->inner.thickness = 2.0f;
    config->inner.gap = 3.0f;
    config->inner.opacity = 1.0f;
    config->outer.enabled = 0;
    config->outer.length = 8.0f;
    config->outer.thickness = 2.0f;
    config->outer.gap = 3.0f;
    config->outer.opacity = 0.8f;
    config->imagePath[0] = L'\0';
}

std::wstring GetImagePath(const CrosshairConfig& config) {
    return std::wstring(config.imagePath, wcsnlen(config.imagePath, 520));
}

void SetImagePath(CrosshairConfig* config, const std::wstring& path) {
    if (!config) {
        return;
    }
    const size_t count = path.size() < 519 ? path.size() : 519;
    wmemcpy(config->imagePath, path.c_str(), count);
    config->imagePath[count] = L'\0';
}

void PublishConfig(SharedState* shared, const CrosshairConfig& config, bool visible) {
    if (!shared) {
        return;
    }
    InterlockedIncrement(&shared->revision);  //Revisione dispari: scrittura in corso.
    MemoryBarrier();
    shared->config = config;
    shared->config.magic = kConfigMagic;
    shared->config.version = kConfigVersion;
    MemoryBarrier();
    InterlockedExchange(&shared->visible, visible ? 1 : 0);
    MemoryBarrier();
    InterlockedIncrement(&shared->revision);  //Revisione pari: dato pronto.
}

bool ReadConfig(SharedState* shared, CrosshairConfig* config, bool* visible) {
    if (!shared || !config) {
        return false;
    }
    for (int attempt = 0; attempt < 16; ++attempt) {
        const LONG before = shared->revision;
        if (before & 1) {
            YieldProcessor();
            continue;
        }
        MemoryBarrier();
        const CrosshairConfig snapshot = shared->config;
        const bool isVisible = shared->visible != 0;
        MemoryBarrier();
        const LONG after = shared->revision;
        if (before == after && !(after & 1)) {
            *config = snapshot;
            if (visible) {
                *visible = isVisible;
            }
            return true;
        }
    }
    return false;
}

}  // namespace mirino
