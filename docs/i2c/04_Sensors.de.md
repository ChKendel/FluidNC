# Allgemeine Sensor-Erweiterung `Sensors/`

[English](04_Sensors.md)

**Stand 2026-12-19:** gebaut (`pio run -e wifi`), `lis2dh12` am Board
`hand` erstmals getestet (§10), `vl53l4cd` noch ohne Sensor. Zweig `main`.

## 1 Zweck

Eine Erweiterung, die alle I2C-Sensoren gleich bedient: ein YAML-Abschnitt
`sensors:`, ein Satz Befehle `$Sensors…`, ein Ausgabeformat `[SNS:…]`. Je
Sensor gibt es nur einen kleinen Treiber. Erste Treiber:

| Treiber | Gerät | Adresse | Werte |
|---|---|---|---|
| `lis2dh12` | Lagesensor LIS2DH12 auf dem Board (auch LIS3DH) | 0x18 (24) | `x_mg,y_mg,z_mg` |
| `vl53l4cd` | Abstandssensor VL53L4CD (Time of Flight) an J16 | 0x29 (41) | `mm,status,sigma_mm,signal_kcps` |

Die Erweiterung besteht nur aus neuen Dateien. **Keine Originaldatei von
FluidNC wurde geändert**; `M260`/`M261` bleiben, wie sie sind. Die Dateien
werden vom bestehenden `build_src_filter` (`+<**/*.cpp>`) mitgebaut,
`platformio.ini` ist unverändert.

## 2 Dateien

| Datei | Zeilen | Inhalt |
|---|---|---|
| `FluidNC/src/Sensors/Sensors.h` | 71 | Treiber-Schnittstelle `SensorDriver`, `SensorFactory` |
| `FluidNC/src/Sensors/Sensors.cpp` | 240 | Abschnitt `sensors:`, Bedienung im Poller, Befehle, Ausgabe |
| `FluidNC/src/Sensors/LIS2DH12.cpp` | 34 | Treiber `lis2dh12` |
| `FluidNC/src/Sensors/VL53L4CD.cpp` | 217 | Treiber `vl53l4cd`, übertragen aus dem ULD von ST (BSD-3-Clause-Hinweis in der Datei) |

## 3 Konfiguration

```yaml
i2c0:
  sda_pin: gpio.21
  scl_pin: gpio.22
  frequency: 100000
sensors:
  i2c_num: 0
  lis2dh12:
    i2c_address: 24
    period_ms: 100
  vl53l4cd:
    i2c_address: 41
    timing_budget_ms: 20
    period_ms: 50
```

| Schlüssel | Wo | Vorgabe | Bedeutung |
|---|---|---|---|
| `i2c_num` | `sensors:` | 0 | Bus `i2cN`; muss konfiguriert sein, sonst sind alle Sensoren aus (Fehler beim Start) |
| `i2c_address` | je Sensor | 24 / 41 | 7-bit-Adresse, dezimal |
| `period_ms` | je Sensor | 100 / 50 | Abstand zwischen zwei Lesungen |
| `stream_ms` | je Sensor | 0 | Stream-Intervall gleich nach dem Start, 0 = aus (siehe §4) |
| `timing_budget_ms` | `vl53l4cd` | 50 | Messzeit 10…200 ms (ULD `SetRangeTiming`, Dauerbetrieb) |

Beim VL53L4CD ist `period_ms` der Abstand der «Daten bereit»-Prüfungen: Ist
das Ergebnis noch nicht da, prüft der Treiber alle 2 ms erneut. Mit
`period_ms` = `timing_budget_ms` wird jede Messung kurz nach ihrem Ende
gelesen; ein grösseres `period_ms` liest weniger Messungen (welches
Ergebnis der Sensor dazwischen bereithält, ist am Board zu prüfen, §10).

- Ohne `sensors:` wird nichts angelegt: kein Objekt, kein Befehl, kein
  Poll-Eintrag; FluidNC verhält sich genau wie vorher.
- Ein konfigurierter Sensor, der beim ersten Kontakt nicht antwortet (oder
  mit falscher Kennung: WHO_AM_I 0x33, Modell-ID 0xEBAA), meldet
  `[MSG:WARN: Sensors: <name> not found, disabled]` und bleibt bis zum
  nächsten Neustart aus; FluidNC läuft normal weiter. Der erste Kontakt
  geschieht im ersten Poll, wenige Millisekunden nach dem Start (§6).
