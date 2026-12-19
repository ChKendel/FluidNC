# Building and flashing the fork

[Deutsch](03_Build_Flash.de.md)

> Moved on 2026-12-18 from hardware3Driver `firmware/fluidnc-patches/README.md`
> (commit 8d98906 there). Decision there (D5, 2026-12-01): FluidNC stays
> separate from the board project, no patch files in the board repo; the
> extensions live only in this fork.

Changes to FluidNC, based on **v4.0.0** (tag `v4.0.0`, commit `b812b52a`,
<https://github.com/bdring/FluidNC/releases/tag/v4.0.0>). License GPL-3.0,
same as FluidNC.

Known older state by the author: fork <https://github.com/ChKendel/FluidNC>
(public), one own commit `15951904` "i2c via M261" from 2026-06-17 on top of
`4aa40185` (6 commits after v4.0.3): M260 (scan, probe, write 1–2 bytes)
and M261 (read n bytes) in `GCode.cpp/.h`, tested on the LIS3DH
(WHO_AM_I 0x33). The diff applies cleanly to v4.0.0 with
`git apply --check`, but not to v4.1.1 or main (checked 2026-11-24,
[`01_Accelerometer_LIS2DH12.md`](01_Accelerometer_LIS2DH12.md) §5.2).
The build made from it, `v4.0.3 (i2c-4aa40185-dirty)`, does not run on the
boards of the arm and is only kept locally by the author (not in Git).

## Fork since 2026-11-24

<https://github.com/ChKendel/FluidNC>, reorganised by the author (remote
`upstream` = bdring/FluidNC):

| Branch | State | Purpose |
|---|---|---|
| `main` | = bdring/FluidNC main (97dfddce) | plain copy, only for syncing |
| `v4.0.0-i2c` | tag v4.0.0 (b812b52a) + M260/M261 (dafe63e3) + pinned dependencies (fe35eb46) | working branch for the board firmware; this firmware runs on the test board |
| `i2c-alt-4aa40185` | 15951904 | old state, kept for reference |

**Since 2026-12-19** only one branch: `main` = the former `v4.0.0-i2c` with
all extensions; `v4.0.0-i2c` and `i2c-alt-4aa40185` are deleted, the old
state is kept as tag `archive/i2c-alt-4aa40185` (README §Branches). The
table above is the state of 2026-11-24.

`v4.0.0-i2c` compared with v4.0.0 (GitHub compare, 2026-11-24): exactly one
commit, `FluidNC/src/GCode.cpp` +121, `GCode.h` +4, `README_i2c.md`,
`docs/i2c-gcode-integration.md`, `UnitTests.vcxproj*`. Transferred without
conflicts.

## Building and flashing: procedure of 2026-11-24 (status: runs, sensor responds, web UI works)

**Building on the laptop** (this works). PowerShell 5:

```powershell
winget install -e --id Python.Python.3.12
# then close and reopen the PowerShell window, otherwise «py» is missing
cd FluidNC   # clone of this fork
git checkout main
git pull
py -m pip install platformio intelhex
py -m platformio run -e wifi
```

The branch (today `main`, then `v4.0.0-i2c`) contains the pinned dependencies since commit
`fe35eb46` (see below); an older state of the branch builds a firmware
with an empty web UI. After the dependencies change, delete the `.pio`
folder first (`Remove-Item -Recurse -Force .pio`).

Result `SUCCESS`, `.pio\build\wifi\firmware.bin` (1 910 832 bytes), flash
96.9 % used (1 904 225 of 1 966 080 bytes). Without `intelhex` the build
fails at the very end at `bootloader.bin` ("No module named 'intelhex'").
The first build takes a few minutes plus the download of the tools (~2 GB
in `%USERPROFILE%\.platformio`).

**Why the dependencies must be pinned.** FluidNC v4.0.0 pulls three parts
in `platformio.ini` without a fixed version, i.e. always the latest state
at build time:

| Part | In v4.0.0 | Pinned to | Reason |
|---|---|---|---|
| ESP32 platform | `platform-espressif32.git` (head) | `#v6.12.0` (2025-07-31, last state before 2026-01-02) | on 2026-11-24 the head is "Update Arduino packages to v4.0" |
| TCP library | `ESP32Async/AsyncTCP` (latest) | `@3.4.10` (2026-01-01) | currently 3.6.1 |
| Web server | `MitchBradley/ESPAsyncWebServer.git#WebDAV` (head) | `#c08d7016…` "Support WebDAV methods" (2025-11-18, branch state until 2026-01-21) | 16 commits since January, including a merge of 3.9.5 |

The first build without pinning (toolchain 14.2, web server from
2026-01-25) ran, but **the web server delivered every file with 0 bytes**
(`index.html.gz`, `config.yaml`, `favicon.ico`): the browser only got the
built-in fallback page "ESP3D tool page" (6828 bytes), the UI was missing.
With the pinned versions (toolchain 8.4.0+2021r2-patch5, web server
3.8.1+WebDAV) the board delivers `index.html.gz` with 120 268 bytes and
`config.yaml` completely (checked 2026-11-24 with `curl` and
`Accept-Encoding: gzip`). Pitfall when pinning: commit `05566ca` from
2026-01-02 belongs to the main branch of ESPAsyncWebServer, not to the
WebDAV branch; with it `HTTP_MKCOL` etc. are missing and `WebDAV.cpp` does
not compile.

