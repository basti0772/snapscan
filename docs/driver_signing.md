# Treibersignierung (Etappe 5)

Stand: 2026-12-12. **Das Paket ist unsigniert.** Diese Seite trennt,
was signiert sein müsste, was vorhanden ist und welche Wege offen sind.
Keine Umgehung (Testmodus, Secure-Boot-/Integritäts-Deaktivierung)
wird angeboten oder empfohlen.

## Drei verschiedene „Signaturen“

| Gegenstand | Zweck | Aktueller Zustand |
|---|---|---|
| `SnapScanWIA.dll` (eingebettete Signatur) | Integrität/Authentizität der Binary | **keine** |
| `SnapScanWIA.cat` (Katalogsignatur) | Hashes aller Paketdateien; von der INF über `CatalogFile` referenziert | CAT per `makecat.exe` (SDK) erzeugt, **unsigniert** |
| PnP-Paket auf Windows 11 x64 | Der Loader verlangt für neue Treiberpakete eine gültige Microsoft-Signatur (WHQL oder Attestation über das Partner Center, i. d. R. mit EV-/Organisationszertifikat) | **nicht vorhanden** — Installation wird abgelehnt |

Wichtig: Ein selbstsigniertes Testzertifikat (falls je eins erstellt
würde — dieses Projekt erstellt **keine** Zertifikate) ändert daran
nichts, solange der Rechner im normalen Modus läuft. Es dient nur
der Entwicklung auf einer dafür freigegebenen Testmaschine.

## Werkzeuge auf diesem Rechner

Vorhanden (Windows SDK 10.0.26100.0, x64-Binär-Ordner):
`signtool.exe`, `makecat.exe`. Nicht vorhanden: WDK mit
`Inf2Cat.exe`/`InfVerif.exe` — Microsoft empfiehlt `Inf2Cat` für
INF-Pakete; `makecat` ist für Nicht-INF-Kataloge dokumentiert. Für
dieses Paket mangels WDK der pragmatische Weg (CAT deckt die DLL ab);
mit WDK wäre `Inf2Cat` der sauberere Schritt und ist in
`build-driver.ps1` als vorhandenes-Zertifikat-Option vorgesehen
(signiert DLL + CAT, falls ein Zertifikat explizit übergeben wird).

## Ehrliche Einordnung (Blocker)

- Ohne (WHQL/Attestation-)Signatur ist Etappe 5c (Installation +
  Live-Tests A–G) auf Windows 11 x64 **blockiert** — unabhängig von
  der Codequalität. Das wird in `PROJECT_STATUS.md` offen geführt.
- Vertriebsfähig wird das Paket erst mit Zertifikatsweg über das
  Microsoft-Hardwareprogramm (Partner Center). Kosten/Prozess sind
  eine offene Entscheidung (O-006 in `DECISIONS.md`).
- Bis dahin bleibt der Nutzen von Etappe 5a/5b bestehen: kompilierter
  Minidriver, Mock-/Simulations-Tests, Testclient, Paketentwurf —
  alles ohne Systemänderung geprüft.

## Was ein künftiger Signierschritt wäre (Freigabe nötig)

1. EV-/Organisations-Code-Signing-Zertifikat beschaffen (kein
   Projekt-interner Schritt).
2. Im Partner Center Attestation/WHQL durchlaufen.
3. Mit `build-driver.ps1 -CertificatePath …` (Zertifikat liegt
   außerhalb des Repos, Passwort nur interaktiv) signieren,
   `validate-driver.ps1` muss die CAT-Verifikation bestehen.
4. Erst dann `install-driver.ps1` — mit Nutzerfreigabe.
