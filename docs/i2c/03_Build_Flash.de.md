# Fork bauen und flashen

[English](03_Build_Flash.md)

> Umgezogen am 2026-12-18 aus hardware3Driver `firmware/fluidnc-patches/README.md`
> (dort Commit 8d98906). Entscheid dort (D5, 2026-12-01): FluidNC bleibt
> vom Board-Projekt getrennt, keine Patch-Dateien im Board-Repo; die
> Erweiterungen leben nur in diesem Fork.

Anpassungen an FluidNC, Bezug **v4.0.0** (Tag `v4.0.0`, Commit `b812b52a`,
<https://github.com/bdring/FluidNC/releases/tag/v4.0.0>). Lizenz GPL-3.0
wie FluidNC.

Bekannter älterer Stand des Autors: Fork <https://github.com/ChKendel/FluidNC>
(öffentlich), ein eigener Commit `15951904` «i2c via M261» vom 2026-06-17 auf
Basis `4aa40185` (6 Commits nach v4.0.3): M260 (Scan, Probe, 1–2 Bytes
schreiben) und M261 (n Bytes lesen) in `GCode.cpp/.h`, am LIS3DH getestet
(WHO_AM_I 0x33). Der Diff lässt sich mit `git apply --check` sauber auf
v4.0.0 anwenden, nicht auf v4.1.1 oder main (Prüfung 2026-11-24,
[`01_Accelerometer_LIS2DH12.de.md`](01_Accelerometer_LIS2DH12.de.md) §5.2).
Der daraus gebaute Stand `v4.0.3 (i2c-4aa40185-dirty)` läuft nicht auf den
Boards des Arms und wird nur lokal beim Autor aufbewahrt (nicht im Git).

## Fork seit 2026-11-24

<https://github.com/ChKendel/FluidNC>, vom Autor neu geordnet (Remote
`upstream` = bdring/FluidNC):

| Zweig | Stand | Zweck |
|---|---|---|
| `main` | = bdring/FluidNC main (97dfddce) | reine Kopie, nur zum Nachziehen |
| `v4.0.0-i2c` | Tag v4.0.0 (b812b52a) + M260/M261 (dafe63e3) + festgelegte Abhängigkeiten (fe35eb46) | Arbeitszweig für die Board-Firmware; diese Firmware läuft auf dem Testboard |
| `i2c-alt-4aa40185` | 15951904 | alter Stand, gesichert |

**Seit 2026-12-19** nur noch ein Zweig: `main` = der frühere `v4.0.0-i2c`
mit allen Erweiterungen; `v4.0.0-i2c` und `i2c-alt-4aa40185` sind gelöscht,
der alte Stand bleibt als Tag `archive/i2c-alt-4aa40185` (README §Zweige).
Die Tabelle oben ist der Stand 2026-11-24.

`v4.0.0-i2c` gegenüber v4.0.0 (GitHub-Vergleich 2026-11-24): genau ein
Commit, `FluidNC/src/GCode.cpp` +121, `GCode.h` +4, `README_i2c.md`,
`docs/i2c-gcode-integration.md`, `UnitTests.vcxproj*`. Übertragen ohne
Konflikt.

## Bauen und flashen: Ablauf 2026-11-24 (Stand: läuft, Sensor antwortet, Weboberfläche geht)

**Bauen am Laptop** (so funktioniert es). PowerShell 5:

```powershell
winget install -e --id Python.Python.3.12
# danach PowerShell-Fenster schliessen und neu öffnen, sonst fehlt «py»
cd FluidNC   # Klon dieses Forks
git checkout main
git pull
py -m pip install platformio intelhex
py -m platformio run -e wifi
```

Der Zweig (heute `main`, damals `v4.0.0-i2c`) enthält die festgelegten Abhängigkeiten seit Commit
`fe35eb46` (siehe unten); ein älterer Stand des Zweigs baut eine Firmware
mit leerer Weboberfläche. Nach einem Wechsel der Abhängigkeiten den Ordner
`.pio` vorher löschen (`Remove-Item -Recurse -Force .pio`).

Ergebnis `SUCCESS`, `.pio\build\wifi\firmware.bin` (1 910 832 Byte), Flash
96.9 % belegt (1 904 225 von 1 966 080 Byte). Ohne `intelhex` scheitert der
Bau am Schluss bei `bootloader.bin` («No module named 'intelhex'»). Erster
Bau einige Minuten plus Download der Werkzeuge (~2 GB in
`%USERPROFILE%\.platformio`).

