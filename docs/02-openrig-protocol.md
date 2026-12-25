# OpenRig Protocol and MIDI Bridge

Source of truth: `references/openrig-tonex-one/tonex-one/nam-a2/docs/sysex-protocol.md` (public protocol v1.0, 2026-12-08), `sysex-catalog.json` (category, model and parameter names) and `pedal-guide.md` (pedal behavior). The reference is pinned at `v1.6.0-rc.2` (`73acac5`), whose firmware declares v1.4.1. What is not in that document is private: the pedal rejects it with `ERROR` 2 if the session is not editor.

## USB Connection

| | |
|---|---|
| Identity | VID `0x1209`, PID `0xA201` |
| Speed | Full speed (12 Mbit/s) |
| Interfaces | USB Audio Class 1 (two streaming) + USB-MIDI 1.0 (MIDIStreaming) |
| MIDI endpoints | Bulk OUT `0x02`, bulk IN `0x82`, 64-byte packets |
| SysEx packets | CIN `0x4` (continues), `0x5`–`0x7` (ends with 1–3 bytes) |
| Power | The pedal uses its own 9 V; the host provides VBUS |

The controller only claims the MIDIStreaming interface and leaves audio alone. The pedal has a single USB port: one host at a time, either the computer with the app or the controller.

## Message format

```
F0 7D 4E 32 <cmd> <payload...> F7
```

- `7D` is the non-commercial manufacturer ID and `4E 32` ("N2") marks OpenRig. Any SysEx not starting with those four bytes is ignored.
- The entire payload is 7 bits (`0x00`–`0x7F`).
- Extension rule: a minor version may add bytes at the end of any message. The receiver ignores those it does not know and does not reject a message for being longer.
- Encodings: `slot` (0–15, shown as 1–16), `u14` (two bytes, low 7 bits first), `name` (ASCII `0x20`–`0x7E`, with length byte), `dB7` (0.5 dB per step; 127 = 0 dBFS), `bool` (0/1; for parameters 0–127, 64–127 counts as on).
- The pedal accepts messages up to 320 bytes and its longest public response, `PRESETS_PAGE`, measures 349. The fork sends up to 64 bytes and reassembles up to 512: it has margin.

## Roles and session

| Role | How to enter | Can send |
|---|---|---|
| none | Session start | Public messages |
| controller | `HELLO` with role 0 | Public messages; can subscribe to streams |
| editor | `HELLO` with role 1 or the app's `PING` (`0x01`) | Everything, including private commands |

- The controller sends `HELLO` first and never `PING` or role 1.
- Any host message keeps subscriptions alive. If there is nothing else to send, a `SUBSCRIBE` at least every 2 s; subscriptions drop after 5 s of silence.
- What a controller changes counts as a change made on the pedal: autosave preserves it if active.
- A private command outside an editor session is answered with `ERROR` 2. The pedal checks the role before the length.
- A different `proto_major` means incompatible: nothing else is sent. A firmware earlier than v1.3.46 does not respond to `HELLO`; if `HELLO_REPLY` does not arrive within 500 ms, the user must be warned that the pedal needs updating.

## Messages

### Host → pedal

| Cmd | Name | Payload | Response | From |
|---|---|---|---|---|
| `0x28` | HELLO | `<major=1> <minor> <role> <streams> <name_len> <name>` | `HELLO_REPLY` | v1.3.46 |
| `0x29` | SUBSCRIBE | `<streams>` | — | v1.3.46 |
| `0x26` | SET_PARAM | `<param> <value>` | — | v1.3.46 |
| `0x27` | SELECT_PRESET | `<slot_lo7> [slot_hi7]` | — | v1.3.46 |
| `0x2A` | PRESETS_GET | — | `PRESETS` (16) | v1.3.46 |
| `0x52` | PRESETS_PAGE_GET | `<start_lo7> <start_hi7> <count 1..16>` | `PRESETS_PAGE` | bit 6 |
| `0x2C` | BLOCKS_GET | — | `BLOCKS` | v1.3.46 |
| `0x2D` | PARAMS_GET | — | `PARAMS` | v1.3.46 |
| `0x31` | BLOCK_SET_ENABLE | `<block 0..13> <bool>` | — | v1.3.46 |
| `0x30` | BLOCK_SET_PARAM | `<block 0..13> <index 0..3> <value>` | — | v1.3.46 |
| `0x50` | CHAIN_GET | — | `CHAIN` | bit 5 |
| `0x0B` | LOOPER | `<op> [a] [b]` | `LOOPER_STATE` | v1.3.46 |
| `0x6B` | SYSEX_V16_CMD | `<sub> <op 0=get> ...` | `SYSEX_V16_REP` | v1.6 channel |

