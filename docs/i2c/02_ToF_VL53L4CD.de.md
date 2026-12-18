# ToF-Sensor VL53L4CD: weitere Anwendung des I2C-Busses

[English](02_ToF_VL53L4CD.md)

> Umgezogen am 2026-12-18 aus hardware3Driver `doc/05_TOF_Sensor.md`
> (dort Commit 8d98906).

**Firmware-Treiber geschrieben, ungetestet; der Rest ist Planung** (Stand
2026-12-18). Sensor VL53L4CD bestellt. Die Firmware-Seite (§5) ist jetzt der
Treiber `vl53l4cd` der allgemeinen Sensor-Erweiterung (`04_Sensors.de.md`),
gebaut auf Zweig `v4.0.0-i2c`, noch auf keinem Board gelaufen. Offene
Entscheide T1–T7 in §11; geplant wird mit den Vorschlägen als vorläufiger
Annahme.

**Kurzfassung.** Der VL53L4CD kommt an J16, an denselben I2C-Bus wie der
Lagesensor (§3). Mit M260/M261 allein lässt er sich nur *lesen*, nicht
einrichten: Seine Register haben 16-bit-Adressen, ein Schreibbefehl braucht
3 Bytes, `M260` kann 2. Deshalb startet der Treiber `vl53l4cd` der
allgemeinen Sensor-Erweiterung `FluidNC/src/Sensors/` im Fork-Zweig
`v4.0.0-i2c` den Sensor selbst, misst im Hintergrund und meldet Messwerte
als Zeilen `[SNS:vl53l4cd,…]` (§5, `04_Sensors.de.md`). Der
Driver ordnet jeder Messung die Armstellung zu und rechnet den Punkt im
Raum (§6). Scan-Modus und Arbeitsbetrieb liegen im Driver bzw. in einer App,
nicht in FluidNC (§7). Aktualisiert wird nur das Board `hand`, über WLAN
(`/updatefw`, §8).

---

## 1 Ziel und Ablauf

Der Roboter (oder was ein hardware3Driver sonst steuert) kennt zwei
Betriebsarten:

| Betriebsart | Bewegungen dienen | Sensor |
|---|---|---|
| **Scan** | nur dem Erfassen der Umgebung: Wege so gewählt, dass der Sensor die Umgebung gut sieht (§7.2) | misst laufend, Driver sammelt Punkte |
| **Arbeitsbetrieb** | der eigentlichen Aufgabe (Programme, Befehle) | aus oder nur auf Abruf |

Ablauf: Start → **Scan** → Umgebungskarte fertig → **Arbeitsbetrieb**.
Ergibt sich im Arbeitsbetrieb eine Pause (Warteschlange leer, kein Programm
läuft), kann ein **Nach-Scan** eines Teilbereichs laufen; er bricht ab,
sobald wieder ein Arbeitsbefehl kommt (§7.3).

## 2 Sensor VL53L4CD

| Grösse | Wert | Quelle |
|---|---|---|
| Messbereich | 1–1300 mm | ST, Datenblatt |
| Genauigkeit | ±7 mm (Anzeige in 1 mm) | ST |
| Sichtfeld | 18° → Messfleck ≈ 9.5 cm bei 30 cm, ≈ 19 cm bei 60 cm | ST, gerechnet `2·d·tan 9°` |
| Messzeit (timing budget) | 10–200 ms, Messrate bis 100 Hz | ULD `SetRangeTiming` |
| Versorgung | 2.6–3.5 V (Chip); Breakout-Platinen meist mit Regler bis 5 V | ST, Breakout |
| I2C | Adresse **0x29** (dezimal 41), **16-bit-Registeradressen**, Auto-Increment | ULD |
| Kennung | Register 0x010F = **0xEBAA** | ULD |
| Lizenz Treiber | ULD (STSW-IMG026), BSD-3-Clause; Arduino-Fassung stm32duino/VL53L4CD | GitHub |

Was der Fleck bedeutet: Der Sensor misst einen Mittelwert über alles im
Fleck. Kanten und kleine Gegenstände verschmieren; nahe heran scannen
verkleinert den Fleck (§7.2).