The pinning is in the fork: commit `fe35eb46` "Build: Plattform 6.12.0,
AsyncTCP 3.4.10, ESPAsyncWebServer WebDAV c08d7016 (Stand v4.0.0)" on
`v4.0.0-i2c`, pushed 2026-11-24 (only `platformio.ini` changed, checked
with GitHub compare).

**Building on GitHub** (tried, failed). Enabled Actions in the fork, set
"Read and write permissions" under Settings → Actions → General, started
"FluidNC Release Builder" on `v4.0.0-i2c` (version accidentally
`v4.0.0.-i2c.1`). Run 45441697284 fails in step "Build" after ~3 min, no
release. Cause not seen (log readable only when signed in), probably the
same missing `intelhex`. Not pursued further, the laptop is sufficient.

**Building on Linux** (2026-12-18, this works). With a separate
PlatformIO folder, so that other PlatformIO projects on the same machine
stay untouched (a build with the shared `~/.platformio` had renamed their
packages and filled the disk on 2026-11-24):

```bash
uv venv ~/.platformio-fluidnc/venv
uv pip install --python ~/.platformio-fluidnc/venv/bin/python platformio intelhex
export PATH=~/.platformio-fluidnc/venv/bin:$PATH     # git-version.py calls «python»
export PLATFORMIO_CORE_DIR=~/.platformio-fluidnc/core
pio run -e wifi
```

Result at tag `v4.0.0-i2c-1` (`fe35eb46`): `SUCCESS`,
`.pio/build/wifi/firmware.bin` 1 910 704 bytes, flash 96.8 % used
(1 904 105 of 1 966 080 bytes, 61 975 bytes free), version string in the
binary `v4.0.0-i2c-1`. First build 15 min; tools 1.6 GB in the separate
folder, `.pio` 231 MB. Without `python` in the path the build aborts with
"'python git-version.py' exited 127".

**Flashing from the Raspberry Pi 5** (in the folder with `upload.sh` on the
Raspberry Pi, from hardware3Driver `firmware/flash/`; the usual `upload.sh`
with USB-serial adapter `/dev/ttyUSB0`). On the laptop, in the `FluidNC`
folder:

```powershell
scp .pio\build\wifi\firmware.bin user@raspberrypi.local:<folder-with-upload.sh>/firmware_i2c.bin
```

On the Pi, with the clip attached:

```bash
cd <folder-with-upload.sh>
sed 's/firmware400\.bin/firmware_i2c.bin/' upload.sh > upload_lis.sh
diff upload.sh upload_lis.sh
sh upload_lis.sh
```

Result: ESP32-D0WD rev 1.1, 8 MB flash detected, all four parts "Hash of
data verified", then "should restart". Bootloader, partitions and
`boot_app0.bin` are those of v4.0.0; only the firmware is new. Back to the
original: `sh upload.sh` (uses `firmware400.bin`).

**After flashing** (resolved 2026-11-24): at first no Wi-Fi, because the
ESP32 was stuck in brownout (supply too weak; the clip only provides
3.3 V). With a sufficient supply the firmware starts: `FluidNC v4.0.0
(v4.0.0-i2c-dafe63e3)`, `config.yaml` with "I2C SDA: gpio.21, SCL: gpio.22,
Freq: 100000, Bus #: 0", all three driver tests passed. The board connects
as a station to the home Wi-Fi (setting kept from an earlier flash) and
therefore does not open its own access point.

Serial console on the Pi: `fluidterm.sh` does not work (system-wide pip
is not allowed, `fluidterm/fluidterm.py` is missing). Instead use
`python3 -m serial.tools.miniterm --rts 0 --dtr 0 --exit-char 4 /dev/ttyUSB0 115200`
(exit with Ctrl + D; without `--exit-char` it is Ctrl + ], which is often
not reachable on a Swiss keyboard, then `pkill -f serial.tools.miniterm`);
it shows the startup messages and accepts commands (`$` shows the help).
Close the console before flashing, otherwise the port is busy. Alternative:
the console of the web UI or Telnet (port 23) over Wi-Fi.

FluidNC Wi-Fi defaults: name `FluidNC`, password `12345678`, address
http://192.168.0.1. Wi-Fi settings are kept when flashing.

## Update over WLAN

Tried on the installed board `hand` (2026-12-18), without the clamp.
FluidNC v4.0.0 accepts new firmware over HTTP (`/updatefw`, writes to the
second app partition and restarts); file system and configuration are
kept.

1. Arm or machine at rest: the motors lose power during the restart.
2. Load the firmware (Windows PowerShell: type `curl.exe`):
   ```bash
   curl -F "file=@firmware.bin" http://<board-address>/updatefw
   ```
   After about 30 s the board runs again; `$I` shows the new version.
