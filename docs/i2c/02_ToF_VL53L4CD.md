# ToF sensor VL53L4CD: another use of the I2C bus

[Deutsch](02_ToF_VL53L4CD.de.md)

> Moved on 2026-12-18 from hardware3Driver `doc/05_TOF_Sensor.md`
> (commit 8d98906 there).

**Firmware driver written, untested; the rest is planning** (as of
2026-12-18). VL53L4CD sensor ordered. The firmware side (§5) is now the
driver `vl53l4cd` of the generic sensor extension (`04_Sensors.md`),
compiled on branch `main`, not yet run with a sensor. Open decisions
T1–T7 in §11; planning uses the proposals as a provisional assumption.

**Summary.** The VL53L4CD goes on J16, on the same I2C bus as the
accelerometer (§3). With M260/M261 alone it can only be *read*, not set
up: its registers have 16-bit addresses, a write command needs 3 bytes,
`M260` can do 2. Therefore the driver `vl53l4cd` of the generic sensor
extension `FluidNC/src/Sensors/` in the fork (branch `main`) starts the
sensor itself, measures in the background and reports readings as lines
`[SNS:vl53l4cd,…]` (§5, `04_Sensors.md`). The Driver assigns the arm pose to each reading and computes the point
in space (§6). Scan mode and working mode live in the Driver or in an app,
not in FluidNC (§7). Only the board `hand` is updated, over WLAN
(`/updatefw`, §8).

---

## 1 Goal and sequence

The robot (or whatever else a hardware3Driver controls) has two operating
modes:

| Operating mode | Movements serve | Sensor |
|---|---|---|
| **Scan** | only capturing the surroundings: paths chosen so that the sensor sees the surroundings well (§7.2) | measures continuously, Driver collects points |
| **Working mode** | the actual task (programs, commands) | off or on request only |

Sequence: start → **scan** → map of the surroundings complete → **working
mode**. If a pause occurs in working mode (queue empty, no program
running), a **follow-up scan** of a partial area can run; it aborts as soon
as a working command arrives (§7.3).

## 2 Sensor VL53L4CD

| Quantity | Value | Source |
|---|---|---|
| Measuring range | 1–1300 mm | ST, datasheet |
| Accuracy | ±7 mm (resolution 1 mm) | ST |
| Field of view | 18° → spot ≈ 9.5 cm at 30 cm, ≈ 19 cm at 60 cm | ST, computed `2·d·tan 9°` |
| Measurement time (timing budget) | 10–200 ms, measurement rate up to 100 Hz | ULD `SetRangeTiming` |
| Supply | 2.6–3.5 V (chip); breakout boards usually with regulator up to 5 V | ST, breakout |
| I2C | address **0x29** (decimal 41), **16-bit register addresses**, auto-increment | ULD |
| Identification | register 0x010F = **0xEBAA** | ULD |
| Driver license | ULD (STSW-IMG026), BSD-3-Clause; Arduino version stm32duino/VL53L4CD | GitHub |

What the spot means: the sensor measures an average over everything in the
spot. Edges and small objects get smeared; scanning from closer up makes the
spot smaller (§7.2).

**Registers the module needs** (from `vl53l4cd_api.h/.cpp` of the
stm32duino version, retrieved 2026-12-18):

| Register | Name | Use |
|---|---|---|
| 0x00E5 | FIRMWARE_SYSTEM_STATUS | = 3 after boot (wait up to 1 s) |
| 0x010F | IDENTIFICATION_MODEL_ID | 2 bytes = EB AA |
| 0x002D…0x0087 | default configuration | 91 bytes from `VL53L4CD_DEFAULT_CONFIGURATION[]` |
| 0x0087 | SYSTEM_START | 0x40 VHV calibration or autonomous, 0x21 continuous, 0x00 stop |
| 0x0030 / 0x0031 | GPIO_HV_MUX_CTRL / GPIO_TIO_HV_STATUS | "data ready" without interrupt line (bit 4 of 0x0030 = polarity, bit 0 of 0x0031) |
| 0x0086 | SYSTEM_INTERRUPT_CLEAR | 0x01 after each read |
| 0x0089 | RESULT_RANGE_STATUS | status (bits 0–4, map to 0 = valid via table `status_rtn`) |
| 0x008E / 0x0092 / 0x0096 | SIGNAL_RATE / SIGMA / DISTANCE | signal (÷8 kcps), spread (÷4 mm), distance (mm) |
| 0x0006, 0x005E, 0x0061, 0x006C, 0x00DE | oscillator, RANGE_CONFIG_A/B, INTERMEASUREMENT, OSC_CALIBRATE | set the measurement time, take the calculation from `SetRangeTiming` |

