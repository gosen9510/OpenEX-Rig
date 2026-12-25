# Third-party licenses

Inventory of third-party code and assets that end up in, or are required to build, the
firmware, plus development-only tools. License texts are not copied here; each entry says
where its license lives. Verified in this working copy on 2026-12-22.

The firmware is a separate git clone (`firmware/`, branch `openrig-local`); paths below
are relative to it.

## Build framework

| Component | Version | License | Copyright | Where |
|---|---|---|---|---|
| ESP-IDF, incl. the Bluedroid BLE stack | v6.0.2 | Apache-2.0 | Espressif Systems (Shanghai) CO LTD | Not vendored; resolved at build time (installed under `C:\esp\v6.0.2`). ESP-IDF bundles its own third-party components under their own licenses |

## Graphics

| Component | Version | License | Copyright | Where |
|---|---|---|---|---|
| LVGL | 8.3.11 (local component per `dependencies.lock`) | MIT | Copyright (c) 2021 LVGL Kft | `source/components/lvgl__lvgl/LICENCE.txt` |
| Montserrat fonts (bundled with LVGL) | sizes 20, 24, 30, 34, 36, 40, 42, 48 enabled in `sdkconfig.defaults` | SIL Open Font License 1.1 | The Montserrat Project Authors | TODO: the OFL notice file was not located inside the vendored LVGL copy; the claim currently rests on the project `NOTICE` and the upstream `tonex-rig` NOTICE |

## ESP-IDF managed components (resolved for esp32s3 per `source/dependencies.lock`)

| Component | Version | License |
|---|---|---|
| espressif/cmake_utilities | 0.5.3 | Apache-2.0 (`license.txt`) |
| espressif/esp_io_expander | 1.2.1 | Apache-2.0 |
| espressif/esp_io_expander_tca9554 | 2.0.3 | Apache-2.0 |
| espressif/esp_lcd_axs15231b | 2.1.1~1 | Apache-2.0 |
| espressif/esp_lcd_sh8601 | 2.0.1~1 | Apache-2.0 |
| espressif/esp_lcd_st7701 | 2.0.3 | Apache-2.0 |
| espressif/esp_lcd_st7796 | 1.5.0 | Apache-2.0 |
| espressif/esp_lcd_touch | 1.2.1 | Apache-2.0 |
| espressif/esp_lcd_touch_cst816s | 1.1.2 | Apache-2.0 |
| espressif/esp_lcd_touch_gt911 | 1.2.2 | Apache-2.0 |
| espressif/jsmn | 1.1.0 | MIT — Copyright (c) 2010 Serge A. Zaitsev |
| espressif/json_generator | 1.2.0 | Apache-2.0 |
| espressif/json_parser | 1.0.3 | Apache-2.0 |
| espressif/mdns | 1.16.1 | Apache-2.0 |

Each ships its license in `source/managed_components/<name>/license.txt` or `LICENSE`.
Not every component is used by the `pirate43B` build (which drives the 4.3B RGB panel
and the GT911 touch); this is what the manifest resolves.

## Vendored components (`source/components/`)

| Component | License | Copyright | Where |
|---|---|---|---|
| espressif__usb | Apache-2.0 (1.6.1 per lock) | Espressif (SPDX headers, 2015–2026) | `LICENSE` |
| espressif__esp_lcd_gc9107 | Apache-2.0 | Espressif | `license.txt` |
| espressif__usb_host_cdc_acm | Apache-2.0 | Espressif | `LICENSE` |
| usb_host_midi | Apache-2.0 | SPDX headers: 2015–2025 Espressif (derived from the Espressif USB host stack) | File headers; no separate license file |
| esp_lcd_touch_cst328 | **TODO: no license file found** — verify origin and license before any distribution | ? | — |
| esp_lcd_touch_ft6336 | **TODO: no license file found** — verify origin and license before any distribution | ? | — |
| lvgl__lvgl | MIT | LVGL Kft | `LICENCE.txt` |

## Other bundled code

| Component | License | Copyright | Where |
|---|---|---|---|
| minimidi | MIT | Copyright (c) 2019 Thorsten Klose (tk@midibox.org) | `firmware/minimidi/source/LICENSE` |

## Development-only tools (not distributed with the firmware)

| Tool | License | Notes |
|---|---|---|
| esptool (Windows binaries in `builds/esptool-windows-amd64/`) | Apache-2.0 (LICENSE bundled) | Local only; `builds/` is gitignored and will not be published |
| Python 3 | PSF License | Host tests and tooling |
| Zig compiler via `pip install ziglang` | MIT (per upstream Zig) — TODO: confirm the exact license of the PyPI `ziglang` package wrapper | Used by `tools/check.ps1` to compile the host tests |
| Git | GPLv2 with linking exception | Cloning and provenance checks |

## Hardware (no software redistributed)

- Waveshare ESP32-S3-Touch-LCD-4.3B board, M-VAVE Chocolate (BLE-MIDI controller),
  IK Multimedia ToneX One. Named for compatibility description only; see the trademark
  notes in [LICENSE_COMPLIANCE.md](LICENSE_COMPLIANCE.md).

## Excluded from this project's license

- IK Multimedia amplifier/pedal skin images in `firmware/skins_png/` and
  `firmware/source/skin_images/`: property of IK Multimedia according to the upstream
  `README-Builty.md`; not covered by Apache-2.0 here; must not be published.