- Die Werte lassen sich wie jeder andere Konfigurationswert zur Laufzeit
  anzeigen und ändern, z. B. `$/sensors/lis2dh12/stream_ms=500`.

## 4 Befehle

Alle Befehle sind asynchron (`AsyncUserCommand`): Sie warten nicht auf
einen leeren Bewegungspuffer, sind in jedem Zustand erlaubt und **greifen
nie auf den I2C-Bus zu**; sie lesen nur die zwischengespeicherten Werte.

| Befehl | Kurzform | Wirkung |
|---|---|---|
| `$Sensors` | `$SN` | eine Zeile je Sensor: Name, Zustand, Adresse, Periode, Stream-Intervall, laufende Nummer, Alter des letzten Werts, Werte |
| `$Sensors/Read=<name>` | `$SR=<name>` | die letzte zwischengespeicherte Messung als eine Zeile `[SNS:…]` an den fragenden Kanal |
| `$Sensors/Stream=<name>,<ms>` | `$SM=<name>,<ms>` | Messungen als Zeilen `[SNS:…]` an alle Kanäle, höchstens eine Zeile je `<ms>`; `1` = jede Messung, `0` = aus |

Die Kurzformen `SN`, `SR`, `SM` sind gegen alle Befehle und Einstellungen
von v4.0.0 geprüft (`SA`, `SC`, `SS`, `SLP`, `S` gibt es; keine
Überschneidung). Die Stream-Einstellung wird nicht gespeichert; nach einem
Neustart gilt `stream_ms` aus der YAML (Vorgabe aus).

Beispielausgabe von `$Sensors`:

```
[MSG:SNS lis2dh12 state=ok addr=24 period_ms=100 stream_ms=0 seq=5321 age_ms=37 values=1012,-16,-76]
[MSG:SNS vl53l4cd state=disabled addr=41 period_ms=50 stream_ms=0 seq=0 age_ms=0 values=]
```

Zustände: `init` (noch nicht angesprochen), `ok`, `disabled` (beim Start
nicht gefunden oder Bus fehlt), `error` (5 Fehllesungen in Folge oder
Zeitüberschreitung; Neustartversuch alle 5 s).

## 5 Ausgabezeilen

```
[SNS:<name>,<seq>,<t_ms>,<v1>,<v2>,…]
[SNS:<name>,ERR,<text>]
```

- `seq` zählt die Messungen je Sensor ab 1; Lücken in einem Stream sind
  nicht ausgegebene Messungen (Stream-Intervall), keine verlorenen Lesungen.
- `t_ms` = Millisekunden seit dem Start, als die Lesung begann (FluidNC
  `get_ms()`, FreeRTOS-Tick, dieselbe Zeitbasis wie `millis()`).
- Werte sind ganze Zahlen: lis2dh12 `x_mg,y_mg,z_mg`; vl53l4cd
  `mm,status,sigma_mm,signal_kcps` mit Status wie im ULD (`0` = gültig,
  `255` = kein Ziel / keine SPADs, übrige siehe ST UM2931).
- `ERR`-Texte: `i2c` (5 Fehlübertragungen in Folge), `boot timeout`,
  `vhv timeout`, `start timeout`, `no data` (VL53L4CD 1 s ohne Ergebnis);
  `$Sensors/Read` antwortet ausserdem `ERR,no data` vor dem ersten Wert und
  je nach Zustand `ERR,disabled` / `ERR,error`.

Beispiele:

```
[SNS:lis2dh12,5321,532140,1012,-16,-76]
[SNS:vl53l4cd,812,532155,412,0,3,1850]
[SNS:vl53l4cd,ERR,i2c]
```

**Weg zu den Kanälen:** Stream- und `ERR`-Zeilen werden mit
`log_stream(allChannels, …)` geschrieben, also als `LogStream` mit Stufe
`MsgLevelNone` in die Ausgabe-Warteschlange von FluidNC; der Ausgabe-Task
gibt sie an `AllChannels::print_msg`, das sie an jeden angemeldeten Kanal
schreibt (USB/UART, Telnet, WebSocket). Stufe `None` passiert jeden
Kanalfilter, `$Message/Level` kann die Zeilen also nicht unterdrücken.
Antworten auf `$Sensors` und `$Sensors/Read` gehen nur an den fragenden
Kanal.

