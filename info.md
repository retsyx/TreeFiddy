# Logitech M240 Silent — chip / debug-port information

What we have been able to determine about the mouse's microcontroller and its
debug interface. Each fact is tagged by source:

- **[SWD]** — read over the Serial Wire Debug port, directly from the silicon.
- **[BLE]** — reported by the running (original Logitech) firmware over Bluetooth (GATT).
- **[DS]** — nRF52820 datasheet / product spec (general part fact, *not* measured on this unit).
- **[given]** — stated by the operator.
- **[probe]** — measured on this board by driving/reading GPIOs over SWD or with the probe firmware (§12).
- **[inferred]** — deduced from the above.

---

## 0. Quick reference — board pin map (nRF52820 QFN40, port P0)

Measured by probing (§9). "Active-low" buttons short the pin to GND when pressed and need
the nRF internal pull-up (no external pull-up fitted).

| GPIO | Function | Status | Notes |
|---|---|---|---|
| P0.00 | **Middle button** (wheel click) | confirmed [probe] | active-low, internal pull-up needed (XL1 pin — no 32 kHz crystal fitted) |
| P0.01 | **Pairing / connect button** (bottom) | confirmed [probe] | active-low, internal pull-up needed (XL2 pin) |
| P0.02 | **Sensor SDIO** | confirmed [probe] | bidirectional data, 3-wire SPI (§10) |
| P0.03 | **Sensor SCLK** | confirmed [probe] | idle high |
| P0.04 | **AA battery voltage sense** (AIN2) | confirmed [probe] | cell voltage through a series resistor (no divider): COMP sweep read ~1.54 V with both the 1.8 V and VDD references; firmware reports it via the Battery Service |
| P0.05 | ? | unknown | floating (no measurable external pull) |
| P0.06 | ? | unknown | floating |
| P0.07 | **LED drive** (pulse input of the LED driver IC) | confirmed [probe+firmware] | must carry a continuous pulse train while P0.18 is high (static level → single ~60 ms flash). Also an open-drain-ish output of the driver IC: after an enable edge it pulls the line low for ~59 ms (sinks 0.15–2 mA) — the source of the earlier "sometimes driven" readings. Firmware: 25 kHz / 50 % from TIMER1+PPI+GPIOTE |
| P0.08 | **Scroll wheel encoder A** | confirmed [probe] | mechanical quadrature, common to GND; no external pull-up (§9.3) |
| P0.14 | ? | unknown | floating |
| P0.15 | ? | unknown | floating |
| P0.16 | **Left button** | confirmed [probe] | active-low, internal pull-up needed |
| P0.17 | **Sensor MOTION** (active-low) | confirmed [firmware] | push-pull output of the sensor; asserted while motion data is pending, released after MOTION/DELTA registers are read. The firmware reads the sensor only on this signal and motion works end to end; also a System OFF wake source |
| P0.18 | **LED enable** (active high) | confirmed [probe+firmware] | external pull-down ~10–30 kΩ keeps the LED driver off by default (with the 13 k pull-up the pin sits in the input hysteresis band and "remembers" the last driven level). LED on = P0.18 high + pulses on P0.07 |
| P0.20 | **Sensor NCS** (chip select) | confirmed [probe] | active-low |
| P0.28 | ? | unknown | floating |
| P0.29 | **Scroll wheel encoder B** | confirmed [probe] | no external pull-up (§9.3) |
| P0.30 | **Right button** | confirmed [probe] | active-low, internal pull-up needed |

Other board facts: VDD = **2.0 V** from one AA cell via a boost converter [given]; **32 MHz crystal
fitted** (HFXO starts in ~10 ms) [probe]; **no 32.768 kHz crystal** (LFXO never starts → use the
internal LFRC with calibration) [probe]; **DC/DC inductor fitted** (REG1 DC/DC runs under BLE load
without brownout) [probe]; white status LED behind a small 5–6 pin driver IC marked `BA9C` / `1FI` [given],
controlled by P0.18 (enable) + a pulse train on P0.07 (§11). Sensor axes are rotated 180° and the wheel's B line (P0.29) leads
when scrolling up (both verified on a host; see §13).

---

## 1. Identity

| Item | Value | Source |
|---|---|---|
| MCU | Nordic **nRF52820** (ARM Cortex-M4 @ 64 MHz) | [given] + corroborated [SWD]/[BLE] |
| Product | Logitech **M240 Silent** wireless mouse | [given] |
| BLE address | per-device, not recorded (assigned by the Logitech firmware) | [BLE] |
| BLE name | `LOGI M240` | [BLE] |
| USB-IF Vendor ID | `0x046D` (Logitech) | [BLE] PnP ID |
| Product ID | `0xB03A` | [BLE] PnP ID |
| Product version | `0x0009` | [BLE] PnP ID |
| Firmware revision | `RBM25.00_0009` (RBM = Nordic/Logitech "Radio BLE Mouse" line) | [BLE] DIS |
| Software revision | `00590A0126` | [BLE] DIS |
| HID spec | 1.11 | [BLE] |

The MCU family is confirmed three ways: the operator identified it as an
nRF52820; the SW-DP IDCODE is the ARM Cortex-M4 debug port used by the nRF52
series; and the device's custom CTRL-AP carries Nordic's JEDEC designer code
with the exact reset value Nordic documents for the nRF52820.

---

## 2. Live debug-port readout (SWD)

Read with OpenOCD 0.12 over a bit-banged SWD link (Raspberry Pi 5 GPIO through
an SN74AXC4T774 level shifter) at ~180 kHz. All values stable across repeated
reads.

| Register | Value | Decode |
|---|---|---|
| **DP DPIDR** | `0x2BA01477` | ARM SW-DP, **DPv1**, PARTNO 0xBA, rev 2 — standard Cortex-M4 SW-DP |
| **DP CTRL/STAT** | `0xF0000041` | CSYSPWRUPACK/REQ=1, CDBGPWRUPACK/REQ=1 (debug + system power domains **up**); READOK=1; ORUNDETECT=1; **no sticky errors** |
| **AHB-AP (AP0) IDR** | `0x23000000` | **Not a valid MEM-AP IDR** → the core/memory access port is disabled (normal unlocked value would be `0x24770011`) |
| **CTRL-AP (AP1) IDR** | `0x02880000` | Nordic custom control AP, CLASS=0x8 (MEM-AP), designer = Nordic Semiconductor — matches nRF52820 datasheet reset value exactly |
| **CTRL-AP APPROTECTSTATUS** (0x0C) | `0x00000000` | bit0 = 0 → **access-port protection ENABLED** |
| **CTRL-AP ERASEALLSTATUS** (0x08) | `0x00000000` | idle (no erase in progress) |
| **CTRL-AP RESET** (0x00) | `0x00000000` | soft-reset not asserted |

### DPIDR `0x2BA01477` bitfields
- [31:28] Revision = `0x2`
- [27:20] PARTNO = `0xBA`
- [16] MIN = 0 (full DP)
- [15:12] DP architecture version = `0x1` → **DPv1** (no TARGETID/DLPIDR)
- [11:1] DESIGNER = `0x23B` → **ARM Ltd** (JEP106)
- [0] RAO = 1

