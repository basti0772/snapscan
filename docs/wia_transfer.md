# WIA-Datenübertragung (Etappe 5)

Stand: 2026-12-12. Implementiert und mock-getestet; Live-Test mit
installiertem Treiber steht aus (`driver_installation.md`).

## Ablauf (`drvAcquireItemData`)

1. Einstellungen aus den Item-Properties lesen (`readSettings`) und
   über `translateSettings` validieren/übersetzen.
2. Format prüfen: nur `WiaImgFmt_BMP`/`TYMED_FILE` und
   `WiaImgFmt_MEMORYBMP`/`TYMED_HGLOBAL`-Puffer (siehe
   `drvGetWiaFormatInfo`, Array per `CoTaskMemAlloc` — WIA-Vertrag).
3. Exklusivität: Ist bereits ein Scan aktiv → `WIA_ERROR_BUSY`.
   Das Backend selbst serialisiert zusätzlich (Mutex); parallele
   Firmware-Uploads sind damit ausgeschlossen.
4. Transfer-Callback beschaffen (`IWiaMiniDrvTransferCallback` über
   den übergebenen `IWiaMiniDrvCallBack`), Zielstrom per
   `GetNextStream` holen.
5. Scan laufen lassen; jede Bildzeile wird gesammelt
   (`onImageLine`). Fortschritt geht als
   `WIA_TRANSFER_MSG_STATUS`/`DEVICE_STATUS` über `SendMessage`
   zurück; `S_FALSE` als Antwort setzt das Cancel-Flag der Engine.
6. Nach vollständigem Empfang BMP/DIB in den Zielstrom schreiben
   (`BmpTransfer`): 54-Byte-Datei-BMP bzw. reiner 40-Byte-DIB-Kopf
   für MEMORYBMP, Bottom-up, BGR, Zeilenpadding auf 4 Byte,
   Grau als R=G=B.
7. Abschluss: `WIA_TRANSFER_MSG_TERMINATION`; bei Abbruch enthält
   `plDevErrVal` `WIA_ERROR_USER_INTERVENTION`.

Es wird **keine** temporäre BMP-Datei angelegt und kein zweiter
Bildpuffer kopiert.

## Pufferung (Begründung)

BMP ist Bottom-up organisiert, die Engine liefert Zeilen
Top-down. Deshalb werden die Zeilen in **einem** interleaved
In-Memory-Puffer gesammelt (A4@300 dpi Farbe ≈ 26 MB) und erst
danach zeilenweise (umgekehrt) in den `IStream` geschrieben.
Das ist die einzige notwendige Vollkopie; Alternative (temporäre
Datei oder Banded-Transfer) wird bewusst nicht verwendet, weil
WIA-Apps für BMP/FILE ohnehin einen Strom erwarten und eine
Temp-Datei zusätzliche Fehlerquellen (Rechte, Aufräumen) brächte.

Maße im BMP-Kopf (Breite/Höhe) stammen aus den **tatsächlich**
gesammelten Zeilen, nicht aus der Geometrie-Vorhersage. Damit ist
die berichtete Item-Größe konsistent zur übertragenen Datei.

## Abbruch

- App sendet während des Transfers `S_FALSE` → Engine-Cancel →
  Scan-Backend stoppt kontrolliert → Abschlussmeldung mit
  `WIA_ERROR_USER_INTERVENTION`, **keine** Teildatei wird als
  Erfolg gemeldet.
- Testclient: Ctrl+C oder `--simulate-cancel-ms` löst denselben
  Pfad über `IWiaDataCallback` aus.

## Fehler→WIA-Code-Abbildung (`WiaTranslation`)

| Interne Art | WIA-Ergebnis (`plDevErrVal`/HRESULT) | Beispiele |
|---|---|---|
| `InvalidSettings` | `WIA_ERROR_INVALID_COMMAND` | dpi nicht in Liste, Intent/Depth falsch, Rechteck außerhalb |
| `UnsupportedFormat` | `WIA_ERROR_INVALID_COMMAND` | Format ≠ BMP/MEMORYBMP |
| `Busy` | `WIA_ERROR_BUSY` | paralleler Scan; Warmup-Timeout |
| `DeviceLocked` | `WIA_ERROR_DEVICE_LOCKED` | Transport `AccessDenied` (z. B. VueScan hält das Gerät) |
| `Offline` | `WIA_ERROR_OFFLINE` | Gerät nicht gefunden / Disconnect |
| `Communication` | `WIA_ERROR_DEVICE_COMMUNICATION` | I/O-Fehler |
| `FirmwareMissing` | `WIA_ERROR_GENERAL_ERROR` (+ Text) | `esfw41.bin` fehlt oder Referenz-Hash weicht ab |
| `Cancelled` | `WIA_ERROR_USER_INTERVENTION` | Benutzer/Abbruch |
| `Exception` | `WIA_ERROR_EXCEPTION_IN_DRIVER` | unerwartete C++-Ausnahme (abgefangen) |

Die Benutzertexte (`drvGetDeviceErrorStr`) nennen die Ursache
ehrlich (z. B. Firmware-Ablageort); Details stehen im Dienst-Log
(`wia_service_permissions.md`), nie in Scans oder Bildinhalten.
