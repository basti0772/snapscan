# TWAIN-Zustandsmaschine der Datenquelle (Etappe 7)

Stand: 2026-12-14. Die DS-Zustandsmaschine (TWAIN 2.x) ist vollständig von
der internen Scanner-Zustandsmaschine (`ScannerInitializer` in der Engine)
getrennt. Ungültige Übergänge werden mit `TWRC_FAILURE` +
`TWCC_SEQERROR` (11) abgelehnt; die App stürzt durch Scannerfehler nicht ab
(nur definierte Return-/Condition-Codes verlassen `DS_Entry`,
`DsEntry.cpp` fängt Exceptions ab).

## Zustände

| Zustand | Bedeutung | Betreten durch |
|---|---|---|
| 3 | DS geladen, geschlossen | `MSG_CLOSEDS`, Prozessstart |
| 4 | DS geöffnet (DSM hat die Quelle geöffnet) | `MSG_OPENDS` |
| 5 | DS aktiviert (UI gezeigt oder Scan läuft) | `MSG_ENABLEDS` |
| 6 | Transfer bereit (Bild liegt vor) | Scanende mit Erfolg |
| 7 | Transfer läuft | `DAT_IMAGEMEMXFER`/`DAT_IMAGENATIVEXFER`/`DAT_IMAGEFILEXFER` `MSG_GET` |

## Übergänge

- **3 → 4:** `DG_CONTROL/DAT_IDENTITY/MSG_OPENDS`. Doppeltes Öffnen →
  `TWCC_SEQERROR` (per Test belegt).
- **4 → 3:** `MSG_CLOSEDS`. Schließen ohne Öffnen → `TWCC_SEQERROR`.
- **4 → 5:** `DG_CONTROL/DAT_USERINTERFACE/MSG_ENABLEDS`.
  - `ShowUI=TRUE`: Win32-UI (`TwainUI`) wird modal gezeigt; der
    Zustandsübergang erfolgt erst nach Fensterschluss mit Ergebnis
    („Bild liegt vor“ → 6, sonst zurück nach 4 mit Fehlermeldung im
    `DAT_STATUS`).
  - `ShowUI=FALSE`: Scan startet asynchron im Hintergrund-Thread,
    Fortschritt über `scanProgress()` (UI) bzw. Polling durch die App.
- **5 → 6:** Scan erfolgreich beendet (Bild vollständig im Speicher).
  - `MSG_XFERREADY`-Ereignis über `DAT_EVENT/MSG_PROCESSEVENT` für die App.
  - `DAT_PENDINGXFERS/MSG_GET` meldet `Count=1`.
- **5 → 4:** Scan abgebrochen/fehlgeschlagen. **Kein Bild** wird geführt
  (`hasImage()==false`), `PENDINGXFERS=0` — ein fehlerhafter Scan wird nie
  als Erfolg gemeldet (per Test belegt: Abbruch → kein Bild).
- **6 → 7:** erster Transferaufruf (`MSG_GET` auf MEM/NATIVE/FILE).
- **7 → 6:** `TWRC_XFERDONE` (Bild vollständig übertragen) — danach
  bestätigt die App mit `DAT_PENDINGXFERS/MSG_ENDXFER`.
- **6 → 4:** `MSG_ENDXFER` (Bild verworfen/übernommen, Puffer freigegeben).
- **5 → 4:** `MSG_DISABLEDS` (bricht laufenden Scan sauber ab, wartet auf
  Thread-Ende).
- **Vorschau** (`runPreview`, nur intern/UI): läuft bei 100 dpi Grau 8 Bit,
  schreibt **nicht** in den Bildpuffer der DS — eine Vorschau kann nicht
  versehentlich als Endscan an die App übertragen werden (per Test belegt).

## Capability-Zugriffe je Zustand

- Zustände 3: nur `DAT_IDENTITY/MSG_GET`, `DAT_STATUS`, `DAT_STATUSUTF8`.
- Zustände 4–7: `DAT_CAPABILITY`, `DAT_PENDINGXFERS`, `DAT_SETUPMEMXFER`,
  `DAT_SETUPFILEXFER`, `DAT_EVENT`, `DAT_USERINTERFACE`.
- Zustände 5–7 zusätzlich Bilddaten:
  `DAT_IMAGEINFO`, `DAT_IMAGELAYOUT`, `DAT_IMAGEMEMXFER`,
  `DAT_IMAGENATIVEXFER`, `DAT_IMAGEFILEXFER`.

## Interne Scanner-Zustandsmaschine

Unverändert Etappe 3/4 (`ScannerInitializer`): INQUIRY-first,
Firmware-Upload bei Bedarf, `Ready`/`Error`/`Disconnected`. Die DS ruft
sie nur über das Backend (`ensureReady` vor jedem Scan) und übersetzt
Fehler in Condition-Codes. Ein Scannerfehler ändert nie den
DS-Zustandsgraphen außerhalb der oben definierten Übergänge.

## Testabdeckung (`tests/twain_test_main.cpp`, 115 Prüfungen)

Identität/`MSG_GET`, OPENDS/CLOSEDS-Sequenzfehler, ENABLEDS ohne UI,
DISABLEDS nach Abbruch, PENDINGXFERS vor/nach Scan, Vorschau ≠ Endbild.
`DS_Entry`-Aufrufe erfolgen direkt gegen das Prozess-Singleton mit
simuliertem Backend (keine Hardware, kein DSM nötig).