**Register, die das Modul braucht** (aus `vl53l4cd_api.h/.cpp` der
stm32duino-Fassung, abgerufen 2026-12-18):

| Register | Name | Verwendung |
|---|---|---|
| 0x00E5 | FIRMWARE_SYSTEM_STATUS | = 3 nach dem Hochfahren (bis 1 s warten) |
| 0x010F | IDENTIFICATION_MODEL_ID | 2 Bytes = EB AA |
| 0x002D…0x0087 | Standardkonfiguration | 91 Bytes aus `VL53L4CD_DEFAULT_CONFIGURATION[]` |
| 0x0087 | SYSTEM_START | 0x40 VHV-Kalibrierung bzw. autonom, 0x21 fortlaufend, 0x00 Stopp |
| 0x0030 / 0x0031 | GPIO_HV_MUX_CTRL / GPIO_TIO_HV_STATUS | «Messung bereit» ohne Interrupt-Leitung (Bit 4 von 0x0030 = Polarität, Bit 0 von 0x0031) |
| 0x0086 | SYSTEM_INTERRUPT_CLEAR | 0x01 nach jedem Lesen |
| 0x0089 | RESULT_RANGE_STATUS | Status (Bits 0–4, über Tabelle `status_rtn` auf 0 = gültig abbilden) |
| 0x008E / 0x0092 / 0x0096 | SIGNAL_RATE / SIGMA / DISTANCE | Signal (÷8 kcps), Streuung (÷4 mm), Distanz (mm) |
| 0x0006, 0x005E, 0x0061, 0x006C, 0x00DE | Oszillator, RANGE_CONFIG_A/B, INTERMEASUREMENT, OSC_CALIBRATE | Messzeit setzen, Rechnung aus `SetRangeTiming` übernehmen |

**Startfolge** (ULD `SensorInit`): warten bis 0x00E5 = 3 → 91 Bytes ab
0x002D → 0x0087 = 0x40, warten auf «bereit» → Interrupt löschen → 0x0087 =
0x00 → 0x0008 = 0x09, 0x000B = 0x00, 0x0024 = 0x0500 (Wort) →
`SetRangeTiming(50, 0)`. Danach Start mit 0x0087 = 0x21 (fortlaufend).

## 3 Anschluss am Board

- **J16** (Lötaugen 3.3 V, SDA, SCL, GND; hardware3Driver `doc/01_Board.de.md` §1.2):
  gpio.21/22, Pull-ups 3.3 kΩ auf dem Board, derselbe Bus wie der LIS2DH12
  (0x18). Keine Adresskollision mit 0x29.
- **Versorgung** 3.3 V aus dem XL1509; der Sensor braucht rund 20 mA im
  Mittel (Spitzen beim Laserpuls höher; mit Breakout-Kondensator unkritisch).
- **XSHUT und GPIO1** des Sensors sind an J16 nicht vorhanden: XSHUT auf der
  Breakout-Platine hochgezogen lassen, «Messung bereit» über Register lesen.
- **Pull-ups**: Breakout-Platinen bringen eigene mit (oft 10 kΩ). Parallel
  zu den 3.3 kΩ des Boards ergibt das ≈ 2.5 kΩ, für 100 kHz in Ordnung.
- **Kabel kurz** (Richtwert ≤ 30 cm), nicht neben den Motorleitungen.
  FluidNC stürzt bei I2C-Störungen im Interrupt ab (#1887, `01_Accelerometer_LIS2DH12.de.md`
  §5.1.2); den Sensor darum nahe am Board `hand` einbauen.
- **Einbaulage**: Richtung und Position an der Hand bestimmt der Autor (T5);
  sie kommen in robot.json (§6).

## 4 Varianten

