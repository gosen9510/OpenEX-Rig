"""Screen captures of the whole interface on the PC: boot selector, OpenEX and Tonex Rig.

    python tools/ui_sim.py                  every capture, into %TEMP%/ui_sim
    python tools/ui_sim.py eq rig-          only the captures whose name contains one of these
    python tools/ui_sim.py --out docs/images
    python tools/ui_sim.py --list

Needs ziglang, Pillow and one firmware build (tools/build-fork-fast.bat): LVGL and its
configuration are the ones of that build. The scenes are in firmware/tests/ui_sim/sim_scenes.h.
"""
import argparse, hashlib, pathlib, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
FW = ROOT / 'firmware/source'
SIM = ROOT / 'firmware/tests/ui_sim'
LVGL = FW / 'managed_components/lvgl__lvgl'
SDKCONFIG = pathlib.Path(r'C:\t\p43\config\sdkconfig.h')
BUILD = pathlib.Path(r'C:\t\ui_sim')
CC = [sys.executable, '-m', 'ziglang', 'cc']

# The firmware's own code. Everything it calls outside this list is faked in firmware/tests/ui_sim.
SOURCES = {
    'main/openex': ['openrig_catalog', 'openrig_caps', 'openrig_units', 'openrig_controls', 'openrig_icons',
                    'openrig_press', 'openrig_protocol', 'openrig_fx_presets', 'openrig_router',
                    'openrig_draft', 'openrig_ui'],
    'main/shared': ['openrig_select', 'openrig_mode', 'openrig_logos'],
    'main/rig': ['songs_ui', 'ui_pages', 'note_glyphs', 'openrig_router_songs'],
    'components/rig': ['fx_names', 'rig_song', 'rig_tone', 'rig_window'],
    'components/openrig_link': ['orl_codec', 'orl_preset'],
}


def flags():
    include = [SIM / 'stubs', SIM, BUILD / 'config', FW / 'main', FW / 'main/openex', FW / 'main/shared',
               FW / 'main/rig', FW / 'components/board/include', FW / 'components/openrig_link/include',
               FW / 'components/rig/include', FW / 'components/rig', LVGL]
    return ['-std=gnu11', '-O1', '-w', '-fno-sanitize=undefined', '-DESP_PLATFORM', '-DLV_CONF_SKIP',
            *(f'-I{p.as_posix()}' for p in include)]


def compile_one(source, obj):
    r = subprocess.run(CC + flags() + ['-c', str(source), '-o', str(obj)], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'{source}\n{r.stderr[:4000]}')
    return obj


def build():
    if not SDKCONFIG.exists() or not LVGL.exists():
        sys.exit('Build the firmware once first: tools\\build-fork-fast.bat')
    (BUILD / 'config').mkdir(parents=True, exist_ok=True)
    shutil.copyfile(SDKCONFIG, BUILD / 'config/sdkconfig.h')

    # LVGL only changes with its configuration or these flags, so its objects are kept.
    key = hashlib.sha1(SDKCONFIG.read_bytes() + ' '.join(flags()).encode()).hexdigest()[:10]
    cache = BUILD / f'lvgl-{key}'
    cache.mkdir(exist_ok=True)
    jobs = []
    for c in sorted((LVGL / 'src').rglob('*.c')):
        obj = cache / ('_'.join(c.relative_to(LVGL / 'src').with_suffix('.o').parts))
        if not obj.exists():
            jobs.append((c, obj))
    lvgl_objs = [cache / ('_'.join(c.relative_to(LVGL / 'src').with_suffix('.o').parts))
                 for c in sorted((LVGL / 'src').rglob('*.c'))]

    app = [FW / folder / f'{name}.c' for folder, names in SOURCES.items() for name in names]
    app += sorted(SIM.glob('*.c'))
    app_objs = [BUILD / f'{c.stem}.o' for c in app]
    jobs += list(zip(app, app_objs))
    with ThreadPoolExecutor(8) as pool:
        list(pool.map(lambda job: compile_one(*job), jobs))

    exe = BUILD / 'ui_sim.exe'
    rsp = BUILD / 'objs.rsp'
    rsp.write_text('\n'.join(f'"{o.as_posix()}"' for o in app_objs + lvgl_objs))
    r = subprocess.run(CC + [f'@{rsp.as_posix()}', '-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr[:6000])
    return exe


def capture(exe, name, out):
    ppm = BUILD / f'{name}.ppm'
    try:
        r = subprocess.run([str(exe), name, str(ppm)], capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        return f'{name}: timeout'
    if r.returncode or not ppm.exists():
        return f'{name}: failed ({r.returncode}) {r.stderr.strip()}'
    Image.open(ppm).save(out / f'{name}.png')
    ppm.unlink()
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('filter', nargs='*', help='parts of capture names; none = all')
    ap.add_argument('--out', type=pathlib.Path, default=pathlib.Path(tempfile.gettempdir()) / 'ui_sim')
    ap.add_argument('--list', action='store_true', help='show the names and stop')
    args = ap.parse_args()

    exe = build()
    names = subprocess.run([str(exe), '--list'], capture_output=True, text=True, check=True).stdout.split()
    if args.filter:
        names = [n for n in names if any(f in n for f in args.filter)]
    if args.list:
        print('\n'.join(names))
        return
    if not names:
        sys.exit('No capture matches. See --list.')

    args.out.mkdir(parents=True, exist_ok=True)     # only files with these names are written
    with ThreadPoolExecutor(8) as pool:
        errors = [e for e in pool.map(lambda n: capture(exe, n, args.out), names) if e]
    print(f'{len(names) - len(errors)}/{len(names)} captures in {args.out}')
    if errors:
        sys.exit('\n'.join(errors))


if __name__ == '__main__':
    main()

