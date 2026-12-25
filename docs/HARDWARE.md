# Hardware

What is verified and where it comes from. Each row carries its evidence; what is missing is in the pending table. Nothing speculative.

## The Board

Waveshare **ESP32-S3-Touch-LCD-4.3B** (SKU 28141), mounted on DIY Pirate MIDI / Polar Max V1 case; so the build profile is `sdkconfig.pirate43B`.

> Note: Waveshare has two very similar boards. The **4.3** (without B) has two USB-C ports and 5V power, and **is not** recommended. The **4.3B** has one USB-C and 9V terminal; this is the one this project uses
> (`firmware/HardwarePlatform_Waveshare4.3B.md`).

## Confirmed

| What | Value | Evidence |
|---|---|---|
| Module | ESP32-S3-WROOM-1-N16R8 | Waveshare wiki |
| CPU | Dual-core Xtensa LX7 at 240 MHz | wiki; `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240` in `sdkconfig.pirate43B` |
| SRAM / ROM | 512 KB / 384 KB (chip specification, **not** free RAM) | Waveshare wiki |
| Flash | 16 MB, QIO mode in build | `CONFIG_ESPTOOLPY_FLASHSIZE_16MB`, `CONFIG_ESPTOOLPY_FLASHMODE_QIO` |
| PSRAM | 8 MB, octal, at 80 MHz | `CONFIG_SPIRAM_MODE_OCT`, `CONFIG_SPIRAM_SPEED_80M` (`sdkconfig.defaults.esp32s3`) |
| Screen | 4.3", 800×480, parallel RGB, 65 K colors | wiki; `esp_lcd_new_rgb_panel` in `platform_ws43.c` |
| LCD Controller | ST7262, per wiki datasheet list; firmware uses ESP-IDF generic RGB panel (no custom init sequence) | Waveshare wiki; `platform_ws43.c` |
| Touch | GT911 via I2C, 5 points, with interrupt; touch reset via CH422G | wiki; `esp_lcd_touch_gt911`, `GT911_CONFIG_SIZE` in `platform_ws43.c` |
| GPIO Expander | CH422G (I2C) | `CH422G.h/.c`, `platform_ws43.c` |
| USB | One USB-C (host; powers pedal via VBUS); USB-UART CH343 on board | wiki; `HardwarePlatform_Waveshare4.3B.md` |
| Power | 9V DC, min 1A, screw terminal (project rule) | `HardwarePlatform_Waveshare4.3B.md`, `README.md` |
| Other Board Peripherals | CAN (TJA1051), RS485, TF slot, I2C | Waveshare wiki |
| Bluetooth | BLE 5, board antenna; Bluedroid stack | wiki; `CONFIG_BT_ENABLED` in `sdkconfig.defaults` |
| TRS MIDI (optional) | UART1 at 31250 baud, TX GPIO 44, RX GPIO 43, enabled in `pirate43B`; needs external hardware (MIDI FeatherWing + TTL-RS485 adapter) | `sdkconfig.pirate43B`; `HardwarePlatform_Waveshare4.3B.md` |
| Partitions (16 MB) | nvs `0x9000`/16 K, otadata `0xd000`/8 K, phy_init `0xf000`/4 K, app `0x10000`/5000 K, skins `0x4f2000`/10 M | `firmware/source/partitions_16MB.csv` |
| Wi-Fi | 2.4 GHz; `wifi_config_init()` called in `main.c`; fork brings config web server (`wifi_config.c`) | wiki; `main.c` |
| Pedal | IK ToneX One with OpenRig firmware 1.3.83; connects to board USB-C (VID `1209`, PID `A201`) | `tools/openrig-upstream.json`; `usb_comms.c` |

## Pending Verification on Board

| What | Why it matters |
|---|---|
| Exact board revision and module silkscreen | To cite hardware in a release |
| Real power input range (wiki FAQ says 7–36 V; project uses 9 V) | 9V rule comes from Builty documentation; do not change without measuring |
| Board + pedal power consumption | Size the power supply |
| Internal RAM and PSRAM free at runtime | See [PERFORMANCE.md](PERFORMANCE.md) |
| Real LCD controller for this unit (ST7262 per Waveshare) | Firmware doesn't touch it, but good to know |
| TF slot: usable from this firmware? | Own storage (NAM/IR, backups) pending and depends on it |
| Isolated footswitch inputs (DI0/DI1) and SX1509 expander | Only if using external footswitches |
| If config web server starts in OpenRig build | See [../SECURITY.md](../SECURITY.md) |

## Known Limitations

- Internal RAM is tight: largest DMA block decides if USB host enumerates the
  pedal (see [00-status.md](00-status.md) and [PERFORMANCE.md](PERFORMANCE.md)).
- Board USB-C powers the pedal: never a second USB source on ToneX.
- Pedal has one USB port: with board connected the app cannot run.
- No own storage: upload NAM/IR or backup pending.
- `CONFIG_TONEX_CONTROLLER_ENABLE_MIDI_THRU=n` in `pirate43B`: TRS MIDI does not forward what arrives over USB.