**Start sequence** (ULD `SensorInit`): wait until 0x00E5 = 3 → 91 bytes from
0x002D → 0x0087 = 0x40, wait for "ready" → clear interrupt → 0x0087 =
0x00 → 0x0008 = 0x09, 0x000B = 0x00, 0x0024 = 0x0500 (word) →
`SetRangeTiming(50, 0)`. Then start with 0x0087 = 0x21 (continuous).

## 3 Connection on the board

- **J16** (solder pads 3.3 V, SDA, SCL, GND; hardware3Driver `doc/01_Board.de.md` §1.2):
  gpio.21/22, 3.3 kΩ pull-ups on the board, the same bus as the LIS2DH12
  (0x18). No address conflict with 0x29.
- **Supply** 3.3 V from the XL1509; the sensor draws about 20 mA on
  average (higher peaks during the laser pulse; not critical with the
  breakout capacitor).
- **XSHUT and GPIO1** of the sensor are not available on J16: leave XSHUT
  pulled up on the breakout board, read "data ready" via register.
- **Pull-ups**: breakout boards bring their own (often 10 kΩ). In parallel
  with the board's 3.3 kΩ this gives ≈ 2.5 kΩ, fine for 100 kHz.
- **Short cable** (guideline ≤ 30 cm), not next to the motor wires.
  FluidNC crashes on I2C disturbances in the interrupt (#1887, `01_Accelerometer_LIS2DH12.md`
  §5.1.2); therefore mount the sensor close to the board `hand`.
- **Mounting position**: direction and position on the hand are determined
  by the author (T5); they go into robot.json (§6).

## 4 Variants

| | A: host via M260/M261 | **B: module in the fork** | C: separate ESP32 |
|---|---|---|---|
| Change FluidNC | yes: extend `M260` to ≥ 3 bytes | yes: new module, small core change only if needed (§5.5) | no |
| Setup (91 bytes) | 91 commands over WLAN, at every restart | in the board, at startup | in the separate ESP32 with a ready-made library |
| Measurement rate | 3–4 round-trip commands per reading → a few Hz, with jitter | up to 50–100 Hz, steady | up to 100 Hz |
| Assignment to arm pose | poor (time of the reading unclear) | good (sequence number + time in the board, §5.3) | medium (second clock, second connection) |
| Load on the motion board | high (many commands on the same connection as the motion commands) | low (≈ 14 % bus time at 50 Hz, §5.4) | none |
| Additional hardware | none | none | ESP32 + supply + holder in the hand |
| Hazard | G-code letters S/T have side effects (spindle, tool) | a bug in the module hits the firmware | one more device to maintain |

**Proposal: B** (T1). A is not suitable for scanning (rate, assignment). C
is the fallback if B fails on the board (e.g. bus errors in operation).

**Stage 0 first, without firmware change**, as soon as the sensor is here:

1. Solder it to J16 on the board `hand` and read the identification with
   the current fork: `M260` (scan, expects 24 and 41), then `M260 P41 Q1 R15`
   (pointer 0x010F) and `M261 P41 L2` → expects `EB AA`. This also
   proves that the sensor accepts a STOP between pointer and read
   (the ST library uses repeated start, Pololu uses STOP for the VL53L1X).
2. Measure accuracy and spread at 30/45/60 cm on any ESP32 with the
   Arduino library (e.g. a board from appRobotMeasurement), against a
   scale or dial gauge. Result: spread per measurement time 20/50/100 ms
   for the choice in §5.2.

## 5 Firmware: driver in the sensor extension (variant B)

Decided on 2026-12-18: no separate module per sensor, but one generic
extension `FluidNC/src/Sensors/` for all sensors; the VL53L4CD is its driver
`vl53l4cd`. Details, commands and tests: `04_Sensors.md`.

### 5.1 Location and files

- Fork `ChKendel/FluidNC`, branch **`main`** (contains M260/M261 and
  the pinned dependencies, `03_Build_Flash.md`); no separate branch. The
  board project hardware3Driver only refers to the fork (decision D5 there).