| | A: Host über M260/M261 | **B: Modul im Fork** | C: eigener ESP32 |
|---|---|---|---|
| FluidNC ändern | ja: `M260` auf ≥ 3 Bytes erweitern | ja: neues Modul, kleiner Kerneingriff nur falls nötig (§5.5) | nein |
| Einrichten (91 Bytes) | 91 Befehle über WLAN, bei jedem Neustart | im Board, beim Start | im eigenen ESP32 mit fertiger Bibliothek |
| Messrate | je Messung 3–4 Befehle hin und zurück → einige Hz, mit Zittern | bis 50–100 Hz, gleichmässig | bis 100 Hz |
| Zuordnung zur Armstellung | schlecht (Zeitpunkt der Messung unklar) | gut (Folgenummer + Zeit im Board, §5.3) | mittel (zweite Uhr, zweite Verbindung) |
| Last auf dem Bewegungs-Board | hoch (viele Befehle auf derselben Verbindung wie die Fahrbefehle) | gering (≈ 14 % Buszeit bei 50 Hz, §5.4) | keine |
| Weitere Hardware | keine | keine | ESP32 + Versorgung + Halter in der Hand |
| Gefahr | G-Code-Buchstaben S/T haben Nebenwirkungen (Spindel, Werkzeug) | Fehler im Modul trifft die Firmware | eigenes Gerät pflegen |

**Vorschlag: B** (T1). A taugt für den Scan nicht (Rate, Zuordnung). C ist
der Ausweg, falls B am Board scheitert (z. B. Busfehler im Betrieb).

**Stufe 0 vorab, ohne Firmware-Änderung**, sobald der Sensor da ist:

1. Am Board `hand` an J16 anlöten und mit dem heutigen Fork die Kennung
   lesen: `M260` (Scan, erwartet 24 und 41), dann `M260 P41 Q1 R15`
   (Zeiger 0x010F) und `M261 P41 L2` → erwartet `EB AA`. Damit ist auch
   belegt, dass der Sensor einen STOP zwischen Zeiger und Lesen annimmt
   (die ST-Bibliothek nutzt Repeated Start, Pololu beim VL53L1X STOP).
2. Genauigkeit und Streuung bei 30/45/60 cm an einem beliebigen ESP32 mit
   der Arduino-Bibliothek messen (z. B. ein Board aus appRobotMeasurement),
   gegen Massstab oder Messuhr. Ergebnis: Streuung je Messzeit 20/50/100 ms
   für die Wahl in §5.2.

## 5 Firmware: Treiber in der Sensor-Erweiterung (Variante B)

Entschieden am 2026-12-18: kein eigenes Modul je Sensor, sondern eine
allgemeine Erweiterung `FluidNC/src/Sensors/` für alle Sensoren; der
VL53L4CD ist deren Treiber `vl53l4cd`. Einzelheiten, Befehle und Tests:
`04_Sensors.de.md`.

### 5.1 Ort und Dateien

- Fork `ChKendel/FluidNC`, Zweig **`v4.0.0-i2c`** (enthält M260/M261 und
  die festgelegten Abhängigkeiten, `03_Build_Flash.de.md`); kein eigener
  Zweig. Das Board-Projekt hardware3Driver verweist nur auf den Fork (dort
  Entscheid D5).
- `FluidNC/src/Sensors/VL53L4CD.cpp`: `class VL53L4CD : public
  SensorDriver`, Selbstanmeldung
  `SensorFactory::InstanceBuilder<VL53L4CD> ("vl53l4cd")`; der Rahmen
  (`Sensors.h/.cpp`) ist ein `ConfigurableModule` `sensors:` (Muster
  `OLED.cpp:564`). Keine Originaldatei von FluidNC geändert,
  `platformio.ini` unverändert.
- Registerwerte, Startfolge, Status-Zuordnung und die Rechnung aus
  `SetRangeTiming` aus dem ULD übernommen, BSD-Hinweis von ST im Dateikopf.

### 5.2 Konfiguration

```yaml
i2c0:
  sda_pin: gpio.21
  scl_pin: gpio.22
  frequency: 100000
sensors:
  i2c_num: 0
  vl53l4cd:
    i2c_address: 41          # 0x29
    timing_budget_ms: 20     # 10…200; aus Stufe 0 wählen
    period_ms: 50            # Abstand der «bereit»-Prüfungen
    stream_ms: 0             # Zeilen [SNS:vl53l4cd,…] erst nach $Sensors/Stream
```