### CTRL-AP IDR `0x02880000` bitfields
- [31:28] Revision = 0
- [27:24] JEP106 continuation = `0x2`, [23:17] identity = `0x44` → **Nordic Semiconductor**
- [16:13] CLASS = `0x8` → MEM-AP class
- [7:4] Variant = 0, [3:0] Type = 0

---

## 3. Access state — WIPED and UNLOCKED

The chip **shipped with APPROTECT (access-port readback protection) enabled**:
the DP answered but the AHB-AP was blocked (`Could not find MEM-AP`), so flash,
RAM, FICR, UICR and the core were all sealed and Logitech's firmware could not
be read out.

**With explicit operator consent, `CTRL-AP ERASEALL` was performed**, which
unlocked the chip (verified by cold reconnect):

- APPROTECTSTATUS = `0x1` (protection disabled)
- AHB-AP(0) IDR = `0x24770011` (valid MEM-AP; was `0x23000000` while locked)
- Core examines: `Cortex-M4 r0p1 processor detected / Examination succeed`
- Flash @ 0x00000000 reads `0xFFFFFFFF` (erased); UICR erased
- Full memory read/write + halt/run/single-step available

**This erased all flash + UICR — Logitech's firmware is gone permanently and
cannot be restored** (no obtainable, flashable image exists). The board now runs
Tree Fiddy (§13).

**ERASEALL procedure (important gotcha):** trigger `CTRL-AP.ERASEALL`
(offset `0x04` = 1) **WITHOUT** holding the core in reset, then poll
`ERASEALLSTATUS` (`0x08`) until it returns to 0 (~175 ms). Holding
`CTRL-AP.RESET` (`0x00`) asserted during the erase gates the flash-erase clock
and the operation never completes (ERASEALLSTATUS stays `1` indefinitely and
APPROTECT never clears).

**Persistence caveat:** this is newer nRF52820 silicon (variant `AAD0`), where
APPROTECT re-enables after a pin/power/brownout reset unless `UICR.APPROTECT`
is programmed to HwDisabled and the firmware sets `APPROTECT.DISABLE` (below).

### REQUIRED to keep SWD open across resets: program UICR.APPROTECT = HwDisabled

On this silicon APPROTECT re-arms on every reset unless **both** of these are done:

1. **UICR.APPROTECT** (`0x10001208`) programmed so its low byte = **`0x5A`
   (HwDisabled)** → write the word **`0xFFFFFF5A`** (flash only clears bits, so
   this is writable over the erased `0xFFFFFFFF`). UICR is flash, so it must be
   written through the NVMC flash controller — a plain `mww` will not stick. Use
   a flash-driver write, e.g. `nrfjprog --memwr 0x10001208 --val 0xFFFFFF5A`, or
   in OpenOCD with an `nrf5` flash bank configured: `flash fillw 0x10001208
   0xFFFFFF5A 1`. A pin/power reset after writing latches it.