- `FluidNC/src/Sensors/VL53L4CD.cpp`: `class VL53L4CD : public
  SensorDriver`, self-registration
  `SensorFactory::InstanceBuilder<VL53L4CD> ("vl53l4cd")`; the frame
  (`Sensors.h/.cpp`) is a `ConfigurableModule` `sensors:` (pattern
  `OLED.cpp:564`). No original FluidNC file changed, `platformio.ini`
  unchanged.
- Register values, start sequence, status mapping and the calculation of
  `SetRangeTiming` taken from the ULD, ST's BSD notice in the file header.

### 5.2 Configuration

```yaml
i2c0:
  sda_pin: gpio.21
  scl_pin: gpio.22
  frequency: 100000
sensors:
  i2c_num: 0
  vl53l4cd:
    i2c_address: 41          # 0x29
    timing_budget_ms: 20     # 10…200; choose from stage 0
    period_ms: 50            # interval of the "ready" checks
    stream_ms: 0             # lines [SNS:vl53l4cd,…] only after $Sensors/Stream
```

Without a `sensors:` section (or without `vl53l4cd:` in it) FluidNC creates
nothing; boards without the sensor run unchanged.

### 5.3 Commands and output

| Command | Effect |
|---|---|
| `$Sensors` | state and last values of all sensors |
| `$Sensors/Read=vl53l4cd` | output the last reading (cached value, no I2C) |
| `$Sensors/Stream=vl53l4cd,<ms>` | lines `[SNS:vl53l4cd,…]` at most every `<ms>`; `1` = every reading, `0` = off |

One line per reading, sent directly to all channels (level `None`, so
that `$Message/Level` does not suppress it):

```
[SNS:vl53l4cd,1234,567890,412,0,3,1850]
              seq  t_ms  mm st sigma signal
```

`seq` = sequence number (in a stream with `<ms>` = 1, gaps = lost
readings), `t_ms` = milliseconds since boot at read time (`get_ms()`, same
time base as `millis()`), `st` = status per ULD (0 = valid), `sigma` in mm,
`signal` in kcps. A field in the `?` report would also be possible, but it
needs a change in `Report.cpp` and only delivers as often as the Driver
polls (T2).

### 5.4 Flow in the board

- `init()` of `sensors:`: check the bus, register the `$Sensors` commands
  and the poll hook. First contact in the first poll: read identification
  0xEBAA, otherwise warning and sensor `disabled`.
- Start sequence §2 as a non-blocking state machine in the poll: boot
  wait, default configuration in 16-byte blocks, VHV, then continuous
  ranging; each wait checked every 2 ms, 1 s timeout.
- Measure in `poll()` of an additional `Module` (task "poller", core 0,
  priority 1; `ConfigurableModule` itself has no `poll()`): check "ready"
  (read 2 bytes), if yes read 0x0089…0x0097 in one block, clear
  interrupt, buffer the value, output a line when streaming.
- **Bus time** at 100 kHz (≈ 90 µs per byte): "ready" ≈ 0.5 ms, result
  ≈ 1.8 ms, clear ≈ 0.4 ms → ≈ 2.7 ms per reading; at 50 Hz ≈ 14 % of the
  bus. The step pulses come from the RMT engine and are not affected by
  this (`01_Accelerometer_LIS2DH12.md` §5.3 risks).
- Errors (NACK, timeout 10 ms): count them, after 5 in a row (or a start
  timeout) state `error` and report `[SNS:vl53l4cd,ERR,…]`; restart
  attempt every 5 s automatically (no `Init` command needed).

### 5.5 I2C questions, to be checked on the board

- **STOP instead of repeated start**: FluidNC can only do separate
  write/read (`01_Accelerometer_LIS2DH12.md` §5.1.1). Stage 0 settles it. If
  not: add `write_read()` with `i2c_master_write_read_device` to `I2CBus`
  (core change, ≈ 20 lines).
- **Concurrent access**: M260/M261 run in the main loop, the extension in
  the poller task. Checked 2026-12-18 (`04_Sensors.md` §7): the ESP-IDF
  v4.4.7 legacy driver holds a per-port mutex for each command list, so
  each single write or read is atomic; the pair pointer + read is not.
  Pairs to *different* devices may interleave harmlessly; do not read a
  device under `sensors:` additionally with M260/M261.
- **Flash**: with the extension (both drivers) 1 919 392 of 1 966 080
  bytes (`firmware.bin`, +8.7 kB, reserve ≈ 46 kB; `04_Sensors.md` §9).
  The app partition must stay the same size for the update over WLAN (§8).

## 6 Driver (appRobotDriver)

