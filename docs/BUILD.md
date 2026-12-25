# Compilar

## Requisitos

- [ESP-IDF v6.0.2](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32s3/get-started/index.html).
  El equipo actual lo tiene en `C:\esp\v6.0.2`.
- Python 3 y Git.
- Para los tests de host: `pip install ziglang` (los compila `python -m ziglang cc`).
- En Windows, carpeta de build corta (`C:\t\p43`): las rutas largas rompen la línea de
  comandos.

## El código fuente

`firmware/` es un clon del fork (rama `openrig-local`). Si no existe:
`powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1`.

## Primer build (crea `C:\t\p43`)

```powershell
cd firmware\source
idf.py -B C:\t\p43 -DSDKCONFIG=C:\t\p43\sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.pirate43B" set-target esp32s3 build
```

## Builds incrementales

```powershell
tools\build-fork-fast.bat               # ≈35 s; mira el final del log:
                                         # "Project build complete" o "FAILED"
tools\build-fork-fast.bat reconfigure    # solo al cambiar Kconfig: regenera el sdkconfig
```

## Verificarlo todo

```powershell
tools\check.ps1            # build + tests de host + compatibilidad con la etiqueta fijada
tools\check.ps1 -NoBuild   # solo tests de host + compatibilidad
```

`check.ps1` compila y corre los tres tests de host (protocolo, sesión, pulsación) y
`tools/check_compat.py`, que compara lo que la placa da por hecho contra la etiqueta de
OpenRig fijada en `tools/openrig-upstream.json` (lee del clon de `references/` con
`git show <tag>:<fichero>`, nunca del árbol de trabajo).

## Configuración (`sdkconfig.pirate43B`)

- Plataforma `WAVESHARE_43B`; ruta OpenRig activada
  (`CONFIG_TONEX_CONTROLLER_OPENRIG_CONTROLLER`), sesión de editor con rol 1.
- 240 MHz, flash de 16 MB, PSRAM octal, tabla `partitions_16MB.csv`.
- MIDI TRS por UART1 (31250 baudios, TX 44, RX 43); `MIDI_THRU` apagado.
- Skins de amplificador y pedal activados (`CONFIG_TONEX_CONTROLLER_SKINS_*`).

## Reglas

- `-Werror` activo: un build con warnings está roto.
- Espera el build **por proceso** (así lo hace `check.ps1`), no con un `sleep` fijo.
- No cambies la configuración de build sin justificarlo en el PR.

## CI

No hay CI todavía, y es deliberado: los tests de host y la comprobación de compatibilidad
necesitan `firmware/` y `references/openrig-tonex-one`, que están fuera de este
repositorio (clones ignorados) y el firmware no está publicado. Cuando el fork se
publique, se puede montar un flujo que clone ambos y corra los tests de host. TODO.

## No verificado

- Build en Linux/macOS: solo se ha construido en Windows.
