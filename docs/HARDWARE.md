# Hardware

Lo que hay verificado y de dónde sale. Cada fila lleva su evidencia; lo que falta está en
la tabla de pendientes. Nada especulativo.

## La placa

Waveshare **ESP32-S3-Touch-LCD-4.3B** (SKU 28141), montada en una carcasa DIY
Pirate MIDI / Polar Max V1; por eso el perfil de build es `sdkconfig.pirate43B`.

> Ojo: Waveshare tiene dos placas casi iguales. La **4.3** (sin B) lleva dos puertos USB-C
> y alimentación de 5 V, y **no** es la recomendada. La **4.3B** lleva un USB-C y regleta
> de 9 V; es la que usa este proyecto
> (`firmware/HardwarePlatform_Waveshare4.3B.md`).

## Confirmado

| Qué | Valor | Evidencia |
|---|---|---|
| Módulo | ESP32-S3-WROOM-1-N16R8 | wiki de Waveshare |
| CPU | Xtensa LX7 de dos núcleos a 240 MHz | wiki; `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240` en `sdkconfig.pirate43B` |
| SRAM / ROM del chip | 512 KB / 384 KB (especificación del chip, **no** es la RAM libre) | wiki de Waveshare |
| Flash | 16 MB, modo QIO en el build | `CONFIG_ESPTOOLPY_FLASHSIZE_16MB`, `CONFIG_ESPTOOLPY_FLASHMODE_QIO` |
| PSRAM | 8 MB, octal, a 80 MHz | `CONFIG_SPIRAM_MODE_OCT`, `CONFIG_SPIRAM_SPEED_80M` (`sdkconfig.defaults.esp32s3`) |
| Pantalla | 4,3", 800×480, RGB paralelo, 65 K colores | wiki; `esp_lcd_new_rgb_panel` en `platform_ws43.c` |
| Controlador de LCD | ST7262, según la lista de datasheets de la wiki; el firmware usa el panel RGB genérico de ESP-IDF (sin secuencia de inicialización propia) | wiki de Waveshare; `platform_ws43.c` |
| Táctil | GT911 por I2C, 5 puntos, con interrupción; el reset del táctil va por el CH422G | wiki; `esp_lcd_touch_gt911`, `GT911_CONFIG_SIZE` en `platform_ws43.c` |
| Expansor de E/S | CH422G (I2C) | `CH422G.h/.c`, `platform_ws43.c` |
| USB | Un USB-C (host; alimenta el pedal por VBUS); USB-UART CH343 en la placa | wiki; `HardwarePlatform_Waveshare4.3B.md` |
| Alimentación | 9 V DC, mínimo 1 A, en regleta de tornillos (regla del proyecto) | `HardwarePlatform_Waveshare4.3B.md`, `README.md` |
| Otros periféricos de la placa | CAN (TJA1051), RS485, ranura TF, I2C | wiki de Waveshare |
| Bluetooth | BLE 5, antena de la placa; pila Bluedroid | wiki; `CONFIG_BT_ENABLED` en `sdkconfig.defaults` |
| MIDI por TRS (opcional) | UART1 a 31250 baudios, TX GPIO 44, RX GPIO 43, activado en `pirate43B`; necesita hardware externo (FeatherWing de MIDI + adaptador TTL-RS485) | `sdkconfig.pirate43B`; `HardwarePlatform_Waveshare4.3B.md` |
| Particiones (16 MB) | nvs `0x9000`/16 K, otadata `0xd000`/8 K, phy_init `0xf000`/4 K, app `0x10000`/5000 K, skins `0x4f2000`/10 M | `firmware/source/partitions_16MB.csv` |
| Wi-Fi | 2,4 GHz; `wifi_config_init()` se llama en `main.c`; el fork trae servidor web de configuración (`wifi_config.c`) | wiki; `main.c` |
| Pedal | IK ToneX One con firmware OpenRig 1.3.83; se conecta al USB-C de la placa (VID `1209`, PID `A201`) | `tools/openrig-upstream.json`; `usb_comms.c` |

## Pendiente de verificar en placa

| Qué | Por qué importa |
|---|---|
| Revisión exacta de la placa y serigrafía del módulo | Para citar el hardware en un release |
| Rango real de la entrada de alimentación (la FAQ de la wiki habla de 7–36 V; el proyecto manda 9 V) | La regla de 9 V viene de la documentación de Builty; no la cambies sin medir |
| Consumo de la placa y del pedal juntos | Dimensionar la fuente |
| RAM interna y PSRAM libres en ejecución | Ver [PERFORMANCE.md](PERFORMANCE.md) |
| Controlador de LCD real de esta unidad (ST7262 según Waveshare) | El firmware no lo toca, pero conviene saberlo |
| Ranura TF: ¿usable desde este firmware? | El almacén propio (NAM/IR, backups) está pendiente y depende de ella |
| Entradas de footswitch aisladas (DI0/DI1) y expansor SX1509 | Solo si se usan footswitches externos |
| Si el servidor web de configuración arranca en el build OpenRig | Ver [../SECURITY.md](../SECURITY.md) |

## Limitaciones conocidas

- La RAM interna va justa: el bloque DMA más grande decide si el host USB enumera el
  pedal (see [00-status.md](00-status.md) and [PERFORMANCE.md](PERFORMANCE.md)).
- El USB-C de la placa alimenta el pedal: nunca una segunda fuente USB en el ToneX.
- El pedal tiene un solo puerto USB: con la placa puesta no va la app.
- Sin almacén propio: subir NAM/IR o hacer backup está pendiente.
- `CONFIG_TONEX_CONTROLLER_ENABLE_MIDI_THRU=n` en `pirate43B`: el MIDI por TRS no
  reenvía lo que llega por USB.
