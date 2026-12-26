"""Simulador en el PC de la UI del Editor: compila openrig_ui.c real y guarda capturas PNG.
Uso: python tools/ui_sim.py  (salida en %TEMP%/ui_sim). Necesita ziglang y Pillow."""
import pathlib, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
root = pathlib.Path(__file__).resolve().parent.parent
src = root / 'firmware/source/main'
sim = root / 'firmware/tests/ui_sim'
lv = root / 'firmware/source/components/lvgl__lvgl'
out = pathlib.Path(tempfile.gettempdir()) / 'ui_sim'
build = pathlib.Path(r'C:\t\ui_sim'); build.mkdir(parents=True, exist_ok=True); out.mkdir(exist_ok=True)
flags = ['-std=gnu11', '-w', '-O1', '-I', str(sim / 'stubs'), '-I', str(src / 'openex'), '-I', str(src),
         '-I', str(src / 'components' / 'board' / 'include'),
         '-I', str(src / 'shared'), '-I', str(lv), '-DLV_CONF_SKIP', '-DLV_CONF_KCONFIG_EXTERNAL_INCLUDE="sdkconfig.h"',
         '-DLV_LVGL_H_INCLUDE_SIMPLE']
cc = [sys.executable, '-m', 'ziglang', 'cc']
def obj(c, force=False):
    o = build / (c.stem + '.o')
    if force or not o.exists():
        subprocess.run(cc + flags + ['-c', str(c), '-o', str(o)], check=True)
    return o
with ThreadPoolExecutor(8) as pool:
    objs = list(pool.map(obj, sorted((lv / 'src').rglob('*.c'))))
own = ['openrig_catalog', 'openrig_caps', 'openrig_units', 'openrig_controls', 'openrig_icons', 'openrig_press', 'openrig_protocol']
objs += [obj(src / 'openex' / (n + '.c'), True) for n in own]
shared_own = ['openrig_select', 'openrig_mode', 'openrig_logos']
objs += [obj(src / 'shared' / (n + '.c'), True) for n in shared_own]
stub_own = ['board']
objs += [obj(sim / 'stubs' / (n + '.c'), True) for n in stub_own]
objs.append(obj(sim / 'sim_main.c', True))
exe = build / 'ui_sim.exe'
(build / 'objs.rsp').write_text('\n'.join(o.as_posix() for o in objs))
link = cc + ['@' + (build / 'objs.rsp').as_posix(), '-o', str(exe)]
r = subprocess.run(link, capture_output=True, text=True)
if r.returncode:
    missing = sorted(set(re.findall(r'undefined symbol: (\w+)', r.stderr)))
    headers = '\n'.join(h.read_text(encoding='utf-8', errors='ignore') for h in src.rglob('*.h'))
    headers = re.sub(r'//[^\n]*|/\*.*?\*/', '', headers, flags=re.S)
    used, body = set(), []
    for name in missing:
        m = re.search(r'^[ \t]*((?:const\s+)?\w+[\s\*]+)' + name + r'\s*\(([^;{]*)\)\s*;', headers, re.M)
        if not m:
            sys.exit(r.stderr[:3000] + '\nSin prototipo: ' + name)
        ret = m.group(1).strip()
        value = '' if ret == 'void' else ' return 0; '
        body.append(f'{ret} {name}({m.group(2)}) {{{value}}}')
    names = sorted({h.name for h in (src / 'openex').glob('openrig_*.h')} | {'midi_control.h', 'net.h'})
    stub = build / 'sim_auto.c'
    stub.write_text('#include <stdint.h>\n#include "openrig_mode.h"\n' + ''.join(f'#include "{n}"\n' for n in names) + '\n'.join(body) + '\n')
    (build / 'objs.rsp').write_text('\n'.join(o.as_posix() for o in objs + [obj(stub, True)]))
    subprocess.run(link, check=True)
for old in out.glob('*'):
    old.unlink()
subprocess.run([str(exe), str(out)], check=True)
from PIL import Image
for ppm in out.glob('*.ppm'):
    Image.open(ppm).save(ppm.with_suffix('.png')); ppm.unlink()
print('\n'.join(sorted(p.name for p in out.glob('*.png'))), out)
