# HANDOFF – DRECKSCHLEUDER

Stand: 14.12.2026 abends · Branch `first-version` (PR #1 mit `hold`) · Klang umgebaut (Hörrunde 2/3), Streifen-Logo von swtdr34mz abgenommen, 5 Drive-Typen drin.
Release 1.0.0 von swtdr34mz freigegeben (14.12. 16:51): PR #1 ohne hold, merged nach grünem Build inkl. Mac. Homepage-Karte + Manual liegen in Homepage-PR #147 (hold) – erst mergen, wenn der Release alle Plattform-Dateien hat. Danach: dann Manual auf der Homepage (Slug dreckschleuder) + Tooltips daraus, Homepage-Karte (FX), `hold` weg.

## Was es ist
Erstes Pedal für D4WN: Stereo-Overdrive mit Tape-Stufe davor und dem MASS/CHAOS-Netz aus COLLAPSE.
Kette: TAPE (Sättigung mit Hysterese, Head Bump, Wow/Flutter mit AGE) -> DRIVE (Low-End straff, Mitten-Buckel, asymmetrischer Clipper,
TONE) [beides 2x Oversampling, Half-Band 47 Taps] -> SPREAD -> Pegelangleich -> MIX -> LEVEL -> Gehörschutz.
- THE WEB: 5 Massen (Duffing-Federn), Topologie nach CHAOS (Kette -> Ring -> Stern -> Netz), Anstoß = Transienten (envF/envS, pegelunabhängig).
  Bewegt Drive (+-8 dB), Clipper-Bias, Tape-Wow und die Pan-Positionen der Bänder. MASS: Gewicht (leicht nervös, schwer langsam) + mehr Dreck.
- PUSH: Makro dn = DRIVE*(0.35+0.65 PUSH) + 0.35 PUSH + 0.12 MASS (+0.3 COLLAPSE).
- SPREAD (swtdr34mz' Wahl A+B): A = Obertöne (Bänder ab 700 Hz) dekorreliert in die Seite, wächst mit dn^0.8; B = drei Bänder (150-700, 700-2500,
  >2500 Hz) per Netz verteilt ab dn ~0.55. Pan monosummen-treu (L = M(1+p), R = M(1-p)). Seite unter 160 Hz mit 24 dB/Okt. raus -> Bass mono.
  Links/rechts unterschiedliche Bandmaschinen nur so weit, wie SPREAD es zulässt (SPREAD 0: Mono bleibt Mono).
- COLLAPSE: Momentary, Chaos voll, Kick ins Netz, +0.3 Drive; rein 30 ms, raus 0,5 s.
- ON: Crossfade 20 ms auf das um die Latenz verzögerte Original (sauberer Bypass, Test).
- Leerlauf: 0,5 s Stille -> schläft, rechnet nichts. CPU ~5 % eines Kerns (Upsampler könnte polyphas werden, halbiert das).

## Stand nach swtdr34mz' Feedback (14.12.)
- Klang war „flachbrüstig“: Limiter jetzt nur Notnetz bei -0,3 dBFS (vorher -3 = Kick platt), Pegelangleich ab 60 Hz, Tape mit Pre-/De-Emphasis,
  Head Bump 68 Hz, Wärme 260 Hz. TONE ist ein Tilt (Mitte offen). Spread fest nach Frequenz: Bass Mitte, tiefe Mitten 0.3, Mitten 0.6, Höhen 1.0.
- TYPE (5): SCREAM, OD, BLUES, GOLD, RODENT – Drehschalter in OVERDRIVE; Wechsel duckt 8 ms; alle Typen pegelgleich (Test ±4 dB).
- Logo: gelber Siebdruck-Streifen (Archivo Black, kursiv ausgespart) mittig auf Displayhöhe, Farbe in Flocken abgeplatzt – swtdr34mz: „boah geil“.
  Abgelehnt: 3D-Metallschrift, geprägt/gestanzt, Armee-Schablone, Hot-Rod/70er-Fuzz.

## 1.1 (Branch sound-1.1-main, PR mit hold bis swtdr34mz die A/B-Dateien gehört hat)
Nach dem Brief eines Kollegen (Profi-Sättigung): geprüft, gemessen, nur Messbares umgebaut. tests/measure + tools/analyse.py:
Aliasing (5,3-kHz-Sinus, Vollgas) 1.0 → 1.1: SCREAM -22→-38, OD -20→-31, BLUES -28→-40, GOLD -23→-38, RODENT -19→-26 dB.
Sub (50 Hz) bei mittlerem Drive deutlich sauberer; bei Vollgas OD/RODENT etwas schmutziger (harte Clipper fuzzen den Rest: Charakter).
Umbau: 4x Oversampling (2 Halbband-Stufen, Latenz 31 + 48), Höhen vor dem Clip -8 dB/danach halb zurück, Sub-Weiche LR4 110 Hz
um den Clip (nicht SCREAM, OD behält 80 %), Pegelangleich 3/4 in dB über ~1 s, Netz-Modulation sanfter (chaos^1.5).
Noch offen: Tape-Modell (frequenzabhängige Kompression, echte Hysterese) – erst mit swtdr34mz' echten WAVs. v0.0.0-Release (vom ersten
Workflow-Push) muss swtdr34mz von Hand löschen; auto-release.yml veröffentlicht 0.0.0 jetzt nie mehr (Vorlage für neue Repos!).

## Tests (tests/engine_tests.cpp, alle grün)
Presets endlich und <= -3 dBFS (auch heißer Eingang), Screaming-Ecken mit COLLAPSE, Bass mono (< -24 dB Seite unter 120 Hz, ist -34),
Breite wächst mit PUSH, SPREAD 0 = Mono bleibt Mono, Pegel gleich bei wenig/viel Drive (±3 dB), Bypass exakt, Schlafen/Aufwachen,
Netz bewegt sich mehr mit CHAOS, Blockgrößen identisch, 44.1/96/192 kHz, kein Knacken bei Reglersprüngen.
Hörbeispiele: `build-tests/demo out/ [eigener Loop.wav]`.

## GUI
SAUNA-Qualität (swtdr34mz' Vorgabe): Pulverlack mit Lampe rechts oben (sui::powderCoat), schwarze 7-Lappen-Glanzknöpfe, OLED hinter Rauchglas
(zeigt das Netz live mit Federn + Ring/Stern/Netz-Verbindungen und das Stereofeld mit den Bändern), 3PDT-Fußschalter aus SCHALL&RAUM
(src/ui/Metal.*, Lampe auf rechts oben gedreht). Eigene Farben: dunkles Schlamm-Oliv, Amber-LEDs/OLED. Panel 1400 x 900.
Sektionen: TAPE MACHINE, OVERDRIVE, PUSH, THE WEB, OUTPUT (Section Zoom auf allen).

## Offen
- Repo ist privat -> nur Linux-Builds. Beim Öffentlichmachen laufen Windows/Mac mit (swtdr34mz erinnern).
- Manual auf der Homepage (tools/manuals/content.py, Slug dreckschleuder), TipsText.h dann aus dem Manual erzeugen.
- Homepage-Karte (Kategorie FX), Discord-Post kommt mit dem Release.
- D4WN: Pedal dort einbinden (Performance-Effekte: COLLAPSE auf Launchkey-Pad).
- Optimierung: gemeinsamer Pedal-Rahmen in swtd-common, sobald das zweite Pedal kommt (Fußschalter, OLED, Pegelangleich, Gehörschutz).
