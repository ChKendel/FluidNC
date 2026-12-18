# Accelerometer LIS2DH12: What FluidNC v4.0.0 offers and what an extension would look like

[Deutsch](01_Accelerometer_LIS2DH12.de.md)

> Moved on 2026-12-18 from hardware3Driver `doc/05_Lagesensor.md`
> (last changed there in commit 8d98906). The section numbers 5.x have
> been kept so that references to them remain valid.

> **Sensor on the board: LIS2DH12** (as of 2026-11-24, corrected twice).
> According to the BOM, U3 is LCSC C110926 = **LIS2DH12TR**; this is what
> JLCPCB assembled. The value in the KiCad schematic wrongly reads
> «LIS2HH12» (the source of the temporarily wrong statement LIS2HH12/0x1E).
> Measured on the board: `M260` finds a device at **address 24 = 0x18** (SA0 to
> GND). The LIS2DH12 is register-compatible with the LIS3DH (WHO_AM_I 0x0F =
> 0x33, CTRL_REG1 0x20, CTRL_REG4 0x23, output from 0x28, auto-increment via
> MSB of the register address); §5.4 therefore applies accordingly; check
> differences in the LIS2DH12 datasheet (among others the sensitivity per mode). Bus gpio.21
> (SDA) / gpio.22 (SCL), 3.3 kΩ pull-ups on the board, INT1/INT2 not
> connected, CS via 3.3 kΩ to 3.3 V (I2C active).

**Planning only, nothing implemented** (2026-11-24; decisions D5 and D6 in the hardware3Driver project). Source review on 2026-11-24 on a checkout of FluidNC v4.0.0 (commit `b812b52a`), extended to v4.0.3, v4.0.4, v4.1.1 and main; line numbers refer to v4.0.0. Pins and address of the board: correction above and hardware3Driver `doc/01_Board.md`.

**Summary.** FluidNC v4.0.0 has a simple I2C bus (`i2c0:`, only `write`/`read`, no repeated start, no mutex), used only by the OLED and by unmaintained pin extenders; no sensor, no M260/M261. The maintainers advise against I2C and are considering removing it. The fork `ChKendel/FluidNC` (public, one commit «i2c via M261», base 6 commits after v4.0.3) worked with the LIS3DH and applies cleanly to v4.0.0, not to v4.1.x. Proposal: separate module `Sensors/LIS3DH` with a `$TL` command, 7–11 h for the basic version, as a branch in the fork on tag v4.0.0 plus a patch file here. Limitation: an accelerometer cannot see rotation about the vertical axis and only measures at rest.

---


