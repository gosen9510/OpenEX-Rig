# OpenEX | RIG  - Waveshare ESP32-S3 4.3B Board

Touch controller for the **IK ToneX One with OpenRig firmware**. The board runs **two systems** from one boot screen:

- **OpenEX** (Controller mode) — edits the pedal over USB using editor SysEx: presets, blocks, EQ, tuner, MIDI map and more.
- **ToneX Rig** (Songs mode) — song-based stage controller: songs, setlists, footswitch actions, tap tempo, edited from a web page.

The board also talks to a Bluetooth MIDI controller (an M-VAVE Chocolate, for example) using its own map.

```
M-VAVE Chocolate (BLE-MIDI) → board (own map, NVS) → SysEx over USB → ToneX
```

The board **does not forward raw MIDI**: it translates each message into an action and sends it as SysEx. The pedal's `0x36` table is for a controller plugged into it, not for Bluetooth.

| What | Details |
|---|---|
| Hardware | Waveshare ESP32-S3-Touch-LCD-4.3B (800×480 touchscreen, 16 MB flash, 8 MB PSRAM), Polar Max variant (`sdkconfig.pirate43B`) |
| Pedal | ToneX One with OpenRig firmware 1.3.83, which exposes editor SysEx and MIDI over USB |
| Base | Fork of [`buzzyc/TonexOneController-OpenRig`](https://github.com/buzzyc/TonexOneController-OpenRig), which builds on [`Builty/TonexOneController`](https://github.com/Builty/TonexOneController). Also borrows code from [`tonex-rig`](https://github.com/highway11/tonex-rig) (rig component, preset codec, store, example library). |
| Status | [docs/00-status.md](docs/00-status.md) |

## Two systems

The board starts on a mode-choice screen and runs one of two systems. Each has its own code path and starts its own dependencies so they do not collide. The choice is remembered in NVS and boots with a 5-second countdown.

| System | What it does | When you use it |
|---|---|---|
| **OpenEX** (Controller mode) | Edits the ToneX One pedal over USB: presets, rename/save/copy/swap, blocks, EQ with faders and curve, 4-Tap timeline, Dynamic EQ, cuts, NAM calibration, tuner, looper, tempo, undo/redo, A/B, studio presets, meters, telemetry, pedal and board MIDI maps, Bluetooth scan/connect. | When you want to shape the pedal's sound. |
| **ToneX Rig** (Songs mode) | Song-based stage controller: songs with up to 6 parts, setlists, footswitch actions (part change, effect on/off, tap tempo), tuner, Jam mode, master EQ, edited from a web page on phone or desktop. Never writes the pedal's presets or firmware. | When you play live and need songs, setlists and instant changes. |

The **web UI** (songs, sounds, setlists, footswitch mapping) is available only in Tonex Rig mode, served from the board's own WiFi hotspot. It includes a fairly complete sound editor for editing effects, amps, cabs and the chain.

## Screenshots

| Mode selector (boot) | OpenEX — Stage |
|---|---|
| ![Mode selector](docs/images/screen-mode-selector.png) | ![Stage](docs/images/screen-openex-stage.png) |
| **OpenEX — Signal blocks** | **OpenEX — Block editor** |
| ![Blocks](docs/images/screen-openex-blocks.png) | ![Block editor](docs/images/screen-openex-editor.png) |
| **OpenEX — Parametric EQ** | **OpenEX — 4-Tap timeline** |
| ![EQ](docs/images/screen-openex-eq.png) | ![4-Tap timeline](docs/images/screen-openex-4tap.png) |
| **OpenEX — Bluetooth controller map** | **Tonex Rig — Songs** |
| ![Controller map](docs/images/screen-openex-midi-map.png) | ![Songs](docs/images/screen-rig-songs.png) |
| **Tonex Rig — Volume and master EQ** | **Tonex Rig — WiFi and web page** |
| ![Master EQ](docs/images/screen-rig-master-eq.png) | ![WiFi and web page](docs/images/screen-rig-wifi-on.png) |

All [43 captures](docs/images/) come from the PC simulator, with made-up pedal and library data: `python tools\ui_sim.py --out docs\images`.

## What it does today

| Area | Status |
|---|---|
| Editor session over USB (`HELLO` role 1, `PING`) | Done |
| Presets: view, rename, save, copy, clear and swap two slots; unsaved in red | Done |
| Blocks: type (family → model), 4 parameters, on/off, order, lanes and split | Done |
| Extended settings per block: EQ with faders, draggable nodes and real curve; 4-Tap with timeline; Dynamic EQ; cuts; NAM calibration; tone | Done |
| Tuner, 3-loop looper and tempo (BPM manual, tap, division per block) | Done |
| Undo / redo (6 snapshots), A/B compare and draft that survives reboot | Done |
| Studio presets per block (105 from the app) and own favorites in NVS | Done |
| Meters (peak per block, compressor, loops, limiter, Dynamic EQ) and spectrum of the edited block | Done |
| Pedal telemetry (CPU, temperature, chip UID) and reboot/panic diagnostics | Done |
| Pedal MIDI map (`0x36`/`0x76`), with quick setups | Done |
| Board's own map (the 26 actions from the pedal's table and A/B), learn by touching a control, tap / hold and "by value" | Done |
| Bluetooth: scan, connect, disconnect and forget | Done |
| Features activate based on the firmware the pedal announces | Done |
| Upload NAM/IR, export and import presets, flash backup, firmware install | Pending: storage missing on board |
| LEDs and preset name on Bluetooth controller | Pending |
| 150 presets and v1.6 channel | Pending: needs pedal firmware 1.4.x |