**Warum die Abhängigkeiten festgelegt werden müssen.** FluidNC v4.0.0 holt
in `platformio.ini` drei Teile ohne feste Version, jeweils den neuesten
Stand beim Bauen:

| Teil | In v4.0.0 | Festgelegt auf | Begründung |
|---|---|---|---|
| ESP32-Plattform | `platform-espressif32.git` (Kopf) | `#v6.12.0` (2025-07-31, letzter Stand vor 2026-01-02) | Kopf ist am 2026-11-24 «Update Arduino packages to v4.0» |
| TCP-Bibliothek | `ESP32Async/AsyncTCP` (neueste) | `@3.4.10` (2026-01-01) | heute 3.6.1 |
| Web-Server | `MitchBradley/ESPAsyncWebServer.git#WebDAV` (Kopf) | `#c08d7016…` «Support WebDAV methods» (2025-11-18, Zweigstand bis 2026-01-21) | seit Januar 16 Commits, u. a. Merge von 3.9.5 |

Der erste Bau ohne Festlegung (Toolchain 14.2, Web-Server vom 2026-01-25)
lief, aber **der Webserver lieferte jede Datei mit 0 Byte aus**
(`index.html.gz`, `config.yaml`, `favicon.ico`): Der Browser bekam nur die
eingebaute Notseite «ESP3D tool page» (6828 Byte), die Oberfläche fehlte.
Mit den festgelegten Ständen (Toolchain 8.4.0+2021r2-patch5, Web-Server
3.8.1+WebDAV) liefert das Board `index.html.gz` mit 120 268 Byte und
`config.yaml` vollständig (geprüft 2026-11-24 per `curl` mit
`Accept-Encoding: gzip`). Falle beim Festlegen: Der Commit `05566ca` vom
2026-01-02 gehört zum Hauptzweig von ESPAsyncWebServer, nicht zum
WebDAV-Zweig; damit fehlen `HTTP_MKCOL` usw. und `WebDAV.cpp` kompiliert
nicht.

Die Festlegung liegt im Fork: Commit `fe35eb46` «Build: Plattform 6.12.0,
AsyncTCP 3.4.10, ESPAsyncWebServer WebDAV c08d7016 (Stand v4.0.0)» auf
`v4.0.0-i2c`, gepusht 2026-11-24 (nur `platformio.ini` geändert,
geprüft per GitHub-Vergleich).

**Bauen auf GitHub** (versucht, gescheitert). Im Fork Actions eingeschaltet,
unter Settings → Actions → General «Read and write permissions» gesetzt,
«FluidNC Release Builder» auf `v4.0.0-i2c` gestartet (Version versehentlich
`v4.0.0.-i2c.1`). Lauf 45441697284 scheitert im Schritt «Build» nach ~3 min,
kein Release. Ursache nicht gesehen (Protokoll nur angemeldet lesbar),
vermutlich dasselbe fehlende `intelhex`. Nicht weiterverfolgt, Laptop genügt.

**Bauen unter Linux** (2026-12-18, so funktioniert es). Mit eigenem
PlatformIO-Ordner, damit andere PlatformIO-Projekte auf demselben Rechner
unberührt bleiben (ein Bau mit dem gemeinsamen `~/.platformio` hatte
2026-11-24 deren Pakete umbenannt und die Platte gefüllt):

```bash
uv venv ~/.platformio-fluidnc/venv
uv pip install --python ~/.platformio-fluidnc/venv/bin/python platformio intelhex
export PATH=~/.platformio-fluidnc/venv/bin:$PATH     # git-version.py ruft «python» auf
export PLATFORMIO_CORE_DIR=~/.platformio-fluidnc/core
pio run -e wifi
```

Ergebnis am Tag `v4.0.0-i2c-1` (`fe35eb46`): `SUCCESS`,
`.pio/build/wifi/firmware.bin` 1 910 704 Byte, Flash 96.8 % belegt
(1 904 105 von 1 966 080 Byte, frei 61 975 Byte), Versionskennung im Binary
`v4.0.0-i2c-1`. Erster Bau 15 min; Werkzeuge 1.6 GB im eigenen Ordner,
`.pio` 231 MB. Ohne `python` im Pfad bricht der Bau ab mit «'python
git-version.py' exited 127».

**Flashen vom Raspberry Pi 5** (im Ordner mit `upload.sh` auf dem Raspberry
Pi, aus hardware3Driver `firmware/flash/`; gewohntes `upload.sh` mit
USB-Seriell-Adapter `/dev/ttyUSB0`). Am Laptop, im Ordner `FluidNC`:

```powershell
scp .pio\build\wifi\firmware.bin user@raspberrypi.local:<folder-with-upload.sh>/firmware_i2c.bin
```

Am Pi, Klammer aufgesetzt:

```bash
cd <folder-with-upload.sh>
sed 's/firmware400\.bin/firmware_i2c.bin/' upload.sh > upload_lis.sh
diff upload.sh upload_lis.sh
sh upload_lis.sh
```

Ergebnis: ESP32-D0WD rev 1.1, Flash 8 MB erkannt, alle vier Teile «Hash of
data verified», danach «should restart». Bootloader, Partitionen und
`boot_app0.bin` sind die von v4.0.0; nur die Firmware ist neu. Zurück auf
das Original: `sh upload.sh` (nimmt `firmware400.bin`).

**Nach dem Flashen** (geklärt 2026-11-24): Zuerst kein WLAN, weil der
ESP32 im Brownout hing (Versorgung zu schwach; über die Klammer kommen nur
3.3 V). Mit ausreichender Versorgung startet die Firmware: `FluidNC v4.0.0
(v4.0.0-i2c-dafe63e3)`, `config.yaml` mit «I2C SDA: gpio.21, SCL: gpio.22,
Freq: 100000, Bus #: 0», alle drei Treibertests bestanden. Das Board
verbindet sich als Station mit dem Heim-WLAN (Einstellung aus früherem
Flashen erhalten) und macht darum kein eigenes WLAN auf.

Serielle Konsole am Pi: `fluidterm.sh` geht nicht (pip vom System
verboten, `fluidterm/fluidterm.py` fehlt). Stattdessen
`python3 -m serial.tools.miniterm --rts 0 --dtr 0 --exit-char 4 /dev/ttyUSB0 115200`
(Ende mit Strg + D; ohne `--exit-char` Strg + ], auf der Schweizer Tastatur
oft nicht erreichbar, dann `pkill -f serial.tools.miniterm`); zeigt die
Startmeldungen und nimmt Befehle an (`$` zeigt die Hilfe). Vor dem Flashen
die Konsole schliessen, sonst ist der Port belegt. Alternative: Konsole der Weboberfläche oder Telnet (Port
23) über das WLAN.

WLAN-Standard von FluidNC: Name `FluidNC`, Passwort `12345678`, Adresse
http://192.168.0.1. WLAN-Einstellungen bleiben beim Flashen erhalten.

## Update über WLAN

Am eingebauten Board `hand` erprobt (2026-12-18), ohne Klammer. FluidNC
v4.0.0 nimmt eine neue Firmware über HTTP an (`/updatefw`, schreibt in die
zweite App-Partition und startet neu); Dateisystem und Konfiguration
bleiben erhalten.

1. Arm bzw. Maschine in Ruhestellung: Beim Neustart werden die Motoren
   stromlos.
2. Firmware laden (Windows PowerShell: `curl.exe` schreiben):
   ```bash
   curl -F "file=@firmware.bin" http://<Board-Adresse>/updatefw
   ```
   Nach etwa 30 s läuft das Board wieder; `$I` zeigt die neue Version.
3. Konfiguration nicht überschreiben, sondern als neue Datei hochladen und
   umschalten; die alte bleibt als Rückweg auf dem Board:
   ```bash
   curl -F "file=@3axis_hand_v11.yaml;filename=/3axis_hand_v11.yaml" http://<Board-Adresse>/files
   ```
   (oder über die Dateiliste der Weboberfläche), dann in der Konsole
   `$Config/Filename=3axis_hand_v11.yaml` und `$Bye`.
   Welche Datei gerade gilt, zeigt `$Config/Filename`; herunterladen mit
   `curl -o alt.yaml http://<Board-Adresse>/<Dateiname>`.
4. Rückweg: ältere `firmware.bin` gleich laden; Konfiguration mit
   `$Config/Filename=<alte Datei>` und `$Bye`. Ist das Board nicht mehr im
   WLAN: Klammer und Raspberry Pi wie oben.

Achtung: Die Konsole nimmt einen Befehl je Zeile; mehrere Befehle in einer
Zeile ergeben `error:3`.

## Erster Test am Board

[`01_Accelerometer_LIS2DH12.de.md`](01_Accelerometer_LIS2DH12.de.md): `i2c0:`
mit `sda_pin: gpio.21`, `scl_pin: gpio.22` (auf dem Testboard schon in
`config.yaml`).