Ohne Abschnitt `sensors:` (oder ohne `vl53l4cd:` darin) legt FluidNC nichts
an; Boards ohne Sensor laufen unverändert.

### 5.3 Befehle und Ausgabe

| Befehl | Wirkung |
|---|---|
| `$Sensors` | Zustand und letzte Werte aller Sensoren |
| `$Sensors/Read=vl53l4cd` | letzte Messung ausgeben (zwischengespeichert, kein I2C) |
| `$Sensors/Stream=vl53l4cd,<ms>` | Zeilen `[SNS:vl53l4cd,…]` höchstens alle `<ms>`; `1` = jede Messung, `0` = aus |

Zeile je Messung, direkt an alle Kanäle (Stufe `None`, damit
`$Message/Level` sie nicht unterdrückt):

```
[SNS:vl53l4cd,1234,567890,412,0,3,1850]
              seq  t_ms  mm st sigma signal
```

`seq` = laufende Nummer (im Stream mit `<ms>` = 1: Lücken = verlorene
Messungen), `t_ms` = Millisekunden seit dem Start beim Lesen (`get_ms()`,
gleiche Zeitbasis wie `millis()`), `st` = Status nach ULD (0 = gültig),
`sigma` in mm, `signal` in kcps. Ein Feld im `?`-Bericht wäre auch
möglich, braucht aber einen Eingriff in `Report.cpp` und liefert nur so
oft, wie der Driver abfragt (T2).

### 5.4 Ablauf im Board

- `init()` von `sensors:`: Bus prüfen, `$Sensors`-Befehle und den
  Poll-Eintrag anlegen. Erster Kontakt im ersten Poll: Kennung 0xEBAA
  lesen, sonst Warnung und Sensor `disabled`.
- Startfolge §2 als nicht blockierender Zustandsautomat im Poll:
  Bootwarten, Grundkonfiguration in Blöcken zu 16 Byte, VHV, dann
  Dauermessung; jede Wartezeit alle 2 ms geprüft, Zeitgrenze 1 s.
- Messen in `poll()` eines zusätzlichen `Module` (Task «poller», Kern 0,
  Priorität 1; `ConfigurableModule` selbst hat kein `poll()`): «bereit»
  prüfen (2 Byte lesen), wenn ja 0x0089…0x0097 in einem Block lesen,
  Interrupt löschen, Wert zwischenspeichern, bei Stream eine Zeile
  ausgeben.
- **Buszeit** bei 100 kHz (≈ 90 µs je Byte): «bereit» ≈ 0.5 ms, Ergebnis
  ≈ 1.8 ms, Löschen ≈ 0.4 ms → ≈ 2.7 ms je Messung; bei 50 Hz ≈ 14 % des
  Busses. Die Schrittimpulse kommen aus der RMT-Engine und werden davon
  nicht berührt (`01_Accelerometer_LIS2DH12.de.md` §5.3 Risiken).
- Fehler (NACK, Timeout 10 ms): zählen, nach 5 in Folge (oder bei einer
  Zeitüberschreitung beim Start) Zustand `error` und
  `[SNS:vl53l4cd,ERR,…]` melden; alle 5 s selbständig Neustartversuch
  (kein `Init`-Befehl nötig).

### 5.5 I2C-Fragen, am Board zu prüfen

- **STOP statt Repeated Start**: FluidNC kann nur getrennte Write/Read
  (`01_Accelerometer_LIS2DH12.de.md` §5.1.1). Stufe 0 klärt es. Falls nicht: `write_read()`
  mit `i2c_master_write_read_device` in `I2CBus` ergänzen (Kerneingriff,
  ≈ 20 Zeilen).
- **Gleichzeitiger Zugriff**: M260/M261 laufen in der Hauptschleife, die
  Erweiterung im Poller-Task. Geprüft 2026-12-18 (`04_Sensors.de.md` §7):
  Der Legacy-Treiber von ESP-IDF v4.4.7 hält je Befehlsliste einen Mutex
  pro Port, jedes einzelne Schreiben oder Lesen ist also unteilbar; das
  Paar Zeiger + Lesen nicht. Paare an *verschiedene* Geräte dürfen sich
  harmlos verschränken; ein Gerät unter `sensors:` nicht zusätzlich mit
  M260/M261 lesen.