Editor only: `0x2B` PRESET_SET_NAME and `0x6A`, the envelope that redirects a command to a slot of 128 or more.

### Pedal → host

| Cmd | Name | Payload | When |
|---|---|---|---|
| `0x65` | HELLO_REPLY | `<proto_major> <proto_minor> <role> <fw x3> <slots> <active_slot> <blocks> <features u14> <installed>` | after `HELLO` |
| `0x5E` | PRESET | `<slot_lo7> [slot_hi7]` | a preset is chosen on the pedal |
| `0x5D` | PARAM | `<param> <value>` | a parameter changes on the pedal |
| `0x77` | PARAMS | `<first=14> <count> <values...>` | after `PARAMS_GET` and after a preset change |
| `0x66` | PRESETS | `<active_slot> <count=16> 16 x (<flags> <name_len> <name>)` | after `PRESETS_GET`, or when renaming or clearing a preset |
| `0x0F` | PRESETS_PAGE | `<active u14> <total u14> <start u14> <count> count x (<flags> <name_len> <name>)` | after `PRESETS_PAGE_GET` |
| `0x70` | BLOCKS | `<active_slot> <count=14> 14 records in chain order` | after `BLOCKS_GET` and after a preset change |
| `0x71` | BLOCK | one block record (8 bytes) | a block changes on the pedal |
| `0x4F` | CHAIN | see «Chain» | after `CHAIN_GET` |
| `0x49` | TUNER | `<active> <note> <cents+64> <fixed>` | stream, 25 per second |
| `0x42` | METERS | `<in dB7> <out dB7> [private bytes]` | stream, 25 per second |
| `0x5C` | LOOPER_STATE | see «Looper» | after `LOOPER` and on looper changes |
| `0x53` | SYSEX_V16_REP | `<sub> ...` | v1.6 channel response |
| `0x5F` | ERROR | `<cmd> <code>` | a rejected command |

A change made by the host is not returned: there is no `PARAM`, `BLOCK` nor `PRESET` for what the controller sends, which keeps its own state. The exception is preset change, by whomever: the pedal always sends `PARAMS` and `BLOCKS` after.

### `features` bits in `HELLO_REPLY`

| Bit | Function |
|---|---|
| 0 | Looper |
| 1 | Tuner stream |
| 2 | Meters |
| 3 | Preset names |
| 4 | Blocks |
| 5 | Chain topology (`CHAIN_GET`) |
| 6 | 150 slots (`PRESETS_PAGE_GET`) |

The reference firmware announces bits 1 to 6, and bit 0 when the looper has memory ready. The bit is checked, not the version number.

## Parameters (14–44)

The IDs match the CCs used by the old firmware. Values 0–127. `PARAMS` brings `<first=14> <count>` and `count` must be read, not assumed: 23 up to v1.3.50, 28 up to v1.3.59, 30 up to v1.3.69 and 31 from v1.3.70.

