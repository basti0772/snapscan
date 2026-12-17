# AGENTS.md — Verbindliche Arbeitsanweisungen für KI-Modelle

> Diese Regeln gelten für **jedes** KI-Modell und jeden KI-Anbieter gleichermaßen.
> Das Projekt darf nicht vom Gedächtnis, Chatverlauf oder Kontextfenster eines
> bestimmten Modells abhängen. Maßgeblich ist allein der Inhalt dieses
> Projektverzeichnisses.

Stand: 2026-12-11 · Projekt: `epsonscanner` (Arbeitsname = Verzeichnisname, Annahme)

## 1. Pflichtlektüre bei Sitzungsbeginn (vor jeder Implementierung)

In dieser Reihenfolge lesen und den tatsächlichen Projektzustand gegenprüfen:

1. `AGENTS.md` (diese Datei)
2. `PROJECT_STATUS.md`
3. `HANDOVER.md`
4. `ROADMAP.md`
5. Git-Status prüfen (`git status`), sofern ein Repository existiert
6. Bei Bedarf: `ARCHITECTURE.md`, `DECISIONS.md`, `TEST_STATUS.md`
7. Aktuelle Aufgabe und Entwicklungsstand nachvollziehen
8. Erst danach mit der Implementierung beginnen

Eine bereits begonnene Entwicklungsetappe wird **fortgesetzt**, nicht ohne
triftigen Grund neu begonnen. Abweichungen vom dokumentierten Stand sind in
`HANDOVER.md` zu vermerken, nicht stillschweigend zu überschreiben.

## 2. Entwicklungsregeln

- Arbeitsbereich ist ausschließlich dieses Projektverzeichnis (und ausdrücklich
  freigegebene Ressourcen). Keine Änderungen außerhalb ohne Freigabe.
- Funktionierenden Quellcode erhalten. Keine bestehenden Funktionen ohne
  ausdrückliche Freigabe löschen.
- Nur die aktuelle Aufgabe aus `ROADMAP.md` bearbeiten; keine unnötigen
  Änderungen außerhalb der Aufgabe („drive-by fixes“ nur nach Freigabe).
- Kleine, unabhängig überprüfbare Schritte. Nach jedem Schritt verifizieren
  (bauen/testen, soweit möglich) — und das Ergebnis ehrlich dokumentieren.
- **Builds immer automatisch ohne Rückfrage ausführen** (Benutzeranweisung
  2026-12-11) — nicht auf Freigabe/Klicks warten; nur Installationen mit
  UAC/Systemeingriff dürfen davon ausgenommen sein.
- **Niemals behaupten, ein Build oder Test sei erfolgreich gewesen, wenn er
  nicht tatsächlich ausgeführt wurde.** Nicht ausgeführte Prüfungen als
  „nicht durchgeführt“ kennzeichnen.
- Keine Passwörter, API-Schlüssel, Token oder Zugangsdaten in Dokumentation
  oder Quellcode speichern.
- Keine modellspezifischen Abhängigkeiten, wenn sie nicht zwingend erforderlich
  sind. Externe Werkzeuge/Abhängigkeiten in `README.md`/`DECISIONS.md` dokumentieren.
- Keine destruktiven Git-Befehle (`reset --hard`, Force-Push, `clean -f` u. ä.).
- Git-Commits, Push-Vorgänge, Tagging oder Veröffentlichungen **nur nach
  ausdrücklicher Freigabe** des Benutzers. Ein Git-Repository wird nur nach
  Freigabe initialisiert (siehe offene Entscheidung O-004 in `DECISIONS.md`).

## 3. Sprachen, Frameworks, Werkzeuge (Ist-Stand)

- **Entschieden (D-007, 2026-12-11):** **C++20 + CMake 4.4.4 + MSVC 19.44**
  (Visual Studio 2022 BuildTools 17.14), Windows SDK 10.0.26100.0. **Kein**
  WDK nötig (USBSCAN-Strukturen ABI-gleich lokal nachgebildet), kein Qt,
  keine WIA/TWAIN-Abhängigkeit in den Bibliotheken. Nur `setupapi`/`cfgmgr32`.
- **TWAIN (Etappe 7, D-016, 2026-12-14):** native Datenquellen
  `SnapScanTWAIN32/64.ds` aus derselben Quellbasis (`src/twain/`,
  offizieller Header `third_party/twain/twain.h`, TWAIN 2.4), keine
  WIA-Weiterleitung, kein Qt; `.ds` ist Benutzermodus-DLL (keine
  Signatur nötig) — Installation/Admin-Schritte nur mit Freigabe
  (§2). Skripte: `scripts/build-twain.ps1` u. a.
- **Etappe 9 (D-022, 2026-12-17):** Produktversion `0.1.0-alpha.1`
  zentral in `include/snapscan/version.h`; Release statisch `/MT`;
  nativer Win32-Installer `tools/snapscan-setup/` (`snapscan-setup.exe`,
  `asInvoker`, angehängte ZIP-Nutzlast), `tools/snapscan-system-check/`,
  Installer-Skripte `scripts/*-snapscan.ps1` + `snapscan-common.ps1`;
  Paketierung `scripts/package-release.ps1` (release-Pakete,
  `SHA256SUMS.txt`, keine Signatur, keine Firmware); GitHub Actions nur
  Build/Test/Workflow-Artefakte. Lizenz-Arbeitsannahme
  GPL-2.0-or-later (`LICENSE`, `THIRD_PARTY_NOTICES.md`); O-007 bleibt
  Veröffentlichungsblocker. Keine Sicherheits-/Signatur-/Testmodus-
  änderungen, keine Zertifikaterstellung.
