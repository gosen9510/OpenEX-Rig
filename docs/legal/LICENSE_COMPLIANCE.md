# License compliance

How this project complies with the licenses it inherits, and what may or may not be
redistributed. Verified in this working copy on 2026-12-22.

> This is a statement of licensing and attribution prepared by the project authors.
> It is not legal advice.

## Licensing summary

| Part | License | File |
|---|---|---|
| Root repository (docs, tools) | Apache-2.0 | `LICENSE` |
| Firmware (`firmware/`, branch `openrig-local`) | Apache-2.0 (inherited from upstream, kept) | `firmware/LICENSE` |
| Data derived from OpenRig | MIT (source license); notice retained in-file | see below |

No GPL, LGPL or AGPL component was found in the build dependency set
(see [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)), so there is no copyleft
conflict with Apache-2.0 distribution. Two vendored touch components still need their
license verified (see the TODOs there).

## Apache-2.0 obligations (inherited code: Builty / buzzyc)

| Requirement (Apache-2.0 §4) | Status | Evidence |
|---|---|---|
| (a) Give recipients a copy of the License | Met | `LICENSE` in the root repo and in `firmware/` |
| (b) Cause modified files to carry prominent notices of change | Partially met | Changes are described in `NOTICE`, in git history and in this repo's docs. Inherited files keep their original headers but carry no per-file "modified by" note. TODO: decide before publishing the firmware repo |
| (c) Retain all copyright/attribution notices in source | Met | Headers verified: Greg Smith (2024/2025), Zolfer Figueiredo (2026), Espressif SPDX headers |
| (d) Reproduce the upstream NOTICE file if one exists | N/A | Neither `Builty/TonexOneController` nor `buzzyc/TonexOneController-OpenRig` ships a NOTICE file (verified with `git cat-file -t`) |

## MIT obligations (OpenRig data)

| Requirement | Status | Evidence |
|---|---|---|
| Include the copyright and permission notice in copies or substantial portions | Met | MIT headers retained in `openrig_catalog.c` and `openrig_fx_presets.c` |

Protocol constants and documentation are derived from reading OpenRig sources; the facts
themselves are not claimed under MIT, but the derivation is documented in
[UPSTREAM_ATTRIBUTION.md](UPSTREAM_ATTRIBUTION.md).

## Redistribution boundaries

| Artifact | May be published? | Condition |
|---|---|---|
| Root repository (this repo: docs + tools) | Yes | Under Apache-2.0 with `NOTICE`. Contains no third-party binaries |
| `firmware/` source (branch `openrig-local`) | **Blocked** | Contains IK Multimedia skin images in `skins_png/` and `source/skin_images/` (property of IK Multimedia per `README-Builty.md`). Do not publish until they are removed from the published tree or cleared |
| Prebuilt `.bin` images (`builds/`, fork `Releases/`) | No | Third-party binaries; Builty images embed the IK artwork |
| OpenRig pedal firmware / IK stock pedal firmware | Never | This project does not modify or redistribute pedal firmware |
| `references/`, `rig/`, `builds/` | Never | Local research clones and downloaded binaries, gitignored in the root repo |

## Trademarks

TONEX is a registered trademark of IK Multimedia Production Srl. Waveshare, M-VAVE,
Pirate MIDI / Polar Max, LVGL and Espressif names belong to their owners. All are used
nominatively, to describe compatibility. No affiliation or endorsement is claimed (see
`README.md` and `NOTICE`).

## Open questions for human review

1. **IK skin images** — the single blocker for publishing the firmware repo. Options:
   strip `skins_png/` and `source/skin_images/` from the published tree (the
   `CONFIG_TONEX_CONTROLLER_SKINS_*` options would need review), keep the repo private,
   or obtain permission. Decision belongs to the copyright holder.
2. **Copyright holder identity** — `LICENSE`/`NOTICE` name the handle `gosen9510`. Decide
   the exact holder wording (handle, real name, or entity).
3. **Security contact** — confirm the email before it is published in `SECURITY.md`.
4. **Per-file change notices** — decide whether inherited modified files get "modified by"
   notes, or whether `NOTICE` + git history suffices.
5. **Vendored touch components without a license file** — `esp_lcd_touch_cst328`,
   `esp_lcd_touch_ft6336` (see [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)).
   Verify origin and license before any distribution.
6. **Montserrat OFL notice** — locate the OFL text inside the vendored LVGL copy (or cite
   the upstream source) before the first release.
7. **CI toolchain** — the `ziglang` PyPI package license needs confirmation if CI is ever
   added (development-only use today).

## Keeping compliance after changes

- Modified inherited code: keep headers, describe changes in `NOTICE`/PR.
- New OpenRig data: regenerate with `tools/gen_catalog.py`, which carries the MIT notice.
- New dependencies: add them to [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) with
  the license file path; reject copyleft code without discussion.
- Before a release: re-run this checklist over the actual published tree.