## 6 Regelmässige Bedienung

`ConfigurableModule` hat kein `poll()`. Möglich waren ein zusätzliches
`Module`, dessen `poll()` FluidNC aufruft, oder ein eigener FreeRTOS-Task.
**Gewählt: das zusätzliche `Module`.** `sensors:` trägt es in seinem
`init()` bei `ModuleFactory` ein; der Task «poller» von FluidNC
(`Protocol.cpp:125`, Kern 0, Priorität 1) ruft in jedem Durchlauf `poll()`
aller Module auf, etwa jede Millisekunde (`vTaskDelay(1)`). Der Poller
startet erst nach allen `init()`-Aufrufen, das Eintragen hat also keinen
Wettlauf.

Gründe:
- kein zusätzlicher Task, kein zusätzlicher Stack (typisch 8 kB), keine
  zweite Planungsentscheidung;
- auch der OLED-Treiber macht seinen I2C-Verkehr im Poller-Task
  (`OLED::autoReport` aus `pollChannels`); Erweiterung und OLED sind damit
  von selbst nacheinander;
- der Poller wird durch Bewegung nie angehalten; er pausiert nur während
  XModem-Uploads.

Regeln in der Erweiterung:
- jedes `poll()` bedient **höchstens einen Sensor** (reihum), die Sensoren
  kommen also nacheinander dran, und ein Durchlauf kostet höchstens die
  Übertragungen eines Sensors;
- ein Sensor wird nur bedient, wenn er fällig ist (`period_ms`, oder
  früher, wenn sein Treiber in einer Startwartezeit ist);
- kein `delay`: Bootwarten des VL53L4CD (Register 0x00E5 = 3),
  VHV-Kalibrierung und erste Messung sind ein Zustandsautomat mit einer
  Prüfung alle 2 ms und je 1 s Zeitgrenze; die 91 Byte
  Grundkonfiguration werden in Blöcken zu 16 Byte geschrieben, einer je
  Aufruf.

Kosten im Poller: LIS2DH12 ≈ 0.9 ms Buszeit je Lesung (Zeiger + 6 Byte bei
100 kHz), also ≈ 1 % bei 100 ms. VL53L4CD ≈ 0.6 ms für die Prüfung
«bereit», ≈ 2.2 ms für Ergebnis + Löschen. Während ein Durchlauf läuft,
liest der Poller keine Echtzeitzeichen (Vorschub-Halt, Reset); die
Verzögerung beträgt wenige Millisekunden, höchstens 10 ms je fehlgeschlagener
Übertragung (I2C-Zeitgrenze).

## 7 I2C und Tasks

- Zugriff nur über `Machine::I2CBus` (`config->_i2c[n]`): `write()` /
  `read()` liefern die Anzahl Bytes, −1 bei Fehler. Repeated Start gibt es
  nicht: Registerzeiger schreiben, STOP, dann lesen. 16-bit-Registeradressen
  (VL53L4CD) gehen als zwei Adressbytes. Mehrbyte-Schreiben nutzt das
  automatische Weiterzählen der Adresse im Gerät (das ULD selbst schreibt
  Wörter und Doppelwörter so).
- `I2CBus::write()` meldet bei jedem fehlgeschlagenen Schreiben
  `[MSG:WARN: Error writing to I2C device -1]` (Kerncode, unverändert). Ein
  fehlender Sensor erzeugt deshalb beim Start eine solche Warnung, ein
  Sensor im Zustand `error` eine je Neustartversuch (alle 5 s).
- **Serialisierung im ESP-IDF** (geprüft 2026-12-18): Dieser Bau nutzt das
  Arduino-ESP32-Paket 2.0.17 (`framework-arduinoespressif32` 3.20017),
  ESP-IDF **v4.4.7**, Legacy-Treiber `driver/i2c.h`. `esp32/i2c.cpp` ruft
  `i2c_master_write_to_device()` / `i2c_master_read_from_device()` auf;
  beide bauen eine Befehlsliste und führen sie mit `i2c_master_cmd_begin()`
  aus, das den Mutex `cmd_mux` des Ports für die ganze Übertragung hält
  (angelegt in `i2c_driver_install`; der IDF-Quelltext liegt nicht im Paket,
  aber die Header und der Text «i2c semaphore error» in `libdriver.a`
  passen zum Treiber v4.4). **Jedes einzelne `write()` oder `read()` ist
  also je Port unteilbar**, auch zwischen Tasks; ein Task, der länger als
  die Zeitgrenze (10 ms) wartet, erhält −1.