| Id | Parameter | Value |
|---|---|---|
| 14–17 | Gain, Bass, Mid, Treble | 0–127. In OpenRig they go to Amp 1 and EQ blocks: not global |
| 18 | Volume | 0–127. Global only if 23 is active; otherwise per preset |
| 19 | Bypass | 64–127 |
| 20 | Output routing (before v1.3.51) | 0–31 stereo, 32–95 wet left / dry right, 96–127 test riff |
| 21 | Preset color | 0–7 |
| 22 | USB re-amp | 64–127 |
| 23 | Volume follows knob | 64–127 |
| 24 | Headphone boost | 0–127 |
| 25 | Input trim | 0–127 |
| 26 | Footswitch mode | 0–29 A/B, 30–59 Stomp, 60–87 extended cycle, 88–113 Looper, 114–127 Pedalboard |
| 27 / 28 | Preset A / B | slot 0–15 |
| 29 | Trails | 64–127 |
| 30 | Tuner | 64–127 |
| 31 | 3 s hold | 64–127 |
| 32 | Mute while tuning | 64–127 |
| 33 | Audio Freeze | 64–127 pressed; momentary: 127 then 0 |
| 34 | What 3 s hold does | 0–63 tuner, 64–127 bypass |
| 35 | Pedalboard focus | block 0–13 |
| 36 | Delay Kill Dry | 64–127 |
| 37 / 38 | USB / headphones output (v1.3.51) | 0 stereo, 1 L amp · R dry, 2 dry stereo, 3 none |
| 39 / 40 | USB / headphones output per preset (v1.3.51) | 64–127 this preset saves its mode; 0–63 global |
| 41 | Computer mix (v1.3.51) | 64–127 |
| 42 | Output limiter (v1.3.60) | 64–127 |
| 43 | Limiter ceiling (v1.3.60) | 0–127 = −12.7 to 0.0 dBFS in 0.1 dB steps (117 = −1.0 dB) |
| 44 | Knob lock (v1.3.70) | 0–42 free, 43–127 the 4 knobs do nothing; saved to flash |

Unknown IDs are ignored. Slider movements are grouped: at most one `SET_PARAM` per parameter every 10 ms, always sending the final value.

## Presets

- `flags`: bit 0 occupied (has a capture), bit 1 with unsaved changes (only makes sense on the active slot).
- The name is the one shown by the app, up to 19 characters. An empty slot has no name.
- `SELECT_PRESET` on an empty slot, or above `total - 1`, does nothing.
- With bit 6 of `features` there are 150 slots: requested 16 at a time with `PRESETS_PAGE_GET`, and `total` says how many there are.

## Blocks

A preset is a chain of 14 blocks. The `id` (0–13) is the fixed position in the preset; the `category` says what effect runs, because the 10 general slots can contain any.

```
record (8 bytes): <id 0..13> <flags> <category> <model> <p0> <p1> <p2> <p3>
flags: bit 0 on, bit 1 loaded (capture or IR ready), bit 2 long IR (Cab 1)
```

| Id | Slot | Id | Slot |
|---|---|---|---|
| 0 | General 1 (Gate) | 7 | General 6 (Delay) |
| 1 | General 2 (Comp) | 8 | General 7 (Reverb) |
| 2 | General 3 (Drive) | 9 | General 8 (Pitch) |
| 3 | Amp 1 (NAM capture) | 10 | General 9 (Filter) |
| 4 | Amp 2 (NAM capture) | 11 | General 10 (Mod 2) |
| 5 | General 4 (EQ) | 12 | Cab 1 (IR) |
| 6 | General 5 (Mod 1) | 13 | Cab 2 (IR) |

- Changing category, model or order is editor only. From the controller you only turn on or off (`BLOCK_SET_ENABLE`) and adjust the 4 parameters (`BLOCK_SET_PARAM`).
- The reference catalog has 17 categories (1–15, 32 Amp, 33 Cab) and 132 models. The fork's has 16 categories and 118 models: missing Shimmer Plate (10/7), Pattern Slicer (7/6), Auto Swell and Sample Grabber (12/2 and 12/3), Bitcrusher, Tape Cassette and Dynamic Voltage Sag (13/3 to 13/5) and the full category 15 (Dynamic EQ and six more).
- An unknown category or model is shown by its number, with parameters "Param 1–4".