- **Flash**: mit der Erweiterung (beide Treiber) 1 919 392 von 1 966 080
  Byte (`firmware.bin`, +8.7 kB, Reserve ≈ 46 kB; `04_Sensors.de.md` §9).
  Die App-Partition muss für das Update über WLAN gleich gross bleiben
  (§8).

## 6 Driver (appRobotDriver)

- **`TofService`** nach dem Muster `robot/AccelerometerService.js`: liest
  die Zeilen `[SNS:vl53l4cd,…]` vom Sender `hand` (Parser in `WSSenderGrbl.js` neben
  `I2CRESP`), merkt sich Empfangszeit, `seq`, Distanz, Status.
- **Stellung zuordnen**: Die Armstellung verteilt sich auf drei Boards. Der
  Driver hat für jedes Board die MPos aus den Statusberichten mit
  Empfangszeit; für jede Messung die Gelenkwerte auf die Messzeit
  interpolieren (Mitte des Messfensters = Empfang − halbe Messzeit −
  Laufzeit). Fehler bei 100 mm/s und ±10 ms Zittern ≈ ±1 mm, klein gegen den
  Fleck (§2).
- **Punkt im Raum**: robot.json bekommt einen Sensor-Eintrag am Link der
  Hand (wie `links.Arm2.sensors[]` für den Lagesensor): Typ `vl53l4cd`,
  Position und Richtung im Link-Koordinatensystem. Punkt = FK(Stellung) ·
  (Position + Distanz · Richtung). Messungen mit Status ≠ 0 verwerfen.
- **API** (Vorschlag): `GET /api/tof` (letzter Wert), `POST /api/tof/stream`
  (ein/aus), dazu die Scan-Endpunkte aus §7.

## 7 Scan-Modus und Arbeitsbetrieb

### 7.1 Wo das lebt

Betriebsart, Scan-Wege und Umgebungskarte sind Sache des Hosts, nicht von
FluidNC. Vorschlag (T3): Der Driver bekommt nur Messwerte, Zuordnung und
eine Betriebsart «scan» (sperrt Arbeitsprogramme, solange der Scan läuft);
Scan-Wege und Karte in einer eigenen App (z. B. `appRobotScan`). So bleibt der Driver schlank, und die Scan-Strategie lässt sich
unabhängig ändern.

### 7.2 Bewegungen, die das Erfassen unterstützen

- **Senkrecht auf die Fläche** schauen: bestes Signal, kleinster Fleck.
- **Grob vor fein**: zuerst aus sicherer Höhe (≈ 60 cm über dem Tisch,
  Fleck ≈ 19 cm) den Arbeitsbereich abfahren; das zeigt, wo frei ist. Dann
  nur in freien Bereichen tiefer (≈ 30 cm, Fleck ≈ 9.5 cm) für Kanten und
  Gegenstände. Grund: Vor dem ersten Scan ist die Umgebung unbekannt, tiefe
  Wege könnten anstossen.
- **Raster**: Abstand der Messpunkte ≈ halber Fleck (Überlappung).
- **Stop-and-measure** zuerst (T4): anfahren, ≈ 0.3 s beruhigen, 3–5
  Messungen mitteln. Genau, aber langsam (≈ 0.5 s je Punkt, 200 Punkte
  ≈ 2 min). **Durchfahren** danach: mit 20 ms Messzeit und 100 mm/s
  verschmiert der Fleck nur um 2 mm; begrenzend ist die Zuordnung (§6).
- **Ergebnis**: Punktwolke plus Höhenkarte (2.5D-Raster über dem Tisch),
  abgelegt mit Zeit und Stellung; die Arbeitsprogramme lesen die Karte.

### 7.3 Nach-Scan in Pausen

