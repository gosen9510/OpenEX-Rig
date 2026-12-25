# MIDI in the app, and how the board replicates it

Written from `tonex-one/software/app/src/midi_surface/`, `pod-midi/src/router.rs`, `pod-midi/src/map.rs`, `core/crates/openrig-core/src/fx_card/picker.rs` and `core/crates/openrig-midi/src/bluetooth/packet.rs` (tag v1.5.20).

## App chain

```
Chocolate (BLE-MIDI) → phone (OpenRig) → SysEx over USB → ToneX
                            ▲                              │
                            └──────── estado (0x73) ───────┘
```

The phone is the pedal's **USB host** and opens an editor session with `PING` or `HELLO` role 1.

## What the app does with each message

`midi_surface/mod.rs` → `handle_from(device.key(), msg, now)`:

1. The port decides **which map** to send: wired uses `self.pedal` (the pedal's map); a Bluetooth uses `w.map`, **its own**.
2. The map (`Router::handle_tonex`) returns `Vec<TonexAction>`.
3. `tonex.rs: apply_midi_action` converts each action into an intent → **SysEx**.

The module itself says: *"The wired controller's map is the pedal's: it goes to the pedal's own mapping table… Bluetooth controllers' maps run in the app only."*

**The app never forwards raw MIDI.** It translates and sends SysEx.

## The two maps

| Map | Lives where | For whom |
|---|---|---|
| Pedal's | In the pedal (`0x36`, 64 entries) | A controller **plugged into the pedal** |
| App's | In the app (one JSON per controller) | Each **Bluetooth** controller |

The app uploads the wired map to the pedal "just in case", for when that controller is plugged into the pedal.

## Learn

- Destination map is the controller's that **sends first**.
- Waits in `Router::pending_learn` until a control arrives.
- Conflicts: *"CC 64 (ch 1) is already assigned: replace, add or tap / hold?"*. "Add" is another entry with same control and different function (firmware updates by control + function + arg0).
- With 64 entries: *"The pedal's MIDI memory is full"*.
- Status bar shows learn in progress.

## Tap and hold

`arg1` bits 1..2 of a button entry: **0** press, **1** tap (on release before 0.6 s), **2** hold (after 0.6 s). With that a button does two things: tap = tap tempo, hold = tuner.

Only makes sense for button actions; for continuous ones the value commands.

## LEDs

`show_lights(state)`: for each connected controller, light messages from **its** map, only changes, and they go out over BLE. State comes from pedal dump (`TonexLedState`).

## BLE-MIDI 1.0

MIDI characteristic packet: header `0b10hh_hhhh`, and before each status byte a timestamp `0b1lll_llll`. Running status exists, and a SysEx can be split across multiple packets; closing `F7` has its own timestamp.

## The board

| Piece | Status |
|---|---|
| USB host and editor session | same as app |
| Bluetooth central (scan and connect) | already in `midi_control.c` |
| Board's own map (NVS) | like app's for Bluetooth |
| Translation of 26 actions to SysEx | `openrig_router.c` |
| Learn pointing to a concrete target | from a parameter, a Global card or a preset |
| Controller LEDs | **pending** |
