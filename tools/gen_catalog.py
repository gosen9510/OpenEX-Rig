"""Regenera firmware/source/main/openex/openrig_catalog.c desde el catálogo de la etiqueta fijada de OpenRig.

Uso:
    python tools/gen_catalog.py --tag v1.5.20
    python tools/gen_catalog.py --tag v1.6.0-rc.2 --out firmware/source/main/openex/openrig_catalog.c

El JSON se lee siempre de la etiqueta, con `git show <tag>:tonex-one/nam-a2/docs/sysex-catalog.json`,
nunca del árbol de trabajo: el clon de references/ sigue la rama main y puede ir por delante.
La cabecera del fichero generado deja escrito de qué etiqueta y de qué firmware del pedal viene.
"""
import argparse
import hashlib
import json
import pathlib
import re
import subprocess

ROOT = pathlib.Path(__file__).resolve().parent.parent
PIN_FILE = ROOT / "tools" / "openrig-upstream.json"
CATALOG_PATH = "tonex-one/nam-a2/docs/sysex-catalog.json"
FW_VERSION_PATH = "tonex-one/nam-a2/fw/fw_version.h"


def de_la_etiqueta(repo: pathlib.Path, tag: str, ruta: str) -> bytes:
    resultado = subprocess.run(["git", "-C", str(repo), "show", f"{tag}:{ruta}"],
                               capture_output=True, check=True)
    return resultado.stdout


def version_fw(repo: pathlib.Path, tag: str) -> str:
    texto = de_la_etiqueta(repo, tag, FW_VERSION_PATH).decode("utf-8", errors="replace")
    partes = []
    for nombre in ("FW_VERSION_MAJOR", "FW_VERSION_MINOR", "FW_VERSION_PATCH"):
        coincidencia = re.search(rf"#define\s+{nombre}\s+(\d+)", texto)
        partes.append(coincidencia.group(1) if coincidencia else "?")
    return ".".join(partes)


analizador = argparse.ArgumentParser(description="Regenera openrig_catalog.c desde una etiqueta de OpenRig.")
analizador.add_argument("--tag", help="etiqueta de OpenRig (por defecto, la fijada)")
analizador.add_argument("--repo", help="ruta del clon (por defecto, la del fichero de la etiqueta)")
analizador.add_argument("--out", default=str(ROOT / "firmware" / "source" / "main" / "openex" / "openrig_catalog.c"))
argumentos = analizador.parse_args()

pin = json.loads(PIN_FILE.read_text(encoding="utf-8"))
repo = ROOT / (argumentos.repo or pin["repo"])
tag = argumentos.tag or pin["tag"]
c_path = pathlib.Path(argumentos.out)

crudo = de_la_etiqueta(repo, tag, CATALOG_PATH)
huella = hashlib.sha256(crudo).hexdigest()
data = json.loads(crudo.decode("utf-8-sig"))
text = c_path.read_text(encoding="utf-8")


def esc(value):
    return value.replace("\\", "\\\\").replace('"', '\\"')


rows = []
for category in data["categories"]:
    for model in category["models"]:
        params = model["params"]
        labels, mask = [], 0
        for index in range(4):
            param = params[index] if index < len(params) else None
            used = bool(param and param.get("used", True))
            labels.append(param.get("label", "Unused") if used else "Unused")
            if used:
                mask |= 1 << index
        rows.append(
            '    { %d, %d, "%s", { %s }, 0x%02X },'
            % (
                category["category"],
                model["model"],
                esc(model["name"]),
                ", ".join('"%s"' % esc(label) for label in labels),
                mask,
            )
        )

models = "static const OpenRigCatalogModel k_models[] = {\n" + "\n".join(rows) + "\n};"
text, count = re.subn(r"static const OpenRigCatalogModel k_models\[\] = \{.*?\n\};", lambda _: models, text, flags=re.S)
assert count == 1, "no se encontro k_models"

names = "\n".join('        { %d, "%s" },' % (c["category"], esc(c["name"])) for c in data["categories"])
text, count = re.subn(
    r"static const struct \{ uint8_t id; const char\* name; \} names\[\] = \{.*?\n    \};",
    lambda _: "static const struct { uint8_t id; const char* name; } names[] = {\n" + names + "\n    };",
    text,
    flags=re.S,
)
assert count == 1, "no se encontro names"

slot_lines = "\n".join('        "%s",' % esc(b["slot"]) for b in sorted(data["blocks"], key=lambda b: b["id"]))
text, count = re.subn(
    r"static const char\* slots\[\d+\] = \{.*?\n    \};",
    lambda _: "static const char* slots[%d] = {\n" % len(data["blocks"]) + slot_lines + "\n    };",
    text,
    flags=re.S,
)
assert count == 1, "no se encontro slots"
if len(data["blocks"]) != 14:
    print("AVISO: el catálogo trae %d bloques y openrig_catalog_block_slot() corta en 14" % len(data["blocks"]))

# La procedencia va en la cabecera, para que el fichero diga de qué etiqueta y firmware viene.
fw = version_fw(repo, tag)
procedencia = (
    "OpenRig catalog data reproduced from public " + CATALOG_PATH + "\n"
    "of OpenRig " + tag + " (pedal firmware " + fw + ").\n"
    "Source: " + pin["repo"] + "@" + tag + ", sha256 " + huella + "."
)
text, count = re.subn(
    r"OpenRig catalog data reproduced from public.*?\n.*?\n(?:Source:.*?\n)?",
    lambda _: procedencia + "\n",
    text,
    count=1,
    flags=re.S,
)
assert count == 1, "no se encontro la procedencia en la cabecera"
c_path.write_text(text, encoding="utf-8", newline="\n")
print("tag:", tag, "| fw:", fw, "| sha256:", huella[:16])
print("models:", len(rows), "categories:", len(data["categories"]), "blocks:", len(data["blocks"]), "->", c_path)
