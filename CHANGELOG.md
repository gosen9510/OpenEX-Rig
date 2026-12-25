# Changelog

Notable changes to this repository (docs + tools). The firmware has its own git history
in the `firmware/` clone (branch `openrig-local`), which is not published yet; its
milestones are recorded below as history.

No releases or tags exist yet (`git tag` is empty). Version numbers will start with the
first release. Format based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- Mode choice screen (boot): OpenEX | RIG logo on top, the tagline `Controller for OpenRig FW on TONEX ONE`,
  two cards (OpenEX and Tonex Rig, each with a short description and `TAP TO OPEN`), a countdown and
  `by gosen9510`. Logos keep their transparency (RGB565 + alpha) via `firmware/source/main/shared/openrig_logos.py`
  (not tested on board).
- Legal foundation: `LICENSE` (Apache-2.0), `NOTICE`, `AUTHORS.md`, and `docs/legal/`
  (upstream attribution, third-party licenses, compliance checklist).
- Community files: `CONTRIBUTING.md`, `SECURITY.md`, `.github/ISSUE_TEMPLATE/`
  (bug report, feature request), `.github/PULL_REQUEST_TEMPLATE.md`.
- Repository hygiene: `.editorconfig`, `.gitattributes`.
- Documentation set: `docs/PROJECT_OVERVIEW.md`, `docs/ARCHITECTURE.md`,
  `docs/HARDWARE.md`, `docs/BUILD.md`, `docs/FLASHING.md`, `docs/PERFORMANCE.md`,
  `docs/UI_UX_GUIDELINES.md`, `docs/ROADMAP.md`, `docs/DEVELOPMENT_LOG.md`.

### Fixed (firmware, not tested on board)

- Songs mode: a Bluetooth connection or message no longer uses the missing control queue.
- Songs mode: the MIDI router is enabled again and its hold gesture is ticked.
- Songs mode: learn screen for the Bluetooth controller (`Menu` > `MIDI controller`).
- `tools/gen_catalog.py` writes the catalog to its new path.
### Changed (firmware, not tested on board)

- Editor: block knobs show real units; stepped knobs (Drop Tune and others) snap to real positions.
- Editor: delay and reverb wet cut frequencies now match the pedal's curve.

- Editor: option buttons, step buttons and numeric keypad replace sliders for choices and whole numbers.
- Editor: overlapping controls fixed; `EXT CYCLE` rows show their real names; tone settings inside their blocks.

- Editor: MIDI map bottom row no longer clipped or covered; Stage chain caption and LED mode names fit.
- Editor: EQ low and high cuts in Hz, with numeric keypad.
- Editor: the EQ response curve drew random lines (points kept in a dead stack buffer).
- Editor: the block editor uses the same CLOSE button as the other panels.
- Editor: fixed header on the five views (preset, BPM, pedal and Bluetooth state, UNDO, REDO, SAVE); taller bottom bar.
- Editor: the DELAY & REVERB TONE panel and its Stage button are gone; each setting is in the EXTRA of its block.
- PC simulator of the Editor UI with screen captures (`tools/ui_sim.py`).

### Removed

- Firmware branch `openrig-min`: other hardware platforms, Valeton GP5, stock IK ToneX
  drivers, skin images and other-board artifacts. See `docs/audits/CODEBASE_AUDIT.md`.

### Fixed

- Documentation said "LVGL 9"; the vendored library is LVGL 8.3.11
  (`firmware/source/components/lvgl__lvgl/lvgl.h`, `dependencies.lock`). Corrected in
  `AGENTS.md`, `.cursorrules`, `.github/copilot-instructions.md` and `docs/00-status.md`.

### Notes

- CI is intentionally not configured yet: the host tests and the compatibility check
  need the `firmware/` clone, which is gitignored in this repository and not published.
  See `docs/BUILD.md`.

## History (pre-foundation, from git history)

Dates are commit dates. Root-repo commits on `main`; firmware commits on `openrig-local`.

| Date | Repo | Milestone |
|---|---|---|
| 2026-12-13 | firmware | Fork base: buzzyc's `TonexOneController-OpenRig` head `46c901c` (v0.1.0 prerelease) |
| 2026-12-19 | — | Phase 0 complete: ESP-IDF v6.0.2 installed, first build of the fork, pedal confirmed on OpenRig v1.5.20 / firmware 1.3.83 (`docs/05-roadmap.md`) |
| 2026-12-20 | root | Repository created with docs and tools (`5d31125`), then drift detector, feature inventory, roadmap and MIDI model docs (28 commits) |
| 2026-12-20 | firmware | OpenRig layer: editor session, protocol, UI, MIDI router, host tests (`13e4247`); catalog regenerated from tag v1.5.20; feature work A1–A24 (meters, spectrum, EQ nodes, 4-Tap timeline, extended cycle, swap, Dual Delay, snapshots, deep undo, A/B mapping, press modes, studio presets, drafts) |
| 2026-12-21 | firmware | MIDI processing moved out of the Bluetooth task (`86cd7ef`); boot-RAM and USB/MIDI robustness work (`e2193b0`); panic trace and crash record (`0c37172`) |
| 2026-12-21 | root | `tools\check.ps1` green: firmware build, three host tests, compatibility check against tag v1.5.20 |

Test status (as recorded in `README.md` on 2026-12-21): everything new is **untested on
hardware**; the path with the pedal and the Bluetooth controller only shows up with the
physical rig.