- **Nicht unteilbar** ist das Paar «Zeiger schreiben + lesen». M260/M261
  laufen in der Hauptschleife (Kern 1) und können dazwischenkommen. Zu
  einem *anderen* Gerät ist das harmlos (jedes Gerät hat seinen eigenen
  Registerzeiger). Zum *selben* Gerät (z. B. der Host liest 0x18 mit
  `M260 P24 Q168` / `M261 P24 L6`, während `lis2dh12` konfiguriert ist)
  kann eine Lesung der einen oder anderen Seite verschobene Bytes liefern.
  Deshalb: Ein Gerät unter `sensors:` mit `$Sensors/Read` lesen, nicht mit
  M260/M261.
  **Am Board gemessen (2026-12-18, Board `hand`):** Der Host las den
  LIS2DH12 weiter alle 2 s mit M260/M261 (Lage `Q168` + `L6`, Temperatur
  `Q140` + `L2`), während `lis2dh12` unter `sensors:` lief. Die
  Temperatur-Antworten lauteten vorher stets `xx 22` / `xx 23`, danach
  zweimal `FD 90` und `FA 30`: Bytes der Beschleunigung, weil der Poller
  seinen Zeiger `0xA8` zwischen Zeiger und Lesen des Hosts setzte. Ein Host,
  der ein Gerät unter `sensors:` noch selbst liest, muss auf
  `$Sensors/Read` umgestellt werden.
