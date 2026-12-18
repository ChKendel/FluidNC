# Lagesensor LIS2DH12: Was FluidNC v4.0.0 bietet und wie eine Anpassung aussähe

[English](01_Accelerometer_LIS2DH12.md)

> Umgezogen am 2026-12-18 aus hardware3Driver `doc/05_Lagesensor.md`
> (dort zuletzt in Commit 8d98906). Die Abschnittsnummern 5.x sind
> geblieben, damit Verweise darauf gültig bleiben.

> **Sensor auf dem Board: LIS2DH12** (Stand 2026-11-24, zweimal
> korrigiert). U3 ist laut BOM LCSC C110926 = **LIS2DH12TR**; so hat
> JLCPCB bestückt. Der Wert im KiCad-Schaltplan lautet fälschlich
> «LIS2HH12» (daraus kam vorübergehend die falsche Angabe LIS2HH12/0x1E).
> Am Board gemessen: `M260` findet ein Gerät an **Adresse 24 = 0x18** (SA0 an
> GND). Der LIS2DH12 ist registergleich mit dem LIS3DH (WHO_AM_I 0x0F =
> 0x33, CTRL_REG1 0x20, CTRL_REG4 0x23, Ausgabe ab 0x28, Auto-Increment über
> MSB der Registeradresse); §5.4 gilt darum sinngemäss, Unterschiede im
> LIS2DH12-Datenblatt prüfen (u. a. Empfindlichkeit je Modus). Bus gpio.21
> (SDA) / gpio.22 (SCL), 3.3 kΩ Pull-ups auf dem Board, INT1/INT2 nicht
> verbunden, CS über 3.3 kΩ an 3.3 V (I2C aktiv).

**Nur Planung, nichts umgesetzt** (2026-11-24; Entscheide D5 und D6 im Projekt hardware3Driver). Quellenprüfung am 2026-11-24 an einem Checkout von FluidNC v4.0.0 (Commit `b812b52a`), ergänzt um v4.0.3, v4.0.4, v4.1.1 und main; die Zeilenangaben gelten für v4.0.0. Pins und Adresse des Boards: Korrektur oben und hardware3Driver `doc/01_Board.md`.

**Kurzfassung.** FluidNC v4.0.0 hat einen einfachen I2C-Bus (`i2c0:`, nur `write`/`read`, kein Repeated Start, kein Mutex), genutzt allein vom OLED und ungepflegten Pin-Extendern; keinen Sensor, kein M260/M261. Die Maintainer raten von I2C ab und erwägen, es zu streichen. Der Fork `ChKendel/FluidNC` (öffentlich, ein Commit «i2c via M261», Basis 6 Commits nach v4.0.3) hat am LIS3DH funktioniert und lässt sich sauber auf v4.0.0 anwenden, nicht auf v4.1.x. Vorschlag: eigenes Modul `Sensors/LIS3DH` mit `$TL`-Befehl, 7–11 h Grundausbau, als Zweig im Fork auf Tag v4.0.0 plus Patch-Datei hier. Grenze: Ein Beschleunigungssensor sieht keine Drehung um die senkrechte Achse und misst nur in Ruhe.

---


