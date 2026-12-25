# Build

## Requirements

- [ESP-IDF v6.0.2](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32s3/get-started/index.html).
  Current setup has it at `C:\esp\v6.0.2`.
- Python 3 and Git.
- For host tests: `pip install ziglang` (builds them via `python -m ziglang cc`).
- On Windows, use a short build folder (`C:\t\p43`): long paths break the command line.

## Source Code

`firmware/` is a clone of the fork (branch `openrig-local`). If it does not exist:
`powershell -ExecutionPolicy Bypass -File tools\sync-references.ps1`.

## First Build (creates `C:\t\p43`)

```powershell
cd firmware\source
idf.py -B C:\t\p43 -DSDKCONFIG=C:\t\p43\sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.pirate43B" set-target esp32s3 build
```

## Incremental Builds

```powershell
tools\build-fork-fast.bat               # ~35 s; check the log end:
                                         # "Project build complete" or "FAILED"
tools\build-fork-fast.bat reconfigure    # only when changing Kconfig: regenerates sdkconfig
```

## Verify Everything

```powershell
tools\check.ps1            # build + host tests + compatibility check against pinned tag
tools\check.ps1 -NoBuild   # host tests + compatibility only
```

`check.ps1` builds and runs three host tests (protocol, session, press) and
`tools/check_compat.py`, which compares what the board assumes against the OpenRig tag
pinned in `tools/openrig-upstream.json` (reads from the clone in `references/` using
`git show <tag>:<file>`, never the working tree).

## Configuration (`sdkconfig.pirate43B`)

- Platform `WAVESHARE_43B`; OpenRig path enabled
  (`CONFIG_TONEX_CONTROLLER_OPENRIG_CONTROLLER`), editor session with role 1.
- 240 MHz, flash of 16 MB, octal PSRAM, table `partitions_16MB.csv`.
- TRS MIDI via UART1 (31250 baud, TX 44, RX 43); `MIDI_THRU` disabled.
- Amplifier and pedal skins enabled (`CONFIG_TONEX_CONTROLLER_SKINS_*`).

## Rules

- `-Werror` active: a build with warnings is broken.
- Wait for the build **by process** (as `check.ps1` does), not with a fixed `sleep`.
- Do not change the build configuration without justifying it in the PR.

## CI

No CI yet, and that is deliberate: host tests and compatibility checks need `firmware/`
and `references/openrig-tonex-one`, which are outside this repository (ignored clones)
and the firmware is not published. When the fork is published, a flow can be set up to
clone both and run the host tests. TODO.

## Not Verified

- Build on Linux/macOS: only built on Windows.






