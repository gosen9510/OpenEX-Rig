# Flash

The board already has the bootloader, partition table, and OTA data from the
`V2.5.0.2_PirateMidi_PolarMax` Builty image: normally flash **app only**.

## App Only (usual)

From `C:\t\p43` (where `tools\build-fork-fast.bat` leaves `TonexController.bin`):

```powershell
python -m esptool --chip esp32s3 --port COM3 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-size 16MB --flash-freq 80m 0x10000 TonexController.bin
```

- esptool binaries are in `builds\esptool-windows-amd64\` (not published), or
  `pip install esptool`.
- If esptool does not enter download mode: hold **BOOT**, press **RESET**, release BOOT.
- Note: the command flashes `--flash-mode dio` while sdkconfig builds with QIO. It is the
  command the project works with; do not change without testing on hardware.

## Flash Everything (first time, or if partition table changes)

```powershell
python -m esptool --chip esp32s3 --port COM3 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-size 16MB --flash-freq 80m 0x0 bootloader\bootloader.bin 0x8000 partition_table\partition-table.bin 0xd000 ota_data_initial.bin 0x10000 TonexController.bin
```

On branch `openrig-min` there is no skins image: partition `skins` remains reserved and unused.
Branch `openrig-local` keeps skins.

> **Branch `openrig-min`:** the table changed (two apps of 3 MB and `library`). The first time
> you must flash **everything**. `nvs` does not move, so saved settings are kept.

## Partition Table (16 MB)

| Partition | Offset | Size |
|---|---|---|
| nvs | 0x9000 | 16 K |
| otadata | 0xd000 | 8 K |
| phy_init | 0xf000 | 4 K |
| ota_0 (app) | 0x10000 | 3 M |
| ota_1 (app) | 0x310000 | 3 M |
| library (littlefs) | 0x610000 | 10176 K |

## Rollback

The fork README (`firmware/README.md`, section «Rollback to stock Builty») has the
command to restore the original Builty image. Save it **before** experimenting:
see `firmware/OpenRigPOC.md`.

## Safety

- Power the board only with 9 V (minimum 1 A, good quality, common ground).
- The board USB-C powers the pedal: never a second USB source on ToneX.
- Flashing writes to the flash of the **board**, not the pedal. Changes made by the
  controller **do** count as changes made to the pedal and, with auto-save, are
  written to its flash.

## Not Verified

- Flash commands are taken from the `README.md` and fork documentation. This
  documentation work has not flashed any board.