3. Do not overwrite the configuration; upload it as a new file and switch
   to it, the old one stays on the board as a way back:
   ```bash
   curl -F "file=@3axis_hand_v11.yaml;filename=/3axis_hand_v11.yaml" http://<board-address>/files
   ```
   (or through the file list of the web UI), then in the console
   `$Config/Filename=3axis_hand_v11.yaml` and `$Bye`.
   `$Config/Filename` shows which file is active; download it with
   `curl -o old.yaml http://<board-address>/<file-name>`.
4. Way back: load an older `firmware.bin` the same way; configuration with
   `$Config/Filename=<old file>` and `$Bye`. If the board is no longer on
   Wi-Fi: clamp and Raspberry Pi as above.

Note: the console takes one command per line; several commands on one line
give `error:3`.

## First test on the board

[`01_Accelerometer_LIS2DH12.md`](01_Accelerometer_LIS2DH12.md): `i2c0:`
with `sda_pin: gpio.21`, `scl_pin: gpio.22` (already in `config.yaml` on the
test board).

- `M260` (scan): **"I2C device found at address 24"** = 0x18, the LIS2DH12
  (2026-11-24, board on the Pi). The scan takes a few seconds.
- `M260 P24 Q15` → `[MSG:INFO: I2CRESP B0 A0x18 WROTE 1]`, then
  `M261 P24 L1` → `[MSG:INFO: I2CRESP B0 A0x18: 33]` = **0x33, WHO_AM_I of
  the LIS2DH12** (2026-11-24). Inputs P/Q/L are decimal, the bytes read are
  printed in hexadecimal. Writing and reading with a STOP in between works
  on the LIS2DH12; a repeated start is not needed.

Reading the acceleration (successful on the board, 2026-11-24), registers
as on the LIS3DH ([`01_Accelerometer_LIS2DH12.md`](01_Accelerometer_LIS2DH12.md) §5.4):

```
M260 P24 Q32 R87
M260 P24 Q35 R136
M260 P24 Q168
M261 P24 L6
```

`Q32 R87` = CTRL_REG1 (0x20) to 0x57 (100 Hz, XYZ on); `Q35 R136` =
CTRL_REG4 (0x23) to 0x88 (BDU, high resolution, ±2 g); `Q168` = 0xA8,
OUT_X_L with auto-increment; `L6` reads X, Y, Z, each L/H (left-aligned, HR:
`(H<<8|L)>>4` in mg). With the board lying flat, Z shows about 1000 mg.

Measurement 2026-11-24 (board tilted on the clip): `I2CRESP B0 A0x18: C0 32
A0 02 30 27` → X = 812 mg, Y = 42 mg, Z = 627 mg; magnitude 1027 mg ≈ 1 g
(sensitivity plausible). Angles: roll 3.8°, pitch −52.3°
(`roll = atan2(ay, az)`, `pitch = atan2(−ax, √(ay²+az²))`). This confirms
on the board the approach "host reads via M260/M261 and computes itself"
([`01_Accelerometer_LIS2DH12.md`](01_Accelerometer_LIS2DH12.md) §5.3 c);
a dedicated FluidNC module is not needed for this.

Second board 2026-11-27 (`hand`, firmware `v4.0.0-i2c-dafe63e3-dirty`
flashed with `upload_lis.sh`): with
`3axis_hand_v7.yaml` every M260 reports "I2C: bus 0 not configured", because
the configuration has no `i2c0:`. With `3axis_hand_v8.yaml` (v7 + `i2c0:`)
the sensor responds: `I2CRESP B0 A0x18: 40 3F 00 FF 40 FB` → X = 1012 mg,
Y = −16 mg, Z = −76 mg, magnitude 1015 mg (board upright, X pointing up).
Caution with `3axis_base_v5.yaml`: there `PWM: enable_pin` uses gpio.22
(SCL); remove the `PWM` section before adding `i2c0:` on the `base` board.

**Set the read pointer again before every read.** A second `M261 P24 L6`
without a preceding `M260 P24 Q168` reads from the register where the
pointer stopped and returns shifted bytes (example:
`32 D0 02 F0 26 D0` instead of `E0 32 B0 02 E0 26`). Therefore always use
the pair `M260 P24 Q168` + `M261 P24 L6` for each query. The settings from
`Q32`/`Q35` remain in effect until power-off.

The same works in the console of the web UI ("Commands" field) at
`http://<board-address>`. Sequence on 2026-11-24: switch on the sensor, set
the pointer, read 6 bytes (`E0 32 B0 02 E0 26` = X 814, Y 43, Z 622 mg); the
second `M261 P24 L6` without a new pointer returns shifted bytes.

| Patch | Purpose | Changed files | Tested |
|---|---|---|---|
| M260/M261 (fork `v4.0.0-i2c`, dafe63e3) | I2C scan, write/read registers via G-code | `GCode.cpp`, `GCode.h` | on the board 2026-11-24: scan finds 0x18, WHO_AM_I = 0x33 |
