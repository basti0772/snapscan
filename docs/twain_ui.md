# TWAIN-Oberfläche (Etappe 7c, Film-Erweiterung Etappe 8c)

Stand: 2026-12-16 (8c, D-021). Implementiert in `src/twain/TwainUI.cpp`
(`showTwainUi(TwainDataSource&, HWND parent)`), reine Win32-API
(`commctrl`), keine Qt-Abhängigkeit. Die DS ist auch vollständig
ohne UI steuerbar (ShowUI=FALSE, z. B. Testclient/Kopf-lose Apps).

## Aufruf

- Nur bei `DAT_USERINTERFACE/MSG_ENABLEDS` mit `ShowUI=TRUE`
  (und `CAP_UICONTROLLABLE=TRUE`).
- Modal zum aufrufenden Fenster (`EnableWindow(parent, FALSE)` während
  der Anzeige, danach Wiederherstellung + Vordergrund).
- Fenster 980×800 (8c: zwei zusätzliche Combo-Zeilen), Titel
  „SnapScan - Epson Perfection 2480 Photo (TWAIN)“.

## Bedienelemente

- **Vorschaufenster** (560×560, linker Bereich): zeigt die interne
  Vorschau (100 dpi, Grau 8 Bit, volle Fläche der gewählten Quelle:
  Flachbett 216×297 mm, Durchlicht 55×125 mm — 8c). Als Roh-Grau
  ohne Filmtyp-Interpretation, damit die Auswahl nie durch ein
  invertiertes Vorschau-Bild verfälscht wird.
  Mit der Maus aufziehbares Auswahlrechteck (gestrichelt rot);
  die Auswahl wird in einen physischen Scanrahmen (mm ab linker oberer
  Ecke, quellenabhängig gerechnet) umgesetzt; Anzeige
  „Auswahl: W × H mm ab (x, y)“ bzw. „Keine Auswahl: volle Fläche …“.
- **Quelle** (Combo, 8c): Flachbett (Auflicht) / Durchlicht (TPU, Film)
  → `ICAP_LIGHTPATH`. Wechsel verwirft Vorschau/Auswahl der alten
  Quelle und klemmt den Rahmen in die neue Fläche.
- **Filmtyp** (Combo, 8c): Positivfilm (Rohdaten) / Farbnegativ /
  S/W-Negativ (invertiert, Engine-8b-Verarbeitung) → interner
  `FilmType`. Nur auf Durchlicht wählbar; auf dem Flachbett
  deaktiviert und erzwungen PositivFilm (Negativtypen lehnt die
  Engine dort ohnehin ab).
- **Auflösung** (Combo): 50–2400 dpi aus der zentralen Capability-Tabelle
  (X=Y). Keine 800/1600/4800 dpi (ehrliche Werte der Tabelle).
- **Pixeltyp** (Combo): Farbe (RGB) / Graustufen / Schwarz-Weiß (1 Bit).
- **Tiefe** (Combo): 8 Bit / 16 Bit je Kanal; bei S/W fest „1 Bit“;
  bei NATIVE-Transfer nur 8 Bit (kein 16-Bit-Eintrag — keine stille
  Reduktion, Auswahl passt sich an Pixeltyp/Mechanismus an).
- **Transfermechanismus** (Combo): Memory / Native (DIB) / File (BMP).
- **Schieberegler**: Helligkeit (−400…400), Kontrast (−100…400),
  Gamma (0,01…4,00 in 0,01-Schritten), Schwelle (0…100, nur S/W wirksam).
- **Schaltflächen**: Vorschau, Scannen, Abbrechen.
  Während eines Scans sind Vorschau/Scannen deaktiviert; Abbrechen
  fordert den Scan-Thread zum Abbruch auf (kein erzwungenes Beenden).
- **Fortschrittsbalken** (0–1000) aus `scanProgress()` per 100-ms-Timer,
  **Statuszeile** (Bereit / Vorschau läuft / Scan läuft / Fehler mit
  Condition-Code).

## Ablauf und Zustände