## Streams

`SUBSCRIBE <streams>`: bit 0 tuner, bit 1 meters, bit 2 looper state. Replaces the set and counts as keep-alive.

- `TUNER`: MIDI note (69 = A4) and cents + 64 (64 = in tune). Turned on and off with parameter 30. While active, 25 messages per second arrive; when turned off, one arrives with `active` 0.
- `METERS`: input and output peak since the previous message. The following bytes are private.
- `LOOPER_STATE`: `<selected 0..3> <used memory %> <restart> 3 x (<state> <level> <length u14 in tenths of a second>)`, with state 0 empty, 1 recording, 2 playing, 3 muted.

### Looper

`LOOPER <op> [a] [b]`. Loop `a`: 0–2 = loops 1–3, 3 = all, greater than 3 = selected loop.

| Op | Does | a | b |
|---|---|---|---|
| 1 | Select loop | loop | |
| 2 | Footswitch press on selected loop: empty → record, recording → play, playing → mute, muted → reactivate | | |
| 3 | Clear selected loop | | |
| 4 | Stop all | | |
| 5 | Loop level | loop | 0–127 |
| 6 | Request `LOOPER_STATE` | | |
| 7 | Stop a loop | loop | |
| 8 | Loop input level | loop | 0–127 |
| 9 | Press a loop (selects and presses) | loop | |
| 10 | Clear a loop | loop | |
| 11 / 12 / 13 | Bass / mids / treble of loop | loop | 0–127, 64 flat |
| 14 | Reverse | loop | 0 no, 1 yes, 2 alternate |
| 15 | Half speed | loop | 0 no, 1 yes, 2 alternate |

No overdub: layers go in the three loops, and loops 2 and 3 adjust to loop 1's length. Loops are not saved on power off.

## Chain (`CHAIN_GET`, bit 5)

```
F0 7D 4E 32 50 F7
F0 7D 4E 32 4F <active_slot> <count=14> <order[0..13]> <lanes[0..13]>
                 <split_enabled> <split_type> <xover_cc>
                 <level_a> <level_b> <pan_a> <pan_b> <split_flags> <blend_cc> F7
```

