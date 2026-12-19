# Generic sensor extension `Sensors/`

[Deutsch](04_Sensors.de.md)

**Status 2026-12-19:** compiled (`pio run -e wifi`), `lis2dh12` tested for
the first time on the board `hand` (§10), `vl53l4cd` not yet with a sensor.
Branch `main`.

## 1 Purpose

One extension that serves all I2C sensors the same way: one YAML section
`sensors:`, one set of commands `$Sensors…`, one output format `[SNS:…]`.
Per sensor there is only a small driver. First drivers:

| Driver | Device | Address | Values |
|---|---|---|---|
| `lis2dh12` | LIS2DH12 accelerometer on the board (also LIS3DH) | 0x18 (24) | `x_mg,y_mg,z_mg` |
| `vl53l4cd` | VL53L4CD time-of-flight sensor on J16 | 0x29 (41) | `mm,status,sigma_mm,signal_kcps` |

The extension consists of new files only. **No original FluidNC file was
changed**; `M260`/`M261` stay as they are. The files are picked up by the
existing `build_src_filter` (`+<**/*.cpp>`), `platformio.ini` is unchanged.

## 2 Files

| File | Lines | Content |
|---|---|---|
| `FluidNC/src/Sensors/Sensors.h` | 71 | driver interface `SensorDriver`, `SensorFactory` |
| `FluidNC/src/Sensors/Sensors.cpp` | 240 | section `sensors:`, servicing in the poller, commands, output |
| `FluidNC/src/Sensors/LIS2DH12.cpp` | 34 | driver `lis2dh12` |
| `FluidNC/src/Sensors/VL53L4CD.cpp` | 217 | driver `vl53l4cd`, ported from ST's ULD (BSD-3-Clause notice in the file) |

## 3 Configuration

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

| Key | Where | Default | Meaning |
|---|---|---|---|
| `i2c_num` | `sensors:` | 0 | bus `i2cN`; it must be configured, otherwise all sensors are disabled (error at start) |
| `i2c_address` | each sensor | 24 / 41 | 7-bit address, decimal |
| `period_ms` | each sensor | 100 / 50 | interval between reads |
| `stream_ms` | each sensor | 0 | stream interval right after boot, 0 = off (see §4) |
| `timing_budget_ms` | `vl53l4cd` | 50 | measurement time 10…200 ms (ULD `SetRangeTiming`, continuous mode) |

For the VL53L4CD, `period_ms` is the interval between «data ready» checks:
if the result is not ready yet, the driver checks again every 2 ms. With
`period_ms` = `timing_budget_ms` every measurement is read shortly after it
is ready; a larger `period_ms` reads fewer measurements (which result the
sensor holds in between is to be checked on the board, §10).

- Without `sensors:` nothing is created: no object, no command, no poll
  hook; FluidNC behaves exactly as before.
- A configured sensor that does not answer (or answers with a wrong
  identity: WHO_AM_I 0x33, model id 0xEBAA) at the first contact gets a
  warning `[MSG:WARN: Sensors: <name> not found, disabled]` and stays off
  until the next restart; FluidNC continues normally. The first contact
  happens in the first poll, a few milliseconds after start (§6).
- The values can also be shown and changed at runtime like any other
  config item, e.g. `$/sensors/lis2dh12/stream_ms=500`.

## 4 Commands

All commands are asynchronous (`AsyncUserCommand`): they do not wait for an
empty motion buffer, are allowed in every state, and **never access the
I2C bus**; they only read the cached values.

| Command | Alias | Effect |
|---|---|---|
| `$Sensors` | `$SN` | one line per sensor: name, state, address, period, stream interval, sequence number, age of the last value, values |
| `$Sensors/Read=<name>` | `$SR=<name>` | the last cached measurement as one `[SNS:…]` line to the asking channel |
| `$Sensors/Stream=<name>,<ms>` | `$SM=<name>,<ms>` | stream measurements as `[SNS:…]` lines to all channels, at most one line per `<ms>`; `1` = every measurement, `0` = off |

