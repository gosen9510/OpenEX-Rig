# Protocol cheatsheet

One page. Details in [02-openrig-protocol.md](02-openrig-protocol.md) and the app table in [07-app-commands.md](07-app-commands.md). What remains to be implemented, in [10-app-features.md](10-app-features.md); what changes between firmware, in [11-compatibility.md](11-compatibility.md).

**Frame**: `F0 7D 4E 32 <cmd> <payload...> F7`, with 7-bit payload.

**Editor session**: private commands only run after `PING` (`0x01`) or `HELLO` (`0x28`) with role 1. Without it the pedal responds `ERROR 0x5F <cmd> 2`.

## Host → pedal

| Cmd | Name | Payload | Response |
|---|---|---|---|
| `0x01` | PING | — | `0x41` |
| `0x0B` | LOOPER | `<op> [a] [b]` | `0x5C` |
| `0x18` | SET_BLOCK_TYPE | `<block> <type>` | `0x1C`, `0x73`, `0x1B` |
| `0x20` | SAVE_PARAMS | `<slot>` | `0x60` |
| `0x22` / `0x23` | AUTOSAVE_GET / SET | `<0\|1>` | `0x62` |
| `0x25` | SLOT_GET_STATE | `<slot>` | `0x63` (saved preset) |
| `0x26` | SET_PARAM | `<param 14..44> <value>` | — |
| `0x27` | SELECT_PRESET | `<slot>` | — |
| `0x28` | HELLO | `<major> <minor> <role> <streams> <length> <name>` | `0x65` |
| `0x29` | SUBSCRIBE | `<streams>` | — |
| `0x2A` | PRESETS_GET | — | `0x66` |
| `0x2B` | PRESET_SET_NAME | `<slot> <length> <name>` | `0x67` |
| `0x2C` | BLOCKS_GET | — | `0x70` |
| `0x2D` | PARAMS_GET | — | `0x77` |
| `0x30` | BLOCK_SET_PARAM | `<block> <index> <value>` | — |
| `0x31` | BLOCK_SET_ENABLE | `<block> <0\|1>` | — |
| `0x32` | SET_ORDER | `<14 bytes>` | `0x72` |
| `0x33` | FX_GET_STATE | — | `0x73` (live dump) |
| `0x35` | SLOT_SET_STATE | `<slot> <153 bytes>` | `0x75` |
| `0x36` | MIDI_MAP | `0` clear, `1 <type> <channel> <number> <action> <a0> <a1>` add, `2` count, `3` save, `4` LED, `5 <index>` read | `0x76` |
| `0x38` | SET_SPLIT | `<9 bytes> [14 lanes]` | `0x78` |
| `0x39` | CAB_SET_MIC_CFG | `<unit> <12 bytes>` | `0x79` |
| `0x3B` | SET_EQ | `<slot\|0x7F> <32 bytes> <lo_cut> <hi_cut> [block]` | `0x7B` |
| `0x3C` | KNOB_SET_MAP | `<slot\|0x7F> <16 bytes>` | `0x7C` |
| `0x3E` | SET_SLOT_DRAFT | `<slot> <0 saved \| 1 with changes>` | — |
| `0x3F` | SET_TONE | `<slot\|0x7F> <8 bytes>` | `0x7F` |
| `0x4B` | MTAP_SET | `<slot\|0x7F> <unit> <22 bytes>` | `0x64` |
| `0x4D` | CLEAR_SLOT | `<slot>` | `0x5B` |
| `0x4F` | TEMPO | `0 <bpm×10 hi7 lo7>` BPM · `1` tap · `2 <slot\|0x7F> <block> <div>` block division · `3 <slot\|0x7F> <div[14]>` all divisions | `0x4F` |
| `0x50` | CHAIN_GET | — | `0x4F` |
| `0x53` | SPECTRUM | `<block\|0x7F>` | `0x7A` |
| `0x57` | DYNEQ_SET | `<slot\|0x7F> <32 bytes> [block]` | `0x4C` |
| `0x59` | NAM_CAL_SET | `<slot\|0x7F> <9 bytes>` | `0x4D` |
| `0x5B` | EQ_CUT_SET | `<slot\|0x7F> <block> <lo> <hi> <pending>` | `0x4E` |

