# Code map

What file touches what, so you don't open the 6,000 lines of the interface for no reason.

Everything is under `firmware/source/main/` except tests, which are in `firmware/tests/`.

## OpenRig layer

| File | Lines | What it owns |
|---|---|---|
| `openrig_protocol.h/.c` | 373 / 755 | The protocol: commands, state (`OpenRigProtocolState`), response parser and SysEx constructor. The PING response (`0x41`) is read by length because it changes between firmware |
| `openrig_caps.h/.c` | — | What the pedal can do based on the firmware it announces: `HELLO_REPLY` version and feature bits |
| `openrig_session.h/.c` | 280 / 1,344 | The session: HELLO, PING, request queue, sends with retry and value-grouped edits |
| `openrig_usb.h/.c` | 177 / 636 | The USB layer: `OpenRigStatus` (what the interface sees) and one function per command |
| `openrig_router.h/.c` | 50 / 352 | The board's own map and translation of the 26 actions to SysEx. Tap/hold and "by value" are separate from `arg1`, because `arg1` is the index in actions 6, 21 and 25 |
| `openrig_press.h/.c` | — | When a map action executes: on press, on release (tap), after 0.6 s (hold) or by value, and how pedal table `arg1` is packed. Pure logic, with host test |
| `openrig_draft.h/.c` | — | The preset draft on board NVS: the last unsaved snapshot, surviving a restart |
| `openrig_fx_presets.h/.c` | — | The app's 105 studio presets per block and the board's own favorites, on its NVS |
| `openrig_catalog.h/.c` | 44 / 219 | The effect catalog (categories and models). Generated with `tools/gen_catalog.py` |
| `openrig_icons.h/.c` | 58 / 1,931 | The category icons |
| `openrig_midi_learn.h` | 25 | The MIDI callback for learn. **Does not** go in `midi_helper.h`: that is included by 14 files |
| `openrig_trace.h` | — | Per-task marks that survive a panic (live in RTC RAM) and what each stack has left |
| `openrig_crash.h/.c` | — | The previous boot panic: reason, task and addresses, saved with `--wrap=esp_panic_handler` |
| `openrig_ui.h/.c` | 23 / 6,295 | The entire interface: Stage, presets, blocks, editor, EQ, MIDI, Bluetooth and texts |

| `shared/metrics.h/.c` | — | Free memory (internal, DMA, PSRAM) in the log every 10 s, in both modes |
| `openrig_units.h/.c` | | What each knob means: real unit, stepped positions, nearest byte. Pure logic, with host test |
| `openrig_controls.h/.c` | | Buttons, steppers, option grid and numeric keypad that drive a hidden slider |
**UI simulator** (PC, no hardware): `python tools\ui_sim.py [name parts] [--out folder] [--list]` draws the
boot selector, OpenEX and Tonex Rig with the real UI code and saves PNG captures (default `%TEMP%\ui_sim`).
It needs one firmware build first: it takes LVGL from `managed_components` and `sdkconfig.h` from `C:\t\p43`.

| File in `firmware/tests/ui_sim/` | What |
|---|---|
| `sim_scenes.h` | One function per capture: the touches that lead to the screen. Add new screens here |
| `sim_main.c` | Virtual screen, touch and clock |
| `fake_openex.c`, `fake_rig.c`, `fake_board.c` | Made-up pedal, song library and board |
| `stubs/` | ESP-IDF and FreeRTOS headers for the PC |

## Inherited from the fork (used by the board, not OpenRig)

| File | Lines | What it provides |
|---|---|---|
| `usb_comms.c` | 985 | USB host to the pedal and its MIDIStreaming interface |
| `midi_control.h/.c` | 1,779 | Bluetooth (scan, connect, notifications) and MIDI over TRS |
| `midi_helper.h/.c` | — | The parser of incoming MIDI (CC, PC and, more recently, notes) |
| `usb_midi_device.c` | — | The host driver of the pedal's MIDI interface |
| `platform_*.c`, `display*.c`, `control.c`, `usb_tonex*.c` | 700-3,600 | The fork's other platforms and screens. Do not touch |

## Tests

| File | Lines | What it tests |
|---|---|---|
| `tests/openrig_protocol_test.c` | 239 | The parser and SysEx constructor, and catalog tags |
| `tests/openrig_session_test.c` | 972 | The full session against a simulated pedal |
| `tests/openrig_press_test.c` | — | Map action timing (press, tap, hold, by value) |

## I want to change…

| What | Where |
|---|---|
| A pedal command | `openrig_protocol.h` (the enum), `openrig_session.c` (the send), `openrig_usb.h/.c` (the function) |
| The text or position of something | `openrig_ui.c`: each panel has its `openrig_ui_create_*` and its refresh |
| Block type (family → model) | `openrig_ui_type_event`, `openrig_ui_model_open_event` in `openrig_ui.c` |
| EQ faders and curve | `openrig_ui_eq_curve` and `openrig_ui_eq_*` in `openrig_ui.c` |
| Learn (what it captures and where it goes) | `openrig_ui_midi_learn_callback`, `openrig_ui_param_learn_event`, `openrig_ui_global_learn_event`, `openrig_ui_slot_learn_event` |
| Board map and its actions | `openrig_router.c` |
| Bluetooth scan and connection | `midi_control.c` (scan) and `openrig_ui_create_bt_panel` (panel) |
| An effect or its name | `openrig_catalog.c`, regenerated with `tools/gen_catalog.py` |
| Undo | `openrig_ui_undo_push` and `openrig_ui_undo_event` |
| What the board did when it restarted | `openrig_crash.c` (panic) and `openrig_trace.h` (per-task marks) |