The aliases `SN`, `SR`, `SM` were checked against all existing commands and
settings of v4.0.0 (`SA`, `SC`, `SS`, `SLP`, `S` exist; no collision). The
stream setting is not stored; after a restart `stream_ms` from the YAML
applies (default off).

Example output of `$Sensors`:

```
[MSG:SNS lis2dh12 state=ok addr=24 period_ms=100 stream_ms=0 seq=5321 age_ms=37 values=1012,-16,-76]
[MSG:SNS vl53l4cd state=disabled addr=41 period_ms=50 stream_ms=0 seq=0 age_ms=0 values=]
```

States: `init` (not yet contacted), `ok`, `disabled` (not found at start,
or bus missing), `error` (5 failed reads in a row or a timeout; restart
attempt every 5 s).

## 5 Output lines

```
[SNS:<name>,<seq>,<t_ms>,<v1>,<v2>,…]
[SNS:<name>,ERR,<text>]
```

- `seq` counts the measurements per sensor from 1; gaps in a stream mean
  measurements that were not output (stream interval), not lost reads.
- `t_ms` = milliseconds since boot when the read started (FluidNC
  `get_ms()`, FreeRTOS tick, the same time base as `millis()`).
- Values are integers: lis2dh12 `x_mg,y_mg,z_mg`; vl53l4cd
  `mm,status,sigma_mm,signal_kcps` with status as in the ULD
  (`0` = valid, `255` = no target / no SPADs, others see ST UM2931).
- `ERR` texts: `i2c` (5 failed transfers in a row), `boot timeout`,
  `vhv timeout`, `start timeout`, `no data` (VL53L4CD 1 s without a
  result); `$Sensors/Read` also answers `ERR,no data` before the first
  value and `ERR,disabled` / `ERR,error` depending on the state.

Examples:

```
[SNS:lis2dh12,5321,532140,1012,-16,-76]
[SNS:vl53l4cd,812,532155,412,0,3,1850]
[SNS:vl53l4cd,ERR,i2c]
```

**Way to the channels:** streamed lines and `ERR` lines are written with
`log_stream(allChannels, …)`, i.e. as a `LogStream` with level
`MsgLevelNone` into FluidNC's output queue; the output task hands them to
`AllChannels::print_msg`, which writes them to every registered channel
(USB/UART, Telnet, WebSocket). Level `None` passes every channel filter, so
`$Message/Level` cannot suppress the lines. Answers to `$Sensors` and
`$Sensors/Read` only go to the channel that asked.

## 6 Periodic servicing

`ConfigurableModule` has no `poll()`. Two ways were possible: an
additional `Module` whose `poll()` is called by FluidNC, or a separate
FreeRTOS task. **Chosen: the additional `Module`.** `sensors:` adds it to
`ModuleFactory` in its `init()`; FluidNC's task «poller»
(`Protocol.cpp:125`, core 0, priority 1) calls `poll()` of all modules in
every pass, about every 1 ms (`vTaskDelay(1)`). The poller is started only
after all `init()` calls, so adding the module does not race.

Reasons:
- no extra task, no extra stack (8 kB would be typical), no second
  scheduler decision;
- the OLED driver also does its I2C traffic in the poller task
  (`OLED::autoReport` from `pollChannels`), so the extension and the OLED
  are serialized by construction;
- the poller is never suspended by motion; it only pauses during XModem
  uploads.

Rules in the extension:
- each `poll()` services **at most one sensor** (round robin), so the
  sensors are serviced one after another and a pass costs at most one
  sensor's transfers;
- a sensor is serviced only when due (`period_ms`, or earlier if its driver
  is in a start-up wait);
- no `delay`: the VL53L4CD boot wait (register 0x00E5 = 3), the VHV
  calibration and the first measurement are a state machine with a check
  every 2 ms and a 1 s timeout each; the 91-byte default configuration is
  written in 16-byte blocks, one per call.

Cost in the poller: LIS2DH12 ≈ 0.9 ms bus time per read (pointer + 6
bytes at 100 kHz), i.e. ≈ 1 % at 100 ms. VL53L4CD ≈ 0.6 ms for the
«ready» check, ≈ 2.2 ms for result + clear. While a pass runs, the poller
does not read realtime characters (feed hold, reset); the delay is a few
milliseconds, at most 10 ms per failed transfer (I2C timeout).

