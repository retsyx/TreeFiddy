# Tree Fiddy

Replacement Bluetooth LE firmware for the **Logitech M240 Silent** mouse. Once installed, the firmware supports OTA updates and mouse functionality configuration, including inverting X axis, Y axis, and scroll wheel direction.

<div align="center"><img src="treefiddy.png" alt="Tree Fiddy, the mouse king" style="vertical-align: middle; padding: 10px; width: 400px"></div>


> **Erasing the mouse destroys the Logitech firmware for good.** The chip is read-protected, so the original firmware cannot be backed up or restored.

## What you need

This project uses a Raspberry Pi and a Texas Instruments SN74AXC4T774 level shifter to flash the firmware onto the M240 mouse. Alternatively, dedicated USB debugger modules like the Segger J-Link, Tigard Protocol Tool, Black Magic Probe or NXP MCU-Link and MCU-Link Pro may be used to flash the mouse. A USB debugger can replace the Raspberry Pi and the level shifter, and be controlled directly from any machine with a USB port. However, the Tree Fiddy erase and flash scripts do not presently support the use of USB debuggers and need to be modified to do so. PRs to add support for USB debuggers are welcome. The rest of this document assumes the use of a Raspberry Pi, and a Ti SN74AXC4T774 level shifter.

- A Logitech M240 Silent Bluetooth Mouse.
- A Raspberry Pi with a 40-pin header, ideally with passwordless sudo, or you will need to reset and flash the mouse as root.
- An SN74AXC4T774 level shifter (dual supply, per-bit direction). A convenient breakout board for the chip is [available on DigiKey](https://www.digikey.com/en/products/detail/texas-instruments/SN74AXC4T774EVM/10313733?s=N4IgTCBcDaIMoDkDsAWAggDQMIoCpNRAF0BfIA). Or a USB debugger as noted above.
- A Mac or Linux PC with this repository's scripts (a checkout, or a release's source code). Windows WSL may work as well.
- The firmware: either a [release](#use-a-release), or build it yourself, which needs:
  - The **nRF Connect SDK v3.4.1** and its toolchain (`nrfutil sdk-manager install v3.4.1`. To use another version: set `NCS_VERSION`.)
  - To build the Bluetooth tool (`treefiddy-config`): **Go 1.25** or later (the macOS version only builds on a Mac).

All scripts talk to the Pi as `pi@raspberrypi.local`; for another user or host set `export M240_PI=user@host`.

## Use a release

Each [release](https://github.com/retsyx/TreeFiddy/releases/latest) has the built firmware and Bluetooth tool, so neither the nRF Connect SDK nor Go is needed to flash or update the mouse:

| File | For |
|---|---|
| `treefiddy-<version>-swd-flash.hex` | initial flashing over SWD |
| `treefiddy-<version>-ble-update.bin` | OTA firmware updates |
| `treefiddy-config-<platform>` | the Bluetooth tool, for OTA updates and settings: `-macos` (universal), `-linux-amd64`, `-linux-arm64`, `-linux-arm`, `-windows-amd64.exe`, `-windows-arm64.exe` |


### Initial flashing of a wired mouse

Download the release's **Source code (tar.gz)** for the scripts and the `.hex`. Follow sections [Prepare the Pi](#prepare-the-pi) through [Flash](#flash) below from the unpacked source, skipping the "Build the firmware" section, and flash the downloaded image:

```
tar xzf TreeFiddy-0.4.0.tar.gz && cd TreeFiddy-0.4.0
scripts/setup-pi.sh
scripts/erase.sh
scripts/flash.sh --detach ../treefiddy-0.4.0-swd-flash.hex
```

### OTA firmware update of a paired mouse

Download the `.bin` and the config tool for your computer, then:

```
chmod +x treefiddy-config-macos                         # macOS and Linux: downloads are not executable
xattr -d com.apple.quarantine treefiddy-config-macos    # macOS only: allow the downloaded program
./treefiddy-config-macos -update treefiddy-0.4.0-ble-update.bin
```

On Windows: `.\treefiddy-config-windows-amd64.exe -update treefiddy-0.4.0-ble-update.bin`. Recovery and details: "Update over Bluetooth".

Updating from firmware before 0.4.0 ends the pairing: the mouse restarts in pairing mode under a new Bluetooth address. Remove the old Tree Fiddy from the computer's Bluetooth settings and pair again.

**Settings** of a paired, awake mouse: the same tool with the options in "Change settings over Bluetooth", e.g. `./treefiddy-config-macos -set invert_x=on`.

## Setup the mouse for programming

Open the mouse and set up the board for programming as described in [harness/README.md](harness/README.md). Open the shell by removing the screw in the battery compartment, under the label. Remove the mouse board from the case by removing the three screws retaining it in place.

## Wire the debug port

Wire the Raspberry Pi to the Mouse through the Ti SN74AXC4T774. DO NOT CONNECT any Pi pin directly to the mouse!

| Raspberry Pi (BCM / header pin) | SN74AXC4T774 | Mouse |
|---|---|---|
| GPIO23 / 16 | A side of the SWCLK channel | SWCLK pad (via B side) |
| GPIO24 / 18 | A side of the SWDIO channel | SWDIO pad (via B side) |
| GPIO22 / 15 | DIR of the SWCLK channel | |
| GPIO25 / 22 | DIR of the SWDIO channel | |
| 3V3 / 17 | VCCA | |
| | VCCB | VCC_MCU pad (~2.0 V) |
| GND / 20 | GND | GND pad |

Use a [good Raspberry Pi pinout reference](https://pinout.xyz) to find the right GPIO pins. Always note the orientation of the Pi as you connect the pins!

Below is an image of a Raspberry Pi wired to the mouse board using the Ti SN74AXC4T774 level shifter breakout board.

<div align="center"><img src="harness/wiring.png" alt="Wiring example" style="vertical-align: middle; padding: 10px; width: 600px"></div>

## Prepare the Pi

```
scripts/setup-pi.sh
```

Copies the SWD helpers to `~/m240` on the Pi, installs OpenOCD if needed and checks the link
(`SWD DPIDR 0x2ba01477`). A new mouse reports `LOCKED` — expected until the mouse is flashed for the first time.

## Build the firmware

Not needed with a [release](#use-a-release).

```
scripts/build.sh --release   # the normal firmware: bootloader + Bluetooth updater + mouse firmware
scripts/build.sh             # debug build: log over SWD (development; cannot be updated over Bluetooth)
                             # -- -DCONFIG_...=...: one-off setting overrides
```

A release build produces `firmware/m240/build/merged.hex` (flashed in "Flash") and `firmware/m240/build/treefiddy-<version>.bin` (for "Update over Bluetooth"). The version is in `firmware/m240/VERSION`.

## Power the mouse

Place an AA battery into the mouse's battery wires to power the mouse.

## Erase the mouse

```
scripts/erase.sh          # asks you to type ERASE;  -y skips the prompt
```

Mass-erases the nRF52820 and unlocks its debug port. Flash right away: a blank chip locks itself again at its next power-on. Once flashed, the chip will remain unlocked. If the chip resets or reboots before flashing it, erase it again to unlock it again.

## Flash

```
scripts/flash.sh          # --detach: release the debugger afterwards;  optional: file.hex
```

Flashes the last build, or the named `.hex`, such as a release's. A mouse that ran a Tree Fiddy build from before the Bluetooth updater needs `scripts/erase.sh` first (the flash layout changed), and pairing again afterwards.

While the debugger holds the SWD port the chip draws ~1.8 mA instead of ~60 µA: use `--detach`
(or `scripts/detach.sh`) before relying on the battery, or remove the wires.

## Pair

The mouse is discoverable as **Tree Fiddy** — pair it in the computer's Bluetooth settings. To move to another computer, hold the bottom button for 3 s: the old pairing is forgotten and the mouse becomes discoverable under a new Bluetooth address (the previous computer no longer recognises it; remove it there).

LED: fast blink = pairing mode, slow blink = reconnecting, 2 s on = connected, 5 quick flashes = low battery. The mouse sleeps after 15 min without use; a click, movement or the wheel wakes it.

## Update over Bluetooth

No wires needed once a release build is on the mouse. With the mouse paired and awake:

```
scripts/build-tools.sh    # once: treefiddy-config, the Bluetooth tool, for macOS, Linux and Windows, in host/build/
scripts/update.sh         # update the mouse with the last release build
scripts/config.sh -info   # show the mouse's firmware version
```

With a [release](#use-a-release) or on another computer, Windows included, run the matching `treefiddy-config` (from the release or `host/build/`; a single file, nothing to install) with the `.bin`: `treefiddy-config -update treefiddy-0.4.0-ble-update.bin`. The mouse restarts into its updater (LED double-blinks, then stays lit), receives the firmware (~30 s) and restarts; the pairing is kept (except when updating from firmware before 0.4.0, see above).

- **No working firmware:** hold the bottom button while inserting the battery, for 1 s, then run `scripts/update.sh -recover` (or `treefiddy-config -recover firmware.bin`). Update mode ends by itself after 5 min without a connection (the mouse sleeps; click to wake it).
- **macOS:** allow Bluetooth access for the terminal when asked. A downloaded tool may need `xattr -d com.apple.quarantine treefiddy-config-macos` first.
- **Linux:** needs BlueZ (`bluetoothd`). **Windows:** Windows 10 1703 or later.

## Change settings over Bluetooth

Cursor and wheel directions, sensitivity, the wheel and what each button does can be changed without rebuilding, on a paired, awake mouse with any Tree Fiddy build (release or debug):

```
scripts/config.sh -list                               # settings with values, defaults, ranges, descriptions
scripts/config.sh -get sensitivity                    # name=value lines (all settings without names)
scripts/config.sh -set invert_x=on sensitivity=133    # change settings
scripts/config.sh -set left_button=right right_button=left  # left-handed
scripts/config.sh -set defaults                       # back to the defaults from mouse.conf
scripts/config.sh -set-password                       # set or change the mouse's password
scripts/config.sh -remove-password                    # remove it
```

With a [release](#use-a-release) or on another computer, use `treefiddy-config` with the same options. The mouse saves changes at once and keeps them across restarts and firmware updates; erasing the mouse clears them. `-get` prints the form that `-set` takes: `scripts/config.sh -get > my.conf` and `scripts/config.sh -set $(cat my.conf)` save and restore all settings.

**Password.** The mouse has none by default, and then any program on the paired computer can change it. With a password set, `-set`, `-update` and the password options ask for it, so other users of the computer cannot change the settings or the firmware; `-list`, `-get` and `-info` do not ask. The tool reads passwords from the terminal, or one per line from standard input. A forgotten password can only be cleared by erasing the mouse over SWD (`scripts/erase.sh`, then flash). Physical access still gets around it: update mode (`-recover`) accepts any firmware.

## Helper scripts

| Script | Purpose |
|---|---|
| `scripts/log.sh [lines]` | follow the debug log (debug builds) |
| `scripts/detach.sh` | release the debugger without unplugging it |
| `scripts/build-tools.sh` | build `treefiddy-config`, the Bluetooth tool, for all platforms, or only the named binaries (needs Go) |
| `scripts/config.sh` | run `treefiddy-config` (`-list`, `-get`, `-set`, `-info`, `-set-password`, `-remove-password`, `-h`), building it when needed |
| `scripts/update.sh` | update the paired mouse over Bluetooth with the last release build (`-recover`, or a `.bin`) |
| `tools/fw.sh` | build + flash in one step (same options as `build.sh`) |

## Configuration: `firmware/m240/mouse.conf`

Edit, then rebuild and flash. Defaults shown. Options with a setting name are only defaults: a value changed with `scripts/config.sh -set` takes their place.

| Option (`CONFIG_…`) | Default | Meaning |
|---|---|---|
| `M240_SENSOR_ROTATION` | 180 | sensor mounting rotation (0/90/180/270); 180 is correct for the M240 |
| `M240_SENSOR_INVERT_X`, `_Y` | n | flip one cursor axis (settings `invert_x`, `invert_y`) |
| `M240_SENSITIVITY_PERCENT` | 100 | cursor speed in % of the sensor's ~750 CPI, 133 ≈ 1000 CPI (setting `sensitivity`) |
| `M240_WHEEL` | y | n = ignore the wheel completely (setting `wheel`) |
| `M240_WHEEL_INVERT` | n | reverse scrolling (setting `wheel_invert`) |
| `M240_WHEEL_MULTIPLIER` | 1 | scroll steps sent per notch (setting `wheel_multiplier`) |
| `M240_LEFT_BUTTON`, `_RIGHT_BUTTON`, `_MIDDLE_BUTTON` | "left", "right", "middle" | what each button does: `left`, `right`, `middle`, `pair` (hold to pair, as the bottom button) or `none` (settings `left_button`, `right_button`, `middle_button`); the bottom button always pairs |
| `M240_DEBOUNCE_MS` | 8 | button debounce time |
| `M240_PAIR_HOLD_MS` | 3000 | pairing-button hold time to enter pairing mode |
| `M240_DEEP_SLEEP` | y | enter deep sleep when idle (n = stay awake and keep advertising) |
| `M240_IDLE_SLEEP_S` | 900 | idle time (connected) before deep sleep |
| `M240_ADV_FAST_S` | 15 | fast-reconnect advertising phase |
| `M240_ADV_RECONNECT_S` | 60 | how long to look for the paired computer before sleeping |
| `M240_ADV_PAIRING_S` | 180 | how long pairing mode lasts |
| `M240_WHEEL_IDLE_MS` | 300 | wheel still for this long → contacts are polled instead of pulled up |
| `M240_WHEEL_POLL_MS` | 10 | wheel polling period right after scrolling |
| `M240_WHEEL_POLL_FAST_FOR_MS` | 3000 | how long the fast polling lasts |
| `M240_WHEEL_POLL_SLOW_MS` | 40 | wheel polling period after that |
| `M240_LED` | y | use the status LED |
| `M240_LED_PWM_HZ`, `_DUTY_PERCENT` | 25000, 50 | LED drive waveform (sets brightness; lower frequency = dimmer) |
| `M240_LED_ON_WAKE` | n | also show the LED when waking from deep sleep |
| `M240_LED_PAIRING_ON_MS`, `_OFF_MS` | 150, 150 | pairing-mode blink |
| `M240_LED_RECONNECT_ON_MS`, `_OFF_MS` | 100, 900 | reconnecting blink |
| `M240_LED_CONNECTED_MS` | 2000 | solid light after connecting (0 = none) |
| `M240_LED_LOWBAT_FLASHES`, `_ON_MS`, `_OFF_MS` | 5, 100, 150 | low-battery flashes at connect (0 flashes = none) |
| `M240_BATTERY_PERIOD_S` | 600 | battery measurement interval |
| `M240_LOW_BATTERY_PCT` | 10 | low-battery threshold |
| `BT_DEVICE_NAME` | "Tree Fiddy" | Bluetooth name |
| `BT_DIS_MANUF_NAME_STR`, `BT_DIS_MODEL_NUMBER_STR` | "Tree Fiddy", "M350" | Device Information strings |
| `BT_DIS_PNP_VID_SRC`, `_VID`, `_PID`, `_VER` | 2, 0x1915, 0x0240, 0x0100 | PnP ID reported to the host |
| `BT_PERIPHERAL_PREF_MIN_INT`, `_MAX_INT` | 6, 12 | preferred connection interval (×1.25 ms) |
| `BT_PERIPHERAL_PREF_LATENCY`, `_TIMEOUT` | 30, 400 | preferred latency (events) and timeout (×10 ms) |
| `M240_DEBUG_LOG` | y | debug log over SEGGER RTT and activity counters (`build.sh --release` = n) |
| `M240_WHEEL_DEBUG`, `M240_SENSOR_DEBUG` | n | extra wheel / sensor logging |

## Make a release

Set the version in `firmware/m240/VERSION` and commit, then tag that commit `v<version>` and push the tag:

```
git tag v0.4.0 && git push origin v0.4.0
```

The Release workflow (`.github/workflows/release.yml`) builds the firmware and `treefiddy-config` and publishes a GitHub release with the files listed in [Use a release](#use-a-release). It fails if the tag does not match `VERSION`.

## More

`info.md` holds the reverse-engineering notes: pin map, sensor protocol, LED driver, power
measurements and the investigation tools in `research/`.

# License

Tree Fiddy source code is licensed under the [GPLv3](LICENSE).
