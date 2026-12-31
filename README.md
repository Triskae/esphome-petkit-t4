# Petkit T4 ESPHome Firmware

**Custom.** Fully replaces the stock firmware of the PetKit PURA MAX (T4) while introducing some extra neat features, as well as native Home Assistant integration.

It's able to work completely offline & without HA, although it's recommended to calibrate the load cell weight sensor before use (see [Weight sensor calibration](#weight-sensor-calibration)).

**Installing:** follow the [interactive install guide](https://triskae.github.io/esphome-petkit-t4/) (backup, calibration extraction, `secrets.yaml`, flashing and restore from the browser), source in [`index.html`](index.html).


## Installing from the ESPHome Device Builder

The firmware lives in [`t4.yaml`](t4.yaml) and has no secrets in it. [`petkit.yaml`](petkit.yaml) only adds your `secrets.yaml`, for local builds. Once the litter box runs ESPHome (first flash: see the [install guide](https://triskae.github.io/esphome-petkit-t4/)), the ESPHome Device Builder (the ESPHome add-on of Home Assistant) can keep it up to date. It pulls the firmware from this repository and updates it over Wi-Fi when ESPHome or the firmware gets a new version.

1. In the Device Builder, open *Secrets* (top right) and add the six lines of your `secrets.yaml`: `wifi_ssid`, `wifi_password`, `ap_ssid`, `ap_password`, `ota_password` and `api_encryption_key`.
   - **Use the same values**: the Builder needs that OTA password to update the device, and Home Assistant needs that API key to keep talking to it.
   - If those names are already taken, rename them and use the new names below.
2. A litter box flashed before with the original egormanga repository, or with an older version of this one, may show up as *Discovered* with an *Adopt* button. **Don't adopt it**: that would import the egormanga configuration. Click *Ignore*. Once installed from the Builder, it no longer shows up that way.
3. Click *New device*, then *Continue*, name it `petkit-t4`, pick *ESP32*, and close the dialog without installing.
4. On the `petkit-t4` card, click *Edit*, replace the whole content with this, and *Save*:

   ```yaml
   substitutions:
     ap_ssid: !secret ap_ssid
     ap_password: !secret ap_password
     ota_password: !secret ota_password
     api_encryption_key: !secret api_encryption_key

   packages:
     t4:
       url: https://github.com/Triskae/esphome-petkit-t4
       ref: master
       refresh: 0s
       files: [t4.yaml]

   wifi:
     ssid: !secret wifi_ssid
     password: !secret wifi_password
   ```
5. In the card menu (⋮), click *Validate*: it must end with `Configuration is valid!`.
6. Click *Install* → *Wirelessly*. The settings and the weight calibration stay on the device.

**Updates:** when the card shows *Update* (after an update of the ESPHome add-on), click it, or *Update All*. `refresh: 0s` fetches the latest version of this repository each time. To stay on a fixed version, put a commit or a tag in `ref`. If the Builder still uses an old copy of the files, click *Clean Build Files* in the card menu.

**Device name:** keep `petkit-t4`. It is how the Builder finds the litter box on the network.


## Features

Behaves like the stock firmware:
- Cleaning after every visit of at least 15 s, the stock recipe: dump, pause, smooth, pause, level ([details](#automatic-cleaning))
- Leveling and maintenance moves following the stock recipes, every drum and flap stop done by the MCU ([details](#motion))
- Full waste bin detected from a failed flap close ([details](#full-waste-bin-and-motor-errors))
- Abnormal motor stops handled as stock: drum stall back-off and retries, flap close retry ([details](#full-waste-bin-and-motor-errors))
- Local menu like stock: Menu steps through Clean, Level, Empty Litter, Maintenance, Bin Emptied and Wi-Fi, OK starts the item ([details](docs/menu.md))
- Empty Litter, the stock "dump litter" mode: tips all the litter into the waste bin, from Home Assistant or the menu ([details](docs/motion.md#empty-litter))

Extra features:
- Native Home Assistant integration: settings, manual motor controls and many internal sensors (motor positions, stop codes, weight, presence)
- Top (menu) button held: Reboot
- Bottom (ok) button, menu closed: Maintenance done / Level the litter
- Advanced status displaying, QR code with a Wi-Fi AP connection shortcut (also from the menu)
- Quieter functioning
- Beep after reaching set amount of litter in maintenance mode
- `Block Movement` switch, and additional safety checks compared to the stock fw (weight, cover, bin, pet presence)
- Optional [Improv-BLE](https://improv-wifi.com) support


## Automatic cleaning

A cleaning is planned after every visit of at least 15 s, whether the pet left waste or not, as the stock firmware does; the waste weight is not looked at.

The cleaning starts `Clean After` minutes after the visit. The delay restarts each time `Approach` clears, and the cleaning waits for the pet to leave if it is still in front or inside ([details](docs/motion.md#fixed-pending-clean-dropped-when-a-pet-is-in-front)). Details and comparison with the stock decision: [docs/cleaning.md](docs/cleaning.md).


## Motion

The drum and the waste flap are driven the way the stock firmware does it: each move carries a **destination** (`pos`) and **the MCU stops the motor itself** when it reaches the matching hall sensor. Previously ESPHome started the drum without a destination and sent a stop when it saw the sensor; the latency let the drum overshoot the narrow level window and stop between positions, which left the litter box stuck with the leveling animation.

| Destination (`pos:` of `pkt4_mcu.motor`) | Code | Used for |
|---|---|---|
| `level` | 1 | leveling, end of cleaning |
| `dump` | 2 | cleaning, way up; manual `Drum Up` |
| `smooth` | 3 | cleaning, way down; leveling from the dump side; manual `Drum Down` |
| `open` / `closed` | 4 / 5 | waste flap |

| Move | Sequence |
|---|---|
| Cleaning | `pos: dump` → 3 s pause → `pos: smooth` → 1.5 s pause → `pos: level` |
| Leveling | `pos: level`; from the dump side it goes past level to smooth first, then back to level |
| Maintenance | flap closed, then a relative move up ([details](docs/motion.md#maintenance-before--after)) |
| Empty Litter | flap open, then `pos: dump` / `pos: smooth` 4 and 3 times, 0.5 s apart, then the leveling ([details](docs/motion.md#empty-litter)) |

ESPHome only sends stops for safety (pet, cover, bin, `Block Movement`, OTA) or when a command is turned off ([details](docs/motion.md#who-stops-the-motors)). When a pet is detected in front of the entrance, the MCU's own proximity protection stops the drum by itself; ESPHome also stops it on `Pet Inside` (weight) and resumes once `Approach` has been off for 5 s ([details](docs/motion.md#stopping-the-drum-when-a-pet-is-detected)).

Motor statuses reported by the MCU are decoded and exposed as diagnostic sensors: `Drum Position` / `Tray Position`, `Drum Stop Code` / `Tray Stop Code` with their `… Stop Reason` text, and `Drum Current` (raw, disabled by default); see [docs/motion.md](docs/motion.md#motor-status-feedback-in-home-assistant). The MCU UART is read robustly (2048-byte RX buffer, every buffered frame parsed each loop, resync on the frame magic).


## Full waste bin and motor errors

The stock firmware has no fill sensor: it infers a full bin when the waste flap fails to close. This firmware does the same: the first failed close reopens and closes the flap again, the second one turns `Tray Full` on. The weight plays no part in it: a single scale weighs the litter, the drum and the bin together, so it can't tell waste from litter. `Tray Full` stays on until the flap is seen closed or the `Bin Emptied` button is pressed, and no cleaning, automatic or manual, starts meanwhile ([details](docs/cleaning.md#full-waste-bin)).

Other abnormal motor stops are handled as stock ([details](docs/motion.md#abnormal-stops)):

| Stop | Reaction |
|---|---|
| Drum stall | pause 14 s, back off and retry, up to 3 times; then `Motor Error` and one leveling attempt |
| Drum timeout | `Motor Error`, cleaning stopped |

`Motor Error` blocks cleanings until the `Clear Motor Error` button is pressed; `Motor Error Reason` tells why.


## Weight sensor calibration

1. Place the T4 on a reasonably flat surface, make sure it's standing on all four its feet, as load cells are attached to each of them.
2. Press the `Weight Calibration Zero` configuration button until the `Weight` diagnostic sensor reads positive zero exactly.
3. Put a precisely (to 0.01 kg) known weight on top of the T4.
4. Enter its exact weight in decimal kilograms to `Weight Calibration` configuration number input **and press enter**.
5. Remove the weight and check for exact positive zero again, press the button again to reach it.
6. Place the weight again and check for its weight drift, re-input the value if needed (you might need to add/remove a trailing non-significant zero in order for the value to be actually sent and saved).
7. Rinse, repeat as desired (a perfect 0.01 kg precision is known to be reachable on T4).

The factory calibration of each unit can be extracted from a stock flash dump with [`tools/extract_stock_calibration.py`](tools/extract_stock_calibration.py), or in a browser by dropping the dump on [`tools/stock-calibration.html`](tools/stock-calibration.html) (also built into the install guide); it is not used by the firmware yet ([details](docs/stock-calibration.md)).


## Documentation

- [docs/cleaning.md](docs/cleaning.md): automatic cleaning decision, full waste bin, comparison with the stock firmware.
- [docs/motion.md](docs/motion.md): drum and flap commands, destinations, abnormal stops, Empty Litter, fixes and hardware tests.
- [docs/menu.md](docs/menu.md): local menu, buttons, and the stock pages it follows.
- [docs/mcu-protocol.md](docs/mcu-protocol.md): frame format, packet types, status bits, sensor words, init sequence, heartbeat and link supervision.
- [Install guide](https://triskae.github.io/esphome-petkit-t4/) ([`index.html`](index.html), shared code in [`site/`](site)): wiring, backup, configuration, flashing, restore.
- [docs/stock-calibration.md](docs/stock-calibration.md): factory weight calibration and the tools (Python script, browser page) that extract it from a stock flash dump.
- [`tests/`](tests): unit tests of the display, the weight at rest, the refusals and the MCU protocol, run on a computer with `uv run tests/run.py` (needs [uv](https://docs.astral.sh/uv/) and a C++20 compiler).


## Roadmap

Cleaning ([docs/cleaning.md](docs/cleaning.md)):
* [x] Auto cleaning start (a.k.a. non-kitten mode)
* [x] Clean after every visit, as stock, instead of on waste weight
* [x] A pending clean waits for the pet to leave instead of being dropped
* [x] Full waste bin detected from a failed flap close, cleanings blocked until the flap closes or `Bin Emptied`
* [ ] Minimum interval between two cleanings
* [ ] Do-not-disturb hours
* [ ] Stock minimum pet weight of 1.5 kg (`Pet Threshold`, 1 kg, is used instead)

Motion ([docs/motion.md](docs/motion.md)):
* [x] Every drum and flap move carries a stock MCU destination and is stopped by the MCU (no more overshoot or stuck leveling screen)
* [x] Cleaning, leveling (via smooth from the dump side) and maintenance follow the stock recipes
* [x] Pet detection: the MCU stops the drum by itself; no spurious resume when passing level
* [x] Abnormal stops handled as stock: drum stall back-off, timeouts raise `Motor Error`, flap close retried once (validated on hardware)
* [x] `Block Movement` blocks every move on its own
* [x] A cleaning interrupted by a pet at dump carries on, and an aborted OTA no longer blocks moves until a reboot
* [x] Empty Litter (stock process 1, "dump litter"): flap open, 7 drum moves between dump and smooth, leveling tail; pauses for a pet, cover or bin; from HA and the menu (validated on hardware)
* [ ] Resume an interrupted step where it stopped (stock keeps the step context, `FUN_4011c1ac`); a cleaning interrupted by a pet restarts from the way up to dump
* [ ] Detect a failed flap opening (only a failed close is detected)
* [ ] Leveling: 0.5 s pauses, final 30-step move, and the swing via smooth even when already level
* [x] Maintenance ends by itself after `Maintenance Timeout` (15 min by default, the stock 900 s wait step)
* [ ] Maintenance: the stock exit path
* [ ] Recipe variants: flap homing before opening, relative moves and shakes (the selecting settings are not identified)
* [ ] Scram mask switched per step (static `0x704C` for now)
* [ ] Tune the timeouts and speeds

Local controls ([docs/menu.md](docs/menu.md)):
* [x] Local menu like stock: Menu steps through the items, OK starts the selected one, closes after 10 s without a press
* [x] Menu items call the same switches and buttons as Home Assistant, so every safety check applies
* [x] A refused Clean or Empty Litter shows why on the display (pet, cover, bin, full bin, motor error…)
* [x] The Maintenance item reads "End Maint." while maintenance is on, since OK ends it
* [x] `Bin Emptied` in the menu instead of the stock drum reset (which `Level` already covers)
* [x] Wi-Fi item shows the fallback AP QR code (stock starts the PetKit app pairing)
* [ ] `Empty Litter` in the menu, with a second OK to confirm (to validate on hardware)
* [ ] Child lock (stock pages 3 and 4)
* [ ] Software power off on a long Menu press, as stock (it reboots instead)
* [ ] Odor and light accessory pages (only shown by stock when an accessory is detected)

MCU link ([docs/mcu-protocol.md](docs/mcu-protocol.md)):
* [x] All packet types sent by the MCU identified; motor statuses decoded and exposed to HA
* [x] Robust UART reading (no lost frames during motion)
* [x] Report an error when the MCU stays silent for 15 s, as stock does (`MCU Link Lost`)
* [x] Weekly MCU reboot (stock, packet `0xA`), only when idle; `Reboot MCU` button
* [x] Complete the heartbeat handshake as stock: init frames 20 ms apart, one sequence counter per frame type (`MCU Handshake`)
* [ ] Identify stock settings `0x12`, `0x23` and `3`, and the remaining stop codes
* [ ] Parametrized MCU init

Weight ([docs/stock-calibration.md](docs/stock-calibration.md)):
* [x] Weight as additional safety check
* [x] Dumping the stock calibration data from factory binaries (per-chip)
* [x] Browser page that extracts the stock calibration from a dump, no Python needed
* [x] Interactive install guide: backup, calibration extraction, `secrets.yaml`, flashing and restore over Web Serial
* [ ] Use the extracted values for the weight (stock two-range conversion; validate with known masses before replacing the current calibration)
* [ ] Automated calibration
* [ ] Residual weight sits around -15 to -22 g after cleanings
* [x] Weight reference rebasing like stock: no button to press after emptying the bin ([details](docs/cleaning.md#weight-at-rest))
* [ ] Detect the waste bin removal (not reported on T4-MAIN-V2.3; not needed for the weight, which follows by itself)

Pets:
* [ ] Pet weight saving
* [ ] Multiple pets support


## Thanks to:

- @egormanga for the [original firmware](https://github.com/egormanga/esphome-petkit-t4) this fork builds on.
- @earlynerd for the pioneering and _enormous_ help in the reverse engineering ([repo](https://github.com/earlynerd/petkit-pura-max-serial-bus)), and for the main board photos shown in the [install guide](https://triskae.github.io/esphome-petkit-t4/), [used with permission](https://github.com/earlynerd/petkit-pura-max-serial-bus/issues/3).
- @dwyschka for the idea and the upstart (earlynerd/petkit-pura-max-serial-bus#1).


## Disclaimer

This is an independent, unofficial community project. It is not affiliated with, endorsed by, sponsored by or supported by PETKIT or any of its subsidiaries or partners.

PETKIT, PURA MAX, T4 and the related names, logos and product designs are trademarks or registered trademarks of their respective owners. They are used here only to identify the hardware this firmware is meant for (nominative use). No affiliation is implied.

This repository contains no PETKIT code, firmware, binaries, keys or other proprietary material. The behaviour of the original firmware was studied on a device owned by the authors, for the sole purpose of interoperability: running the device with open-source software and controlling it locally. The documentation describes that behaviour in the authors' own words; the addresses and identifiers it cites only point to where that behaviour was observed. The calibration tools read values from the user's own backup, in the browser or on their computer, and never ship any. The code comes from [egormanga's firmware](https://github.com/egormanga/esphome-petkit-t4) and its contributors, and from the changes made in this fork.

Use at your own risk. Opening the device, flashing a custom firmware or modifying the hardware will most likely void your warranty, and may damage the device or harm the animals using it: this firmware drives motors in a device your pet goes into. Always keep a backup of the original firmware, never leave a pet near the litter box while testing, and keep the safety checks enabled. The software is provided "as is", without warranty of any kind, and the authors accept no liability for any damage or loss arising from its use.

If you are a rights holder and believe something here infringes your rights, please open an issue and it will be looked at promptly.