2. **Runtime `APPROTECT.DISABLE`** — the firmware must write `0x5A` to the
   APPROTECT peripheral's DISABLE register early in startup. The nRF5 SDK / MDK
   `system_nrf52.c` does this automatically (the "ENABLE_APPROTECT / handle
   APPROTECT" workaround), so a normally-built image handles it; bare-metal code
   must add the write itself.

- Without them a power cut **re-locks** the chip (seen while it was blank): OpenOCD
  then reports a bogus "Cortex-M4 r0p0, 0 breakpoints" and memory reads fail.
  ERASEALL unlocks it again.
- `UICR.APPROTECT` is programmed to **`0xFFFFFF5A`** (via OpenOCD
  `flash fillw 0x10001208 0xFFFFFF5A 1` on the `nrf52.uicr` bank), and every image
  we flash writes `APPROTECT.DISABLE` (`0x40000558`) ← `UICR.APPROTECT` and `0x5A`
  as its first instructions.
- Verified: after a full power-off/power-on (RESETREAS = 0, i.e. power-on reset)
  the debug port stays **unlocked** and the core is readable.
- The helper `m240_flash` (tools/m240_procs.tcl) does all of this automatically:
  unlocks with ERASEALL only if needed, writes + verifies the image, ensures the
  UICR word, resets.
- Note: ERASEALL also clears UICR, so after any future ERASEALL the UICR word must
  be re-programmed (`m240_flash` does it).

---

## 4. nRF52820 reference facts (datasheet — not measured here)

These are general part specifications; the on-chip FICR values (§5) confirm them.

| Item | Value | Source |
|---|---|---|
| Core | ARM Cortex-M4 (no FPU), up to 64 MHz | [DS] |
| Flash | 256 KB | [DS] |
| RAM | 32 KB | [DS] |
| Radio | 2.4 GHz, Bluetooth LE / 802.15.4 | [DS] |
| SWDIO pin | QFN40 pin 19 (WLCSP G1); dedicated debug, internal **pull-up** ~13 kΩ | [DS] |
| SWDCLK pin | QFN40 pin 20 (WLCSP G2); dedicated debug, internal **pull-down** ~13 kΩ | [DS] |
| nRESET | configurable on P0.18 (QFN40 pin 16) — separate from the SWD pins | [DS] |
| SWDCLK frequency | **min 0.125 MHz, max 8 MHz** | [DS] |
| Debug power-up | debugger must assert CxxxPWRUPREQ in the SWJ-DP before AP access (done automatically by OpenOCD) | [DS] |

Our measured static levels — SWDIO idle = 1 (pull-up), SWDCLK idle = 0
(pull-down) — match the datasheet's internal pulls exactly, confirming we are
landed on the genuine dedicated SWD pins.

---

## 5. Values read directly from the chip (after unlock)

Read over the AHB-AP after the unlock (§3):

| Register | Address | Value | Meaning |
|---|---|---|---|
| FICR INFO.PART | `0x10000100` | `0x00052820` | **nRF52820** (confirmed from silicon) |
| FICR INFO.VARIANT | `0x10000104` | `0x41414430` | ASCII "AAD0" |
| FICR INFO.PACKAGE | `0x10000108` | `0x00002007` | package code 0x2007 |
| FICR INFO.RAM | `0x1000010C` | `0x00000020` | **32 KB** RAM |
| FICR INFO.FLASH | `0x10000110` | `0x00000100` | **256 KB** flash |
| FICR DEVICEID[0..1] | `0x10000060` | per-device, not recorded | unique 64-bit device ID |
| FICR CODEPAGESIZE | `0x10000010` | `0x00001000` | flash page = **4 KB** |
| FICR CODESIZE | `0x10000014` | `0x00000040` | **64 pages** (64 × 4 KB = 256 KB) |
| FICR DEVICEADDRTYPE | `0x100000A0` | `0xFFFFFFFF` | bit0=1 → **random** address |
| FICR DEVICEADDR[0..1] | `0x100000A4` | per-device, not recorded | factory BLE address (random-static) |
| SCB CPUID | `0xE000ED00` | `0x410FC241` | ARM **Cortex-M4 r0p1**, ARMv7-M |
| SCB CPACR (FPU) | `0xE000ED88` | `0x00000000` | CP10/CP11 denied → **no FPU** (per datasheet) |
| UICR.BOOTLOADERADDR | `0x10001014` | `0xFFFFFFFF` | no bootloader registered |
| UICR.APPROTECT | `0x10001208` | `0xFFFFFF5A` | HwDisabled, programmed by `m240_flash` (§3) |

### Verified working

- **RAM read/write confirmed** across the whole bank: wrote/read `0x20000000`
  (deadbeef) and the top word `0x20007FFC` (a5a5a5a5); `0x20008000` reads 0 →
  exactly **32 KB** mapped, functional.
- **Full debug control** available: memory read/write, halt/run/single-step,
  6 hardware breakpoints, 4 watchpoints (reported by OpenOCD).
- Note: on the blank chip, `halt` warns "target in unknown state" (CPU lockups
  on the erased vector table) — harmless; AHB-AP memory access works regardless.

### Memory map (nRF52820)

| Region | Range | Notes |
|---|---|---|
| Code flash | `0x00000000`–`0x00040000` | 256 KB, 4 KB pages; partitions in §14 |
| SRAM | `0x20000000`–`0x20008000` | 32 KB; verified writable |
| FICR | `0x10000000`+ | read-only factory info |
| UICR | `0x10001000`+ | user config (flash-like, NVMC to write) |
| APB peripherals | `0x40000000`+ | — |
| Core (PPB) | `0xE0000000`+ | SCB/NVIC/FPB/DWT; CPUID at `0xE000ED00` |

### BLE address note

The factory FICR address is **not** the address the mouse advertised on-air
with the Logitech firmware. Logitech's firmware assigned that
address itself; it lived in the now-erased firmware, so it is gone. The chip's
intrinsic factory random-static address is the FICR value above; Tree Fiddy does not
use it on air (§13).

Additional silicon facts measured after the unlock:

| Item | Value | Meaning |
|---|---|---|
| FICR `0x10000130` / `0x10000134` | `0x10` / `0x3` | errata-detection IDs: nRF52820 rev 3 → errata 230 does **not** apply, so the GPIO set is P0.00–P0.08, P0.14–P0.18, P0.20, P0.28–P0.30 (18 pins) |
| OpenOCD nrf5 driver | "nRF52820-QDAA (build code: D0)" | QFN40 package |
| DWT_CTRL `0xE0001000` | `0x4F000001` | NOCYCCNT=1 → **no DWT cycle counter** on this part; use TIMERn/RTC for timing |
| CLOCK LFXO test | LFCLKSTARTED never fires (3 s) with XL1/XL2 released | **no 32.768 kHz crystal** |
| CLOCK HFXO test | HFCLKSTARTED after ~10 ms, HFCLKSTAT=`0x10001` | 32 MHz crystal present |
| POWER.DCDCEN | `0` at reset; **DC/DC inductor is fitted** | setting DCDCEN=1 over SWD while connected over BLE ran 15 s with no reset/brownout; the firmware boots in DC/DC mode (`&reg1` in the board DTS) |
| POWER.USBREGSTATUS | `0` | no VBUS (USB not used) |

Not dumped (deliberately): FICR encryption/identity roots (ER `0x10000080`,
IR `0x10000090`) — per-device crypto secrets, not relevant to this work.

---

## 6. BLE-side facts (original Logitech firmware)

Enumerated over BlueZ while bonded to the host.

- Services: GAP `0x1800`, GATT `0x1801`, Device Info `0x180A`, Battery `0x180F`,
  **HID-over-GATT `0x1812`**, Logitech "BLE Pro" vendor `0xFD72`, Logitech
  **HID++** `0x00010000-0000-1000-8000-011f2000046d` (char `00010001` = the HID++ pipe).
- Firmware update path over BLE: proprietary **HID++ DFU** only, images are
  **Logitech-signed** — no custom-firmware route over BLE.

---

## 7. Hardware: Pi ↔ level shifter ↔ MCU wiring

The Pi runs its GPIO at 3.3 V; the mouse MCU runs at its own `VCC_MCU` rail.
A **Texas Instruments SN74AXC4T774** sits between them — a 4-bit dual-supply
voltage translator with **per-bit direction control**, which is what makes it
suitable for SWD's half-duplex, bidirectional `SWDIO` line (TSSOP-16 package).

### Signal / GPIO map

| Signal | Pi BCM GPIO | Pi header pin | Shifter A-side (3.3 V) | Direction pin | Shifter B-side (VCC_MCU) | nRF52820 pin | Mouse pad |
|---|---|---|---|---|---|---|---|
| **SWDCLK** | GPIO23 | pin 16 | A (ch. used for SWCLK) | DIR ← GPIO22 (pin 15) | B → mouse SWCLK | pin 20 `SWDCLK` [DS] | SWCLK test pad |
| **SWDIO** | GPIO24 | pin 18 | A (ch. used for SWDIO) | DIR ← GPIO25 (pin 22) | B → mouse SWDIO | pin 19 `SWDIO` [DS] | SWDIO test pad |
| 3V3 (VCCA ref) | 3V3 | pin 17 | **VCCA** | — | — | — | — |
| VCC_MCU (VCCB ref) | — | — | — | — | **VCCB** | VDD rail | VCC_MCU pad |
| GND | GND | pin 20 | GND | — | GND | VSS | GND pad |

The nRF52820 `SWDIO`/`SWDCLK` are dedicated debug pins (QFN40 pin 19 / pin 20)
with no alternate function; on the mouse they are brought out as test pads
grouped next to the `VCC_MCU` pad. The exact mouse-PCB pad numbering is not
documented here — identify them by the group that includes `VCC_MCU`.

### Direction control (per-bit DIR)

Measured, and matches the TI datasheet (with OE low): **DIR high → A→B (Pi→mouse,
drive); DIR low → B→A (mouse→Pi, read).**

- **SWCLK** is always host-driven, so hold its direction pin **GPIO22 high** for
  the whole session: `sudo pinctrl set 22 op dh`.
- **SWDIO** reverses on every SWD turnaround, so its direction pin **GPIO25** is
  toggled by the debugger — in OpenOCD it is the `swdio_dir … -active-high` line.

### Output enable (OE) — read this if both lines go dead

`OE` is **active-LOW**: tie it to **GND to enable** translation. If `OE` is high
or floating, **both ports go high-impedance and every channel dies at once.** TI
also recommends a pull-up to VCCA so the part defaults to Hi-Z during power
up/down — meaning it must be *actively* held low to operate.

> **If SWD goes silent on both lines together, check OE and VCCB first — not the
> individual signal joints.** Symptom seen here: both SWCLK and SWDIO read high-Z
> (the Pi's own internal pulls win on both lines); reseating the shared OE / VCCB /
> ground path fixed it.

### Supply / reference rails

- **VCCA = 3.3 V** (Pi side). The control pins (`DIRx`, `OE`) are referenced to VCCA.
- **VCCB = the mouse's `VCC_MCU` rail**. The `Bx` pins are referenced to VCCB, so
  using the MCU's own rail guarantees the translated levels match the nRF52820 I/O.
- A **common ground** across Pi, shifter, and mouse battery is mandatory.

### Timing — minimum clock required by the chip

- **nRF52820 `SWDCLK`: minimum 0.125 MHz (125 kHz), maximum 8 MHz** [DS].
  Clocking **below 125 kHz is out of spec** and fails (seen at 8–50 kHz).
- The SN74AXC4T774 is rated far above this (hundreds of MHz), so **the shifter is
  never the speed bottleneck.**
- The Pi 5 bit-bang (OpenOCD `linuxgpiod`, which **ignores `adapter speed`**)
  reaches only **~180–230 kHz** — just above the floor. A hardware CMSIS-DAP probe
  (e.g. an RP2040 running "debugprobe") removes the constraint entirely (MHz-range,
  clean edges) and is the recommended upgrade.

TI datasheet: <https://www.ti.com/lit/gpn/SN74AXC4T774> (SCES898).

---

## 8. How to reconnect (self-contained recipe)

Wiring: Pi 5, 40-pin header = `gpiochip0` (RP1). Pi on the shifter's
A port (3.3 V), mouse on B port (VCCB = the mouse's VCC_MCU rail).

- GPIO23 (pin 16) = SWCLK, GPIO24 (pin 18) = SWDIO, GND pin 20.
- GPIO22 (pin 15) = SWCLK direction, GPIO25 (pin 22) = SWDIO direction.
- DIR polarity (measured): **high = Pi→mouse, low = mouse→Pi**.
- SWCLK is always host-driven, so hold GPIO22 high: `sudo pinctrl set 22 op dh`.

OpenOCD config (`/tmp/swd.cfg` on the Pi):

```
adapter driver linuxgpiod
adapter gpio swclk 23 -chip 0
adapter gpio swdio 24 -chip 0
adapter gpio swdio_dir 25 -chip 0 -active-high
transport select swd
adapter speed 1000        ; ignored — linuxgpiod has no configurable speed
gdb port disabled
tcl port disabled
telnet port disabled
swd newdap chip cpu -enable
dap create chip.dap -chain-position chip.cpu
target create chip.cpu cortex_m -dap chip.dap
```

Read registers, e.g.:

```
sudo pinctrl set 22 op dh
sudo openocd -f /tmp/swd.cfg \
  -c "init" \
  -c {echo "[format 0x%08x [chip.dap apreg 1 0x0c]]"} \
  -c "exit"
```

Note: `linuxgpiod` ignores `adapter speed`; it bit-bangs at the raw syscall rate
(this Pi 5 reaches ~180–230 kHz, above the 125 kHz floor). For a faster/cleaner
link, a hardware CMSIS-DAP probe (e.g. an RP2040 running "debugprobe") is the
recommended upgrade.

---

## 9. GPIO probing (how the pin map in §0 was found)

All done over SWD with no firmware help except a "keepalive" image (the AHB-AP can
read/write the GPIO peripheral at `0x50000000` directly; `P0.IN` = `0x50000510`,
`PIN_CNF[n]` = `0x50000700 + 4n`). Polling `P0.IN` through OpenOCD's TCL port runs at
**~2,150 reads/s** on the Pi bit-bang link — fast enough to watch buttons and the wheel live.

1. **Pull test** — every pin configured as input with pull-up, then pull-down, then no pull,
   plus a "precharge then float" drift test:
   - P0.07 / P0.17: same level under both pulls → actively driven by another device.
   - P0.18: low under pull-up but follows when driven → resistive pull-down / transistor base.
   - P0.08 / P0.29: float high immediately → first taken for external pull-ups; they are the wheel
     encoder, which has none (item 3).
   - P0.04: floats high in ~0.5 s → weak external pull-up (battery sense?).
   - everything else: follows the internal pull (floating or high-impedance load).
2. **Interactive mapping** — a logger (`research/gpiolog.py`) recorded every `P0.IN` change with
   timestamps while the operator pressed each control 3× in marked time windows
   (`research/mark.sh`, `research/analyze.py`):

   | Action | Pin(s) that toggled | Notes |
   |---|---|---|
   | Left ×3 | P0.16 ×6 | clean, no bounce seen at 2 kHz sampling |
   | Right ×3 | P0.30 ×6 | |
   | Middle (wheel click) ×3 | P0.00 ×6 | |
   | Pairing button ×3 | P0.01 ×6 | |
   | Wheel up 5 / down 5 | P0.08 ×98, P0.29 ×94 | mechanical encoder with ms-scale contact bounce |
   | Move mouse / tickle sensor | P0.17 ×3 | slow level changes only (motion indicator), no data activity |

3. **Scroll wheel encoding** — the encoder has detents at **both** `11` and `00` (verified by
   notch-by-notch logging: the wheel rests seconds at either state), so **one notch = 2 quadrature
   transitions** (`11→10→00` or `00→01→11`, etc.). **Scrolling up (away from the user), P0.29 (B)
   changes first; scrolling down, P0.08 (A) changes first** — verified against a real host (the
   first guess from the operator logs was the opposite). A bounces for up to ~35 ms, B only briefly;
   a quadrature transition table cancels the bounce. The common goes to GND and there are **no
   external pull-ups** (with internal pulls off, nothing raises the lines), so at a `00` detent the
   13 kΩ internal pull-ups would draw ~300 µA continuously: the firmware duty-cycles them (see §13).

## 10. Optical sensor

Found by brute force with the probe firmware (§12): every ordered (NCS, SCLK, SDIO) triple
of the floating pins was tried with a PixArt-style register read; exactly one combination
answered consistently:

| Signal | GPIO |
|---|---|
| NCS (active-low chip select) | **P0.20** |
| SCLK | **P0.03** |
| SDIO (bidirectional data) | **P0.02** |
| MOTION (active-low) | P0.17 |

**Protocol** (PixArt 3-wire, verified working at ~500 kHz bit-bang): SCLK idles high; host
changes SDIO while SCLK is low, device samples on the rising edge; MSB first. Byte 1 =
address with bit 7 = 0 for read / 1 for write. For reads, the host releases SDIO after the
address and waits (used 10 µs), then clocks 8 data bits in (device updates SDIO after each
falling edge). NCS low around each transaction.

**Identity:** Product ID (reg `0x00`) = **`0x4B`**, Revision ID (reg `0x01`) = **`0x02`**. The part
is unmarked/unidentified (no public teardown names it); the **register layout matches
PixArt's PMW3610 family**:

| Reg | Name (PMW3610-style) | Observed |
|---|---|---|
| 0x00 | Product_ID | 0x4B |
| 0x01 | Revision_ID | 0x02 |
| 0x02 | Motion (bit 7 = motion since last read) | 0x80 when moved |
| 0x03 | Delta_X_L | low 8 bits of X |
| 0x04 | Delta_Y_L | low 8 bits of Y |
| 0x05 | Delta_XY_H | X[11:8] in high nibble, Y[11:8] in low nibble (12-bit signed deltas) |
| 0x06 | SQUAL | 15–56 on paper, ~3–6 when lifted |
| 0x07/0x08 | Shutter hi/lo | 60–270 on paper; 1600 (max) when lifted |
| 0x09/0x0A/0x0B | Pix_Max / Pix_Avg / Pix_Min | e.g. 0xB0 / 0xA2 / 0x9E |

Power-on register dump (reads of 0x00–0x7F, no side effects observed):

```
00: 4b 02 00 00 00 00 05 06 40 b0 a2 9e 80 80 00 00
10: 00 00 00 02 0a 14 04 19 5e 05 0a 40 d4 ff d5 08
20: 1a 22 6a 07 00 00 1f 88 1f 88 1f 1f 01 88 c7 64
30: 00 08 00 00 00 f8 ff 07 00 00 00 00 00 12 20 00
40: 00 00 c7 c8 05 0f 00 03 00 00 22 04 4a 00 03 16
50: 61 64 40 26 04 68 28 54 8f 01 88 23 26 10 21 14
60: 3f 00 70 0d 40 80 01 20 6a 00 2d 05 00 09 47 00
70: 00 aa 80 80 00 00 00 00 00 00 00 18 02 00 00 28
```

**Motion verified:** reading 0x02→0x05 in a loop while the mouse was slid ~10 cm horizontally
accumulated **X ≈ −2950, Y ≈ −50** → the sensor X axis is the mouse's horizontal axis;
roughly **750 counts/inch** at the power-on default (rough, hand-measured distance).
The sensor is mounted rotated 180° (§0).
The sensor is powered whenever the mouse is on (no MCU-controlled power switch found).

**Bench caveat:** the debug rig holds the mouse slightly off the desk; it only tracks while
pressed flat (SQUAL jumps from ~4 to 15–56, shutter from 1600 to <300).

## 11. White status LED

The bright white LED sits behind a small 5–6 pin driver IC (marked `BA9C`, possibly `1FI`;
not in public marking databases). A white LED needs more than the 2.0 V rail, so the IC is
presumably a small boost/charge-pump driver. **Control, found by experiment:**

- **P0.18 = enable** (active high; external pull-down keeps the driver off).
- **P0.07 = drive input**: while P0.18 is high, P0.07 must keep toggling. A continuous pulse
  train from 100 Hz to 50 kHz keeps the LED lit with no visible flicker; a static level gives
  only a single ~60 ms flash. Brightness depends on the waveform — measured by eye with an A/B
  mode that was temporarily built into the firmware (A lit 3 s, 1 s gap, B lit 3 s, 6 s gap; order swapped to cancel
  dark-adaptation bias):

  | First | Second | Brighter |
  |---|---|---|
  | 1 kHz 50 % | 1 kHz 90 % | first (50 %) |
  | 1 kHz 90 % | 1 kHz 50 % | second (50 %) — not a position effect |
  | 1 kHz 10 % | 1 kHz 50 % | second (50 %) |
  | 1 kHz 50 % | 10 kHz 50 % | second (10 kHz) |
  | 10 kHz 50 % | 50 kHz 50 % | about the same |

  → brightest at **50 % duty**, rising with frequency up to ~10 kHz and flat from 10 to 50 kHz —
  behaviour typical of a charge pump clocked by P0.07. Firmware default: **25 kHz, 50 %**
  (on the plateau, above the audible range). Lower frequencies give a dimmer, lower-power light.
- P0.07 is also driven *by* the IC: if P0.07 was low and is then released to a pull-up, a rising
  edge on P0.18 makes the IC pull P0.07 low for ~59 ms (clean logic-level low, no switching
  activity at 1 µs resolution, sink between ~0.15 and ~2 mA). That one-shot is what produced
  the isolated "very short blink" and the dim, decaying flashes during the hunt.

How it was found (for the record): every single-pin static/toggle test and all two-pin static
partitions of the floating pins failed. An 8-pin partition test that included P0.07 and P0.04
gave a "very short blink every ~7 s"; probing showed the P0.18 → P0.07 one-shot; holding P0.18
high while pulsing P0.07 (probe firmware square-wave generator) finally gave steady light.
Ruled out along the way: GPIO control of the main boost voltage (VDD stays 2.014 V whatever
pin is driven, measured via the COMP battery/VDD ratio), an I²C device on P0.18/P0.07 (no ACK),
a hardware power-on indicator (LED stays dark at power-up).

Firmware implementation: `src/led.c` — P0.18 GPIO + Zephyr software PWM (`&sw_pwm`, TIMER1 +
PPI + GPIOTE, so the CPU is idle while lit) on P0.07, default 25 kHz / 50 %. Patterns:
pairing = fast blink, reconnecting = slow blink, connected = 2 s solid, low battery = 5 quick
flashes at connect; silent after a deep-sleep wake. All timings in `mouse.conf`.

## 12. Tooling (this repo)

**Pi side** (`tools/`, copied to `~/m240` on the Pi by `scripts/setup-pi.sh`):

| File | Purpose |
|---|---|
| `m240.cfg` | OpenOCD config: linuxgpiod bit-bang + stock `target/nordic/nrf52.cfg` (gives the `nrf5` flash + UICR banks) |
| `m240_procs.tcl` | `m240_unlock` (ERASEALL only if locked, never holding reset), `m240_uicr_approtect_off`, `m240_flash <hex>` |
| `ocd_common.sh` | sourced by the scripts below: stop the RTT logger and OpenOCD, take the SWD lines |
| `flash.sh <hex>` | stop server → unlock/flash/verify/UICR/reset → restart server (~10–20 s for small images) |
| `erase.sh`, `swd_check.sh` | mass-erase + unlock; check the link (DPIDR, lock state, chip ID) |
| `ocd_server.sh` | persistent OpenOCD (TCL 6666, telnet 4444, GDB 3333, localhost only), log in `/tmp/openocd.log` |
| `ocd.py` | minimal OpenOCD TCL-RPC client (`rd`, `rdn`, `wr`, `wrn`, `cmd`) |
| `pins.py` | drive / release / read GPIOs directly over SWD |
| `swd_release.sh`, `swd_attach.sh` | detach the debugger completely for power measurements / reconnect it |
| `stats.py` | read the firmware's activity counters (`m240_stats`, debug builds) over SWD and print per-interval rates |
| `rtt_start.py`, `rttlog.py` | attach OpenOCD's RTT reader to the firmware, stream it into `~/m240/rtt.log` |
| `evread.py` | read the Linux input events of the paired mouse on the Pi (`/dev/input/eventN`) |

**Mac side:** step scripts in `scripts/` (`setup-pi.sh`, `erase.sh`, `build.sh`, `flash.sh`, `log.sh`,
`detach.sh`, `build-tools.sh`, `config.sh`, `update.sh` — see `README.md`); `tools/ncs-env.sh` finds the
NCS toolchain; `tools/fw.sh` = build + flash.

**Research** (`research/`): the investigation behind §0–§11. The scripts import `ocd.py` (and
`probe_host.py`), so copy them to `~/m240` on the Pi to run one again.

| File | Purpose |
|---|---|
| `probe_pins.py`, `probe2.py`, `probe_lfxo.py` | first survey of the bare chip: GPIO classification by pull-up/pull-down response (+ FICR/UICR), floating-pin leakage drift, crystal presence (LFXO/HFXO), regulator status |
| `gpiolog.py`, `mark.sh`, `analyze.py` | GPIO change logger + operator time-window markers + correlation |
| `probe_host.py` | host side of the probe-firmware mailbox, incl. waveform-engine builder |
| `scan.py`, `scan3.py`, `rd.py` | 2-wire / 3-wire PixArt pin brute force; register reads at several bit timings |
| `sdump.py`, `motionlog.py`, `squal.py` | sensor register dump, motion accumulator, surface-quality logger |
| `ledcycle.py`, `blink.py`, `keeper.py`, `ledgroup.py`, `ledpairs.py`, `ledlast.py` | LED hunting, pin characterisation |
| `comp_sweep.py`, `wheelpwr.py`, `motpin.py` | COMP voltage sweep on AIN0–3, wheel pull-up source test, MOTION-pin correlation |
| `vddtest.py`, `p18p07.py`, `p18pulse.py`, `p18reset.py`, `p18blink.py`, `p07arm.py`, `p07sink.py`, `p07load.py`, `p07scope.py`, `i2cscan.py`, `ledpwm.py`, `ledpwm2.py`, `ledphases.py`, `ledarm.py`, `ledtry*.py` | LED-driver investigation: VDD-vs-pin test, P0.18→P0.07 one-shot timing/arming/sink strength/load, P0.18 blink loop, 1 µs scope via the probe waveform engine, I²C scan, PWM sweeps and side-by-side brightness phases |

Bare-metal images (`research/`):

- `keepalive/` — 284-byte bare-metal image: disables APPROTECT, then `WFE` forever.
- `probe/` — bare-metal probe agent. Mailbox at `0x20004000` (`magic`=`0xB0B0CAFE`, `cmd`,
  `status`, `seq`, `arg[12]`, `result[48]`), scratch buffer at `0x20005000` (12 KB). Commands:
  1 ping, 2 PixArt read (sclk, sdio, ncs, addr, count, half-period, turnaround),
  3 PixArt write, 4 2-wire pair scan, 5 fast `P0.IN` sampler, 6 SCLK resync, 7 delay,
  8 square wave (mask, high ticks, ms, low-mask, low ticks, restore cnf),
  9 waveform engine (steps of {outset, outclr, dirset, dirclr, delay} with `P0.IN` captured
  after each step), 10 3-wire triple scan. Timebase = TIMER1 @ 16 MHz.

Build (bare metal): `. tools/ncs-env.sh` (puts the SDK's GCC on `PATH`), then
`arm-zephyr-eabi-gcc -mcpu=cortex-m4 -mthumb <opt> -nostdlib -nostartfiles -ffreestanding -T link.ld ...`
with `<opt>` = `-Os` for `keepalive/`, `-O2` for `probe/`.
SDK for the real firmware: nRF Connect SDK **v3.4.1**, located through `nrfutil sdk-manager` (`tools/ncs-env.sh`).

## 13. Tree Fiddy firmware (`firmware/m240`)

A fresh BLE mouse firmware for this board, built on nRF Connect SDK **v3.4.1** (Zephyr 4.4 +
SoftDevice Controller). Custom board definition: `firmware/m240/boards/logitech/m240`
(nRF52820 QDAA, pin map from §0, LFRC clock, DC/DC on, `sense-edge-mask` so every input
interrupt uses the low-power GPIO SENSE/PORT mechanism instead of GPIOTE channels).

**Behaviour**

- BLE HID mouse (HOGP): 3 buttons, 16-bit X/Y, 8-bit wheel in one input report; boot-mouse
  protocol supported; Battery Service (from the COMP measurement of P0.04) and Device Information.
- Advertises as **"Tree Fiddy"** from a random static address of its own: Bluetooth identity 1
  (`CONFIG_BT_ID_MAX=2`), created on first boot and kept in the settings with the bond. The
  address stays the same while a bond lasts; pairing mode replaces it (`bt_id_reset`), so hosts
  paired before no longer recognise the mouse. No privacy (0.3.0 used resolvable private
  addresses): hosts need no IRK. The factory address (identity 0, FICR DEVICEADDR, §5) is not
  used; bonds that firmware before 0.4.0 left on it are dropped at boot (they would take the only
  key slot), so those hosts must re-pair. LE Secure Connections, Just Works, bond stored in flash
  (NVS, last 8 KB).
- One host. No bond → pairing mode automatically. **Hold the bottom button 3 s** (or a button set
  to `pair`, §15) → forget the host and become discoverable (180 s); on a sleeping mouse the press
  that wakes it counts (the hold is timed from boot, less the second MCUboot waits for the bottom
  button, §14). Outside pairing mode, new pairing attempts are rejected.
- Reconnect: fast (20–30 ms) then slow (100–150 ms) advertising for 60 s; links that never encrypt
  are dropped. Observed: wake-from-sleep → reconnected in **75 ms**, encrypted at 240 ms (BlueZ).
- Deep sleep (System OFF) after 15 min idle while connected or when advertising times out; any
  button (except one set to `none`), sensor motion, or the wheel (from a `11` detent) wakes it.
  The wake click itself is not sent.
- Reports are paced by the radio (≤2 notifications queued; motion accumulates in between).
- Wheel power: after 300 ms idle, contacts resting closed get pull-*downs* (no current) and are
  sampled with a 3 µs pull-up pulse — every 10 ms for the first 3 s, then every 40 ms (measured:
  ~100 polls/s for 3 s, then 25/s); open contacts keep pull-up + SENSE (no polling at all).
  The `wheel` setting (§15, default `CONFIG_M240_WHEEL`) disables the wheel entirely, also at
  runtime: both pins go back to their reset state (verified `PIN_CNF = 0x2`), zero current in any
  position, no interrupts or polling.
- Hardware watchdog (20 s, fed from the system work queue); reset on fatal error.
  Gotcha: the nRF52 watchdog survives a soft reset, so flashing a non-feeding image (e.g. the
  probe firmware) over a running mouse image causes one watchdog reset ~20 s later.
- Status LED (§11): pairing fast blink, reconnect slow blink, 2 s solid when connected, low-battery
  flashes; dark when waking from deep sleep (configurable).

**Settings — one file: `firmware/m240/mouse.conf`** (merged over `prj.conf`): sensor rotation
(180 for this board) and per-axis flips, sensitivity %, wheel enable / direction / steps per notch,
button functions, debounce, pairing hold time, sleep/advertising timeouts, wheel power-saving
timings, battery period / low threshold, BLE name / DIS / PnP IDs, preferred connection
parameters, LED waveform and blink timings, debug switches. Option definitions and help text
are in `firmware/m240/Kconfig`. The axis flips, sensitivity, wheel options and button functions
are only the defaults of runtime settings (§15).

**Build / flash / debug** (from the repo root on the Mac):

```
tools/fw.sh                         # pristine build, flash over the Pi, attach RTT log
tools/fw.sh --release               # release set (§14): MCUboot + updater + firmware, no logging/RTT
tools/fw.sh -- -DCONFIG_M240_IDLE_SLEEP_S=20   # one-off option override
scripts/log.sh                      # live log (SEGGER RTT via OpenOCD)
```

`fw.sh` always builds pristine: with NCS 3.4.1, re-running CMake on an existing build dir fails
("malformed string literal in assignment to MBEDTLS_CONFIG_FILE") because nrf_security leaves
unquoted `CONFIG_*_CONFIG_FILE` strings in the CMake cache. Flashing gotchas, all handled by
`tools/m240_procs.tcl`: (1) a running Zephyr image leaves the MPU on with SRAM execute-never,
which makes OpenOCD's RAM-resident nrf5 flash loader time out → `m240_flash` masks IRQs and
disables the MPU first; (2) a sleeping mouse (System OFF) is seen by the debugger in an emulated
System OFF where memory reads may still work but the CPU cannot run the flash loader (algorithm
timeout) → `m240_wake` always does a CTRL-AP soft reset before the APPROTECT check (this also keeps a
sleeping chip from being mistaken for a locked one and mass-erased). OpenOCD stops draining RTT after a halt/resume; re-run
`rtt_start.py` (fw.sh does) if the log goes quiet.

**Idle behaviour (measured with the SWD-readable `m240_stats` counters, `tools/stats.py`):**
between inputs the MCU sits in System ON idle (WFE, low-power sub-mode) with the BLE link up.
Untouched — lifted in the rig (90 s) and resting flat on the desk under a cloth (60 s) — there were
**zero** MOTION interrupts, sensor reads, wheel polls, button interrupts or reports: the sensor
manages its run/rest modes on its own and only pulls MOTION when it sees real motion (placing the
cloth produced 159 genuine reports in two bursts, no empty reads). Remaining wake sources while
idle: BLE connection events (macOS: 7.5 ms × (44+1) ≈ every 0.34 s), watchdog feed (5 s), LFRC
calibration, log thread, battery check (10 min) — plus wheel polling **only** while the wheel rests
on a `00` detent (100 Hz for 3 s after it stops, then 25 Hz). Any MOTION/button/wheel event
restarts the 15-min deep-sleep timer.

**Measured current (PPK2 sourcing 1.5 V at the battery contacts, idle + connected to macOS, sensor
covered):** release build ~58 µA mean once the sensor has been still for ~10 min, ~75 µA before
that (sensor's intermediate rest mode — likely its default Rest2→Rest3 downshift time; the battery
check also runs at 10 min, so not yet proven); debug build ~20 µA more (logging thread + RTT). BLE
events every 337 ms carry ~30 % of the charge. **Deep sleep (System OFF): ~24 µA**, almost all of it
the sensor's rest frames (480 ms rhythm); entered on schedule 15 min after the last input. LED lit: ~3 mA. **With the SWD debugger attached it reads ~1.86 mA** — the nRF52 stays in
debug-interface mode while OpenOCD holds the DAP power-up requests (RTT polling adds more). Before
measuring, run `~/m240/swd_release.sh` on the Pi (clears CDBGPWRUPREQ/CSYSPWRUPREQ, stops OpenOCD,
parks the level shifter mouse-side high-Z); no power cycle needed. `swd_attach.sh` (or `fw.sh`)
reconnects.

**Resource use:** debug build (standalone, no LTO) 191,436 B flash, 31,120 B RAM (95 %); release
build (no logging, LTO) 150,128 B of the 155,592 B MCUboot slot (5,464 B free), 27,664 B RAM (84 %).
Without LTO the release image is ~160 KB and would not fit the slot.

**Verified on hardware:** buttons, wheel (every notch, both directions), motion, axis directions
and scroll direction (operator, macOS), pairing via the button, bond persistence across reflash,
battery level (1560 mV → 100 %), sleep entry, wake on click + reconnect, DC/DC operation,
status LED (reconnect blink + connected glow after power-on, seen by the operator). Hosts
seen: BlueZ 5.82 (15 ms / latency 30) and macOS (7.5 ms / latency 44 / 2 s timeout). Address
scheme (0.4.0, BlueZ): the update from 0.3.0 dropped the old bond and came up in pairing mode under
a new static address; that address survived deep sleep and 18 reboots through the updater; a
pairing-button hold switched to a new address, and the old host never reconnected.

**Not yet done / open:** wake-on-motion not explicitly tested (same SENSE
mechanism as the buttons); default
sensitivity is the sensor's power-on resolution (~750 CPI; `CONFIG_M240_SENSITIVITY_PERCENT=133`
≈ the original 1000 DPI).

## 14. Bluetooth firmware updates (MCUboot + updater)

Release builds (`scripts/build.sh --release`, sysbuild) are three images. No signing: MCUboot only
checks each image's SHA-256.

| Partition | Address | Size | Content |
|---|---|---|---|
| `boot_partition` | `0x00000` | 12 KB | MCUboot (~10 KB), firmware-loader mode — `firmware/m240/sysbuild/mcuboot/` |
| `slot0_partition` | `0x03000` | 152 KB | mouse firmware (150 KB, needs LTO) |
| `slot1_partition` | `0x29000` | 84 KB | updater (~80 KB) — `firmware/updater/` |
| `storage_partition` | `0x3E000` | 8 KB | bonds (NVS), also used by debug builds |

Debug builds stay standalone (`firmware/m240/standalone.overlay`: one code partition `0x0–0x3E000`):
with logging they are ~175 KB even with LTO, too big for slot0. Flashing one replaces MCUboot and the
updater; flashing a release build restores them. Bonds survive both (same storage partition).

**MCUboot** runs at every reset and starts the updater instead of slot0 when (a) the mouse firmware
set the retained boot-mode byte (GPREGRET1, `zephyr,boot-mode`), (b) the bottom button (P0.01) is held
≥1 s at power-on — MCUboot honours the pin only when RESETREAS is 0, i.e. battery insertion, not a wake
from System OFF (it still waits up to ~1 s on every boot while the button is down), or (c) slot0 has no valid image. It hash-checks each image once and records that in
the slot trailer (`MCUBOOT_VALIDATE_PRIMARY_SLOT_ONCE`, set by `sysbuild/mcuboot_hooks` because Kconfig
offers it only for single-slot mode): checking the 148 KB image takes ~340 ms on this chip (no flash
cache), reset-to-firmware is ~4 ms. Before jumping, the hook write-protects MCUboot and the updater
with the ACL (verified: regions `0x0+0x3000` and `0x29000+0x15000`, perm 2), unless `DHCSR.C_DEBUGEN` is
set; `m240_wake` (tools/m240_procs.tcl) sets it so both regions stay reflashable over SWD.

**Mouse firmware** (`src/update.c`, release builds only): GATT service
`aacb0001-7758-4ab2-a227-5f29afbf6455`, encryption required — info `aacb0002` (read
`[1, major, minor, patch, updater ID LE16]`, version from `firmware/m240/VERSION`) and control
`aacb0003` (write `0x01`: disconnect, set the boot mode, reboot). Updater ID = low 16 bits of
FICR.DEVICEID[0].

**Updater:** Zephyr's open-source controller (with the SoftDevice Controller it is ~98 KB and does not
fit); advertises "Tree Fiddy Update XXXX" from the FICR address with the low byte inverted, no pairing;
MCUmgr SMP image upload straight into slot0 (progressive, partial erase; slot0's trailer is scrambled
before the first write, so MCUboot rejects an interrupted upload) and reset; LED double blink while
waiting, steady while connected; System OFF after 5 min without a connection; keeps feeding (or starts)
the 20 s watchdog, which survives the soft reset from the mouse firmware.

**Host tool** (`treefiddy-config` in `host/`, Go + `tinygo.org/x/bluetooth`; `-update`, `-recover`,
`-info`, and the settings options of §15): finds the paired mouse per OS (BlueZ lists
connected devices with their services; CoreBluetooth `retrieveConnectedPeripheralsWithServices`;
Windows `BTHLEDEVICE\{service}_…_<address>` device nodes), reads the info, sends the control command,
then finds the updater by name and uploads with a minimal SMP/CBOR client. A lost connection is retried
— MCUmgr resumes an upload of the same image (same SHA-256). Linux/Windows binaries cross-compile
without cgo; the macOS one needs cgo (built on a Mac, universal).

**Gotchas found here:**

- The open-source controller does Tx/Rx switching in software on TIMER1 (no hardware tIFS with
  `BT_CTLR_RADIO_ENABLE_FAST`). The LED's `sw_pwm` also defaults to TIMER1; sharing it broke
  advertising and connections in the updater, so its `app.overlay` moves the LED to TIMER2.
- The controller's "advanced" options take values only with `BT_CTLR_ADVANCED_FEATURES=y`. Both the
  late-prepare assert and a development assert (`BT_CTLR_ASSERT_DEBUG`) fired in the updater; both off.
- An MCUboot config directory (`sysbuild/mcuboot/`) replaces MCUboot's own `app.overlay`: it has to set
  `zephyr,code-partition = &boot_partition`, or MCUboot links into slot0.
- With the SWD debugger attached, the updater's Bluetooth link is unreliable (uploads drop): detach
  (`scripts/detach.sh`) before testing updates.

**Measured** (Pi 5, BlueZ 5.82): 148 KB upload ~21 s, whole update ~26 s; 8 of 8 consecutive updates
succeeded (one with an automatic reconnect). Interrupted upload → reset → MCUboot starts the updater →
`-recover` completes. macOS: recovery upload in 24 s. **Not tested:** Windows; macOS with a paired mouse;
the bottom-button entry; the updater LED by eye.

## 15. Runtime settings over Bluetooth (`src/config.c`)

Release and debug builds. Settings `invert_x`, `invert_y`, `sensitivity`, `left_button`,
`right_button`, `middle_button`, `wheel`, `wheel_invert`, `wheel_multiplier`, with the mouse.conf
options as defaults. A change is saved at once (system work queue) with Zephyr settings in the bond
storage as `m240/<name>` (int16) and loaded before the input modules start; "defaults" deletes the
saved values. The input code reads the values per event, so changes apply immediately.

The bottom button cannot be remapped and always pairs: settings survive firmware updates, so a mouse
without a pairing button whose host forgot it could only be recovered over SWD. A button set to
`none` gets no interrupt, so it neither reports nor wakes the mouse.

GATT service `aacb0010-7758-4ab2-a227-5f29afbf6455`, characteristic `aacb0011`, encryption required:

- read: `[1, count]`, then per setting type (0 on/off, 1 number, 2 button function), value, default,
  min, max (int16 LE each), name and description (each length-prefixed). The host tool
  (`treefiddy-config -list`, `-get`, `-set`) lists and checks settings from this table, so a new
  setting of these types needs no host change; it names button functions itself (`enum btn_fn`:
  0 left, 1 right, 2 middle, 3 pair, 4 none) and shows unknown types as numbers. Keep the table
  under 512 bytes (459 with the button settings).
- write: `[index, value LE16]` sets one setting (ATT error 0x13 outside its range, 0x0D for a wrong
  length); `[0xFF]` restores the defaults.

**Handles:** the service is registered after the HID service with fixed handles from `0x0080`. So the
update from 0.1.0 only appended it, and it sits at the same handles in debug and release builds (they
differ by the update service, which moves HID). When it was numbered right after HID (`0x2c` debug,
`0x31` release), switching debug → release left BlueZ 5.82 with a GATT cache missing the HID and update
services: the cached copy of this service lay inside HID's new range. BlueZ kept that cache (it had
stored the new database hash) and stopped reconnecting the mouse as HID. Recovery: stop bluetoothd,
delete `/var/lib/bluetooth/<adapter>/cache/<mouse address>`, start it, connect. Rule: new services go
after the existing ones, at the same handles in every build.

**Password** (0.5.0; `treefiddy-config -set-password`, `-remove-password`): second characteristic
`aacb0012` of the same service, appended at `0x83`/`0x84`. Threat: other users and programs on the
paired computer, which all share its one link to the mouse; so there is no unlocked state, and every
write that changes the mouse carries an 8-byte key: settings writes (`[index, value, key]`,
`[0xFF, key]`), the update control (`[0x01, key]`) and the password commands. Reads stay open.

- read: `[1, flags (bit 0 = password set), seconds until keys are accepted again, salt (8)]`; salt =
  FICR.DEVICEID.
- write: `[0x01, current key (zeros without a password), new key]` sets or changes, `[0x02, key]`
  removes, `[0x03, key]` checks. ATT errors 0x80 key missing (what tools before 0.5.0 get), 0x81
  wrong key, 0x82 waiting.
- key = PBKDF2-HMAC-SHA256(password, "Tree Fiddy" + salt, 600000 iterations), first 8 bytes, made by
  the host tool; the mouse keeps only the key (`m240/password`; "defaults" keeps it). Each wrong key
  blocks all keys for 1 s, doubling up to 64 s (RAM, so a restart clears it).
- Every write fits the default ATT MTU (20 bytes), hence the short key: guessing it online is
  hopeless at that rate, and reading it from flash needs SWD, which owns the mouse anyway.
- Pairing a new host (bonded `pairing_complete`, so only in pairing mode, which needs the pairing
  button) removes the password: the way out of a forgotten one.
- Not covered: update mode (`-recover`, physical access) takes any image, and older firmware ignores
  the password.

Tested on macOS (2026-12-03, mouse 1 bonded to the Mac): set, change, remove, wrong key and
back-off, tools before 0.5.0 refused, update refused / done with the password, password kept
across the update and "defaults". Not tested: Linux, Windows.