## 7 I2C and threads

- Access only through `Machine::I2CBus` (`config->_i2c[n]`): `write()` /
  `read()` return the byte count, −1 on error. There is no repeated start:
  register pointer write, STOP, then read. 16-bit register addresses
  (VL53L4CD) are sent as two address bytes. Multi-byte writes use the
  device's address auto-increment (the ULD itself writes words and double
  words that way).
- `I2CBus::write()` logs `[MSG:WARN: Error writing to I2C device -1]` on
  every failed write (core code, unchanged). A missing sensor therefore
  causes one such warning at start; a sensor in state `error` one per
  restart attempt (every 5 s).
- **Serialization in ESP-IDF** (checked 2026-12-18): this build uses the
  Arduino-ESP32 package 2.0.17 (`framework-arduinoespressif32`
  3.20017), ESP-IDF **v4.4.7**, legacy driver `driver/i2c.h`.
  `esp32/i2c.cpp` calls `i2c_master_write_to_device()` /
  `i2c_master_read_from_device()`; each builds one command list and runs
  it with `i2c_master_cmd_begin()`, which holds the per-port mutex
  `cmd_mux` for the whole transfer (created in `i2c_driver_install`; the
  IDF source is not part of the package, but the headers and the string
  «i2c semaphore error» in `libdriver.a` match the v4.4 driver). So **each
  single `write()` or `read()` is atomic per port**, also between tasks; a
  task that waits longer than the timeout (10 ms) gets −1.
- **Not atomic** is the pair «pointer write + read». M260/M261 run in the
  main loop (core 1) and can come between the two. To *another* device
  this is harmless (each device keeps its own register pointer). To the
  *same* device (e.g. the host reads 0x18 with `M260 P24 Q168` /
  `M261 P24 L6` while `lis2dh12` is configured) one read of either side
  can return shifted bytes. Therefore: when a device is under `sensors:`,
  read it with `$Sensors/Read` and not with M260/M261.
  **Measured on the board (2026-12-18, board `hand`):** the host kept
  reading the LIS2DH12 every 2 s with M260/M261 (attitude `Q168` + `L6`,
  temperature `Q140` + `L2`) while `lis2dh12` ran under `sensors:`. The
  temperature answers were always `xx 22` / `xx 23` before, afterwards
  twice `FD 90` and `FA 30`: acceleration bytes, because the poller set its
  pointer `0xA8` between the host's pointer write and read. A host that
  still reads a device under `sensors:` itself must switch to
  `$Sensors/Read`.