- **`TofService`** following the pattern of `robot/AccelerometerService.js`:
  reads the lines `[SNS:vl53l4cd,…]` from the sender `hand` (parser in
  `WSSenderGrbl.js` next to `I2CRESP`), stores receive time, `seq`,
  distance, status.
- **Assign the pose**: the arm pose is spread over three boards. For each
  board the Driver has the MPos from the status reports with receive time;
  for each reading, interpolate the joint values to the measurement time
  (middle of the measurement window = receive time − half the measurement
  time − latency). Error at 100 mm/s and ±10 ms jitter ≈ ±1 mm, small
  compared with the spot (§2).
- **Point in space**: robot.json gets a sensor entry on the link of the
  hand (like `links.Arm2.sensors[]` for the accelerometer): type
  `vl53l4cd`, position and direction in the link coordinate system. Point =
  FK(pose) · (position + distance · direction). Discard readings with
  status ≠ 0.
- **API** (proposal): `GET /api/tof` (last value), `POST /api/tof/stream`
  (on/off), plus the scan endpoints from §7.

## 7 Scan mode and working mode

### 7.1 Where this lives

Operating mode, scan paths and map of the surroundings are the host's
business, not FluidNC's. Proposal (T3): the Driver only gets readings,
assignment and an operating mode "scan" (blocks working programs while the
scan is running); scan paths and map in a separate app (e.g.
`appRobotScan`). This keeps the Driver lean, and the scan strategy can be
changed independently.

### 7.2 Movements that support capturing

- Look **perpendicular to the surface**: best signal, smallest spot.
- **Coarse before fine**: first cover the working area from a safe height
  (≈ 60 cm above the table, spot ≈ 19 cm); this shows where it is clear.
  Then go lower (≈ 30 cm, spot ≈ 9.5 cm) only in clear areas for edges and
  objects. Reason: before the first scan the surroundings are unknown, low
  paths could collide.
- **Grid**: spacing of the measurement points ≈ half the spot (overlap).
- **Stop-and-measure** first (T4): move there, settle ≈ 0.3 s, average 3–5
  readings. Accurate but slow (≈ 0.5 s per point, 200 points
  ≈ 2 min). **Continuous motion** afterwards: with 20 ms measurement time
  and 100 mm/s the spot smears by only 2 mm; the limit is the assignment
  (§6).
- **Result**: point cloud plus height map (2.5D grid above the table),
  stored with time and pose; the working programs read the map.

### 7.3 Follow-up scan during pauses

- Condition: working mode, queue empty, no program active, all
  boards `Idle` for N s (proposal 5 s).
- Only a partial area (e.g. where the last grip took place).
- Abort as soon as a working command arrives: stop sending scan paths,
  let the current movement finish (no feed hold in the middle of a path).
- Triggered automatically or only by button press (T6). Proposal: by button
  press only at first, automatically only after experience on the arm.

## 8 Updating the firmware

Only the board **`hand`** needs the new firmware; `base` and `elbow`
stay as they are.

1. **Build** as in `03_Build_Flash.md` (on Linux with a separate
   PlatformIO folder or on Windows), branch `main`. Check the
   size: `firmware.bin` ≤ 1 966 080 bytes.
2. **Test board first**, on the clip at the Pi: like `upload_lis.sh`, with
   a separate file `firmware_tof.bin`. Check the startup messages,
   `$Sensors` (test list `04_Sensors.md` §10).
3. **Installed board `hand` over WLAN.** FluidNC v4.0.0 accepts a
   firmware over HTTP: `/updatefw` (`WebUI/WebUIServer.cpp:182`,
   writes to the second app partition, restarts after success). The
   partition table `min_littlefs.csv` has two app partitions
   (`app0`/`app1`, 0x1E0000 each). The configuration in the file system is
   kept. Either via the board's web interface (firmware update in the
   settings area) or by command. **Tried by command on the board `hand`
   (2026-12-18)**, procedure in `03_Build_Flash.md` §Update over WLAN:
   ```bash
   curl -F "file=@.pio/build/wifi/firmware.bin" http://<board-address>/updatefw
   ```
   (In Windows PowerShell 5 write `curl.exe`; `curl` alone is
   `Invoke-WebRequest` there.)
4. **Move the arm to a safe rest position first.** The restart de-energizes
   the motors of the board `hand`; afterwards determine the hand's position
   again (homing or `M114 R` as usual).
