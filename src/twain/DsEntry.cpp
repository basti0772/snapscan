#include "TwainDataSource.h"

namespace {

// Eine Datenquellen-Instanz je Prozess (DSM laedt die DS in den
// Prozess der Anwendung und oeffnet genau eine Instanz). Die
// eigentliche Logik liegt in TwainDataSource (unit-testbar ohne DSM).
snapscan::twain::TwainDataSource& dataSource() {
    static snapscan::twain::TwainDataSource instance;
    return instance;
}

} // namespace

extern "C" TW_UINT16 TW_CALLINGSTYLE DS_Entry(pTW_IDENTITY pOrigin, TW_UINT32 dg, TW_UINT16 dat,
                                               TW_UINT16 msg, TW_MEMREF pData) {
    // Keine C++-Ausnahme darf ueber die TWAIN-Grenze propagieren.
    try {
        return dataSource().entry(pOrigin, dg, dat, msg, pData);
    } catch (...) {
        return TWRC_FAILURE;
    }
}