## Test status

- `tools\check.ps1` green (last verified): board firmware build, three host tests—protocol, session, press—and compatibility check against OpenRig tag v1.5.20, pedal firmware 1.3.83.
- **Tested on the board (v0.8.0):** pedal connection over USB, M-VAVE Chocolate connection over Bluetooth, and MIDI learn.
- **Rig (Songs) mode needs more testing.** Other features are not all verified on the board. Pending items are in [docs/00-status.md](docs/00-status.md).

## Structure

| Folder | Content | Git |
|---|---|---|
| `docs/` | Architecture, protocol, function matrix, inventory of pending work, limits, roadmap and decisions | this repository |
| `tools/` | Maintenance scripts: build, tests, catalog and compatibility check | this repository |
| `firmware/` | Board controller code: fork snapshot adapted for OpenRig path | this repository |

The board firmware code is **in** this repository under `firmware/`. The `.gitignore` excludes third-party clones (`references/`, `rig/`) and downloaded binaries (`builds/`); they are not versionaged.

## Build and flash

Requirements: [ESP-IDF v6.0.2](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32s3/get-started/index.html), Python 3 and Git. On Windows, a short build folder is recommended, because long paths break the command line.

```powershell
# incremental build (≈35 s). Binary goes to C:\t\p43\TonexController.bin
tools\build-fork-fast.bat

# build + three host tests + compatibility, one command
tools\check.ps1

# host tests alone (no hardware needed)
tools\check.ps1 -NoBuild
```

Full build, first time:

```powershell
cd firmware\source
idf.py -B C:\t\p43 -DSDKCONFIG=C:\t\p43\sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.pirate43B" set-target esp32s3 build
```

Flash **app only** (normal; bootloader and partition table are already on the board), from `C:\t\p43`:

```powershell
python -m esptool --chip esp32s3 --port COM3 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-size 16MB --flash-freq 80m 0x10000 TonexController.bin
```

Flash **everything** (first time, or if partition table changes), from `C:\t\p43`:

```powershell
python -m esptool --chip esp32s3 --port COM3 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-size 16MB --flash-freq 80m 0x0 bootloader\bootloader.bin 0x8000 partition_table\partition-table.bin 0xd000 ota_data_initial.bin 0x10000 TonexController.bin
```

`pirate43B` is the config that enables the OpenRig path. Details are in [docs/01-architecture.md](docs/01-architecture.md).

## Development

`tools\\sync-references.ps1` downloads read-only clones of OpenRig and Tonex-Rig into `references/` and `rig/` for protocol comparison and development. These clones are excluded by `.gitignore` and are not part of this repository.

## Credits

This project would not exist without the work of others:

