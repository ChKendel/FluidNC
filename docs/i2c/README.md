# I2C extensions of this fork

[Deutsch](README.de.md)

This fork of [FluidNC](https://github.com/bdring/FluidNC) adds access to the
I2C bus to FluidNC v4.0.0. It is built and tested on the controller board
[hardware3Driver](https://github.com/ChKendel/hardware3Driver) (ESP32, three
TMC2209). The board project itself uses unmodified FluidNC and only refers
to this fork.

## Devices on the bus

Bus `i2c0` on gpio.21 (SDA) / gpio.22 (SCL), 100 kHz, 3.3 kΩ pull-ups on the
board; brought out on the solder pads J16 (3.3 V, SDA, SCL, GND).

| Address | Device | Status | Documentation |
|---|---|---|---|
| 0x18 | LIS2DH12 accelerometer on the board | working: the host reads it with `M260`/`M261`; driver `lis2dh12` of the sensor extension runs on the board `hand` (first test 2026-12-18, `04_Sensors.md` §10); do not use both ways at once (§7) | [01_Accelerometer_LIS2DH12.md](01_Accelerometer_LIS2DH12.md), [04_Sensors.md](04_Sensors.md) |
| 0x29 | VL53L4CD time-of-flight distance sensor on J16 | driver `vl53l4cd` of the sensor extension written, untested (sensor not yet connected) | [02_ToF_VL53L4CD.md](02_ToF_VL53L4CD.md), [04_Sensors.md](04_Sensors.md) |

Both are served by the generic sensor extension `FluidNC/src/Sensors/`
(section `sensors:`, commands `$Sensors…`, lines `[SNS:…]`).

## Files

| File | Content |
|---|---|
| [`../../README_i2c.md`](../../README_i2c.md) | reference of the G-code commands `M260`/`M261` |
| [`../i2c-gcode-integration.md`](../i2c-gcode-integration.md) | analysis and implementation of `M260`/`M261` (German) |
| [01_Accelerometer_LIS2DH12.md](01_Accelerometer_LIS2DH12.md) | what FluidNC v4.0.0 offers for I2C, accelerometer, proposed module, patch or fork |
| `01_Accelerometer_LIS2DH12.de.tex` | shortened German version as a book chapter (from the hardware3Driver book) |
| [02_ToF_VL53L4CD.md](02_ToF_VL53L4CD.md) | VL53L4CD plan: firmware side, host side, scan mode, update over WLAN |
| [03_Build_Flash.md](03_Build_Flash.md) | branches, building, flashing, first measurements on the board |
| [04_Sensors.md](04_Sensors.md) | generic sensor extension `Sensors/`: YAML, commands, output lines, threading, adding a sensor, tests |

Each `.md` has a German counterpart `.de.md`.

## Branches

Since 2026-12-19 there is only one branch: **`main`** = FluidNC release
v4.0.0 + `M260`/`M261` + pinned dependencies + sensor extension
`Sensors/`. Versions are tags:

| Tag | Content |
|---|---|
| `v4.0.0-i2c-1` | v4.0.0 + `M260`/`M261` + pinned dependencies (fe35eb46) |
| `archive/i2c-alt-4aa40185` | oldest state of `M260`/`M261`, based on 4aa40185, kept for reference only |

Until 2026-12-18 the working branch was called `v4.0.0-i2c`, and `main` was
a copy of bdring/FluidNC main. The original is reachable through the remote
`upstream` (bdring/FluidNC); new FluidNC releases are adopted deliberately,
not synced continuously.

License: GPL-3.0, like FluidNC.