As of: 2026-11-24. Source code: `git clone --depth 1 --branch v4.0.0 https://github.com/bdring/FluidNC`,
HEAD = `b812b52a7ef51562cebb54922dc80232fc299a03` (2026-01-02, «Merge pull request #1627 from bdring/GPIODumpS3») – commit b812b52a confirmed.
Paths below are relative to `FluidNC/` in the repo (i.e. `FluidNC/src/...`), lines = state of v4.0.0.
For comparison, also fetched shallowly: v4.0.3, v4.0.4, v4.1.1 (`fdc17a2c`) and main (`97dfddce`, 2026-11-18).

## 5.1 State of v4.0.0

### 5.1.1 I2C bus: configuration and API

- **YAML**: numbered sections `i2c0:`/`i2c1:` – `handler.sections("i2c", 0, MAX_N_I2C, false, _i2c)`
  (`src/Machine/MachineConfig.cpp:51`). A section `i2c:` without a number has no effect.
  Oddity: the line is under `#if MAX_N_I2SO` instead of `#if MAX_N_I2C` (`MachineConfig.cpp:50`); irrelevant on the ESP32, since `MAX_N_I2SO 1` (`esp32/esp32/Platform.h:21`).
- **Entries**: `sda_pin`, `scl_pin`, `frequency` (default 100000) – `src/Machine/I2CBus.cpp:19-23`, `src/Machine/I2CBus.h:17-19`.
- **Number of buses**: `MAX_N_I2C = SOC_I2C_NUM` (`esp32/esp32/Platform.h:16`); classic ESP32 = 2 (cf. assert `_i2cBusId < 2`, `src/Extenders/I2CPinExtenderBase.cpp:76`).
- **Initialisation**: only configured buses, in `main_init` (`src/Main.cpp:96-102`). Without `i2c0:` in the YAML, FluidNC does not touch the pins.
- **Class** `Machine::I2CBus : Configuration::Configurable` (`src/Machine/I2CBus.h:9-29`):
  ```cpp
  int write(uint8_t address, const uint8_t* data, size_t count);  // I2CBus.h:25, .cpp:57-69
  int read (uint8_t address, uint8_t* data, size_t count);        // I2CBus.h:26, .cpp:71-77
  ```
  Return value: number of bytes on success, `-1` on error (`esp32/i2c.cpp:82-87`, `:93`).
  **No combined write-then-read with repeated start** – each `write`/`read` is a separate transaction with STOP
  (`i2c_master_write_to_device` / `i2c_master_read_from_device`, `esp32/i2c.cpp:82`, `:93`). Timeout fixed at 10 ms (`:82`, `:93`).
- **Driver**: legacy ESP-IDF driver `driver/i2c.h` (`esp32/i2c.cpp:7`, active because `USE_ARDUINO_I2C_DRIVER 0`, `esp32/esp32/Platform.h:49`); internal pull-ups enabled (`esp32/i2c.cpp:18-19`). Low-level interface: `include/Driver/fluidnc_i2c.h:10-12`.
- **No mutex** in `I2CBus.cpp` (entire file, lines 1-79). I have not checked whether the IDF driver serialises concurrent calls from two tasks.
- **Bus scan** only via the compile switch `SCAN_I2C_BUS` at init (`I2CBus.cpp:37-54`), no command.

### 5.1.2 Existing I2C users

| User | File/line | Remark |
|---|---|---|
| OLED SSD1306 | `src/OLED.h:120-128` (YAML `oled:` with `i2c_num`, `i2c_address`, …), `src/OLED.cpp:27` (requires `i2cN`), `:72` (`new SSD1306_I2C(..., config->_i2c[_i2c_num], ...)`), `:564` (registration `ConfigurableModuleFactory::InstanceBuilder<OLED> ... ("oled")`) | The OLED is also a `Channel`, reads status reports, writes via `I2CBus::write` (`src/SSD1306_I2C.cpp:33`, `:68`, `:87`) |
| Pin extenders PCA9539, PCA9535/9555 | `src/Extenders/PCA9539.cpp:20`, `src/Extenders/PCA9535_9555.cpp:20`, base `src/Extenders/I2CPinExtenderBase.cpp` | own FreeRTOS task `isr_handler` (`:87`); register read = `write(reg)` + `read(1)` (`:28-42`). Notable: `if (err)` treats the success return value 1 as an error (`:29-31`) – not tested, suggests unmaintained code |
| I2SO | `src/Machine/MachineConfig.cpp:48` | **not I2C**, but I2S shift registers |

The maintainers' stance on maintenance (important for the decision):
- M. Bradley, 2025-08-11: «The only supported usage of I2C is for OLED displays, and we discourage even that» (https://github.com/bdring/FluidNC/issues/1544#issuecomment-3175550666).
- M. Bradley, 2026-10-03: «Another possibility is to stop supporting I2C altogether. I2C is a reliability problem waiting to happen. … We have never supported the I2C pin expander feature.» (https://github.com/bdring/FluidNC/issues/1887#issuecomment-5971005948); crash in the I2C interrupt on interference without external pull-ups (#1887, comment 2026-10-02).
- Wiki «Displays»: «All future development of displays should be done using UART Channels … we will likely remove it at some point» (http://wiki.fluidnc.com/en/config/displays).

### 5.1.3 Sensors, M260/M261

- **No sensors**: `grep -riE "lis3dh|accelerometer|mpu6050|imu|inclin|adxl|bno0|tilt"` over `FluidNC/` and `example_configs/` = 0 hits; «accel» only appears as motion acceleration (planner, stepper, axis).
- **M260/M261: no**. The M-code switch `src/GCode.cpp:619-732` knows M0-M9, M30, M56, M61, M62-M68; otherwise `default: return Error::GcodeUnsupportedCommand` (`:731-732`). `grep M260|M261` = 0 hits.
  Group `MM10 = 17, // [M100-M199] User Defined` is declared (`src/GCode.h:50`), but not used in v4.0.0.

### 5.1.4 Extension points

- **Modules** (`src/Module.h:1-115`): `Module` has `init/poll/status_report/build_info/wifi_stats`; `ConfigurableModule` (with YAML via `group()`) has only `init/deinit` (`Module.h:95-105`).
  Registration: `ConfigurableModuleFactory::InstanceBuilder<T> name __attribute__((init_priority(N))) ("yamlname");` (pattern `src/OLED.cpp:564`, explanation `Module.h:20-28`).
  The YAML section is recognised at the top level (`MachineConfig.cpp:76`; the factory `src/Configuration/GenericFactory.h:107-127` only creates the object if the section is present in the YAML).
  `init()` of all ConfigurableModules: `src/Main.cpp:134-136` (after I2C init `:96-102`).
- **`Module::poll()`** runs in the task «poller» (`src/Protocol.cpp:140-143`; task priority 1, core `SUPPORT_TASK_CORE = 0`, `Protocol.cpp:208-215`, `src/Config.h:17`).
- **`Module::status_report()` is not called anywhere in v4.0.0**: `report_realtime_status` (`src/Report.cpp:492-610`) assembles `<State|MPos|Bf|Ln|FS|Pn|WCO|Ov|A|…>` in fixed form; `Modules()` appears in `Report.cpp` only for `$I`/sign-on (`:164`, `:374`, `:394`). A custom field in the `?` report therefore requires a change in `Report.cpp` (e.g. before `msg << ">";`, `:608`). Also unchanged on main (Report.cpp only `Modules()` at `:163/:380/:401`).
- **`$` commands**: `new UserCommand("XY", "Group/Name", fn, checker)` (`src/Settings.h:385-395`); examples `src/ProcessSettings.cpp:968`, `:1013`, outside: `src/FileCommands.cpp:678-679` (called from `ProcessSettings.cpp:168`).
  Synchronous commands wait for an empty motion buffer (`protocol_buffer_synchronize()`, `ProcessSettings.cpp:1048-1049`); `AsyncUserCommand` does not (`Settings.h:396-404`).
- **G-code parameters** (alternative for output): system/global parameters `get_system_param` (`src/Parameters.cpp:231`), `global_named_params` (`:108`), config path `#</…>` via `get_config_item` (`:215-227`, `:416-417`). Possible, but unusual for measured values.
- **Build**: `platformio.ini:16` `default_envs = wifi`; `env:wifi` (`:144-149`) takes `+<**/*.cpp>` (`:85`) – a new file `src/Sensors/LIS3DH.cpp` is built without any change to `platformio.ini`. `platformio_override.ini` is provided for as an additional file (`:17-18`). Partitions `min_littlefs.csv` (`:70`).

### 5.1.5 UART/TMC2209 (for context)

- `uart1:` with `txd_pin`, `rxd_pin`, `baud` (`example_configs/4x_2209_atc.yaml:10-13`); motor `tmc_2209: uart_num: 1, addr: 0..2` (`:42-44`, `:77-79`, `:112-114`); access `config->_uarts[_uart_num]` (`src/Motors/TrinamicUartDriver.cpp:24-25`).
- FluidNC allows GPIO 9/10 as UART-capable (`esp32/esp32/GPIOCapabilities.cpp:20-21`, `:30-31`); GPIO 6-8 and 11 are reserved for flash (`:52-56`). UART and I2C are separate peripherals, no conflict.

## 5.2 Newer versions, issues/PRs, fork

- **v4.0.3, v4.0.4, v4.1.1, main**: no sensor, no M260/M261 (`git grep` over `FluidNC/` for each version = 0 hits).
- **main changes the I2C layer**: `esp32/i2c.cpp` gets the new IDF driver `driver/i2c_master.h` (switch `USE_I2C_MASTER_DRIVER`, `0` on the classic ESP32, `esp32/esp32/Platform.h:102` on main), length-dependent timeout; `I2CBus` only gets documentation comments. The OLED moves to `FluidNC/esp32/OLED.cpp`. The `write/read` API stays the same, still no combined write-read command.
- **Extent of changes**: `git diff --stat v4.0.0 v4.1.1` = 565 files, +76 417/−8 158 lines; up to main 626 files. Platform on main: pioarduino 55.03.39 (IDF 5.5) instead of Arduino 2.0.17 (`platformio.ini:133` on main vs. `:64-66` in v4.0.0).
- **GitHub search** (API, 2026-11-24, `repo:bdring/FluidNC`): «LIS3DH», «accelerometer», «M260», «M261», «IMU», «gyro», «inclinometer» = 0 hits each. «I2C» = 80 hits, of which on topic: #1544 (I2C example, answer §5.1.2), #1887 (open, OLED I2C watchdog crashes, v4.1.1), PR #1948 (S3: new i2c_master driver), PR #1951 (smaller OLED fonts), PR #1952 (initialise ConfigurableModules earlier – changes the init order compared to `Main.cpp:131-136`), PR #777 (2023, channel OLED). No open PR for sensors or I2C M-codes.
- **Fork https://github.com/ChKendel/FluidNC: public** (API `private: false`, fork of bdring/FluidNC, last push 2026-06-18).
  - Only branch `main` (`git ls-remote`: HEAD = refs/heads/main = `15951904`), no tags.
  - Compared to upstream main: 1 commit ahead, 151 behind; base `4aa40185` (2026-05-14) = 6 commits after v4.0.3, 12 before v4.0.4 – consistent with «v4.0.3 (i2c-4aa40185-dirty)».
  - Commit `15951904` «i2c via M261» (chk, 2026-06-17): `FluidNC/src/GCode.cpp` (+121), `FluidNC/src/GCode.h` (+4, `NonModal::I2C_Write = 2000`, `I2C_Read = 2001`), new `README_i2c.md`, `docs/i2c-gcode-integration.md`, plus `UnitTests.vcxproj*`.
  - Function: `M260` scan, `M260 P<addr>` probe, `M260 P<addr> Q<b> [R<b2>]` write 1–2 bytes, `M261 P<addr> L<n>` read n bytes; bus 0 only; output as `[MSG:INFO: I2CRESP …]`; inputs decimal (`README_i2c.md` lines 20-60), bytes read are returned in hexadecimal (on the board 2026-11-24: `I2CRESP B0 A0x18: 33` = WHO_AM_I 0x33 of the LIS2DH12, with STOP between write and read).
  - According to `README_i2c.md` lines 64-82 verified on a LIS3DH (0x18): WHO_AM_I = 0x33, `CTRL_REG1 = 0x57`, readout via `M260 P24 Q168` + `M261 P24 L6`. This shows in practice that the LIS3DH also responds with a STOP between the register-pointer write and the read (the datasheet formally requires a repeated start, see 4).
  - **Applicability**: `git apply --check` of the fork diff (only `FluidNC/src`) against **v4.0.0: clean** (offset −11 lines); against **v4.1.1 and main: fails** (`GCode.cpp` hunk 1).

### 5.2.1 Reading the orientation with the fork (verified on the board, 2026-11-24)

Once after power-up `M260 P24 Q32 R87` and `M260 P24 Q35 R136`
(100 Hz, XYZ on; ±2 g, high resolution). For each query `M260 P24 Q168`
(pointer to OUT_X_L with auto-increment) and `M261 P24 L6`. Set the pointer
again before every read, otherwise the bytes are shifted. Conversion per
axis `(H<<8|L)` as int16, `>>4` = mg; angles see §5.4. Commands,
measured values and explanation: `03_Build_Flash.md`.

Prerequisite is `i2c0:` in the configuration, otherwise every M260 reports
«I2C: bus 0 not configured». Second board 2026-11-27 (`hand`, with
`3axis_hand_v8.yaml` = v7 + `i2c0:`): `I2CRESP B0 A0x18: 40 3F 00 FF 40 FB`
= X 1012, Y −16, Z −76 mg, magnitude 1015 mg (board upright, X pointing up).
With `3axis_base_v5.yaml`, `PWM: enable_pin` uses gpio.22; remove it before
adding `i2c0:`.

In the console of the web interface (field «Commands»): enable the sensor,
set the pointer, read 6 bytes (`E0 32 B0 02 E0 26` = X 814, Y 43, Z 622 mg).
A second `M261 P24 L6` without a new pointer returns shifted bytes.

## 5.3 Proposal «LIS3DH tilt sensor in FluidNC»

> **Realized (2026-12-18)** in a different form: not as a separate module,
> but as the driver `lis2dh12` of the generic sensor extension
> `FluidNC/src/Sensors/` (section `sensors:`, `$Sensors/Read=lis2dh12`,
> lines `[SNS:lis2dh12,…]` in mg, cached in the poller, no `Report.cpp`
> change); see [04_Sensors.md](04_Sensors.md). Angles and averaging stay on
> the host. The proposal below is kept as background.

**Goal**: tilt (two angles, degrees) readable via a `$` command, optionally as a field in the `?` status; optionally a plausibility check of the joint position.
**Physical limitation**: an accelerometer only measures the orientation relative to gravity. Rotations about a **vertical** axis (e.g. SCARA joints) are invisible; only joints with a non-vertical rotation axis can be checked, and only at rest (motion acceleration distorts the result).

**Files**
- new `FluidNC/src/Sensors/LIS3DH.h/.cpp` – `class LIS3DH : public ConfigurableModule` with `group()`, `init()`, registration `ConfigurableModuleFactory::InstanceBuilder<LIS3DH> lis3dh_module ("lis3dh");` (pattern `OLED.cpp:564`).
- `init()`: check bus `config->_i2c[_i2c_num]` (pattern `OLED.cpp:27`), read WHO_AM_I (= 0x33), write `CTRL_REG1` and `CTRL_REG4`, create the `$` command: `new UserCommand("TL", "Sensor/Tilt", show_tilt, anyState);` (signature `Settings.h:385-395`). Synchronous → measures only with an empty motion buffer (`ProcessSettings.cpp:1048-1049`), which is exactly what an orientation check needs.
- Reading: `write(addr, {0xA8}, 1)` + `read(addr, buf, 6)` (pattern `I2CPinExtenderBase.cpp:28-42`, return value = count, not 0!).
- optionally changed `FluidNC/src/Report.cpp` (before `:608`): field e.g. `|Tilt:1.2,-0.4` from a cached value – **never** read I2C in the report path. Caching via `poll()` would only be possible with an additional `Module` (ConfigurableModule has no `poll()`, `Module.h:95-105`) or a separate task.
- optionally `FluidNC/src/Machine/I2CBus.h/.cpp`: `write_read()` with repeated start (IDF `i2c_master_write_read_device`) – only needed if the STOP variant fails on the device; increases the patch surface.

**YAML example** (pins from KiCad; module name still from the LIS3DH draft)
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

**Effort (honest estimate)**
| Part | Hours | Reason |
|---|---|---|
| Set up PlatformIO v4.0.0 build environment, flash the original | 1–2 | Arduino 2.0.17 package, partitions; first build downloads a lot |
| LIS3DH module (YAML, init, `$TL`, conversion, averaging) | 3–4 | ~150–200 lines following the OLED/extender pattern |
| Test on the board, mounting orientation/offsets, error cases (sensor missing, NACK) | 2–3 | Axis assignment is a matter of experience |
| Patch file, documentation, example YAML | 1–2 | |
| **Total basic version** | **7–11** | |
| optional `?` status field (Report.cpp + cache/task) | +2–4 | Change in core code, thread safety |
| optional joint plausibility (kinematics → target tilt, threshold, alarm) | +6–12 | depends on kinematics, alarm logic is delicate |

**Risks**
- *Timing*: step pulses come from the timer/RMT/I2S engine, not from the I2C task; a blocking read does not disturb the ISR directly. It does, however, delay the task that fills the segment buffer (lead ≈ 10 ms × `segments`, `src/Stepping.h:49-54`, default 12, `Stepping.cpp:30`). 7 bytes at 100 kHz ≈ 0.7 ms; in the error case up to the 10 ms timeout per transaction (`esp32/i2c.cpp:82`). A synchronous `$` command avoids this entirely.
- *Concurrent access*: the OLED writes in the poller task (core 0), `$` commands run in the main loop – no mutex in `I2CBus` (§5.1.1). With an OLED on the same bus, collisions are possible.
- *Bus interference*: #1887 shows watchdog crashes in the I2C interrupt with weak pull-ups; according to the maintainer, the internal ESP32 pull-ups are ~10× too high in resistance. Check external pull-ups (e.g. 4.7 kΩ) on the board, especially with a long line brought out of the board.
- *Flash/RAM*: module small (estimated a few kB); `min_littlefs.csv` (4 MB flash) is tight with `wifi` – check with `pio run -t size` after the build.
- *Maintenance*: 565 changed files up to v4.1.1, driver change on main, maintainer considering removal of I2C → the patch must be rechecked with every update; a pure add-on module (new file) is more robust than changes to `GCode.cpp`/`Report.cpp`.

**Alternatives**
- (a) Do not use the sensor – no risk, no effort; the orientation check is dropped.
- (b) Patch against v4.0.0 (separate file + registration, without changes to the core) – recommended starting point.
- (c) Fork – ChKendel/FluidNC already exists with generic M260/M261. Sufficient right away for diagnostics/host-side evaluation (the host sends M260/M261 and computes the angles itself). Drawback: base 4aa40185 instead of v4.0.0, change to `GCode.cpp`, not applicable to v4.1.x.
- (d) Read the sensor from an external host via I2C: only possible if the lines brought out of the board are on the same bus as the LIS3DH. **If `i2c0:` is configured in FluidNC, the ESP32 is master; a second master (Raspberry Pi or similar) collides** – FluidNC does not provide for multi-master operation (no arbitration/retry code in `I2CBus.cpp`, only `log_warn`, lines 65-67); lost arbitration or a hung bus would be the result. Feasible only if FluidNC has **no** `i2c0:` on these pins (then FluidNC does not touch them, `Main.cpp:96-102`) and the host is the sole master; observe levels (3.3 V) and pull-ups. FluidNC then stays unchanged, but the angle is only available on the host.

## 5.4 LIS3DH as a tilt sensor (datasheet DocID17530 Rev 2, Dec. 2016)

- **Address**: SAD = `001100x`b; SA0 to VDD → 0x19, to GND → 0x18 (p. 25).
- **Register access**: after SAD+W the sub-address byte; 7 LSB = register, **MSB = 1 → auto-increment** (p. 25). Read: ST, SAD+W, SUB, **SR** (repeated start), SAD+R, data, NMAK, SP (pp. 25-26, Tables 19/20). FluidNC cannot do SR (§5.1.1); the fork test shows that STOP+START works on the LIS3DH (§5.2).
- **WHO_AM_I 0x0F** = `00110011` = 0x33 (p. 34, Table 24).
- **CTRL_REG1 0x20** = ODR[3:0] | LPen | Zen | Yen | Xen; default ODR 0000 = power-down; 0101 = 100 Hz (p. 35, Tables 29-31). Proposal `0x57` (100 Hz, LPen = 0, XYZ on) – note: Rev 1 (2010) wrongly states 50 Hz for 0000.
- **CTRL_REG4 0x23** = BDU | BLE | FS1 | FS0 | HR | ST1 | ST0 | SIM; BDU = 1 keeps MSB/LSB consistent, FS 00 = ±2 g, HR = 1 high resolution (p. 37, Tables 37/38). Proposal `0x88`.
- **Modes/sensitivity** (p. 16, Table 10; p. 10, Table 4): low-power 8 bit/16 mg, normal 10 bit/4 mg, high resolution 12 bit/**1 mg/digit** at ±2 g; HR bandwidth ODR/9.
- **Output** OUT_X_L 0x28 … OUT_Z_H 0x2D, two's complement **left-justified** (p. 40). Read: pointer `0x28 | 0x80 = 0xA8`, 6 bytes; HR: `raw = (int16_t)(H<<8 | L) >> 4` → mg.
- **Averaging**: average N samples arithmetically (e.g. 16 at 100 Hz = 160 ms); alternatively the 32-level FIFO in the chip (p. 1, pp. 22-23, `FIFO_CTRL_REG 0x2E`) – probably not needed in the patch.
- **Angles** (common form; AN3461 defines pitch = angle of the X axis, roll = angle of the Y axis to the horizontal, theta = Z axis to gravity, and recommends two-axis arctan with quadrant evaluation, pp. 3-4; formulas there given as a figure):
  `roll = atan2(ay, az)`, `pitch = atan2(−ax, sqrt(ay² + az²))` (degrees = ·180/π). atan2 resolves the quadrants; zero point/mounting orientation via offset in the YAML. Accuracy is worse near ±90°, since the axis concerned has hardly any sensitivity there (AN3461 pp. 2-3).

## 5.5 Patch or fork (GPL-3.0)

FluidNC is licensed under GPLv3 «or later» (`LICENSE:3-7`). Anyone who distributes firmware binaries must make the complete modified source code («Corresponding Source») available; it may be hosted on a different server, provided it is clearly stated next to the binary where it is (`LICENSE:290-304`, §6d). Modified files require a prominent modification notice (§5a, `LICENSE:232`).

| | Patch `firmware/fluidnc-patches/*.patch` against tag v4.0.0 | Fork repo with branch (`ChKendel/FluidNC`, branch `v4.0.0-i2c`, since 2026-11-24) |
|---|---|---|
| GPL compliance | Patch + tag reference + build instructions; «complete source code» only together with upstream – instructions must be unambiguous | complete directly, clearly fulfilled |
| Traceability | small, versioned in the own project repo, easy to review | diff against tag visible on the web, but a second repo |
| Update to a new FluidNC version | `git apply --3way`, conflicts visible | rebase/merge, same conflicts |
| Building by third parties | clone + patch required | cloning is enough, CI possible |
| Upstream contribution | difficult | PR possible (but the maintainer is likely to reject an I2C extension, §5.1.2) |

**Recommendation**: development in a **branch of the existing fork** based on **tag v4.0.0** (not 4aa40185), so that the delivered firmware is exactly v4.0.0 + change; additionally store the patch file generated from it in `firmware/fluidnc-patches/` of the project repo, with a reference to the fork branch and commit. Keep the change as a separate module (`Sensors/LIS3DH.*`), changes to the core (`Report.cpp`, `GCode.cpp`) only if really necessary. The fork's M260/M261 applies cleanly to v4.0.0 and can be taken along as a diagnostic tool.

**Decided 2026-12-01** (hardware3Driver, decision D5): FluidNC stays
separate from the board project. No patch files in hardware3Driver; the
extensions and their documentation live only in this fork (since 2026-12-18 in
`docs/i2c/`).

## 5.6 Sources (retrieved 2026-11-24)

FluidNC v4.0.0 (b812b52a), paths under `FluidNC/`:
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

Other versions: v4.1.1 `fdc17a2c`, main `97dfddce` (`esp32/i2c.cpp`, `esp32/esp32/Platform.h:100-102`, `platformio.ini:133`, `src/Report.cpp`).

Web:
- https://github.com/bdring/FluidNC (tags via `git ls-remote`), https://github.com/bdring/FluidNC/issues/1544#issuecomment-3175550666, https://github.com/bdring/FluidNC/issues/1887 (comments -5960204600, -5971005948), PRs #1948, #1951, #1952, #777
- GitHub search API `https://api.github.com/search/issues?q=repo:bdring/FluidNC+<term>`
- https://github.com/ChKendel/FluidNC, commit `15951904` (`README_i2c.md`, `docs/i2c-gcode-integration.md`), comparison `https://api.github.com/repos/bdring/FluidNC/compare/main...ChKendel:FluidNC:main`
- http://wiki.fluidnc.com/en/config/displays, http://wiki.fluidnc.com/en/config/extenders (page «Extenders» outdated: keys `i2c:`/`sda:` do not match the code `i2c0:`/`sda_pin`)
- LIS3DH datasheet DocID17530 Rev 2 (Dec. 2016), copy https://cdn.sparkfun.com/assets/b/c/1/3/a/CD00274221.pdf (st.com not reachable); Rev 1 (May 2010) https://ece-classes.usc.edu/ee459/library/datasheets/LIS3DH.pdf for comparison only
