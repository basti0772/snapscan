#pragma once

// Win32-Bedienoberflaeche der TWAIN-Datenquelle (Etappe 7c).
// Wird nur bei MSG_ENABLEDS mit ShowUI=TRUE angezeigt; die Quelle
// funktioniert vollstaendig ohne Oberflaeche (ShowUI=FALSE).

#include <windows.h>

namespace snapscan::twain {

class TwainDataSource;

// Modaler Dialog (eigene Nachrichtenschleife). true = Scan wurde
// per Oberflaeche gestartet und ist abgeschlossen (Bild bereit),
// false = Benutzerabbruch oder Scanfehler (Details im DS-Status).
bool showTwainUi(TwainDataSource& dataSource, HWND parent);

} // namespace snapscan::twain