- I2C disturbances on long cables can crash FluidNC in the I2C interrupt
  (upstream issue #1887, `01_Accelerometer_LIS2DH12.md` §5.1.2); the
  extension cannot prevent that.

## 8 Adding a sensor

One new file `FluidNC/src/Sensors/<NAME>.cpp`, nothing else (the driver
registers itself, there is no list to edit):

```cpp
#include "Sensors.h"

namespace Sensors {
    class MySensor : public SensorDriver {
    public:
        MySensor(const char* name) : SensorDriver(name) { _address = 0x40; }

        bool begin() override {  // first contact, no waiting
            uint8_t id;
            return read_reg(0x0F, &id, 1) && id == 0x42 && write8(0x20, 0x01);
        }
        int service(uint32_t now, int32_t* v) override {  // when due
            uint8_t b[2];
            if (!read_reg(0x28, b, 2)) {
                return -1;  // I2C error, 5 in a row -> state error
            }
            v[0] = int16_t(b[1] << 8 | b[0]);
            return 1;  // number of values (max. 4), 0 = nothing new yet
        }
    };
    SensorFactory::InstanceBuilder<MySensor> mysensor_registration("mysensor");
}
```

- The registration name is the YAML key under `sensors:` and the name in
  `[SNS:…]`.
- Additional YAML items: override `group()`, call `SensorDriver::group()`
  first (see `VL53L4CD.cpp`, `timing_budget_ms`).
- 16-bit register addresses: set `_reg_bytes = 2` in the constructor.
- Waits: return 0 and set `_next_ms = now + <ms>`; never call `delay`.
- Fatal errors: set `_err = "<text>"` and return −2.
- At most 4 values (`kMaxValues`); more means changing that constant.

## 9 Flash size

| | `firmware.bin` | «Flash» line of `pio run -e wifi` |
|---|---|---|
| before (HEAD `cf23f302`, rebuilt 2026-12-18) | 1 910 736 bytes | 96.8 % (1 904 137 of 1 966 080) |
| with the extension | 1 919 392 bytes | 97.3 % (1 912 789 of 1 966 080) |
| difference | +8 656 bytes | +8 652 bytes |

Remaining space in the app partition: 1 966 080 − 1 919 392 =
46 688 bytes. RAM (static) +56 bytes.

## 10 Tests

**Done:** build (`pio run -e wifi`, no warnings from the new files); the
VL53L4CD default configuration was compared byte by byte with the ULD
table by a script.

**First test on the board `hand` (2026-12-18)**, firmware
`v4.0.0-i2c-27de19df` (this commit's code without the docs), loaded over
WLAN (`/updatefw`, `03_Build_Flash.md` §Update over WLAN):

| No. | Check | Result |
|---|---|---|
| – | start, `$I`, `$SS` | version correct, all three driver tests passed, WLAN connected |
| 6 | configuration without `sensors:` | `$Sensors…` → `error:3`, FluidNC as before ✅ |
| 2 | `$Sensors` with `lis2dh12` (`period_ms: 100`) | `state=ok`, `seq` 152 → 424 in about 27 s (≈ 10/s) ✅ |
| 3 | `$Sensors/Read=lis2dh12` | `[SNS:lis2dh12,424,47295,-117,267,838]`, magnitude ≈ 0.89 g, plausible ✅ |
| – | host reads the same sensor with M260/M261 | collision measured, see §7 ⚠️ |
| 4, 5, 7–10 | stream, jogging, wrong address, VL53L4CD, long run | open |

**To do on the board** (test board first, then `hand`; flash as in
`03_Build_Flash.md`, then add `sensors:` to `config.yaml` and restart):

1. Start messages: `[MSG:INFO: Sensors: lis2dh12 i2c0 address 0x18]`,
   `[MSG:INFO: Sensors: lis2dh12 found]`; without the ToF sensor
   `[MSG:WARN: Sensors: vl53l4cd not found, disabled]`. `$SS` shows the
   start log again.
2. `$Sensors` → states, `seq` increases between two calls, `age_ms` ≤ `period_ms`.
3. `$Sensors/Read=lis2dh12` → `[SNS:lis2dh12,…,x,y,z]`; board upright about
   1000 mg on one axis, magnitude ≈ 1000 mg (compare with §5.2.1 of
   `01_Accelerometer_LIS2DH12.md`).
4. `$Sensors/Stream=lis2dh12,500` → two lines per second; `$Message/Level=None`
   → lines still arrive; `$Sensors/Stream=lis2dh12,0` → stop.
5. Same with a jog or a running program: lines keep coming, motion is
   smooth, feed hold `!` reacts as before.
6. Configuration without `sensors:` → `$Sensors` answers `error:3`
   (unknown command), FluidNC as before.
7. Wrong address (e.g. `i2c_address: 25`) → warning, `disabled`, FluidNC
   continues.
8. Pull the ToF cable or touch SDA during streaming → after 5 errors
   `[SNS:vl53l4cd,ERR,i2c]`, restart every 5 s, back to `ok` after
   reconnecting.
9. VL53L4CD: `$Sensors/Stream=vl53l4cd,1` → lines at about the timing
   budget; distance against a ruler at 100/300/600 mm, status 0;
   no target → status 255 or ≠ 0. Watch for `boot timeout` /
   `vhv timeout` (would mean the 16-byte block writes are not accepted:
   then write the default configuration byte by byte). Then
   `period_ms: 50` with `timing_budget_ms: 20`: does `mm` follow a moving
   hand without lag (fresh result, not an old one)?
10. Both sensors streaming at full rate for 10 min, check `$Heap` and that
    no `ERR` lines appear.
