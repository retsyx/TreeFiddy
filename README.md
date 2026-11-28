# Tree Fiddy

Replacement Bluetooth LE firmware for the **Logitech M240 Silent** mouse:

> **Erasing the mouse destroys the Logitech firmware for good.** The chip is read-protected, so the
> original firmware cannot be backed up or restored.

## What you need

- A Logitech M240 Silent, opened and set up for programming as described in [harness/README.md](harness/README.md).
- A Raspberry Pi with a 40-pin header (tested: Pi 5, Debian trixie), reachable over SSH, passwordless sudo.
- An SN74AXC4T774 level shifter (dual supply, per-bit direction).
- A Mac or Linux PC with the **nRF Connect SDK v3.4.1** and its toolchain
  (`nrfutil sdk-manager install v3.4.1`; the scripts locate it through `nrfutil`). Another version: set `NCS_VERSION`.

All scripts talk to the Pi as `pi@raspberrypi.local`; for another user or host set `export M240_PI=user@host`.

## 1. Wire the debug port

| Raspberry Pi (BCM / header pin) | SN74AXC4T774 | Mouse |
|---|---|---|
| GPIO23 / 16 | A side of the SWCLK channel | SWCLK pad (via B side) |
| GPIO24 / 18 | A side of the SWDIO channel | SWDIO pad (via B side) |
| GPIO22 / 15 | DIR of the SWCLK channel | |
| GPIO25 / 22 | DIR of the SWDIO channel | |
| 3V3 / 17 | VCCA | |
| | VCCB | VCC_MCU pad (~2.0 V) |
| GND / 20 | GND and OE | GND pad |

The SWCLK/SWDIO test pads are grouped with the VCC_MCU pad. OE must be tied to GND. Details: `info.md` §7.

## 2. Prepare the Pi

```
scripts/setup-pi.sh
```

Copies the SWD helpers to `~/m240` on the Pi, installs OpenOCD if needed and checks the link
(`SWD DPIDR 0x2ba01477`). A new mouse reports `LOCKED` — expected until step 3.

## 3. Erase the mouse

```
scripts/erase.sh          # asks you to type ERASE;  -y skips the prompt
```

Mass-erases the nRF52820 and unlocks its debug port. Flash right away: a blank chip locks itself again
at its next power-on (step 5 then unlocks it automatically).

## 4. Build

```
scripts/build.sh          # --release: no debug logging (smaller, ~20 µA less idle current)
                          # -- -DCONFIG_...=...: one-off setting overrides
```

## 5. Flash

```
scripts/flash.sh          # --detach: release the debugger afterwards;  optional: file.hex
```

While the debugger holds the SWD port the chip draws ~1.8 mA instead of ~60 µA: use `--detach`
(or `scripts/detach.sh`) before relying on the battery, or remove the wires.

## 6. Pair

With no pairing stored the mouse is discoverable as **Tree Fiddy** — pair it in the computer's
Bluetooth settings. To move to another computer, hold the bottom button for 3 s: the old pairing is
forgotten and the mouse becomes discoverable.

LED: fast blink = pairing mode, slow blink = reconnecting, 2 s on = connected, 5 quick flashes =
low battery. The mouse sleeps after 15 min without use; a click, movement or the wheel wakes it.

## Helper scripts

| Script | Purpose |
|---|---|
| `scripts/log.sh [lines]` | follow the debug log (debug builds) |
| `scripts/detach.sh` | release the debugger without unplugging it |
| `tools/fw.sh` | build + flash in one step (same options as `build.sh`) |

## Configuration: `firmware/m240/mouse.conf`

Edit, then rebuild and flash. Defaults shown.

| Option (`CONFIG_…`) | Default | Meaning |
|---|---|---|
| `M240_SENSOR_ROTATION` | 180 | sensor mounting rotation (0/90/180/270); 180 is correct for the M240 |
| `M240_SENSOR_INVERT_X`, `_Y` | n | flip one cursor axis |
| `M240_SENSITIVITY_PERCENT` | 100 | cursor speed in % of the sensor's ~750 CPI (133 ≈ 1000 CPI) |
| `M240_WHEEL` | y | n = ignore the wheel completely |
| `M240_WHEEL_INVERT` | n | reverse scrolling |
| `M240_WHEEL_MULTIPLIER` | 1 | scroll steps sent per notch |
| `M240_SWAP_BUTTONS` | n | swap left/right (left-handed) |
| `M240_DEBOUNCE_MS` | 8 | button debounce time |
| `M240_PAIR_HOLD_MS` | 3000 | pairing-button hold time to enter pairing mode |
| `M240_DEEP_SLEEP` | y | enter deep sleep when idle |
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
| `M240_LED_LOWBAT_FLASHES`, `_ON_MS`, `_OFF_MS` | 5, 100, 150 | low-battery flashes at connect |
| `M240_BATTERY_PERIOD_S` | 600 | battery measurement interval |
| `M240_LOW_BATTERY_PCT` | 10 | low-battery threshold |
| `BT_DEVICE_NAME` | "Tree Fiddy" | Bluetooth name |
| `BT_DIS_MANUF_NAME_STR`, `BT_DIS_MODEL_NUMBER_STR` | "Tree Fiddy", "M240" | Device Information strings |
| `BT_DIS_PNP_VID_SRC`, `_VID`, `_PID`, `_VER` | 2, 0x1915, 0x0240, 0x0100 | PnP ID reported to the host |
| `BT_PERIPHERAL_PREF_MIN_INT`, `_MAX_INT` | 6, 12 | preferred connection interval (×1.25 ms) |
| `BT_PERIPHERAL_PREF_LATENCY`, `_TIMEOUT` | 30, 400 | preferred latency (events) and timeout (×10 ms) |
| `M240_DEBUG_LOG` | y | debug log over SEGGER RTT (`build.sh --release` = n) |
| `M240_WHEEL_DEBUG`, `M240_SENSOR_DEBUG` | n | extra wheel / sensor logging |
| `M240_LED_AB_TEST` | n | LED brightness comparison mode (`tools/ledab.py`) |

## More

`info.md` holds the reverse-engineering notes: pin map, sensor protocol, LED driver, power
measurements and the investigation tools in `tools/`.