5. **Only then** add the `sensors:` section (with `vl53l4cd:`) to the
   board's `config.yaml` and restart. The other way round, the old firmware reports an
   unknown section (not checked how severely).
6. **Way back**: the board `hand` currently runs
   `v4.0.0-i2c-dafe63e3-dirty` (state with uncommitted changes).
   The clean way back is the firmware from tag `v4.0.0-i2c-1` (same code,
   pinned dependencies, reproducible, `03_Build_Flash.md`); load it the
   same way via `/updatefw`. If the board does not join the WLAN after
   the update: clip and Pi (`upload_lis.sh`). There is no automatic
   fallback.

## 9 Effort

| Part | Effort |
|---|---|
| Stage 0: identification via M260/M261, measurement on ESP32 with library | 1–2 h |
| Driver `vl53l4cd` in the sensor extension (§5) | written and compiled 2026-12-18; test on the board open |
| Build, flash test board, check; per round | ≈ 1 h (build ≈ 15 min the first time), expect 2–3 rounds |
| Host: `TofService`, assignment, robot.json, API (§6) | 4–6 h |
| Basic scan: stop-and-measure grid, height map (§7.2) | 8–12 h |
| Follow-up scan during pauses (§7.3) | 3–4 h |
| Mounting the sensor, tests on the arm | |

There is a pattern for every part: the OLED module in FluidNC, M260/M261 in
this fork, `AccelerometerService` in the host. The register sequence comes
ready-made from the ULD, and every risk (§10) shows up on the test board.
The module should stay small (flash reserve §5.5). It only gets more
involved if the scan strategy is to go beyond a fixed grid (paths depending
on what the sensor has already seen).

## 10 Risks

- I2C disturbance in operation → FluidNC crash (#1887): short cable,
  external pull-ups (§3); if in doubt, variant C.
- STOP instead of repeated start (§5.5): stage 0 settles it before any line
  of code.
- Concurrent access extension ↔ M260/M261 (§5.5).
- Flash reserve ≈ 46 kB with the extension (§5.5).
- Update over WLAN fails → clip (§8).
- Optics: cover glass, sunlight, reflective metal surfaces and very dark
  objects degrade the measurement; discard status ≠ 0.
- Maintenance: the fork stays on v4.0.0; moving to v4.1.x means
  re-fitting M260/M261 and the extension `Sensors/` (`01_Accelerometer_LIS2DH12.md` §5.2).

## 11 Open decisions

| No. | Question | Proposal |
|---|---|---|
| T1 | Variant A, B or C (§4) | B, fallback C |
| T2 | Output as a separate line `[SNS:vl53l4cd,…]` or field in the `?` report | separate line (implemented) |
| T3 | Scan mode in the Driver or in a separate app | Driver: readings + operating mode; app: paths + map |
| T4 | Scan first stop-and-measure or continuous motion | stop-and-measure |
| T5 | Mounting location and viewing direction on the hand | author |
| T6 | Follow-up scan automatically or by button press | button press first |
| T7 | Which breakout board was ordered (Pololu, Adafruit, SparkFun, bare chip)? | author names it; pull-ups, regulator, XSHUT depend on it |

☐ all as proposed ☐ different: ……………

## 12 Sources (retrieved 2026-12-18)

- ST VL53L4CD datasheet, copy https://cdn.sparkfun.com/assets/d/b/b/7/c/vl53l4cd.pdf
- ULD in Arduino version: https://github.com/stm32duino/VL53L4CD
  (`src/vl53l4cd_api.h`, `src/vl53l4cd_api.cpp`: `SensorInit`,
  `StartRanging`, `CheckForDataReady`, `SetRangeTiming`, `GetResult`;
  `src/platform.cpp` reads with repeated start), license BSD-3-Clause
- FluidNC fork https://github.com/ChKendel/FluidNC, branch `main` (until 2026-12-18 `v4.0.0-i2c`):
  `FluidNC/src/WebUI/WebUIServer.cpp:182` (`/updatefw`), `:898-977`
  (`WebUpdateUpload`, admin rights only), `FluidNC/src/WebUI/OTA.cpp`
  (ArduinoOTA), `min_littlefs.csv` (app0/app1, 0x1E0000 each)
- `01_Accelerometer_LIS2DH12.md` (FluidNC I2C, modules, risks),
  `03_Build_Flash.md` (building, flashing, flash usage)
- appRobotDriver `robot/AccelerometerService.js`, `robot/WSSenderGrbl.js`
  (I2CRESP parser, status report)
