# Project status

A single page to resume work. The rest is in [01](01-architecture.md), [02](02-openrig-protocol.md) and [07-app-porting-plan.md](07-app-porting-plan.md).

## Versions

| Item | Version |
|---|---|
| Pedal firmware | 1.3.83 |
| OpenRig app installed | v1.5.20 (packages firmware 1.3.83) |
| `references/openrig-tonex-one` clone | follows `main`: currently v1.6.0-rc.2 (firmware 1.4.1, pre-release) |
| Pinned tag for code | the one in `tools/openrig-upstream.json` |

What remains to be implemented, with the command for each item, is in
[10-app-features.md](10-app-features.md). What changes when updating the pedal
firmware, and how to do it without breaking the board, is in [11-compatibility.md](11-compatibility.md).

## Signal chain

```
M-VAVE Chocolate (BLE-MIDI) → board (own map, NVS) → SysEx over USB → ToneX (OpenRig firmware)
                       └─ its map translates each message into an action; does not forward raw MIDI
```

- `openrig_router.c` — the board's own map and translation of the 26 actions to SysEx.
- `openrig_caps.c` — what the pedal can do based on the firmware it announces.
- `midi_control.c` — Bluetooth (scan, connect, notifications) and TRS. Came from the fork.
- `openrig_usb.c` / `openrig_session.c` — the editor session over USB.
- `openrig_ui.c` — the entire interface (LVGL 8.3).

## Done

| Area | File |
|---|---|
| Editor session, presets, blocks, split, cab mics | `openrig_usb.c`, `openrig_ui.c` |
| Extended settings (EQ with faders and curve, 4-Tap, Dynamic EQ, cuts, NAM cal, tone), with the block's own setting when it has one | block `EXTRA` panel |
| Block type in two steps (family → model) with model memory | editor `TYPE` and `MODEL` |
| Undo / redo (10 steps) | Stage `UNDO` / `REDO` |
| Unsaved presets in red (`0x3E`) | preset list |
| Pedal MIDI map (`0x36`/`0x76`), quick setups, learn with the bar | `MIDI MAP` panel, `PEDAL MAP` mode |
| Board's own map + directed learn (parameter, Global, preset) | `MIDI MAP` panel, `CONTROLLER MAP` mode |
| Bluetooth: status on Stage and scan/connect/disconnect/forget panel | Stage `BT:` line |
| Pedal telemetry (CPU, temperature, chip UID, boot) read from PING response and visible on Stage | `openrig_protocol.c`, `openrig_usb.c`, `openrig_ui.c` |
| The two missing tone bytes: flags (Kill Dry, Key Source, Hiss Guard, EQ pending) and Shimmer Plate interval | Block `EXTRA` |
| Manual BPM: panel with `-1`, `+1` and slider from 40 to 240, applied by the pedal since firmware 1.3.52 | `TEMPO` panel, opens by touching Stage BPM |
| `0x42` meters: output peak of each block and its compressor reduction, inside each chain chip | `openrig_protocol.c`, `openrig_ui.c` |
| Live spectrum of the block being edited, behind the EQ curve (input dim, output live) | `EQ` panel |
| Dynamic EQ: flag byte of each band (ON and knee) in the block settings panel | block `EXTRA` panel |
| Extended footswitch cycle (`0x34`): cycle slots, bank colors and LED mode | `EXTENDED CYCLE` panel, PEDAL page |
| Swap two slots with their names (`SWAP WITH`), plus copy | preset panel (long press on list) |
| `Dual Delay` preset from a 4-Tap delay, with the app's taps | `DUAL DELAY` button in block `EXTRA` panel |
| State snapshots: deep undo/redo (6 snapshots) and A/B compare with the other side's snapshot | `openrig_session.c`, `openrig_ui.c` |
| Unsaved per setting: in red what differs from the saved preset (block, EQ and settings panels) | `openrig_session.c`, `openrig_ui.c` |
| Dynamic EQ per-band reduction meters, read from `0x42` (with host test) | `openrig_protocol.c` |
| Selector of which spectrum to see (off / input / output / both) and NAM input calibration per capture | `EQ` panel and `EXTRA` panel |
| Press mode and "by value" visible and editable in each MIDI panel row (`MODE`), with pedal table `arg1` packed per firmware (host test) | `MIDI` panel, `openrig_press.c` |
| Compressor meters (input and output), per-loop peak and output limiter, on screen | `openrig_protocol.c`, `openrig_ui.c` |
| Saved value behind the current one (`(was …)`) in block parameters, selected EQ band and settings panel rows | `openrig_ui.c` |
| A/B as action 27 of the board map (does not go through the pedal), with A/B state on the USB layer | `openrig_usb.c`, `openrig_router.c` |
| The three Dynamic EQ startup presets (`PALM MUTE`, `CAB FIZZ`, `MID RES`) and per-band live gain in the block editor | block `EXTRA` panel and block editor |
| Copy and paste an entire block between presets (`COPY` / `PASTE`), with the app's compatibility rule | block editor |
| Draggable 4-Tap timeline (`TIMELINE`): dragging a tap moves its time and level | `EXTRA` panel of a 4-Tap delay |
| Preset draft on board NVS and `RESTORE DRAFT` button on preset panel | `openrig_draft.c`, `openrig_ui.c` |
| Studio presets per block (the 105 from the app) and own favorites on NVS (`PRESETS` / `SAVE FAV`) | `openrig_fx_presets.c`, block editor |
| Capabilities per pedal firmware (version and feature bits) | `openrig_caps.c` |
| Board map tap/hold no longer overwrites `arg1` of actions that use it as index | `openrig_router.c`, `openrig_ui.c` |
| Board map tap/hold (0.6 s) and "by value" now execute | `openrig_press.c`, `openrig_router.c` (missing from panel rows) |
| Compatibility check against OpenRig pinned tag | `tools/check_compat.py`, inside `tools\check.ps1` |
| Bluetooth MIDI no longer processed inside the Bluetooth task: queue and `MIDIRX` task | `midi_helper.c` |
| Type selector now changes effect: four-column grid with icon and name, created when opening panel | editor `TYPE`, `openrig_ui.c` |
| MIDI driver can no longer crash the board: `ESP_ERROR_CHECK` on open, send transfers and close return error and clean up | `components/usb_host_midi/midi_host.c` |
| MIDI open with retry every 2 s and pedal not considered connected until open; IK ToneX DMA reservation released before opening | `usb_comms.c`, `openrig_usb.c`, `usb_tonex_common.c` |
| Reception no longer takes the state mutex (USB-MIDI task completes sends): message queue processed by class task | `openrig_usb.c` |
| Sends leave the state mutex: session leaves them in a queue and class task sends them. With mutex held 50 ms per send, screen could not read state and stayed mute | `openrig_usb.c`, `openrig_ui.c` |
| Message buffers and both queues go to PSRAM: board internal RAM is so tight that MIDI driver could not install its task | `openrig_usb.c` |
| Class task stack from 3 KB to 6 KB, send buffers and state copy off the stack | `usb_comms.c`, `openrig_usb.c`, `openrig_ui.c` |
| Per-task trace (screen, class, MIDI, USB-MIDI, routing) and panic log: reason, task and addresses, on a fixed Stage card | `openrig_trace.h`, `openrig_crash.h/.c`, `openrig_ui.c` |
| `0x73` dump requested on receiving `HELLO_REPLY` with editor role, and parser no longer reads beyond the 324 fixed bytes | `openrig_session.c`, `openrig_protocol.c` |