- `M260` (Scan): **«I2C device found at address 24»** = 0x18, der LIS2DH12
  (2026-11-24, Board am Pi). Der Scan dauert einige Sekunden.
- `M260 P24 Q15` → `[MSG:INFO: I2CRESP B0 A0x18 WROTE 1]`, dann
  `M261 P24 L1` → `[MSG:INFO: I2CRESP B0 A0x18: 33]` = **0x33, WHO_AM_I des
  LIS2DH12** (2026-11-24). Eingaben P/Q/L sind dezimal, die Ausgabe der
  gelesenen Bytes hexadezimal. Schreiben und Lesen mit STOP dazwischen
  funktioniert am LIS2DH12; ein Repeated Start ist nicht nötig.

Beschleunigung lesen (am Board 2026-11-24 erfolgreich), Register wie LIS3DH
([`01_Accelerometer_LIS2DH12.de.md`](01_Accelerometer_LIS2DH12.de.md) §5.4):

```
M260 P24 Q32 R87
M260 P24 Q35 R136
M260 P24 Q168
M261 P24 L6
```

`Q32 R87` = CTRL_REG1 (0x20) auf 0x57 (100 Hz, XYZ an); `Q35 R136` =
CTRL_REG4 (0x23) auf 0x88 (BDU, High-Resolution, ±2 g); `Q168` = 0xA8,
OUT_X_L mit Auto-Increment; `L6` liest X, Y, Z je L/H (linksbündig, HR:
`(H<<8|L)>>4` in mg). Liegt das Board flach, zeigt Z etwa 1000 mg.

Messung 2026-11-24 (Board schräg an der Klammer): `I2CRESP B0 A0x18: C0 32
A0 02 30 27` → X = 812 mg, Y = 42 mg, Z = 627 mg; Betrag 1027 mg ≈ 1 g
(Empfindlichkeit plausibel). Winkel: Roll 3.8°, Pitch −52.3°
(`roll = atan2(ay, az)`, `pitch = atan2(−ax, √(ay²+az²))`). Damit ist der
Weg «Host liest über M260/M261 und rechnet selbst»
([`01_Accelerometer_LIS2DH12.de.md`](01_Accelerometer_LIS2DH12.de.md) §5.3 c)
am Board belegt; ein eigenes FluidNC-Modul ist dafür nicht nötig.

Zweites Board 2026-11-27 (`hand`, Firmware `v4.0.0-i2c-dafe63e3-dirty` mit
`upload_lis.sh` geflasht): Mit
`3axis_hand_v7.yaml` meldet jeder M260 «I2C: bus 0 not configured», denn die
Konfiguration hat kein `i2c0:`. Mit `3axis_hand_v8.yaml` (v7 + `i2c0:`)
antwortet der Sensor: `I2CRESP B0 A0x18: 40 3F 00 FF 40 FB` → X = 1012 mg,
Y = −16 mg, Z = −76 mg, Betrag 1015 mg (Board hochkant, X nach oben).
Achtung `3axis_base_v5.yaml`: Dort belegt `PWM: enable_pin` gpio.22 (SCL);
vor einem `i2c0:` auf dem Board `base` den Abschnitt `PWM` entfernen.

**Lesezeiger vor jedem Lesen neu setzen.** Ein zweites `M261 P24 L6` ohne
`M260 P24 Q168` davor liest ab dem Register, bei dem der Zeiger
stehengeblieben ist, und liefert verschobene Bytes (Beispiel:
`32 D0 02 F0 26 D0` statt `E0 32 B0 02 E0 26`). Darum je Abfrage immer das
Paar `M260 P24 Q168` + `M261 P24 L6`. Die Einstellungen aus `Q32`/`Q35`
gelten bis zum Ausschalten.

Dasselbe geht in der Konsole der Weboberfläche (Feld «Commands») unter
`http://<board-address>`. Ablauf am 2026-11-24: Sensor einschalten, Zeiger
setzen, 6 Bytes lesen (`E0 32 B0 02 E0 26` = X 814, Y 43, Z 622 mg); das
zweite `M261 P24 L6` ohne neuen Zeiger liefert verschobene Bytes.

| Patch | Zweck | Geänderte Dateien | Getestet |
|---|---|---|---|
| M260/M261 (Fork `v4.0.0-i2c`, dafe63e3) | I2C-Scan, Register schreiben/lesen per G-Code | `GCode.cpp`, `GCode.h` | am Board 2026-11-24: Scan findet 0x18, WHO_AM_I = 0x33 |