- Bedingung: Arbeitsbetrieb, Warteschlange leer, kein Programm aktiv, alle
  Boards `Idle` seit N s (Vorschlag 5 s).
- Nur einen Teilbereich (z. B. dort, wo zuletzt gegriffen wurde).
- Abbruch, sobald ein Arbeitsbefehl kommt: Scan-Wege nicht weiter senden,
  laufende Bewegung zu Ende fahren lassen (kein Feed-Hold mitten im Weg).
- Auslösen automatisch oder nur auf Knopfdruck (T6). Vorschlag: zuerst nur
  auf Knopfdruck, automatisch erst nach Erfahrung am Arm.

## 8 Firmware aktualisieren

Nur das Board **`hand`** braucht die neue Firmware; `base` und `elbow`
bleiben.

1. **Bauen** wie in `03_Build_Flash.de.md` (unter Linux mit eigenem
   PlatformIO-Ordner oder unter Windows), Zweig `v4.0.0-i2c`. Grösse
   prüfen: `firmware.bin` ≤ 1 966 080 Byte.
2. **Testboard zuerst**, an der Klammer am Pi: wie `upload_lis.sh`, mit
   eigener Datei `firmware_tof.bin`. Startmeldungen prüfen, `$Sensors`
   (Testliste `04_Sensors.de.md` §10).
3. **Eingebautes Board `hand` über WLAN.** FluidNC v4.0.0 nimmt eine
   Firmware über HTTP an: `/updatefw` (`WebUI/WebUIServer.cpp:182`,
   Schreiben in die zweite App-Partition, Neustart nach Erfolg). Die
   Partitionstabelle `min_littlefs.csv` hat zwei App-Partitionen
   (`app0`/`app1` je 0x1E0000). Die Konfiguration im Dateisystem bleibt
   erhalten. Weg über die Weboberfläche des Boards (Firmware-Update im
   Einstellungsbereich) oder per Befehl. **Per Befehl am Board `hand`
   erprobt (2026-12-18)**, Ablauf in `03_Build_Flash.de.md` §Update über
   WLAN:
   ```bash
   curl -F "file=@.pio/build/wifi/firmware.bin" http://<Adresse-des-Boards>/updatefw
   ```
   (In Windows PowerShell 5 `curl.exe` schreiben, `curl` allein ist dort
   `Invoke-WebRequest`.)
4. **Vorher Arm in sichere Ruhestellung.** Der Neustart schaltet die Motoren
   des Boards `hand` stromlos; danach die Stellung der Hand neu bestimmen
   (Homing bzw. `M114 R` wie gewohnt).
5. **Erst dann** den Abschnitt `sensors:` (mit `vl53l4cd:`) in
   `config.yaml` des Boards ergänzen und neu starten. Umgekehrt meldet die alte Firmware einen
   unbekannten Abschnitt (nicht geprüft, wie hart).
6. **Rückweg**: Das Board `hand` läuft heute mit
   `v4.0.0-i2c-dafe63e3-dirty` (Stand mit nicht committeten Änderungen).
   Sauberer Rückweg ist die Firmware vom Tag `v4.0.0-i2c-1` (gleicher Code,
   festgelegte Abhängigkeiten, nachbaubar, `03_Build_Flash.de.md`); sie
   genauso über `/updatefw` laden. Kommt das Board nach
   dem Update nicht ins WLAN: Klammer und Pi (`upload_lis.sh`). Ein
   automatisches Zurückfallen gibt es nicht.

## 9 Aufwand

| Teil | Aufwand |
|---|---|
| Stufe 0: Kennung über M260/M261, Messung an ESP32 mit Bibliothek | 1–2 h |
| Treiber `vl53l4cd` in der Sensor-Erweiterung (§5) | geschrieben und gebaut 2026-12-18; Test am Board offen |
| Bauen, Testboard flashen, prüfen; je Runde | ≈ 1 h (Bau ≈ 15 min beim ersten Mal), mit 2–3 Runden rechnen |
| Host: `TofService`, Zuordnung, robot.json, API (§6) | 4–6 h |
| Scan Grundausbau: Raster stop-and-measure, Höhenkarte (§7.2) | 8–12 h |
| Nach-Scan in Pausen (§7.3) | 3–4 h |
| Einbau Sensor, Tests am Arm | |