## Pending

Summary. The full inventory is in [10-app-features.md](10-app-features.md).

| Item | Reason |
|---|---|
| Verify on board that the pedal connects on first try and knobs do not restart | Done in code and with host tests; hardware missing |
| Bluetooth controller LEDs | The app sends them via BLE based on pedal state |
| SD: upload NAM/IR, export/import presets, backup | Need to decide storage (decision D1 in [10-app-features.md](10-app-features.md)) |
| Pedal firmware and flash copy | Only with own storage |
| MIDI panel redesign | Tight rows, only five visible; rows also do not show tap/hold or "by value" |
| Tap / hold in routing | Already executes on release and after 0.6 s; missing from panel rows |

## Mode choice screen (not tested on board)

- `shared/openrig_select.c`: OpenEX | RIG logo, tagline `Controller for OpenRig FW on TONEX ONE`, two cards
  (OpenEX to edit the pedal over USB, Tonex Rig for songs, setlists and live changes), countdown and `by gosen9510`.
  Accent colours: orange for OpenEX, steel blue for Tonex Rig. The selected card (last mode) has a 2 px border.
- Logos: `shared/assets/*.png` cropped and converted by `shared/openrig_logos.py` into `openrig_logos.c/.h` as
  `LV_IMG_CF_TRUE_COLOR_ALPHA`, so the background stays transparent. The dark ink is lightened for the dark screen;
  the orange symbol is kept. Regenerate with `python openrig_logos.py` from `shared/`.
- Checked with `tools\check.ps1` (build and host tests). Preview of the logos is written to `%TEMP%`.
  `tools\ui_sim.py` does not draw this screen, so the layout is not checked in pixels yet.


## Songs mode: Bluetooth and memory report (not tested on board)

- Bluetooth in Songs mode no longer writes to the control task queue, which only exists in Controller mode.
  Program Change and CC are not applied to presets or parameters there.
- The song router is enabled again (tap, hold, by value). Its map is filled in `Menu` > `MIDI controller`:
  tap an action, press the button. One button per action; `Forget all` empties it. Kept in NVS (`rig`).
  Checked with a throwaway host test of the router; **not tested on board**.
- `CONFIG_LCD_RGB_RESTART_IN_VSYNC` is off, as in tonex-rig. An existing build directory keeps its old
  `sdkconfig`: change it there too, or delete it.
- `shared/metrics.c` logs free, minimum and largest block (internal, DMA, PSRAM) every 10 s. Once the pedal
  link takes the USB port, read it on the UART (GPIO 44 TX, 31250 baud).
