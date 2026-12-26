# AGENTS.md — OpenEX | RIG

Instructions for any AI or person touching this repository. Everything else is in `docs/`, starting with `docs/00-status.md`.

## What is this

Touch controller (Waveshare ESP32-S3 4.3B, 800×480) for the **IK ToneX One with OpenRig firmware**. The board acts as the phone: edits the pedal over USB with editor SysEx and talks to a Bluetooth MIDI controller (an M-VAVE Chocolate, for example), with its own map.

```
Chocolate (BLE-MIDI) → board (own map, NVS) → SysEx over USB → ToneX
```

The board **does not forward raw MIDI**: it translates each message to an action and sends it as SysEx. The pedal's `0x36` table is for a controller plugged into it, not for Bluetooth.

## Build and test

**Requirements:** ESP-IDF v6.0.2 at `C:\esp\v6.0.2`, Git, and Python 3.

```powershell
# Build (≈35 s incremental). Binary: C:\t\p43\TonexController.bin
tools\build-fork-fast.bat

# Build + host tests (no hardware needed)
tools\check.ps1

# Host tests alone
cd firmware\source\main
python -m ziglang cc -std=c11 -Wall -Wextra -o C:\t\openrig_protocol_test.exe ..\..\tests\openrig_protocol_test.c openex\openrig_protocol.c openex\openrig_catalog.c openex\openrig_caps.c -I.
python -m ziglang cc -std=c11 -Wall -Wextra -o C:\t\openrig_session_test.exe ..\..\tests\openrig_session_test.c openex\openrig_protocol.c openex\openrig_session.c openex\openrig_caps.c -I.
python -m ziglang cc -std=c11 -Wall -Wextra -o C:\t\openrig_press_test.exe ..\..\tests\openrig_press_test.c openex\openrig_press.c -I.
```

**Wait for the build to finish by process** (do not use `sleep`). Check the log end: `Project build complete` or `FAILED`. Flash app only (bootloader and partition table are already on the board): see `README.md`.

## Conventions

- C, **`-Werror` on**: no warnings.
- **LVGL 8.3**: no vertical cursors (EQ faders are drawn by hand), `lv_line_set_points` uses `lv_point_t`, touchscreen gives screen coordinates (subtract object position).
- Comments and docs **in English**. UTF-8 **without BOM**.
- Large changes are split: editor cuts at 6000 characters per operation.

## Key things

- **`midi_helper.h` is included by 14 files**: touching it recompiles the whole app (~3 min). OpenRig-specific code goes in `openrig_*.h` headers.
- **Firmware versions matter**: the board runs with OpenRig firmware 1.3.83. Protocol details are in `tools/openrig-upstream.json` (pinned tag). See `docs/11-compatibility.md`.
- Dump `0x73` has 324 fixed bytes and, from there, each block's own settings. Documented in `docs/09-protocol-cheatsheet.md` and in the code.
- Faders in a row are rebuilt when opening the panel: do not call `openrig_ui_midi_rows()` while dragging one.
- **Tested on the board (v0.8.0): pedal connection, Chocolate connection and MIDI learn.** Rig (Songs) mode needs more testing. Treat any new MIDI or Bluetooth change as untested, and state that when closing the task.
- `components/` contains local copies of `espressif__usb`, `espressif__usb_host_cdc_acm` and `lvgl__lvgl`. They are vendorized here so cloning and building does not require downloading them from the registry. Changes to their code are not propagated upstream.

## Documentation

| I want to… | Read |
|---|---|
| Understand project status and pending work | `docs/00-status.md` |
| Know what firmware version matters | `docs/11-compatibility.md` |
| Find which file does what | `docs/00-code-map.md` |
| Learn the pedal protocol and commands | `docs/09-protocol-cheatsheet.md`, `docs/02-openrig-protocol.md` |
| Understand board architecture | `docs/01-architecture.md` |
| See how the app handles MIDI | `docs/08-midi-model.md` |
| View the effects catalog | `firmware/source/main/openex/openrig_catalog.c` (auto-generated) |
| See legal and licenses | `docs/legal/`, `NOTICE`, `LICENSE` |
| Build or flash the firmware | `docs/BUILD.md`, `docs/FLASHING.md` |
| Check hardware specs | `docs/HARDWARE.md` |

## Principles

1. **Nothing invented**: every command comes from the OpenRig firmware or the app. No guesses.
2. **Build must be green** (`tools\build-fork-fast.bat` → `Project build complete`) and **all tests pass** (`tools\check.ps1` → `Todo en verde`). Check both before submitting.
3. **State what you tested and what you did not** when closing the task. Example: "MIDI flow over Bluetooth untested on board."
4. Do not modify `references/` (read-only) or the pedal firmware without a backup first.
5. When in doubt, check `docs/00-status.md` for the current state.
