# Flashear

La placa ya lleva el bootloader, la tabla de particiones y los datos OTA de la imagen
`V2.5.0.2_PirateMidi_PolarMax` de Builty: lo normal es flashear **solo la app**.

## Solo la app (lo habitual)

Desde `C:\t\p43` (ahí deja `tools\build-fork-fast.bat` el `TonexController.bin`):

```powershell
python -m esptool --chip esp32s3 --port COM3 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-size 16MB --flash-freq 80m 0x10000 TonexController.bin
```

- Hay binarios de esptool en `builds\esptool-windows-amd64\` (no se publican), o
  `pip install esptool`.
- Si esptool no entra solo en modo descarga: mantén **BOOT**, pulsa **RESET**, suelta BOOT.
- Nota: el comando flashea `--flash-mode dio` mientras el sdkconfig compila QIO. Es el
  comando con el que el proyecto funciona; no lo cambies sin probarlo en placa.

## Flashear todo (primera vez, o si cambia la tabla de particiones)

```powershell
python -m esptool --chip esp32s3 --port COM3 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-size 16MB --flash-freq 80m 0x0 bootloader\bootloader.bin 0x8000 partition_table\partition-table.bin 0xd000 ota_data_initial.bin 0x10000 TonexController.bin
```

En la rama `openrig-min` no hay imagen de skins: la partición `skins` queda reservada y sin usar.
La rama `openrig-local` conserva las skins.

> **Rama `openrig-min`:** la tabla cambió (dos apps de 3 MB y `library`). La primera vez hay que
> flashear **todo**. `nvs` no se mueve, así que los ajustes guardados se conservan.

## Tabla de particiones (16 MB)

| Partición | Offset | Tamaño |
|---|---|---|
| nvs | 0x9000 | 16 K |
| otadata | 0xd000 | 8 K |
| phy_init | 0xf000 | 4 K |
| ota_0 (app) | 0x10000 | 3 M |
| ota_1 (app) | 0x310000 | 3 M |
| library (littlefs) | 0x610000 | 10176 K |

## Volver atrás

El README del fork (`firmware/README.md`, sección «Rollback to stock Builty») trae el
comando para restaurar la imagen original de Builty. Guárdala **antes** de experimentar:
ver `firmware/OpenRigPOC.md`.

## Seguridad

- Alimenta la placa solo con 9 V (mínimo 1 A, buena calidad, tierras unidas).
- El USB-C de la placa da corriente al pedal: nunca una segunda fuente USB en el ToneX.
- Flashear escribe la flash de la **placa**, no la del pedal. Los cambios que hace el
  controlador **sí** cuentan como cambios hechos en el pedal y, con auto-guardado, se
  escriben en su flash.

## No verificado

- Los comandos de flasheo están sacados del `README.md` y de la documentación del fork.
  Este trabajo de documentación no ha flasheado ninguna placa.