Für jeden Teil gibt es ein Muster: OLED-Modul in FluidNC, M260/M261 in
diesem Fork, `AccelerometerService` im Host. Die Registerfolge kommt fertig
aus dem ULD, und jedes Risiko (§10) zeigt sich am Testboard. Das Modul
soll klein bleiben (Flash-Reserve §5.5). Aufwendiger wird es erst, wenn die
Scan-Strategie über ein festes Raster hinausgehen soll (Wege je nach dem,
was der Sensor schon gesehen hat).

## 10 Risiken

- I2C-Störung im Betrieb → FluidNC-Absturz (#1887): kurzes Kabel, externe
  Pull-ups (§3); im Zweifel Variante C.
- STOP statt Repeated Start (§5.5): Stufe 0 klärt es vor jeder Codezeile.
- Paralleler Zugriff Erweiterung ↔ M260/M261 (§5.5).
- Flash-Reserve ≈ 46 kB mit der Erweiterung (§5.5).
- Update über WLAN schlägt fehl → Klammer (§8).
- Optik: Abdeckglas, Sonnenlicht, spiegelnde Metallflächen und sehr dunkle
  Gegenstände verschlechtern die Messung; Status ≠ 0 verwerfen.
- Wartung: Der Fork bleibt auf v4.0.0; ein Wechsel auf v4.1.x heisst
  M260/M261 und die Erweiterung `Sensors/` neu einpassen (`01_Accelerometer_LIS2DH12.de.md` §5.2).

## 11 Offene Entscheide

| Nr. | Frage | Vorschlag |
|---|---|---|
| T1 | Variante A, B oder C (§4) | B, Ausweg C |
| T2 | Ausgabe als eigene Zeile `[SNS:vl53l4cd,…]` oder Feld im `?`-Bericht | eigene Zeile (umgesetzt) |
| T3 | Scan-Modus im Driver oder in eigener App | Driver: Messwerte + Betriebsart; App: Wege + Karte |
| T4 | Scan zuerst stop-and-measure oder durchfahren | stop-and-measure |
| T5 | Einbauort und Blickrichtung an der Hand | Autor |
| T6 | Nach-Scan automatisch oder auf Knopfdruck | zuerst Knopfdruck |
| T7 | Welche Breakout-Platine ist bestellt (Pololu, Adafruit, SparkFun, nackter Chip)? | Autor nennt sie; davon hängen Pull-ups, Regler, XSHUT ab |

☐ alle wie Vorschlag ☐ anders: ……………

## 12 Quellen (abgerufen 2026-12-18)

- ST VL53L4CD Datenblatt, Kopie https://cdn.sparkfun.com/assets/d/b/b/7/c/vl53l4cd.pdf
- ULD in Arduino-Fassung: https://github.com/stm32duino/VL53L4CD
  (`src/vl53l4cd_api.h`, `src/vl53l4cd_api.cpp`: `SensorInit`,
  `StartRanging`, `CheckForDataReady`, `SetRangeTiming`, `GetResult`;
  `src/platform.cpp` liest mit Repeated Start), Lizenz BSD-3-Clause
- FluidNC-Fork https://github.com/ChKendel/FluidNC, Zweig `v4.0.0-i2c`:
  `FluidNC/src/WebUI/WebUIServer.cpp:182` (`/updatefw`), `:898-977`
  (`WebUpdateUpload`, nur mit Admin-Recht), `FluidNC/src/WebUI/OTA.cpp`
  (ArduinoOTA), `min_littlefs.csv` (app0/app1 je 0x1E0000)
- `01_Accelerometer_LIS2DH12.de.md` (FluidNC-I2C, Module, Risiken),
  `03_Build_Flash.de.md` (Bauen, Flashen, Flash-Belegung)
- appRobotDriver `robot/AccelerometerService.js`, `robot/WSSenderGrbl.js`
  (I2CRESP-Parser, Statusbericht)