| Field | Meaning |
|---|---|
| `order` | block IDs in execution order |
| `lanes[id]` | block lane: 0 pre-split, 1 route A, 2 route B, 3 post-merge |
| `split_enabled` | 0 series, 1 parallel (PRE → A // B → POST) |
| `split_type` | 0 Y, 1 crossover |
| `xover_cc` | crossover frequency, 80 Hz to 4000 Hz |
| `level_a` / `level_b` | output level of each route (96 = 0 dB, 127 = +6 dB) |
| `pan_a` / `pan_b` | pan (0 left, 64 center, 127 right) |
| `split_flags` | bit 0 inverts route B phase |
| `blend_cc` | A/B blend (0 = 100 % A, 64 = A + B, 127 = 100 % B) |

Read-only. `BLOCKS` gives the same flattened order, without lanes.

## v1.6 channel (`0x6B` → `0x53`)

Channel multiplexed by `sub`. GETs (op 0) work for controller and editor; SETs (op 1) editor only.

| Sub | Content |
|---|---|
| `0x01` | `preset_v2_flags` |
| `0x02` | `fx_out_vol`: per-block output volume |
| `0x03` | `fx_ext_p`: per-block extended settings (EQ, 4-Tap) |
| `0x04` | `looper_pos`: looper before or after chain |
| `0x05` | Order and footswitch mode mask (global) |
| `0x06` | Action and argument of footswitch hold (global) |
| `0x07` | GET of all the above from a preset |

No `features` bit: to know if it exists, a GET is sent and `ERROR` 1 is treated as "not available".

## Errors

| Code | Meaning |
|---|---|
| 1 | Unknown command |
| 2 | Not allowed in this role |
| 3 | Payload too short |
| 4 | Busy (firmware installation, backup or check in progress) |

With "busy", a controller can only read, and send `HELLO` and `SUBSCRIBE`.

## MIDI Bridge

The controller is the USB host, so it can send notes, CC and Program Change to the pedal over the same MIDIStreaming interface (CIN `0x9` note, `0xB` CC, `0xC` Program Change). The pedal comes with nothing: since v1.3.46 it only executes what it has in its 64-entry map table, and every matching map entry executes.

- An on/off button changes with each value of 64 or more and ignores those below 64. Best is a momentary button: 127 on press, 0 on release (or 127 on each press).
- Program Change and MMC are presses without release.
- A button can do one thing on tap and another on holding 0.6 s.
- Maps are created once in the app (right-click on effect, knob or preset, and press button) or on the pedal (ALT + button, presets only).

Pedal table actions (`fw/midi_map.h`) covering what the controller role cannot reach:

| Action | Does |
|---|---|
| 1 | Choose preset (slots 0–149) |
| 9 / 10 | Next / previous preset |
| 11 | Save preset (writes to flash) |
| 12 | Split A/B blend (continuous CC) |
| 13 | Turn parallel split on or off |
| 20 | Turn autosave on or off |
| 24 | Tap tempo (v1.3.52) |
| 25 | Change block type (v1.3.55) |
| 26 | Knob lock (v1.3.74) |

What has no shortcut is reordering blocks, uploading captures or IR, and configuring knobs.

The fork already sends part of this: reorder blocks (`0x32`), change type (`0x18`), rename (`0x2B`), save (`0x20`), cab mics (`0x39`) and autosave (`0x22`/`0x23`). Missing capture and IR upload and knob adjustment.

## What the fork uses today

| Part | Status |
|---|---|
| `HELLO` role 1 (editor) and editor `PING` every 1.5 s | Yes |
| `PRESETS_GET`, `BLOCKS_GET`, `PARAMS_GET`, `CHAIN_GET` | Yes |
| `SELECT_PRESET`, `SET_PARAM` 14–44, `BLOCK_SET_ENABLE`, `BLOCK_SET_PARAM` | Yes |
| `TUNER` with `SET_PARAM 30` and `SUBSCRIBE` | Yes |
| `LOOPER` (`0x0B`), `METERS` (`0x42`), `TEMPO` (`0x4F`: BPM, tap and per-block division) | Yes |
| Per-block spectrum (`0x53` → `0x7A`) | Yes |
| Type change (`0x18`), reorder (`0x32`), split (`0x38`) | Yes |
| `PRESET_SET_NAME` (`0x2B`) and `SAVE_PARAMS` (`0x20`) | Yes |
| Cab mics (`0x39`), autosave (`0x22`/`0x23`), preset dump (`0x33`), knob map (`0x3C`) | Yes |
| Copy a slot (`0x25` + `0x35`) and clear it (`0x4D`) | Yes |
| Delay and reverb tone (`0x3F`) | Yes |
| Extended settings: EQ (`0x3B`), 4-Tap (`0x4B`), Dynamic EQ (`0x57`), EQ cuts (`0x5B`), NAM calibration (`0x59`) | Yes, and per block (`0x3B` and `0x57` with block byte) |
| Pedal MIDI map (`0x36`: clear, add, count, save, read) and its response `0x76` | Yes |
| `PRESETS_PAGE_GET`, v1.6 channel | No |
| Notes, CC and Program Change | No |
| NAM and IR capture upload | No |

## To confirm

- Pedal firmware version: 1.3.83 (OpenRig v1.5.20), confirmed 2026-12-19. Does not have v1.6 channel or `PRESETS_PAGE_GET`.
- The protocol document places the v1.6 channel in a "firmware v1.6.0", but the pinned reference declares v1.4.1. Since there is no `features` bit for that channel, it must be probed.
- `MM_ACT_TOGGLE_FX` and `MM_ACT_SET_FX_PARAM` refer to blocks 0–11 in the firmware comment, and the chain has 14.