- I2C-Störungen an langen Kabeln können FluidNC im I2C-Interrupt abstürzen
  lassen (Upstream-Issue #1887, `01_Accelerometer_LIS2DH12.de.md` §5.1.2);
  die Erweiterung kann das nicht verhindern.

## 8 Einen Sensor ergänzen

Eine neue Datei `FluidNC/src/Sensors/<NAME>.cpp`, sonst nichts (der Treiber
meldet sich selbst an, es gibt keine Liste zu ändern):

```cpp
#include "Sensors.h"

namespace Sensors {
    class MySensor : public SensorDriver {
    public:
        MySensor(const char* name) : SensorDriver(name) { _address = 0x40; }

        bool begin() override {  // erster Kontakt, ohne Warten
            uint8_t id;
            return read_reg(0x0F, &id, 1) && id == 0x42 && write8(0x20, 0x01);
        }
        int service(uint32_t now, int32_t* v) override {  // wenn fällig
            uint8_t b[2];
            if (!read_reg(0x28, b, 2)) {
                return -1;  // I2C-Fehler, 5 in Folge -> Zustand error
            }
            v[0] = int16_t(b[1] << 8 | b[0]);
            return 1;  // Anzahl Werte (max. 4), 0 = noch nichts Neues
        }
    };
    SensorFactory::InstanceBuilder<MySensor> mysensor_registration("mysensor");
}
```

- Der Name der Registrierung ist der YAML-Schlüssel unter `sensors:` und
  der Name in `[SNS:…]`.
- Weitere YAML-Werte: `group()` überschreiben, zuerst
  `SensorDriver::group()` aufrufen (siehe `VL53L4CD.cpp`,
  `timing_budget_ms`).
- 16-bit-Registeradressen: im Konstruktor `_reg_bytes = 2` setzen.
- Warten: 0 zurückgeben und `_next_ms = now + <ms>` setzen; nie `delay`.
- Schwere Fehler: `_err = "<text>"` setzen und −2 zurückgeben.
- Höchstens 4 Werte (`kMaxValues`); mehr heisst diese Konstante ändern.

## 9 Flash-Bedarf

| | `firmware.bin` | Zeile «Flash» von `pio run -e wifi` |
|---|---|---|
| vorher (HEAD `cf23f302`, neu gebaut 2026-12-18) | 1 910 736 Byte | 96.8 % (1 904 137 von 1 966 080) |
| mit Erweiterung | 1 919 392 Byte | 97.3 % (1 912 789 von 1 966 080) |
| Unterschied | +8 656 Byte | +8 652 Byte |

Freier Platz in der App-Partition: 1 966 080 − 1 919 392 = 46 688 Byte.
RAM (statisch) +56 Byte.

## 10 Tests

**Gemacht:** Bau (`pio run -e wifi`, keine Warnungen aus den neuen
Dateien); die Grundkonfiguration des VL53L4CD wurde per Skript Byte für
Byte mit der Tabelle im ULD verglichen.

**Erster Test am Board `hand` (2026-12-18)**, Firmware
`v4.0.0-i2c-27de19df` (Stand dieses Commits ohne Doku), über WLAN geladen
(`/updatefw`, `03_Build_Flash.de.md` §Update über WLAN):

| Nr. | Prüfung | Ergebnis |
|---|---|---|
| – | Start, `$I`, `$SS` | Version richtig, alle drei Treibertests bestanden, WLAN verbunden |
| 6 | Konfiguration ohne `sensors:` | `$Sensors…` → `error:3`, FluidNC wie vorher ✅ |
| 2 | `$Sensors` mit `lis2dh12` (`period_ms: 100`) | `state=ok`, `seq` 152 → 424 in etwa 27 s (≈ 10/s) ✅ |
| 3 | `$Sensors/Read=lis2dh12` | `[SNS:lis2dh12,424,47295,-117,267,838]`, Betrag ≈ 0.89 g, plausibel ✅ |
| – | Host liest denselben Sensor mit M260/M261 | Kollision gemessen, siehe §7 ⚠️ |
| 4, 5, 7–10 | Strom, Joggen, falsche Adresse, VL53L4CD, Dauerlauf | offen |

**Am Board zu tun** (zuerst Testboard, dann `hand`; flashen wie in
`03_Build_Flash.de.md`, dann `sensors:` in `config.yaml` ergänzen und neu
starten):

1. Startmeldungen: `[MSG:INFO: Sensors: lis2dh12 i2c0 address 0x18]`,
   `[MSG:INFO: Sensors: lis2dh12 found]`; ohne ToF-Sensor
   `[MSG:WARN: Sensors: vl53l4cd not found, disabled]`. `$SS` zeigt das
   Startprotokoll nochmals.
2. `$Sensors` → Zustände, `seq` steigt zwischen zwei Aufrufen, `age_ms` ≤ `period_ms`.
3. `$Sensors/Read=lis2dh12` → `[SNS:lis2dh12,…,x,y,z]`; Board aufrecht etwa
   1000 mg auf einer Achse, Betrag ≈ 1000 mg (Vergleich mit §5.2.1 von
   `01_Accelerometer_LIS2DH12.de.md`).
4. `$Sensors/Stream=lis2dh12,500` → zwei Zeilen je Sekunde;
   `$Message/Level=None` → Zeilen kommen weiter; `$Sensors/Stream=lis2dh12,0`
   → Ende.
5. Dasselbe beim Joggen oder mit laufendem Programm: Zeilen kommen weiter,
   Bewegung ruhig, Vorschub-Halt `!` reagiert wie vorher.
6. Konfiguration ohne `sensors:` → `$Sensors` antwortet `error:3`
   (unbekannter Befehl), FluidNC wie vorher.
7. Falsche Adresse (z. B. `i2c_address: 25`) → Warnung, `disabled`,
   FluidNC läuft weiter.
8. ToF-Kabel während des Streams lösen oder SDA berühren → nach 5 Fehlern
   `[SNS:vl53l4cd,ERR,i2c]`, Neustartversuch alle 5 s, nach dem Wiederanstecken
   wieder `ok`.
9. VL53L4CD: `$Sensors/Stream=vl53l4cd,1` → Zeilen etwa im Takt der Messzeit;
   Abstand gegen Massstab bei 100/300/600 mm, Status 0; ohne Ziel → Status
   255 oder ≠ 0. Auf `boot timeout` / `vhv timeout` achten (hiesse, dass
   die Blockschreibungen zu 16 Byte nicht angenommen werden: dann die
   Grundkonfiguration Byte für Byte schreiben). Danach `period_ms: 50` mit
   `timing_budget_ms: 20`: folgt `mm` einer bewegten Hand ohne Verzögerung
   (frisches, nicht altes Ergebnis)?
10. Beide Sensoren 10 min mit voller Rate streamen, `$Heap` prüfen und dass
    keine `ERR`-Zeilen kommen.