| Who | What | License |
|---|---|---|
| [askit.fun](https://askit.fun) — [`askitcommv-bit/openrig-tonex-one`](https://github.com/askitcommv-bit/openrig-tonex-one) | **OpenRig**: pedal firmware and app. Source of the SysEx protocol, effects catalog, studio presets and MIDI model (Bluetooth maps live in the app) | MIT |
| [Builty](https://github.com/Builty/TonexOneController) (Greg Smith) | **TonexOneController** original: base of the controller, Bluetooth and MIDI | Apache-2.0 |
| [buzzyc](https://github.com/buzzyc/TonexOneController-OpenRig) | Fork with the OpenRig path, from which `firmware/` starts | Apache-2.0 |
| [highway11](https://github.com/highway11/tonex-rig) | `tonex-rig`, another reference implementation; read-only | MIT |
| Espressif | ESP-IDF v6.0.2, Bluedroid and components | Apache-2.0 |
| LVGL | The graphical interface, with Montserrat font | MIT (font: SIL OFL 1.1) |

What is inherited from whom, and full license notices, are in [NOTICE](NOTICE) and [docs/legal/](docs/legal/LICENSE_COMPLIANCE.md).

## Legal

- **License.** The board's own work (documents, tools and additions to firmware) is published under the [Apache License 2.0](LICENSE). Code inherited from Builty and buzzyc stays Apache-2.0. Data taken from OpenRig (effects catalog and studio presets) stays MIT, with its notice in each file.
- **Trademarks.** TONEX is a registered trademark of IK Multimedia Production Srl. Waveshare, M-VAVE and other names mentioned belong to their owners; here they are only named to describe what this works with.
- **No affiliation.** This is a third-party project: not affiliated with or endorsed by IK Multimedia, Waveshare, OpenRig, Builty, buzzyc or M-VAVE.
- **Pedal untouched.** This project does not modify or redistribute the pedal firmware. The board only talks to it over USB. Installing OpenRig on the pedal, or backing up its flash, is each person's responsibility and risk.
- **No warranty.** Everything is provided "as is", without warranty of any kind. The author is not responsible for damage to the board or pedal, or loss of presets.
- **Notice.** This is a license and attribution statement, not legal advice.

## Safety

- Power the board only with 9 V. Its USB-C port supplies current (VBUS) to the pedal: do not connect a second USB source to the ToneX One.
- Keep the original Builty image to roll back; the procedure is in `OpenRigPOC.md` inside the fork.
- What the controller changes counts as a change made to the pedal. If autosave is on, it writes to the pedal's flash.
- The pedal has one USB port: with the controller connected you cannot use the app at the same time.

## Documentation

Start with 00; for code, start with the map and `AGENTS.md`.

1. [Status: what's done and what's missing](docs/00-status.md)
2. [Code map: what file touches what](docs/00-code-map.md)
3. [Protocol cheatsheet](docs/09-protocol-cheatsheet.md)
4. [MIDI in the app, and how the board replicates it](docs/08-midi-model.md)
5. [Board architecture](docs/01-architecture.md)
6. [OpenRig protocol, in detail](docs/02-openrig-protocol.md)
7. [Build and flash](docs/BUILD.md)
8. [Flashing](docs/FLASHING.md)
9. [Hardware](docs/HARDWARE.md)
10. [Compatibility with pedal firmware](docs/11-compatibility.md)
11. [Attribution](docs/legal/UPSTREAM_ATTRIBUTION.md)
12. [Third-party licenses](docs/legal/THIRD_PARTY_LICENSES.md)
13. [License compliance](docs/legal/LICENSE_COMPLIANCE.md)

For any AI or person starting: [AGENTS.md](AGENTS.md) (and `.cursorrules`, which point to the same thing).

## Repository base

- Changes and versions: [CHANGELOG.md](CHANGELOG.md)
- Legal: [docs/legal/UPSTREAM_ATTRIBUTION.md](docs/legal/UPSTREAM_ATTRIBUTION.md), [docs/legal/THIRD_PARTY_LICENSES.md](docs/legal/THIRD_PARTY_LICENSES.md), [docs/legal/LICENSE_COMPLIANCE.md](docs/legal/LICENSE_COMPLIANCE.md)
- Attribution: [NOTICE](NOTICE)








