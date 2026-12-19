# I2C-Erweiterungen dieses Forks

[English](README.md)

Dieser Fork von [FluidNC](https://github.com/bdring/FluidNC) erweitert
FluidNC v4.0.0 um den Zugriff auf den I2C-Bus. Gebaut und getestet wird er
auf dem Controller-Board [hardware3Driver](https://github.com/ChKendel/hardware3Driver)
(ESP32, drei TMC2209). Das Board-Projekt selbst verwendet das unveränderte
FluidNC und verweist nur auf diesen Fork.

## Geräte am Bus

Bus `i2c0` auf gpio.21 (SDA) / gpio.22 (SCL), 100 kHz, Pull-ups 3.3 kΩ auf dem
Board; nach aussen geführt an den Lötaugen J16 (3.3 V, SDA, SCL, GND).

| Adresse | Gerät | Stand | Doku |
|---|---|---|---|
| 0x18 | LIS2DH12, Lagesensor auf dem Board | läuft: Host liest über `M260`/`M261`; Treiber `lis2dh12` der Sensor-Erweiterung läuft am Board `hand` (erster Test 2026-12-18, `04_Sensors.de.md` §10); nicht beide Wege gleichzeitig (§7) | [01_Accelerometer_LIS2DH12.de.md](01_Accelerometer_LIS2DH12.de.md), [04_Sensors.de.md](04_Sensors.de.md) |
| 0x29 | VL53L4CD, Abstandssensor (Time of Flight) an J16 | Treiber `vl53l4cd` der Sensor-Erweiterung geschrieben, ungetestet (Sensor noch nicht angeschlossen) | [02_ToF_VL53L4CD.de.md](02_ToF_VL53L4CD.de.md), [04_Sensors.de.md](04_Sensors.de.md) |

Beide bedient die allgemeine Sensor-Erweiterung `FluidNC/src/Sensors/`
(Abschnitt `sensors:`, Befehle `$Sensors…`, Zeilen `[SNS:…]`).

## Dateien

| Datei | Inhalt |
|---|---|
| [`../../README_i2c.md`](../../README_i2c.md) | Referenz der G-Code-Befehle `M260`/`M261` (englisch) |
| [`../i2c-gcode-integration.md`](../i2c-gcode-integration.md) | Analyse und Umsetzung von `M260`/`M261` |
| [01_Accelerometer_LIS2DH12.de.md](01_Accelerometer_LIS2DH12.de.md) | Was FluidNC v4.0.0 an I2C bietet, Lagesensor, Vorschlag Modul, Patch oder Fork |
| `01_Accelerometer_LIS2DH12.de.tex` | gekürzte Fassung als Buchkapitel (aus dem Buch von hardware3Driver) |
| [02_ToF_VL53L4CD.de.md](02_ToF_VL53L4CD.de.md) | Planung VL53L4CD: Firmware, Driver, Scan-Modus, Update über WLAN |
| [03_Build_Flash.de.md](03_Build_Flash.de.md) | Zweige, Bauen, Flashen, erste Messungen am Board |
| [04_Sensors.de.md](04_Sensors.de.md) | allgemeine Sensor-Erweiterung `Sensors/`: YAML, Befehle, Ausgabezeilen, Tasks, Sensor ergänzen, Tests |

## Zweige

Seit 2026-12-19 gibt es nur noch einen Zweig: **`main`** = FluidNC-Release
v4.0.0 + `M260`/`M261` + festgelegte Abhängigkeiten + Sensor-Erweiterung
`Sensors/`. Versionen sind Tags:

| Tag | Inhalt |
|---|---|
| `v4.0.0-i2c-1` | v4.0.0 + `M260`/`M261` + festgelegte Abhängigkeiten (fe35eb46) |
| `archive/i2c-alt-4aa40185` | ältester Stand von `M260`/`M261` auf Basis 4aa40185, nur gesichert |

Bis 2026-12-18 hiess der Arbeitszweig `v4.0.0-i2c`, und `main` war eine
Kopie von bdring/FluidNC main. Das Original ist über das Remote `upstream`
(bdring/FluidNC) erreichbar; auf neue Releases von FluidNC wird bewusst
umgezogen, nicht laufend nachgezogen.

Lizenz: GPL-3.0 wie FluidNC.