## Meters message `0x42`

The pedal sends it 25 times per second when editor is subscribed (`SUBSCRIBE`, `0x29`). Length
changes with firmware, so each segment is read only if the message reaches it
(`send_meters_sysex` in `fw/main.c`):

| Payload | What | From |
|---|---|---|
| `<in> <out>` | input and output peak (0..127) | always |
| `<comp gain ×10> <comp in ×10> <comp out ×10>` | per assignable slot, in `fx_slot_index` order; gain is 64 + 2 dB (64 = no reduction) | 1.3.8 |
| `<loop ×3>` | peaks of three loops | 1.3.36 |
| `<block ×14>` | output peak of each block, in `FX_*` order | 1.3.59 |
| `<limiter>` | output limiter reduction, 0.5 dB per step | 1.3.60 |
| `<dyneq ×4>` | gain of four bands of first active Dynamic EQ block (64 + 2 dB) | 1.3.61 |
| `<dyneq ×4 ×10>` | same, per assignable slot | 1.3.73 |

## `0x73` dump (payload offsets)

| Offset | What |
|---|---|
| 0 | active slot |
| 4-17 | chain order |
| 18-101 | 14 blocks, 6 bytes each (on/off, model, 4 parameters) |
| 102-115 | lanes |
| 116-124 | split |
| 127-150 | cab mics (2 × 12) |
| 151-182 | EQ: 10 bands × 3, level, flags |
| 183-194 | knob map |
| 195-196 | EQ cuts of preset |
| 198-201 | Main knob |
| 202-206 | tone |
| 207-251 | 4-Tap |
| 252-265 | tempo division |
| 266-267 | BPM |
| 268-299 | Dynamic EQ |
| 300-308 | NAM calibration |
| 309-320 | cuts of extra EQs |
| 321-323 | duck, freeze, reverb extras |
| 324 | `n`, and `n × (<block> <32 B>)`: each block's own **Dynamic EQ** setting (fw 1.3.73) |
| … | `n_eq`, and `n_eq × (<block> <32 B>)`: each block's own **multi-band EQ** setting (fw 1.3.77) |
| … | the 7 scalars (gain, bass, mid, treble, volume, color, route), only in `0x63`, saved preset |

The order and format of those two sections are what `send_fx_state` writes in the firmware. The `references/` code (tag v1.5.20) **is** pedal firmware 1.3.83: `fw_version.h` says so. Watch the numbers: v1.5.20 is app version and 1.3.83 is firmware version.

## Commands that firmware 1.3.83 supports and board does not use

All are editor commands (require role 1). They are in the pedal's own command table
of tag v1.5.20.

| Cmd | What it does | Where used in app |
|---|---|---|
| `0x0E` | Hardware report and LED color order | Firmware tab |
| `0x19` / `0x1A` | Read and write per-type settings memory | When changing block type |
| `0x2E` / `0x2F` | Read-only flash backup | Firmware step 2 |
| `0x34` | Extended footswitch cycle (22 bytes: count, LED mode, 4 bank colors, 16 slots) | Editor bar |
| `0x45` / `0x47` | Write pedal flash | Firmware steps 2 and 3 |
| `0x51` | USB audio (mode and stats) | Audio panel |
| `0x55` / `0x56` | Names, lengths and weights of slot's captures and IR, and their download | Import from pedal |
| `0x58` / `0x5A` / `0x5C` | Read Dynamic EQ, NAM calibration and cuts from a slot | Editors |
| `0x7F` | `R U N` starts installed firmware; `S D P` restarts to bootloader | Firmware tab |

Capture and IR upload commands still to verify on tag v1.5.20
(`0x10` to `0x17`): version 1.4.1 table has them, but we haven't looked at 1.3.83's.

## Rules

1. Nothing invented: every command comes from pedal firmware or app code.
2. `0x7F` as destination means "the sounding preset".
3. `arg1` bits of a MIDI entry carry tap/hold in bits 1-2.
4. A change made from the board counts as made on the pedal: with autosave active it writes to flash.
