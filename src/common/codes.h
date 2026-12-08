#pragma once

#include "common/config.h"

#include <string>

namespace mirino {

struct ImportResult {
    bool ok = false;
    std::wstring source;   // "Valorant" oppure "CS2"
    std::wstring detail;   // descrizione esito / errore
    CrosshairConfig config;
};

// Riconosce automaticamente il formato:
//  - Valorant:  "0;P;c;5;h;0;0t;1;..."
//  - CS2 nuovo: "CS" + 44 caratteri (dal 30/09/2026)
//  - CS2/CSGO:  "CSGO-XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"
// Non modifica le preferenze di overlay (monitor, offset, modalita').
ImportResult ImportCrosshairCode(const std::string& code, const CrosshairConfig& base);

}  // namespace mirino