1. Einstellungen werden beim Klick auf „Scannen“ über
   `TwainDataSource::setSettings()` validiert (X=Y, Tiefen/Mechanismus-
   Kombination); ungültige Kombinationen zeigen den Fehler in der
   Statuszeile und starten **keinen** Scan.
2. `startScanAsync()` startet den Scan-Thread (Zustand 5); die UI pollt
   den Fortschritt. Bei Erfolg (Bild vorhanden) schließt sich das Fenster
   mit Ergebnis TRUE → DS-Zustand 6, die App überträgt das Bild
   (die Vorschau selbst wird nie übertragen, s.
   `twain_state_machine.md`).
3. Bei Fehler/Abbruch bleibt das Fenster geöffnet, zeigt
   „Scan fehlgeschlagen/abgebrochen (TWCC=…)“ und erlaubt erneutes
   Scannen oder Schließen (Ergebnis FALSE).
4. Fenster-Schließen (X) während eines Scans fordert Abbruch an statt
   sofort zu schließen (kein Datenverlust, kein hängender Prozess).

## Grenzen

- Die UI ist bewusst schlank (kein Bildspeichern, kein Profil-Manager);
  Speichern/Exportieren ist Aufgabe der aufrufenden App (MEMORY/NATIVE/FILE).
- Vorschau deckt immer die volle Fläche der gewählten Quelle ab
  (8c); ein Teilbereichs-Scan entsteht erst durch die
  Rechteckauswahl (mm-Rahmen). Der Kopf-lose (headless) Pfad
  (`ShowUI=FALSE`) ist von der UI-Erweiterung unberührt.
- Keine Geräteanzeige jenseits des Fenstertitels (ein Gerät, fester Typ).

## Teststand

- Kompilierung x86+x64 (Debug/Release) und automatisierte DS-Tests
  (simuliert) bestanden. UI-Smoke-Test mit installierter DS
  (2026-12-14, automatisiert per BM_CLICK, simuliert):
  Fenster und Buttons erscheinen; Vorschau-Klick fand einen
  Stack-Überlauf in der Zeichnung (`BITMAPINFO.bmiColors[256]`),
  **behoben** (eigenes Palette-Struct). Fix-`.ds` am 2026-12-14 um
  20:16 nachinstalliert; Vorschau-Nachweis danach bestanden
  („Vorschau bereit.“, kein Absturz). Derselbe Smoke-Test fand
  einen zweiten UI-Befund: Der Scan-Klick meldete trotz
  erfolgreichem (simuliertem) Scan „fehlgeschlagen (TWCC=0)“, weil
  der Timer das Ergebnis nie einsammelte (`collectFinishedScan`
  läuft nur in DS-Entry-Aufrufen, die im modalen UI-Pfad ausbleiben).
  Behoben (`collectFinishedScanIfDone`, Regressionstest in
  `twain_test_main.cpp`, 115 Prüfungen). Collect-Fix-`.ds` am
  2026-12-14 um 20:54 installiert; **UI-Scan-Nachweis bestanden**
  (simuliert x86: Vorschau ok, Scannen schließt das Fenster,
  `ENABLEDS rc=0`, 261.075 B transferiert, sauberer Prozessende),
  s. `twain_application_tests.md`.
- **Modellose UI (`ModalUI=FALSE`, Fix 2026-12-14):** Fordert die
  Anwendung ein modelloses UI, läuft die Oberfläche auf eigenem
  Thread und `ENABLEDS` kehrt sofort zurück; Fertigmeldung per
  `MSG_XFERREADY` (Callback/`PROCESSEVENT`), bei Abbruch
  `MSG_CLOSEDSREQ`. Befund: IrfanView 4.76 — vorher blockierte die
  DS modal und die App holte das Bild nie ab. **Fix 2026-12-15
  installiert** (UAC Exit 0, `validate-twain.ps1` OK) +
  **IrfanView-Retest bestanden** (Einzel: Bild 2552×3507×24;
  Batch: JPG); Testclient-UI simuliert x86+x64 je Exit 0
  (`docs/twain_application_tests.md`, `HANDOVER.md` Fallstrick 15).