- Songs mode crashed on entry (LoadProhibited in `l2c_free`, Bluedroid cleanup). Probable cause: no internal RAM
  for the Bluetooth task. Now Bluetooth starts before the screen, the draw buffer has 12 lines and the
  `openrig_ui` static data lives in PSRAM (this also affects Controller mode). Confirmed on board: both modes
  connect to the pedal and the Chocolate, smooth and without flicker. Long sessions, `UNDO`/`REDO` and the
  `mem:` log are not checked yet.

## Phase 1b: Editor UI (in progress; then phases 2 to 9)

- Done: every knob shows its real unit (Hz, ms, dB, semitones) in the block editor and `EXTRA`.
  Drop Tune, Glide, Key, Scale, Interval and FET ratio sliders only have the positions the pedal has.
  Delay and reverb wet cuts now use the firmware's logarithmic curve (the board showed a linear one).
- Per-knob control rule approved ([12-knob-units.md](12-knob-units.md)): option buttons, `-`/`+` steps, numeric
  keypad for Hz and ms. Also applied to `PEDAL`, `EXT CYCLE`, `EXTRA` and the MIDI map.
- Overlaps seen in the board photos are fixed in Stage, Presets, Blocks, block editor, Pedal and MIDI map.
- Fixed header on the five views and taller bottom bar. Floating panels leave the header visible, except the
  MIDI map. UNDO and REDO close the panels that edit a copy (EXTRA, EQ, 4-Tap, mics, knobs) first.
- `TONE` panel removed after the board test of the block settings. The EQ cut slopes are under `EXTRA` / `CUTS`.
- **Header and bottom bar not tested on board** (checked with `tools/ui_sim.py`). Pending: 44 px minimum
  (header buttons 36 px plus 4 px touch margin, MIDI rows 36 px, tempo 34 px). Then phases 2 to 9.

## How to test

- Build: `tools\build-fork-fast.bat` (35 s, incremental). The `.bin` is output to `C:\t\p43\TonexController.bin`.
- Host tests (no hardware), run from `firmware\source\main`:
  ```
  python -m ziglang cc -std=c11 -Wall -Wextra -o C:\t\openrig_protocol_test.exe ..\..\tests\openrig_protocol_test.c openex\openrig_protocol.c openex\openrig_catalog.c openex\openrig_caps.c -I.
  python -m ziglang cc -std=c11 -Wall -Wextra -o C:\t\openrig_session_test.exe ..\..\tests\openrig_session_test.c openex\openrig_protocol.c openex\openrig_session.c openex\openrig_caps.c -I.
  python -m ziglang cc -std=c11 -Wall -Wextra -o C:\t\openrig_press_test.exe ..\..\tests\openrig_press_test.c openex\openrig_press.c -I.
  ```
- On board: flash only the app at `0x10000` (bootloader and partition table already on board). See end of README.
- **Nothing new is tested on board**: the path with the Chocolate and the pedal is only visible with the hardware.

## Boot memory

The IK pedal needs large contiguous CDC buffers in internal RAM (DMA). `tonex_common_preallocate_memory()` reserves
about 9 KB at the end of `app_main`, **after** the screen, Bluetooth and MIDI: if by then internal RAM is
fragmented or tight, the reservation fails and the pedal is not detected even though the rest of the board works.

- Each task stack and each state snapshot added before `init_usb_comms()` is subtracted from that margin.
- When there is no pedal, the Stage telemetry line shows board RAM: free, historical minimum and largest DMA block. `main.c` logs the same around USB startup.
- That is why routing uses a reduced state view (`openrig_usb_get_router_view`, about 80 bytes) instead of the full `OpenRigStatus` copy (3 KB), and the type grid only exists while the panel is open.
- **The OpenRig pedal does not use that reservation**: in an OpenRig build (`CONFIG_TONEX_CONTROLLER_OPENRIG_CONTROLLER`) `init_usb_comms()` no longer does it. With tight internal RAM, those 8,960 DMA bytes left the USB host without a block to enumerate the pedal, and the board stayed in "Waiting for ToneX One (USB)". The MIDI driver then requests its own DMA buffers (512 + 512 + 64 bytes).
- The Stage telemetry line shows internal RAM (`iram`), total (`free`) and largest DMA block (`dma`). If `dma` is 0, the USB host cannot enumerate anything.

## When the board restarts on its own

- The restart reason and the last step mark of each task appear on the Stage telemetry line
  (`marks screen/class/MIDI/USB-MIDI/routing`) and in a toast at startup. The mark is **per task**: a single
  global mark is not enough, because the screen refreshes every 40 ms and overwrites the others.
- If the previous boot ended in a panic, `openrig_crash.c` (wrapping `esp_panic_handler` with `--wrap`)
  stores the reason, **the task** and addresses in RTC RAM, and Stage shows them on a fixed card.
  With the address, `addr2line -e TonexController.elf <pc>` gives the exact line.
- Each task publishes its free stack (`stack` on the same line): screen, MIDIRX, class and USB-MIDI.


## Decisions not worth revisiting

- The board is the pedal's USB host; the pedal (OpenRig) carries MIDI over USB.
- The pedal map (`0x36`) is for a controller plugged into it; the Chocolate's map lives on the board.
- Learn writes to the board map, not to the pedal's.
- SD is left for the end.