- Nachgewiesen auf diesem Rechner eingerichtet (2026-12-11): Windows 11 Pro
  x64 (NT 10.0.26300.0), VS2022 BuildTools mit VC-Tools x64, SDK 10.0.26100.0,
  CMake 4.4.4 (winget, im Benutzer-PATH), Python 3.13.17, Git-Client.
  **Nicht** vorhanden/nötig: .NET, Node.js, GCC/Clang, Java, Go, Rust, WDK.
- Kompilierung/Test: CMake (VS-Generator, x64). Exakte Befehle stehen in
  `README.md` (Build) und `TEST_STATUS.md` (Tests) und werden hier nur
  referenziert, nicht dupliziert.

## 4. Einschränkungen

- **Hardware bekannt (Etappe 1 abgeschlossen):** Epson Perfection 2480 Photo (USB `VID_04B8&PID_0121`), Vollscan mit VueScan erfolgreich (Benutzerangabe). Ist-Bindung Hamrick-INF → `usbscan.sys`; Details in `docs/architecture.md`. **VueScan-Referenzinstallation und Treiberbindungen nicht verändern/entfernen** und keine Windows-Signatur-/Sicherheitseinstellungen ändern (nur mit Freigabe).
- Alle Hardwareaussagen sind bis zu einem dokumentierten Test als **ungeklärt**
  zu behandeln. Annahmen sind als solche zu kennzeichnen
  (Fakt / Annahme / ungeklärt — siehe `PROJECT_STATUS.md`).
- Vereinbarte Projektziele (`ROADMAP.md`, `DECISIONS.md`) nicht eigenmächtig ändern.

## 5. Arbeit mit Entwicklungsetappen

- Es wird jeweils an **einer** Etappe gearbeitet. Status in `ROADMAP.md` pflegen:
  `OFFEN` → `IN BEARBEITUNG` → `ABGESCHLOSSEN` bzw. `GETESTET`;
  `BLOCKIERT` nur mit Grund + benötigter Entscheidung.
- `GETESTET` nur, wenn die Abnahmekriterien tatsächlich geprüft wurden
  (Ergebnis in `TEST_STATUS.md`).
- Vor Abschluss einer Etappe: Abnahmekriterien gegenprüfen, Dokumentation
  aktualisieren, dann Status erhöhen.

## 6. Laufende Dokumentation (Pflicht, nicht erst am Sitzungsende)

| Anlass | Zu aktualisierende Datei(en) |
|---|---|
| Arbeitsschritt abgeschlossen | `HANDOVER.md`, ggf. `PROJECT_STATUS.md` |
| Wichtige technische Entscheidung | `DECISIONS.md`, ggf. `ARCHITECTURE.md` |
| Build gelaufen (ok/fehlgeschlagen) | `HANDOVER.md`, `TEST_STATUS.md` |
| Test gelaufen (ok/fehlgeschlagen) | `TEST_STATUS.md`, `HANDOVER.md` |
| Problem aufgetreten | `HANDOVER.md`, `PROJECT_STATUS.md` (bekannte Probleme) |
| Etappe beendet / bevorstehend | `ROADMAP.md`, `PROJECT_STATUS.md`, `HANDOVER.md` |
| Sitzungsende | immer `HANDOVER.md` + `PROJECT_STATUS.md` |

Dokumentation kompakt und aktuell halten — kein Sitzungsprotokoll. Löschen/
kürzen veralteter Einträge in `HANDOVER.md` ist erlaubt und erwünscht; der
aktuelle Zustand muss jederzeit ohne Chatverlauf verständlich sein.

## 7. Kontext- und Tokenmanagement

- Nur tatsächlich benötigte Quellcodedateien laden; keine unnötigen Wiederholungen.
- Keine umfangreichen Quellcodeausgaben im Chat — Ergebnisse im Projekt speichern.
- Große Aufgaben in kleine Teiletappen zerlegen. Nicht auf automatische
  Chat-Zusammenfassungen vertrauen — die Markdown-Dateien sind die Wahrheit.

## 8. Standardisierte Übergabe

### Befehl `HANDOVER` oder `KI-WECHSEL`

1. Aktuellen Arbeitsschritt an einem möglichst stabilen Punkt beenden.
2. Git-Status prüfen (falls Repo vorhanden).
3. Geeignete Builds und Tests ausführen, sofern möglich (Ergebnisse notieren).
4. Alle relevanten Dokumentationsdateien aktualisieren, besonders `HANDOVER.md`
   (inkl. nächstem konkreten Arbeitsschritt und ggf. Git-Commit-ID).
5. Keine neuen Entwicklungsaufgaben beginnen.

### Befehl `RESUME` oder `FORTSETZEN`

1. Pflichtlektüre gemäß §1 lesen.
2. Tatsächlichen Zustand des Projekts prüfen (Dateien, Git-Status, ggf. Build).
3. Mit `HANDOVER.md` abgleichen; Abweichungen feststellen und dokumentieren.
4. Entwicklung entsprechend der dokumentierten Aufgabe fortsetzen.

## 9. Sprache der Dokumentation

Deutsch (wie in diesem Repository üblich), Fachbegriffe/Bezeichner englisch,
wie im jeweiligen Kontext üblich. Datumsformat: `JJJJ-MM-TT`.
