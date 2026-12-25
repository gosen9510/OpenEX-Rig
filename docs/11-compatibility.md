# Compatibility with pedal firmware

Which version matters, what changes when pedal updates, and how to update this project
without breaking the board.

## The version that matters is pedal firmware's

The board doesn't talk to the app: it talks to the pedal. App version only matters as
reference for what to implement (see [10-app-features.md](10-app-features.md)).
Everything the board takes for granted (command IDs, dump offsets, `arg1` bits, catalog names)
comes from pedal firmware.

| Item | Version |
|---|---|
| Bench pedal firmware | 1.3.83 |
| Installed app | v1.5.20 (packages firmware 1.3.83) |
| Pinned reference | OpenRig repo tag, see `tools/openrig-upstream.json` |
| `references/` clone status | follows `main`, currently v1.6.0-rc.2 (firmware 1.4.1, pre-release) |

## What does NOT change between 1.3.83 and 1.4.1

Verified comparing both tags' code:

- **`0x73` and `0x63` dumps** have same offsets: 324 fixed bytes, then per-block Dynamic EQ
  section, then per-block multi-band EQ section, and seven scalars only in `0x63`. All
  `OPENRIG_STATE_*_OFFSET` constants still valid.
- **`0x35` payload** (write preset to slot) has same offsets.
- **`0x76`** (one MIDI map entry) still has same 9 bytes per entry.

## What DOES change and can break the board

| # | What | Firmware 1.3.83 | Firmware 1.4.1 | Effect on board |
|---|---|---|---|---|
| 1 | `arg1` of action 1 (select preset) | bit 0 = "by value" | bit 0 = high part of slot (0..149); "by value" no longer applies to that action | Board sets that bit to zero on action 1 when pedal announces firmware 1.4.0 or later |
| 2 | PING response (`0x41`) | 44 bytes | 45 bytes, with chip UID and temperature | Board currently ignores message; when parsing it must read by length, not offsets |
| 3 | `0x75` (slot write) and `0x5B` (clear slot) acks | 8 bytes | 9, with high part of slot | Board only reads state, so still valid |

Additionally, in 1.4.x new commands appear that board doesn't know: `0x52` (preset page, public),
`0x6A` (extended slot, editor), `0x6B` (v1.6 channel) and feature bit 0x40, which announces
150 presets.

## Minimum firmware required for each feature

App constants (`pod-midi/src/tonex.rs`), which are the reference for board capabilities:

| Feature | Minimum firmware |
|---|---|
| Parameters via SysEx, Drive 2, alternate presets, looper modes | 1.3.46 |
| MIDI map with MMC | 1.3.47 |
| Clear a slot | 1.3.49 |
| USB audio | 1.3.53 |
| Per-block spectrum | 1.3.54 |
| Change block type and per-type memory | 1.3.55 |
| Dynamic EQ | 1.3.61 |
| NAM calibration and per-block cuts | 1.3.62 |
| Pedal Lock | 1.3.70 |
| Shimmer Plate and its interval | 1.3.71 |
| Per-block Dynamic EQ | 1.3.73 |
| Hardware report, board check, knob lock | 1.3.74 |
| Per-block multi-band EQ, no compressor hiss | 1.3.77 |
| 150 presets | 1.4.0 |

## Policy

1. A **stable tag** of OpenRig repo is pinned. `main` is for looking at what's coming, not building.
2. Every command, offset and name board uses comes from that tag, and `tools/check_compat.py`
   compares it against what board code assumes.
3. Board compiles to **tolerate two firmwares at once**: features activate based on version
   pedal announces in its `HELLO_REPLY` and feature bits, not on what was compiled.

## Procedure when new version comes out

```
1. powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1 -UpdateReferences -Tag vX.Y.Z
2. python tools\check_compat.py            # reports what changed; exits non-zero if breaking
3. python tools\gen_catalog.py --tag vX.Y.Z  # regenera openrig_catalog.c
4. implement what's missing from docs/10-app-features.md
5. tools\check.ps1                         # build + host tests + compatibility check
6. flash board and test against pedal with that firmware
```

## Note on working tree

`references/openrig-tonex-one` follows `main`, so its content may be ahead of
pinned tag. Drift detector always reads from the **tag**, with
`git show <tag>:<file>`, never from working tree.