Stand: 2026-11-24. Quellcode: `git clone --depth 1 --branch v4.0.0 https://github.com/bdring/FluidNC`,
HEAD = `b812b52a7ef51562cebb54922dc80232fc299a03` (2026-01-02, «Merge pull request #1627 from bdring/GPIODumpS3») – Commit b812b52a bestätigt.
Pfade unten relativ zu `FluidNC/` im Repo (also `FluidNC/src/...`), Zeilen = Stand v4.0.0.
Zum Vergleich zusätzlich flach geholt: v4.0.3, v4.0.4, v4.1.1 (`fdc17a2c`) und main (`97dfddce`, 2026-11-18).

## 5.1 Stand v4.0.0

### 5.1.1 I2C-Bus: Konfiguration und API

- **YAML**: nummerierte Abschnitte `i2c0:`/`i2c1:` – `handler.sections("i2c", 0, MAX_N_I2C, false, _i2c)`
  (`src/Machine/MachineConfig.cpp:51`). Ein Abschnitt `i2c:` ohne Nummer greift nicht.
  Kuriosum: Die Zeile steht unter `#if MAX_N_I2SO` statt `#if MAX_N_I2C` (`MachineConfig.cpp:50`); auf dem ESP32 egal, da `MAX_N_I2SO 1` (`esp32/esp32/Platform.h:21`).
- **Einträge**: `sda_pin`, `scl_pin`, `frequency` (Vorgabe 100000) – `src/Machine/I2CBus.cpp:19-23`, `src/Machine/I2CBus.h:17-19`.
- **Anzahl Busse**: `MAX_N_I2C = SOC_I2C_NUM` (`esp32/esp32/Platform.h:16`); klassischer ESP32 = 2 (vgl. Assert `_i2cBusId < 2`, `src/Extenders/I2CPinExtenderBase.cpp:76`).
- **Initialisierung**: nur konfigurierte Busse, in `main_init` (`src/Main.cpp:96-102`). Ohne `i2c0:` im YAML fasst FluidNC die Pins nicht an.
- **Klasse** `Machine::I2CBus : Configuration::Configurable` (`src/Machine/I2CBus.h:9-29`):
  ```cpp
  int write(uint8_t address, const uint8_t* data, size_t count);  // I2CBus.h:25, .cpp:57-69
  int read (uint8_t address, uint8_t* data, size_t count);        // I2CBus.h:26, .cpp:71-77
  ```
  Rückgabe: Anzahl Bytes bei Erfolg, `-1` bei Fehler (`esp32/i2c.cpp:82-87`, `:93`).
  **Kein kombiniertes Write-then-Read mit Repeated Start** – jedes `write`/`read` ist eine eigene Transaktion mit STOP
  (`i2c_master_write_to_device` / `i2c_master_read_from_device`, `esp32/i2c.cpp:82`, `:93`). Timeout fest 10 ms (`:82`, `:93`).
- **Treiber**: Legacy-ESP-IDF-Treiber `driver/i2c.h` (`esp32/i2c.cpp:7`, aktiv weil `USE_ARDUINO_I2C_DRIVER 0`, `esp32/esp32/Platform.h:49`); interne Pull-ups eingeschaltet (`esp32/i2c.cpp:18-19`). Low-Level-Schnittstelle: `include/Driver/fluidnc_i2c.h:10-12`.
- **Kein Mutex** in `I2CBus.cpp` (ganze Datei, Z. 1-79). Ob der IDF-Treiber parallele Aufrufe aus zwei Tasks serialisiert, habe ich nicht geprüft.
- **Bus-Scan** nur per Compile-Schalter `SCAN_I2C_BUS` beim Init (`I2CBus.cpp:37-54`), kein Befehl.

### 5.1.2 Bestehende I2C-Nutzer

| Nutzer | Datei/Zeile | Bemerkung |
|---|---|---|
| OLED SSD1306 | `src/OLED.h:120-128` (YAML `oled:` mit `i2c_num`, `i2c_address`, …), `src/OLED.cpp:27` (verlangt `i2cN`), `:72` (`new SSD1306_I2C(..., config->_i2c[_i2c_num], ...)`), `:564` (Registrierung `ConfigurableModuleFactory::InstanceBuilder<OLED> ... ("oled")`) | OLED ist zugleich `Channel`, liest Statusberichte, schreibt per `I2CBus::write` (`src/SSD1306_I2C.cpp:33`, `:68`, `:87`) |
| Pin-Extender PCA9539, PCA9535/9555 | `src/Extenders/PCA9539.cpp:20`, `src/Extenders/PCA9535_9555.cpp:20`, Basis `src/Extenders/I2CPinExtenderBase.cpp` | eigener FreeRTOS-Task `isr_handler` (`:87`); Register-Lesen = `write(reg)` + `read(1)` (`:28-42`). Auffällig: `if (err)` wertet den Erfolgs-Rückgabewert 1 als Fehler (`:29-31`) – nicht getestet, deutet auf ungepflegten Code |
| I2SO | `src/Machine/MachineConfig.cpp:48` | **kein I2C**, sondern I2S-Schieberegister |

Wartungshaltung der Maintainer (wichtig für die Entscheidung):
- M. Bradley, 2025-08-11: «The only supported usage of I2C is for OLED displays, and we discourage even that» (https://github.com/bdring/FluidNC/issues/1544#issuecomment-3175550666).
- M. Bradley, 2026-10-03: «Another possibility is to stop supporting I2C altogether. I2C is a reliability problem waiting to happen. … We have never supported the I2C pin expander feature.» (https://github.com/bdring/FluidNC/issues/1887#issuecomment-5971005948); Absturz im I2C-Interrupt bei Störungen ohne externe Pull-ups (#1887, Kommentar 2026-10-02).
- Wiki «Displays»: «All future development of displays should be done using UART Channels … we will likely remove it at some point» (http://wiki.fluidnc.com/en/config/displays).

### 5.1.3 Sensoren, M260/M261

- **Keine Sensoren**: `grep -riE "lis3dh|accelerometer|mpu6050|imu|inclin|adxl|bno0|tilt"` über `FluidNC/` und `example_configs/` = 0 Treffer; «accel» kommt nur als Bewegungsbeschleunigung vor (Planner, Stepper, Axis).
- **M260/M261: nein**. M-Code-Schalter `src/GCode.cpp:619-732` kennt M0-M9, M30, M56, M61, M62-M68; sonst `default: return Error::GcodeUnsupportedCommand` (`:731-732`). `grep M260|M261` = 0 Treffer.
  Gruppe `MM10 = 17, // [M100-M199] User Defined` ist deklariert (`src/GCode.h:50`), aber in v4.0.0 nicht belegt.

### 5.1.4 Erweiterungspunkte

- **Module** (`src/Module.h:1-115`): `Module` hat `init/poll/status_report/build_info/wifi_stats`; `ConfigurableModule` (mit YAML über `group()`) hat nur `init/deinit` (`Module.h:95-105`).
  Registrierung: `ConfigurableModuleFactory::InstanceBuilder<T> name __attribute__((init_priority(N))) ("yamlname");` (Muster `src/OLED.cpp:564`, Erklärung `Module.h:20-28`).
  YAML-Abschnitt wird auf oberster Ebene erkannt (`MachineConfig.cpp:76`, Fabrik `src/Configuration/GenericFactory.h:107-127` legt das Objekt nur an, wenn der Abschnitt im YAML steht).
  `init()` aller ConfigurableModules: `src/Main.cpp:134-136` (nach I2C-Init `:96-102`).
- **`Module::poll()`** läuft im Task «poller» (`src/Protocol.cpp:140-143`; Task Priorität 1, Kern `SUPPORT_TASK_CORE = 0`, `Protocol.cpp:208-215`, `src/Config.h:17`).
- **`Module::status_report()` wird in v4.0.0 nirgends aufgerufen**: `report_realtime_status` (`src/Report.cpp:492-610`) baut `<State|MPos|Bf|Ln|FS|Pn|WCO|Ov|A|…>` fest zusammen; `Modules()` erscheint in `Report.cpp` nur bei `$I`/Sign-on (`:164`, `:374`, `:394`). Ein eigenes Feld im `?`-Bericht erfordert daher eine Änderung in `Report.cpp` (z. B. vor `msg << ">";`, `:608`). Auch auf main unverändert (Report.cpp nur `Modules()` bei `:163/:380/:401`).
- **`$`-Befehle**: `new UserCommand("XY", "Gruppe/Name", fn, checker)` (`src/Settings.h:385-395`); Beispiele `src/ProcessSettings.cpp:968`, `:1013`, ausserhalb: `src/FileCommands.cpp:678-679` (aufgerufen aus `ProcessSettings.cpp:168`).
  Synchrone Befehle warten auf leeren Bewegungspuffer (`protocol_buffer_synchronize()`, `ProcessSettings.cpp:1048-1049`); `AsyncUserCommand` nicht (`Settings.h:396-404`).
- **G-Code-Parameter** (Alternative zur Ausgabe): System-/globale Parameter `get_system_param` (`src/Parameters.cpp:231`), `global_named_params` (`:108`), Konfig-Pfad `#</…>` über `get_config_item` (`:215-227`, `:416-417`). Möglich, aber ungewöhnlich für Messwerte.
- **Build**: `platformio.ini:16` `default_envs = wifi`; `env:wifi` (`:144-149`) übernimmt `+<**/*.cpp>` (`:85`) – eine neue Datei `src/Sensors/LIS3DH.cpp` wird ohne Änderung an `platformio.ini` mitgebaut. `platformio_override.ini` als Zusatzdatei vorgesehen (`:17-18`). Partitionen `min_littlefs.csv` (`:70`).

### 5.1.5 UART/TMC2209 (zur Einordnung)

- `uart1:` mit `txd_pin`, `rxd_pin`, `baud` (`example_configs/4x_2209_atc.yaml:10-13`); Motor `tmc_2209: uart_num: 1, addr: 0..2` (`:42-44`, `:77-79`, `:112-114`); Zugriff `config->_uarts[_uart_num]` (`src/Motors/TrinamicUartDriver.cpp:24-25`).
- GPIO 9/10 lässt FluidNC als UART-fähig zu (`esp32/esp32/GPIOCapabilities.cpp:20-21`, `:30-31`); GPIO 6-8 und 11 sind als Flash reserviert (`:52-56`). UART und I2C sind getrennte Peripherie, kein Konflikt.

## 5.2 Neuere Versionen, Issues/PRs, Fork

- **v4.0.3, v4.0.4, v4.1.1, main**: kein Sensor, kein M260/M261 (`git grep` über `FluidNC/` je Stand = 0 Treffer).
- **main ändert den I2C-Unterbau**: `esp32/i2c.cpp` erhält den neuen IDF-Treiber `driver/i2c_master.h` (Schalter `USE_I2C_MASTER_DRIVER`, auf klassischem ESP32 `0`, `esp32/esp32/Platform.h:102` auf main), Timeout längenabhängig; `I2CBus` bekommt nur Doku-Kommentare. OLED wandert nach `FluidNC/esp32/OLED.cpp`. API `write/read` bleibt gleich, weiterhin kein Write-Read-Kombibefehl.
- **Umfang der Änderungen**: `git diff --stat v4.0.0 v4.1.1` = 565 Dateien, +76 417/−8 158 Zeilen; bis main 626 Dateien. Plattform auf main: pioarduino 55.03.39 (IDF 5.5) statt Arduino 2.0.17 (`platformio.ini:133` auf main vs. `:64-66` in v4.0.0).
- **GitHub-Suche** (API, 2026-11-24, `repo:bdring/FluidNC`): «LIS3DH», «accelerometer», «M260», «M261», «IMU», «gyro», «inclinometer» = je 0 Treffer. «I2C» = 80 Treffer, davon thematisch: #1544 (I2C-Beispiel, Antwort §5.1.2), #1887 (offen, OLED-I2C-Watchdog-Abstürze, v4.1.1), PR #1948 (S3: neuer i2c_master-Treiber), PR #1951 (OLED-Fonts kleiner), PR #1952 (ConfigurableModules früher initialisieren – ändert die Init-Reihenfolge gegenüber `Main.cpp:131-136`), PR #777 (2023, Channel-OLED). Kein offener PR für Sensoren oder I2C-M-Codes.
- **Fork https://github.com/ChKendel/FluidNC: öffentlich** (API `private: false`, Fork von bdring/FluidNC, letzter Push 2026-06-18).
  - Nur Zweig `main` (`git ls-remote`: HEAD = refs/heads/main = `15951904`), keine Tags.
  - Gegenüber upstream main: 1 Commit voraus, 151 zurück; Basis `4aa40185` (2026-05-14) = 6 Commits nach v4.0.3, 12 vor v4.0.4 – passt zu «v4.0.3 (i2c-4aa40185-dirty)».
  - Commit `15951904` «i2c via M261» (chk, 2026-06-17): `FluidNC/src/GCode.cpp` (+121), `FluidNC/src/GCode.h` (+4, `NonModal::I2C_Write = 2000`, `I2C_Read = 2001`), neu `README_i2c.md`, `docs/i2c-gcode-integration.md`, dazu `UnitTests.vcxproj*`.
  - Funktion: `M260` Scan, `M260 P<addr>` Probe, `M260 P<addr> Q<b> [R<b2>]` 1–2 Bytes schreiben, `M261 P<addr> L<n>` n Bytes lesen; nur Bus 0; Ausgabe als `[MSG:INFO: I2CRESP …]`; Eingaben dezimal (`README_i2c.md` Z. 20-60), gelesene Bytes kommen hexadezimal zurück (am Board 2026-11-24: `I2CRESP B0 A0x18: 33` = WHO_AM_I 0x33 des LIS2DH12, mit STOP zwischen Schreiben und Lesen).
  - Laut `README_i2c.md` Z. 64-82 an einem LIS3DH (0x18) verifiziert: WHO_AM_I = 0x33, `CTRL_REG1 = 0x57`, Auslesen über `M260 P24 Q168` + `M261 P24 L6`. Damit ist praktisch belegt, dass der LIS3DH auch mit STOP zwischen Registerzeiger-Write und Read antwortet (Datenblatt verlangt formal Repeated Start, s. 4).
  - **Anwendbarkeit**: `git apply --check` des Fork-Diffs (nur `FluidNC/src`) gegen **v4.0.0: sauber** (Versatz −11 Zeilen); gegen **v4.1.1 und main: schlägt fehl** (`GCode.cpp` Hunk 1).

### 5.2.1 Lage abfragen mit dem Fork (am Board belegt, 2026-11-24)

Einmal nach dem Einschalten `M260 P24 Q32 R87` und `M260 P24 Q35 R136`
(100 Hz, XYZ an; ±2 g, High-Resolution). Je Abfrage `M260 P24 Q168`
(Zeiger auf OUT_X_L mit Auto-Increment) und `M261 P24 L6`. Den Zeiger vor
jedem Lesen neu setzen, sonst sind die Bytes verschoben. Umrechnung je
Achse `(H<<8|L)` als int16, `>>4` = mg; Winkel siehe §5.4. Befehle,
Messwerte und Erklärung: `03_Build_Flash.de.md`.

Voraussetzung ist `i2c0:` in der Konfiguration, sonst meldet jeder M260
«I2C: bus 0 not configured». Zweites Board 2026-11-27 (`hand`, mit
`3axis_hand_v8.yaml` = v7 + `i2c0:`): `I2CRESP B0 A0x18: 40 3F 00 FF 40 FB`
= X 1012, Y −16, Z −76 mg, Betrag 1015 mg (Board hochkant, X nach oben).
Bei `3axis_base_v5.yaml` belegt `PWM: enable_pin` gpio.22; vor `i2c0:`
entfernen.

In der Konsole der Weboberfläche (Feld «Commands»): Sensor einschalten,
Zeiger setzen, 6 Bytes lesen (`E0 32 B0 02 E0 26` = X 814, Y 43, Z 622 mg).
Ein zweites `M261 P24 L6` ohne neuen Zeiger liefert verschobene Bytes.

## 5.3 Vorschlag «LIS3DH-Neigungssensor in FluidNC»

> **Umgesetzt (2026-12-18)** in anderer Form: nicht als eigenes Modul,
> sondern als Treiber `lis2dh12` der allgemeinen Sensor-Erweiterung
> `FluidNC/src/Sensors/` (Abschnitt `sensors:`, `$Sensors/Read=lis2dh12`,
> Zeilen `[SNS:lis2dh12,…]` in mg, im Poller zwischengespeichert, kein
> Eingriff in `Report.cpp`); siehe [04_Sensors.de.md](04_Sensors.de.md).
> Winkel und Mittelung bleiben beim Host. Der Vorschlag unten bleibt als
> Hintergrund stehen.

**Ziel**: Neigung (zwei Winkel, Grad) lesbar per `$`-Befehl, optional als Feld im `?`-Status; optional Plausibilitätsprüfung der Gelenkstellung.
**Physikalische Grenze**: Ein Beschleunigungssensor misst nur die Lage zur Schwerkraft. Drehungen um eine **senkrechte** Achse (z. B. SCARA-Gelenke) sind unsichtbar; prüfbar sind nur Gelenke mit nicht-senkrechter Drehachse, und nur in Ruhe (Bewegungsbeschleunigung verfälscht).

**Dateien**
- neu `FluidNC/src/Sensors/LIS3DH.h/.cpp` – `class LIS3DH : public ConfigurableModule` mit `group()`, `init()`, Registrierung `ConfigurableModuleFactory::InstanceBuilder<LIS3DH> lis3dh_module ("lis3dh");` (Muster `OLED.cpp:564`).
- `init()`: Bus `config->_i2c[_i2c_num]` prüfen (Muster `OLED.cpp:27`), WHO_AM_I lesen (= 0x33), `CTRL_REG1` und `CTRL_REG4` schreiben, `$`-Befehl anlegen: `new UserCommand("TL", "Sensor/Tilt", show_tilt, anyState);` (Signatur `Settings.h:385-395`). Synchron → misst nur bei leerem Bewegungspuffer (`ProcessSettings.cpp:1048-1049`), für einen Lagecheck gerade erwünscht.
- Lesen: `write(addr, {0xA8}, 1)` + `read(addr, buf, 6)` (Muster `I2CPinExtenderBase.cpp:28-42`, Rückgabe = Anzahl, nicht 0!).
- optional geändert `FluidNC/src/Report.cpp` (vor `:608`): Feld z. B. `|Tilt:1.2,-0.4` aus einem zwischengespeicherten Wert – **nie** I2C im Report-Pfad lesen. Zwischenspeichern über `poll()` ginge nur mit einem zusätzlichen `Module` (ConfigurableModule hat kein `poll()`, `Module.h:95-105`) oder eigenem Task.
- optional `FluidNC/src/Machine/I2CBus.h/.cpp`: `write_read()` mit Repeated Start (IDF `i2c_master_write_read_device`) – nur nötig, falls STOP-Variante am Gerät versagt; erhöht Patch-Fläche.

**YAML-Beispiel** (Pins aus KiCad; Modulname noch vom LIS3DH-Entwurf)
```yaml
i2c0:
  sda_pin: gpio.21
  scl_pin: gpio.22
  frequency: 100000
lis3dh:                  # für das Board: lis2hh12
  i2c_num: 0
  i2c_address: 24        # 0x18, LIS2DH12 mit SA0 an GND (Board, gemessen)
  samples: 16            # Mittelung
  axis_map: xyz          # Einbaulage, ggf. Vorzeichen
  offset_x_deg: 0.0
  offset_y_deg: 0.0
```

**Aufwand (ehrlich)**
| Teil | Stunden | Begründung |
|---|---|---|
| Build-Umgebung PlatformIO v4.0.0 aufsetzen, Original flashen | 1–2 | Arduino 2.0.17-Paket, Partitionen; erster Build lädt viel |
| Modul LIS3DH (YAML, init, `$TL`, Umrechnung, Mittelung) | 3–4 | ~150–200 Zeilen nach OLED-/Extender-Muster |
| Test am Board, Einbaulage/Offsets, Fehlerfälle (Sensor fehlt, NACK) | 2–3 | Achsenzuordnung ist Erfahrungssache |
| Patch-Datei, Doku, Beispiel-YAML | 1–2 | |
| **Summe Grundausbau** | **7–11** | |
| optional `?`-Statusfeld (Report.cpp + Zwischenspeicher/Task) | +2–4 | Eingriff in Kerncode, Thread-Sicherheit |
| optional Gelenk-Plausibilität (Kinematik → Sollneigung, Schwelle, Alarm) | +6–12 | kinematikabhängig, Alarm-Logik heikel |

**Risiken**
- *Timing*: Stepper-Pulse kommen aus Timer-/RMT-/I2S-Engine, nicht aus dem I2C-Task; blockierendes Lesen stört die ISR nicht direkt. Es verzögert aber den Task, der den Segmentpuffer füllt (Vorlauf ≈ 10 ms × `segments`, `src/Stepping.h:49-54`, Vorgabe 12, `Stepping.cpp:30`). 7 Byte bei 100 kHz ≈ 0,7 ms; Fehlerfall bis 10 ms Timeout je Transaktion (`esp32/i2c.cpp:82`). Synchroner `$`-Befehl umgeht das ganz.
- *Parallelzugriff*: OLED schreibt im Poller-Task (Kern 0), `$`-Befehle laufen im Hauptloop – kein Mutex in `I2CBus` (§5.1.1). Mit OLED auf demselben Bus kollisionsgefährdet.
- *Bus-Störungen*: #1887 zeigt Watchdog-Abstürze im I2C-Interrupt bei schwachen Pull-ups; interne ESP32-Pull-ups sind laut Maintainer ~10× zu hochohmig. Externe Pull-ups (z. B. 4,7 kΩ) am Board prüfen, besonders bei herausgeführter, langer Leitung.
- *Flash/RAM*: Modul klein (geschätzt wenige kB); `min_littlefs.csv` (4-MB-Flash) bei `wifi` knapp – nach Build `pio run -t size` prüfen.
- *Wartung*: 565 geänderte Dateien bis v4.1.1, Treiberwechsel auf main, Maintainer erwägt I2C-Entfernung → Patch muss bei jedem Update neu geprüft werden; ein reines Zusatzmodul (neue Datei) ist robuster als Eingriffe in `GCode.cpp`/`Report.cpp`.

**Alternativen**
- (a) Sensor nicht nutzen – kein Risiko, kein Aufwand; Lagecheck entfällt.
- (b) Patch gegen v4.0.0 (eigene Datei + Registrierung, ohne Kern-Eingriff) – empfohlener Einstieg.
- (c) Fork – ChKendel/FluidNC existiert bereits mit generischem M260/M261. Reicht für Diagnose/Host-seitige Auswertung sofort (Host sendet M260/M261 und rechnet Winkel selbst). Nachteil: Basis 4aa40185 statt v4.0.0, `GCode.cpp`-Eingriff, nicht auf v4.1.x anwendbar.
- (d) Sensor über externen Host per I2C lesen: Nur möglich, wenn die herausgeführten Leitungen am selben Bus wie der LIS3DH hängen. **Ist `i2c0:` in FluidNC konfiguriert, ist der ESP32 Master; ein zweiter Master (Raspberry Pi o. ä.) kollidiert** – FluidNC sieht keinen Multi-Master-Betrieb vor (kein Arbitrierungs-/Wiederholungscode in `I2CBus.cpp`, nur `log_warn`, Z. 65-67); verlorene Arbitrierung oder ein hängender Bus wären die Folge. Gangbar nur, wenn FluidNC **kein** `i2c0:` auf diesen Pins hat (dann fasst FluidNC sie nicht an, `Main.cpp:96-102`) und der Host alleiniger Master ist; Pegel (3,3 V) und Pull-ups beachten. Dann ist FluidNC unverändert, der Winkel liegt aber nur beim Host.

## 5.4 LIS3DH als Neigungssensor (Datenblatt DocID17530 Rev 2, Dez. 2016)

- **Adresse**: SAD = `001100x`b; SA0 an VDD → 0x19, an GND → 0x18 (S. 25).
- **Registerzugriff**: nach SAD+W das Sub-Address-Byte; 7 LSB = Register, **MSB = 1 → Auto-Increment** (S. 25). Lesen: ST, SAD+W, SUB, **SR** (Repeated Start), SAD+R, Daten, NMAK, SP (S. 25-26, Tab. 19/20). FluidNC kann kein SR (§5.1.1); der Fork-Test zeigt, dass STOP+START am LIS3DH funktioniert (§5.2).
- **WHO_AM_I 0x0F** = `00110011` = 0x33 (S. 34, Tab. 24).
- **CTRL_REG1 0x20** = ODR[3:0] | LPen | Zen | Yen | Xen; Vorgabe ODR 0000 = Power-down; 0101 = 100 Hz (S. 35, Tab. 29-31). Vorschlag `0x57` (100 Hz, LPen = 0, XYZ an) – Achtung: Rev 1 (2010) nennt für 0000 fälschlich 50 Hz.
- **CTRL_REG4 0x23** = BDU | BLE | FS1 | FS0 | HR | ST1 | ST0 | SIM; BDU = 1 hält MSB/LSB konsistent, FS 00 = ±2 g, HR = 1 High-Resolution (S. 37, Tab. 37/38). Vorschlag `0x88`.
- **Modi/Empfindlichkeit** (S. 16, Tab. 10; S. 10, Tab. 4): Low-power 8 bit/16 mg, Normal 10 bit/4 mg, High-Resolution 12 bit/**1 mg/digit** bei ±2 g; HR-Bandbreite ODR/9.
- **Ausgabe** OUT_X_L 0x28 … OUT_Z_H 0x2D, Zweierkomplement **linksbündig** (S. 40). Lesen: Zeiger `0x28 | 0x80 = 0xA8`, 6 Bytes; HR: `raw = (int16_t)(H<<8 | L) >> 4` → mg.
- **Mittelung**: N Proben (z. B. 16 bei 100 Hz = 160 ms) arithmetisch mitteln; alternativ FIFO 32 Stufen im Chip (S. 1, S. 22-23, `FIFO_CTRL_REG 0x2E`) – im Patch eher nicht nötig.
- **Winkel** (übliche Form; AN3461 definiert Pitch = Winkel der X-Achse, Roll = Winkel der Y-Achse zur Horizontalen, Theta = Z-Achse zur Schwerkraft, und empfiehlt Zwei-Achsen-arctan mit Quadrantenauswertung, S. 3-4; Formeln dort als Grafik):
  `roll = atan2(ay, az)`, `pitch = atan2(−ax, sqrt(ay² + az²))` (Grad = ·180/π). atan2 löst die Quadranten auf; Nullpunkt/Einbaulage per Offset im YAML. Genauigkeit nahe ±90° schlechter, da dort die betreffende Achse kaum Empfindlichkeit hat (AN3461 S. 2-3).

## 5.5 Patch oder Fork (GPL-3.0)

FluidNC steht unter GPLv3 «or later» (`LICENSE:3-7`). Wer Firmware-Binärdateien weitergibt, muss den vollständigen geänderten Quelltext («Corresponding Source») zugänglich machen; er darf auf einem anderen Server liegen, sofern neben dem Binary klar steht, wo (`LICENSE:290-304`, §6d). Geänderte Dateien brauchen einen sichtbaren Änderungsvermerk (§5a, `LICENSE:232`).

| | Patch `firmware/fluidnc-patches/*.patch` gegen Tag v4.0.0 | Fork-Repo mit Zweig (`ChKendel/FluidNC`, Zweig `v4.0.0-i2c`, seit 2026-11-24) |
|---|---|---|
| GPL-Nachweis | Patch + Tag-Verweis + Bauanleitung; «vollständiger Quelltext» nur zusammen mit upstream – Anleitung muss eindeutig sein | direkt vollständig, klar erfüllt |
| Nachvollziehbarkeit | klein, im eigenen Projekt-Repo versioniert, Review leicht | Diff gegen Tag im Web sichtbar, aber zweites Repo |
| Update auf neue FluidNC-Version | `git apply --3way`, Konflikte sichtbar | Rebase/Merge, gleiche Konflikte |
| Bauen durch Dritte | Klonen + Patchen nötig | Klonen genügt, CI möglich |
| Upstream-Beitrag | schwierig | PR möglich (Maintainer lehnt I2C-Ausbau aber eher ab, §5.1.2) |

**Empfehlung**: Entwicklung in einem **Zweig des bestehenden Forks** auf Basis **Tag v4.0.0** (nicht 4aa40185), damit die gelieferte Firmware exakt v4.0.0 + Änderung ist; zusätzlich die daraus erzeugte Patch-Datei in `firmware/fluidnc-patches/` des Projekt-Repos ablegen, mit Verweis auf Fork-Zweig und Commit. Änderung als eigenes Modul (`Sensors/LIS3DH.*`) halten, Kern-Eingriffe (`Report.cpp`, `GCode.cpp`) nur, wenn wirklich nötig. Das M260/M261 des Forks lässt sich sauber auf v4.0.0 anwenden und kann als Diagnose-Werkzeug mitgenommen werden.

**Entschieden 2026-12-01** (hardware3Driver, Entscheid D5): FluidNC bleibt
vom Board-Projekt getrennt. Keine Patch-Dateien in hardware3Driver; die
Erweiterungen und ihre Doku leben nur in diesem Fork (seit 2026-12-18 in
`docs/i2c/`).

## 5.6 Quellen (abgerufen 2026-11-24)

FluidNC v4.0.0 (b812b52a), Pfade unter `FluidNC/`:
- `src/Machine/I2CBus.h:9-29`, `src/Machine/I2CBus.cpp:5-79`, `include/Driver/fluidnc_i2c.h:10-12`
- `esp32/i2c.cpp:5-95`, `esp32/arduino_i2c_driver.cpp:5-33`, `esp32/esp32/Platform.h:15-25,49`, `esp32/esp32/GPIOCapabilities.cpp:19-56`
- `src/Machine/MachineConfig.h:69-91`, `src/Machine/MachineConfig.cpp:37-89`, `src/Main.cpp:68-136`
- `src/Module.h:1-115`, `src/Configuration/GenericFactory.h:50-128`, `src/Configuration/Configurable.h:22-26`
- `src/OLED.h:120-128`, `src/OLED.cpp:26-91,564`, `src/SSD1306_I2C.cpp:11-15,33,68,87`
- `src/Extenders/I2CPinExtenderBase.cpp:28-60,76-92`, `src/Extenders/PCA9539.cpp:20`, `src/Extenders/PCA9535_9555.cpp:20`
- `src/GCode.cpp:614-732`, `src/GCode.h:49-50`, `src/Report.cpp:164,374,394,492-610`
- `src/Protocol.cpp:125-143,208-215`, `src/Config.h:17`, `src/Settings.h:380-404`, `src/ProcessSettings.cpp:168,959-1018,1042-1056`, `src/FileCommands.cpp:653-682`
- `src/Parameters.cpp:108,200-240,404-425`, `src/Stepping.h:49-56`, `src/Stepping.cpp:30,216`
- `platformio.ini:11-18,63-105,137-156`, `example_configs/4x_2209_atc.yaml:10-22,42-44`, `LICENSE:1-17,232,263-304`

Andere Stände: v4.1.1 `fdc17a2c`, main `97dfddce` (`esp32/i2c.cpp`, `esp32/esp32/Platform.h:100-102`, `platformio.ini:133`, `src/Report.cpp`).

Web:
- https://github.com/bdring/FluidNC (Tags via `git ls-remote`), https://github.com/bdring/FluidNC/issues/1544#issuecomment-3175550666, https://github.com/bdring/FluidNC/issues/1887 (Kommentare -5960204600, -5971005948), PRs #1948, #1951, #1952, #777
- GitHub-Such-API `https://api.github.com/search/issues?q=repo:bdring/FluidNC+<Begriff>`
- https://github.com/ChKendel/FluidNC, Commit `15951904` (`README_i2c.md`, `docs/i2c-gcode-integration.md`), Vergleich `https://api.github.com/repos/bdring/FluidNC/compare/main...ChKendel:FluidNC:main`
- http://wiki.fluidnc.com/en/config/displays, http://wiki.fluidnc.com/en/config/extenders (Seite «Extenders» veraltet: Schlüssel `i2c:`/`sda:` passen nicht zum Code `i2c0:`/`sda_pin`)
- LIS3DH-Datenblatt DocID17530 Rev 2 (Dez. 2016), Kopie https://cdn.sparkfun.com/assets/b/c/1/3/a/CD00274221.pdf (st.com nicht erreichbar); Rev 1 (Mai 2010) https://ece-classes.usc.edu/ee459/library/datasheets/LIS3DH.pdf nur zum Vergleich
- Freescale AN3461 Rev 2 (06/2007) «Tilt Sensing Using Linear Accelerometers», Kopie https://www.thierry-lequeu.fr/data/AN3461.pdf
