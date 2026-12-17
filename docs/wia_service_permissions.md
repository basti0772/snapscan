# WIA-Dienst: Pfade, Rechte, Log (Etappe 5)

Stand: 2026-12-12. **Nicht verifiziert auf dem Live-System**: Der
WIA-Dienst (`stisvc`, Konto `NT AUTHORITY\LocalService`) wurde mit
diesem Treiber noch nicht betrieben, weil keine Installation erfolgte.
Aussagen zu Rechten sind daher Plan/Auslegung aus dem Code, keine
Live-Belege.

## Was der Dienstprozess braucht

Die DLL läuft im WIA-Dienst (LocalService). Sie darf sich **nicht**
auf das Arbeitsverzeichnis, das Benutzerprofil oder die
Entwickler-Firmware (`firmware\` im Repo) verlassen.

| Ressource | Pfad | Zugriff | Wer richtet ein? |
|---|---|---|---|
| Firmware | `%ProgramData%\SnapScan-Windows\Firmware\esfw41.bin` | Lesen (nur) | Administrator kopiert die **lokale** Datei einmalig dorthin. Das Paket enthält **keine** Firmware (proprietär, nie redistributieren). |
| Logs | `%ProgramData%\SnapScan-Windows\Logs\wia-<JJJJ-MM-TT>.log` | Schreiben/Lesen/Rotieren | Legt der Logger selbst an (`WiaServiceLogger`); Fallback `%TEMP%\SnapScan-Windows\Logs`, wenn ProgramData fehlt. |
| Gerät | USB-Interface über `usbscan.sys` | Öffnen exklusiv | Bestehende Bindung; bei Belegung durch VueScan/Diag → ehrlich `DeviceLocked`. |

Der Firmware-Suchpfad des Echt-Backends ist ausschließlich
`%ProgramData%\SnapScan-Windows\Firmware` (kein Repo-Pfad, kein CWD).
Die Datei wird wie in Etappe 3 vollständig validiert (Größe,
Epson-LE16-Payloadlänge, SHA-256/Referenzgleichheit); Abweichungen
führen zu `FirmwareMissing` statt zu einem Upload-Versuch mit
falscher Datei.

## ACL-Empfehlung (wird von keinem Skript gesetzt!)

- `Firmware\`: SYSTEM und Administratoren Vollzugriff; LocalService
  (und idealerweise `Authenticated Users`) nur Lesen. **Kein Schrieb
  für den Dienst** — der Dienst muss die Datei nie ändern können.
- `Logs\`: LocalService Schreiben/Erstellen/Löschen (Rotation),
  Administratoren Vollzugriff.

Kein Skript in `driver/` ändert ACLs, das Dienstkonto, Secure Boot,
Testmodus oder Signaturprüfungen. ACLs setzt der Administrator
gegebenenfalls manuell; die genauen Schritte sind Teil der
Installations-Freigabe (`driver_installation.md`), kein Automatismus.

## Log

`WiaServiceLogger` (in `SnapScanWiaSupport`):

- Tagesdatei `wia-<JJJJ-MM-TT>.log`, Rotation bei 5 MB
  (`.1`, `.2` als ältere Stände), Flush pro Zeile.
- Protokolliert: DLL-Ladung/Initialisierung, Eigenschaften,
  Sperren, Firmwareentscheidung, Aufwärm-/Kalibrierphasen,
  Transfer/Fortschritt/Ende/Abbruch, Fehlerart + Ressourcen
  (Freigaben). **Keine** Bildinhalte, keine persönlichen Inhalte.
- Im Mock-Test (`snapscan-wia-tests`) wird derselbe Logger gegen ein
  Temp-Verzeichnis geprüft (Konfiguration, Schreiben, Rotation
  vorbereitet).

## Bekannte offene Punkte (Live-Verifikation ausstehend)

1. Ob LocalService das Gerät über die neue INF-Bindung öffnen darf
   (Interface-ACL von `usbscan.sys` ist systemweit gleich, aber
   unbelegt für *diese* Bindung).
2. Ob der Dienst das Logverzeichnis unter `%ProgramData%` anlegen
   darf (Standard: `%ProgramData%` erlaubt Dienstkonten das
   Erstellen eigener Unterordner — zu verifizieren).
3. Ob die Firmware in `%ProgramData%` für LocalService lesbar ist
   (hängt von der manuellen ACL ab, s. o.).
