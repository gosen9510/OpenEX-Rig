#!/usr/bin/env python3
"""Comprueba que lo que la placa da por hecho sigue valiendo en la etiqueta fijada de OpenRig.

Lee el firmware del pedal y su catálogo de la etiqueta fijada en `tools/openrig-upstream.json`
(siempre con `git show <tag>:<fichero>`, nunca del árbol de trabajo) y lo compara con lo que
el código de `firmware/source/main/` da por supuesto.

Uso:
    python tools/check_compat.py                    # informe; sale 1 si algo rompe la placa
    python tools/check_compat.py --strict           # además sale 1 si algo no se pudo verificar
    python tools/check_compat.py --tag v1.6.0-rc.2  # probar otra etiqueta

Cada hallazgo va en una de tres clases:

- ROMPE: la placa envía o interpreta algo que el firmware de la etiqueta no tiene, o lo tiene
  con otra forma. Hay que arreglarlo antes de dar por buena la etiqueta.
- AVISO: algo cambió o falta, pero la placa sigue funcionando.
- INFO: dato de contexto (versión del firmware, comandos nuevos, longitudes).
"""

from __future__ import annotations

import argparse
import ast
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAIN = ROOT / "firmware" / "source" / "main"
PIN_FILE = ROOT / "tools" / "openrig-upstream.json"
FW = "tonex-one/nam-a2/fw/"
DOCS = "tonex-one/nam-a2/docs/"

rompe: list[str] = []
avisa: list[str] = []
info: list[str] = []
sin_verificar: list[str] = []

# Acciones que solo existen en el mapa de la placa: no van al pedal. La 27 es el A/B, que la placa
# resuelve con su foto del estado (el pedal no tiene comando para comparar).
ACCIONES_PROPIAS = {27}


def rompelo(texto: str) -> None:
    rompe.append(texto)


def avisa_de(texto: str) -> None:
    avisa.append(texto)


def anota(texto: str) -> None:
    info.append(texto)


class Lectura:
    """Lee ficheros de la etiqueta fijada del repositorio de OpenRig."""

    def __init__(self, repo: pathlib.Path, tag: str) -> None:
        self.repo = repo
        self.tag = tag
        self._cache: dict[str, str | None] = {}

    def texto(self, ruta: str) -> str | None:
        if ruta in self._cache:
            return self._cache[ruta]
        resultado = subprocess.run(
            ["git", "-C", str(self.repo), "show", f"{self.tag}:{ruta}"],
            capture_output=True,
            check=False,
        )
        texto = None
        if resultado.returncode == 0:
            texto = resultado.stdout.decode("utf-8", errors="replace")
        self._cache[ruta] = texto
        return texto

    def junta(self, rutas: list[str]) -> str:
        partes = [self.texto(ruta) or "" for ruta in rutas]
        return "\n".join(partes)


def tablero(ruta: pathlib.Path) -> str:
    """Texto de un fichero de la placa."""
    if not ruta.is_file():
        sin_verificar.append(f"no existe {ruta}")
        return ""
    return ruta.read_text(encoding="utf-8", errors="replace")


def bloque_enum(texto: str, nombre: str) -> str:
    """Cuerpo del `enum nombre { ... }`, o cadena vacía."""
    inicio = texto.find(f"enum {nombre}")
    if inicio < 0:
        return ""
    abre = texto.find("{", inicio)
    if abre < 0:
        return ""
    nivel = 0
    for indice in range(abre, len(texto)):
        if texto[indice] == "{":
            nivel += 1
        elif texto[indice] == "}":
            nivel -= 1
            if nivel == 0:
                return texto[abre + 1:indice]
    return ""


def constantes_enum(texto: str, nombre: str) -> dict[str, int]:
    """Pares nombre -> valor de un enum de C."""
    cuerpo = bloque_enum(texto, nombre)
    salida: dict[str, int] = {}
    for nombre_c, valor in re.findall(r"\b([A-Za-z_]\w*)\s*=\s*(0x[0-9A-Fa-f]+|\d+)", cuerpo):
        salida[nombre_c] = int(valor, 0)
    return salida


def defines(texto: str) -> dict[str, str]:
    """Pares nombre -> expresión de los `#define` de una línea."""
    salida: dict[str, str] = {}
    for linea in texto.splitlines():
        limpio = linea.split("/*", 1)[0].split("//", 1)[0]
        coincidencia = re.match(r"\s*#define\s+([A-Za-z_]\w*)\s+(.+?)\s*$", limpio)
        if coincidencia:
            salida[coincidencia.group(1)] = coincidencia.group(2)
    return salida


def sin_comentarios(texto: str) -> str:
    """Quita los comentarios de C, para que no estorben a las expresiones regulares."""
    sin_bloque = re.sub(r"/\*.*?\*/", " ", texto, flags=re.S)
    return "\n".join(linea.split("//", 1)[0] for linea in sin_bloque.splitlines())


def evalua(expresion: str, conocidos: dict[str, int]) -> int | None:
    """Evalúa una expresión aritmética de C ya sin sufijos ni referencias."""
    limpia = re.sub(r"\b(0[xX][0-9A-Fa-f]+|\d+)[uUlL]+\b", r"\1", expresion)
    for nombre in sorted(conocidos, key=len, reverse=True):
        limpia = re.sub(rf"\b{re.escape(nombre)}\b", str(conocidos[nombre]), limpia)
    limpia = limpia.replace("/", "//").strip()
    if not re.fullmatch(r"[0-9xXa-fA-F+\-*/()\s]+", limpia):
        return None
    try:
        arbol = ast.parse(limpia, mode="eval")
    except SyntaxError:
        return None
    total = 0
    for nodo in ast.walk(arbol):
        if isinstance(nodo, ast.BinOp) and not isinstance(nodo.op, (ast.Add, ast.Sub, ast.Mult, ast.FloorDiv)):
            return None
        if isinstance(nodo, ast.Name):
            return None
    try:
        total = int(eval(compile(arbol, "<expr>", "eval"), {"__builtins__": {}}, {}))  # noqa: S307
    except Exception:  # noqa: BLE001
        return None
    return total


def comprueba_version(lectura: Lectura, pin: dict) -> None:
    texto = lectura.texto(FW + "fw_version.h") or ""
    definiciones = defines(texto)
    try:
        mayor = int(definiciones["FW_VERSION_MAJOR"].rstrip("uU"), 0)
        menor = int(definiciones["FW_VERSION_MINOR"].rstrip("uU"), 0)
        parche = int(definiciones["FW_VERSION_PATCH"].rstrip("uU"), 0)
    except (KeyError, ValueError):
        sin_verificar.append("no se pudo leer la versión del firmware (fw_version.h)")
        return
    actual = f"{mayor}.{menor}.{parche}"
    anota(f"firmware del pedal de la etiqueta {lectura.tag}: {actual}")
    esperado = pin.get("pedal_fw")
    if esperado and esperado != actual:
        avisa_de(f"la etiqueta dice firmware {actual} y la placa está documentada para {esperado}")


def comprueba_comandos(lectura: Lectura, proto: str) -> None:
    gates = lectura.texto(FW + "controller_proto.c") or ""
    tabla: dict[int, tuple[str, int | None]] = {}
    for identificador, clase, largo in re.findall(r"\[(0x[0-9A-Fa-f]+)\]\s*=\s*(PUB|PRIV)\(([^)]*)\)", gates):
        tabla[int(identificador, 16)] = (clase, int(largo) if largo.isdigit() else None)
    if not tabla:
        sin_verificar.append("no se pudo leer la tabla de comandos del firmware (controller_proto.c)")
        return
    comandos = constantes_enum(proto, "OpenRigHostCommand")
    if not comandos:
        sin_verificar.append("no se pudo leer el enum de comandos de la placa")
        return
    for nombre, valor in sorted(comandos.items(), key=lambda par: par[1]):
        if valor not in tabla:
            rompelo(f"la placa envía {nombre} (0x{valor:02X}) y el firmware de la etiqueta no lo tiene")
    if tabla.get(0x35, ("", None))[1]:
        anota(f"0x35 exige al menos {tabla[0x35][1] - 1} bytes; la placa manda 153")
    nuevos = sorted(valor for valor in tabla if valor not in comandos.values())
    if nuevos:
        anota("comandos del firmware que la placa no usa: " + " ".join(f"0x{valor:02X}" for valor in nuevos))


def comprueba_respuestas(lectura: Lectura, proto: str) -> None:
    fuentes = lectura.junta([FW + "main.c", FW + "controller_proto.c", FW + "controller_proto.h",
                             FW + "midi_map.h", FW + "param_sysex.h"])
    if not fuentes.strip():
        sin_verificar.append("no se pudieron leer las fuentes del firmware para las respuestas")
        return
    respuestas = constantes_enum(proto, "OpenRigPedalCommand")
    if not respuestas:
        sin_verificar.append("no se pudo leer el enum de respuestas de la placa")
        return
    for nombre, valor in sorted(respuestas.items(), key=lambda par: par[1]):
        if not re.search(rf"0x{valor:02X}[uU]?\b", fuentes):
            avisa_de(f"la placa espera {nombre} (0x{valor:02X}) y no aparece en el firmware de la etiqueta")


def comprueba_features(lectura: Lectura, proto: str) -> None:
    """Los bits de feature se comparan por nombre y por valor: una renumeración rompe la placa."""
    cabecera = lectura.texto(FW + "controller_proto.h") or ""
    del_fw = {nombre.replace("PROTO_FEAT_", ""): int(valor, 16)
              for nombre, valor in re.findall(r"#define\s+(PROTO_FEAT_\w+)\s+(0x[0-9A-Fa-f]+)", cabecera)}
    if not del_fw:
        sin_verificar.append("no se pudieron leer los bits de feature del firmware")
        return
    de_la_placa = {nombre.replace("OPENRIG_FEATURE_", ""): int(base) << int(desplazamiento)
                   for nombre, base, desplazamiento in
                   re.findall(r"(OPENRIG_FEATURE_\w+)\s*=\s*(\d+)U?\s*<<\s*(\d+)", proto)}
    if not de_la_placa:
        sin_verificar.append("no se pudieron leer los bits de feature de la placa")
        return

    # El firmware llama NAMES a lo que la placa llama PRESET_NAMES.
    alias = {"NAMES": "PRESET_NAMES"}
    del_fw = {alias.get(nombre, nombre): valor for nombre, valor in del_fw.items()}

    for nombre, valor_fw in sorted(del_fw.items(), key=lambda par: par[1]):
        if nombre not in de_la_placa:
            avisa_de(f"el firmware anuncia el bit de feature {nombre} (0x{valor_fw:02X}) y la placa no lo conoce")
        elif de_la_placa[nombre] != valor_fw:
            rompelo(f"el bit de feature {nombre}: la placa usa 0x{de_la_placa[nombre]:02X} y el firmware "
                    f"0x{valor_fw:02X}")
    sobran = sorted((nombre, valor) for nombre, valor in de_la_placa.items() if nombre not in del_fw)
    for nombre, valor in sobran:
        anota(f"la placa conoce el bit de feature {nombre} (0x{valor:02X}); este firmware no lo anuncia "
              "y la placa solo lo usa si el pedal lo anuncia")


def comprueba_parametros(lectura: Lectura, proto: str, router: str) -> None:
    tabla = lectura.texto(FW + "param_sysex.h") or ""
    ids = {nombre: int(valor, 0) for nombre, valor in re.findall(r"\b(PARAM_[A-Z_0-9]+)\s*=\s*(\d+)", tabla)}
    if not ids:
        sin_verificar.append("no se pudo leer la tabla de parámetros (param_sysex.h)")
        return
    definiciones = defines(proto)
    try:
        primero = int(definiciones["OPENRIG_FIRST_PARAMETER_ID"], 0)
        ultimo = int(definiciones["OPENRIG_LAST_PARAMETER_ID"], 0)
    except (KeyError, ValueError):
        sin_verificar.append("no se pudieron leer los límites de parámetro de la placa")
        return
    menor_fw, mayor_fw = min(ids.values()), max(ids.values())
    if primero < menor_fw or ultimo > mayor_fw:
        rompelo(f"la placa usa parámetros {primero}..{ultimo} y el firmware solo define {menor_fw}..{mayor_fw}")
    else:
        anota(f"parámetros: la placa usa {primero}..{ultimo}, el firmware define {menor_fw}..{mayor_fw}")

    cuerpo = re.search(r"param_stomp_mode_value\(.*?\)\s*\{(.*?)\n\}", tabla, re.S)
    en_fw = [int(valor) for valor in re.findall(r"return\s+(\d+)[uU]?;", cuerpo.group(1))] if cuerpo else []
    fila_placa = re.search(r"stomp_mode_value\[\d+\]\s*=\s*\{([^}]*)\}", router)
    en_placa = [int(parte.strip()) for parte in fila_placa.group(1).split(",")] if fila_placa else []
    if en_fw and en_placa and en_fw != en_placa:
        rompelo(f"los valores del modo del footswitch no coinciden: firmware {en_fw}, placa {en_placa}")
    elif not en_fw or not en_placa:
        sin_verificar.append("no se pudieron comparar los valores del modo del footswitch")

    umbral_fw = re.search(r"param_pedal_lock_from_value\(uint8_t v\)\s*\{\s*return\s*\(v\s*<\s*(\d+)", tabla)
    valor_fw = re.search(r"param_pedal_lock_value\(uint8_t lock\)\s*\{\s*return\s*lock\s*\?\s*(\d+)", tabla)
    en_placa_lock = re.search(
        r"openrig_usb_set_parameter\(\s*PARAM_KNOB_LOCK,\s*\(\s*status\.parameters\[PARAM_KNOB_LOCK\]\s*>=\s*(\d+)\s*\)"
        r"\s*\?\s*\d+\s*:\s*(\d+)\s*\)", router, re.S)
    if umbral_fw and valor_fw and en_placa_lock:
        del_fw = (int(umbral_fw.group(1)), int(valor_fw.group(1)))
        del_board = (int(en_placa_lock.group(1)), int(en_placa_lock.group(2)))
        if del_fw != del_board:
            avisa_de(f"Pedal Lock: el firmware usa umbral y valor {del_fw} y la placa {del_board}")
    else:
        sin_verificar.append("no se pudo comparar Pedal Lock")


def comprueba_midi(lectura: Lectura, router: str, ui: str) -> None:
    mapa = lectura.texto(FW + "midi_map.h") or ""
    if not mapa:
        sin_verificar.append("no se pudo leer el mapa MIDI del firmware (midi_map.h)")
        return
    acciones = {nombre: int(valor, 0) for nombre, valor in re.findall(r"^\s*(MM_ACT_\w+)\s*=\s*(\d+)", mapa, re.M)}
    tipos = {nombre: int(valor, 0) for nombre, valor in re.findall(r"^\s*(MM_TYPE_\w+)\s*=\s*(\d+)", mapa, re.M)}
    definiciones = defines(mapa)
    casos = {int(valor) for valor in re.findall(r"case\s+(\d+)\s*:", router)}
    for nombre, valor in sorted(acciones.items(), key=lambda par: par[1]):
        if valor not in casos:
            avisa_de(f"la placa no sabe ejecutar la acción {nombre} ({valor}) del mapa del pedal")
    for valor in sorted(casos):
        if valor and valor not in acciones.values() and valor not in ACCIONES_PROPIAS:
            rompelo(f"la placa ejecuta la acción {valor} y el firmware de la etiqueta no la tiene")
    # Las acciones propias de la placa: existen en su mapa y no mandan nada al pedal.
    for valor in sorted(ACCIONES_PROPIAS):
        cuerpo_propio = re.search(rf"case\s+{valor}\s*:(.*?)\n\s*break;", router, re.S)
        if not cuerpo_propio:
            avisa_de(f"la placa declara la acción propia {valor} y el router no la ejecuta")
        elif re.search(r"openrig_usb_(set_|looper|select_preset|save_preset|tap)", cuerpo_propio.group(1)):
            rompelo(f"la acción propia {valor} manda algo al pedal y no debería")
        else:
            anota(f"la acción {valor} es propia de la placa: no pasa por el pedal")
    # La tabla del pedal no puede ofrecer las acciones propias.
    tope_pedal = max(acciones.values())
    if not re.search(rf"midi_mode == 0\)\s*\?\s*{tope_pedal - 1}\s*:\s*{tope_pedal}", ui):
        avisa_de("el panel MIDI no limita las acciones de la tabla del pedal a las del firmware")
    tabla_nombres = re.search(r"midi_action_name\[(\d+)\]", ui)
    if tabla_nombres:
        entradas = int(tabla_nombres.group(1))
        if entradas != len(acciones) + 1 + len(ACCIONES_PROPIAS):
            avisa_de(f"el panel MIDI de la placa tiene {entradas} nombres para {len(acciones)} acciones "
                     f"del firmware")
    for nombre, valor in sorted(tipos.items(), key=lambda par: par[1]):
        if valor not in (1, 2, 3) and not re.search(rf"\b{valor}\b", router):
            avisa_de(f"el firmware acepta el tipo de control {nombre} ({valor}) y la placa no lo contempla")

    necesarias = ("MM_ARG1_BY_VALUE", "MM_ARG1_PRESS_SHIFT", "MM_ARG1_PRESS_MASK", "MM_ARG1_BLOCK_SHIFT")
    if not all(clave in definiciones for clave in necesarias):
        sin_verificar.append("no se pudieron leer los bits de arg1 del firmware")
        return
    por_valor = evalua(definiciones["MM_ARG1_BY_VALUE"], {})
    desplazamiento = evalua(definiciones["MM_ARG1_PRESS_SHIFT"], {})
    mascara = evalua(definiciones["MM_ARG1_PRESS_MASK"], {})
    bloque = evalua(definiciones["MM_ARG1_BLOCK_SHIFT"], {})
    if None in (por_valor, desplazamiento, mascara, bloque):
        sin_verificar.append("no se pudieron evaluar los bits de arg1 del firmware")
        return

    # La tabla del pedal (0x36): la placa compone su arg1 en openrig_press.c (lógica pura, con test
    # de host). El mapa propio de la placa no pasa por esto, porque su tap/hold va aparte.
    prensa = tablero(MAIN / "openex" / "openrig_press.c")
    composicion = re.search(r"openrig_press_pedal_arg1\s*\([^)]*\)\s*\{(.*?)\n\}", prensa, re.S)
    if not composicion:
        sin_verificar.append("no se encontró cómo compone la placa el arg1 de la tabla del pedal")
        return
    cuerpo = composicion.group(1)
    limpia = re.search(r"value\s*&\s*~(0x[0-9A-Fa-f]+)U?", cuerpo)
    desplaza = re.search(r"press\s*&\s*0x03U?\)\s*<<\s*(\d+)", cuerpo)
    por_valor_placa = re.search(r"value\s*\|=\s*(0x[0-9A-Fa-f]+)U?", cuerpo)
    if not (limpia and desplaza and por_valor_placa):
        sin_verificar.append("no se pudo leer cómo empaqueta la placa el tap/hold en el arg1 del pedal")
        return
    mascara_placa = int(limpia.group(1), 16)
    desplaza_placa = int(desplaza.group(1))
    if desplaza_placa != desplazamiento or mascara_placa != mascara:
        rompelo(f"la placa empaqueta el tap/hold en el desplazamiento {desplaza_placa} y la máscara "
                f"0x{mascara_placa:02X}; el firmware usa {desplazamiento} y 0x{mascara:02X}")
    elif int(por_valor_placa.group(1), 16) != por_valor:
        rompelo(f"la placa pone «por valor» en 0x{int(por_valor_placa.group(1), 16):02X} del arg1 del pedal; "
                f"el firmware usa 0x{por_valor:02X}")
    else:
        anota(f"arg1 del pedal: tap/hold en el desplazamiento {desplazamiento}, máscara 0x{mascara:02X}, "
              f"por valor en 0x{por_valor:02X}")

    envolvente = re.search(r"openrig_ui_midi_pedal_arg1\s*\([^)]*\)\s*\{(.*?)\n\}", ui, re.S)
    if "midi_map_slot_arg" in mapa:
        if not envolvente or not re.search(r"action\s*==\s*1\)\s*&&\s*shown\.caps\.select_slot_high",
                                           envolvente.group(1)):
            rompelo("el firmware usa el bit 0 de arg1 como parte alta del slot en la acción 1 y la placa "
                    "no lo pone a cero")
        else:
            anota("el firmware direcciona slots de 0 a 149 en la acción 1; la placa pone a cero el bit 0 "
                  "de arg1 en esa acción cuando el pedal lo usa como parte alta")

    # Las acciones que el pedal conmuta «por valor» (mm_by_value en main.c) tienen que ser las
    # mismas que la placa conoce para la tabla del pedal.
    fuente_main = lectura.texto(FW + "main.c") or ""
    cuerpo_by_value = re.search(r"mm_by_value\s*\([^)]*\)\s*\{(.*?)\n\}", fuente_main, re.S)
    cuerpo_switch = re.search(r"openrig_press_pedal_switch\s*\([^)]*\)\s*\{(.*?)\n\}", prensa, re.S)
    if cuerpo_by_value and cuerpo_switch:
        en_fw = {acciones[nombre] for nombre in re.findall(r"case\s+(MM_ACT_\w+)\s*:", cuerpo_by_value.group(1))
                 if nombre in acciones}
        en_placa = {int(valor) for valor in re.findall(r"case\s+(\d+)\s*:", cuerpo_switch.group(1))}
        if en_fw != en_placa:
            rompelo(f"las acciones que el pedal conmuta «por valor» son {sorted(en_fw)} y la placa "
                    f"acepta {sorted(en_placa)}")
        else:
            anota(f"«por valor» del pedal: las mismas {len(en_fw)} acciones en el firmware y en la placa")
    else:
        sin_verificar.append("no se pudo comparar la lista de acciones «por valor» del pedal")

    # Las acciones que no admiten tap/hold: las continuas del firmware y el freeze.
    cuerpo_continuas = re.search(r"midi_map_is_continuous\s*\([^)]*\)\s*\{(.*?)\n\}", mapa, re.S)
    cuerpo_denegadas = re.search(r"openrig_press_mode_denied\s*\([^)]*\)\s*\{(.*?)\n\}", prensa, re.S)
    if cuerpo_continuas and cuerpo_denegadas:
        en_fw = {acciones[nombre] for nombre in re.findall(r"case\s+(MM_ACT_\w+)\s*:",
                                                             cuerpo_continuas.group(1)) if nombre in acciones}
        if "MM_ACT_FREEZE_TRIGGER" in acciones:
            en_fw.add(acciones["MM_ACT_FREEZE_TRIGGER"])
        en_placa = {int(valor) for valor in re.findall(r"case\s+(\d+)\s*:", cuerpo_denegadas.group(1))}
        if en_fw != en_placa:
            rompelo(f"las acciones sin tap/hold del firmware son {sorted(en_fw)} y la placa deniega "
                    f"{sorted(en_placa)}")
        else:
            anota(f"tap/hold: la placa deniega las mismas {len(en_fw)} acciones que el firmware")
    else:
        sin_verificar.append("no se pudo comparar qué acciones admiten tap/hold")

    # El mapa propio de la placa: arg1 es el índice de algunas acciones, así que el tap/hold no
    # puede ir dentro.
    cabecera_router = tablero(MAIN / "openex" / "openrig_router.h")
    if "openrig_router_set_flags" in cabecera_router and "openrig_router_set_flags" in ui:
        anota("el mapa propio de la placa guarda el tap/hold y el «por valor» aparte de arg1")
    elif re.search(r"entry->arg1", router):
        avisa_de("la placa usa arg1 como índice (parámetro de bloque, banda del looper y bloque del tipo) "
                 "y a la vez mete ahí los bits de tap/hold")


def resuelve(nombre: str, macros: dict[str, str], asignaciones: dict[str, int], conocidos: dict[str, int]) -> int | None:
    """Valor de una constante del firmware, ya sea de un #define o de un enum."""
    if nombre in conocidos:
        return conocidos[nombre]
    if nombre in asignaciones:
        conocidos[nombre] = asignaciones[nombre]
        return conocidos[nombre]
    if nombre in macros:
        valor = evalua(macros[nombre], conocidos)
        if valor is not None:
            conocidos[nombre] = valor
        return valor
    return None


def comprueba_volcado(lectura: Lectura, proto: str) -> None:
    """Recalcula los offsets del volcado 0x73 con las constantes del firmware."""
    fuentes = lectura.junta([FW + "fx.h", FW + "dsp.h", FW + "eq_store.h", FW + "dyneq_store.h",
                             FW + "fx_store.h"])
    if not fuentes.strip():
        sin_verificar.append("no se pudieron leer las cabeceras del firmware para recalcular el volcado")
        return
    macros = defines(fuentes)
    limpias = sin_comentarios(fuentes)
    asignaciones = {nombre: int(valor) for nombre, valor in
                    re.findall(r"^\s*([A-Za-z_]\w*)\s*=\s*(\d+)[uU]?\s*,?\s*$", limpias, re.M)}
    conocidos: dict[str, int] = {}
    nombres = ("FX_NUM_BLOCKS", "FX_TIME_INSTANCES", "MTAP_UNIT_WIRE", "KNOB_LAYERS", "KNOB_COUNT",
               "KNOB_MAP_WIRE", "EQ_WIRE_LEN", "DYNEQ_WIRE_LEN", "NAM_CAL_WIRE_LEN",
               "EQ_CUT_EXT_MAX", "EQ_CUT_EXT_WIRE_LEN")
    for _ in range(4):
        for nombre in nombres:
            resuelve(nombre, macros, asignaciones, conocidos)
    faltan = [nombre for nombre in nombres if nombre not in conocidos]
    if faltan:
        sin_verificar.append("no se pudieron resolver las constantes del volcado: " + ", ".join(faltan))
        return

    bloques = conocidos["FX_NUM_BLOCKS"]
    at = 4                                  # slot, NAM 1, NAM 2, número de bloques
    at += bloques                           # orden de la cadena
    at += bloques * 6                       # los bloques
    at += bloques                           # carriles
    at += 9                                 # split
    at += 2                                 # IR de cabina listos
    cab_mic = at
    at += 24
    eq_ext = at
    at += conocidos["EQ_WIRE_LEN"]
    knob_map = at
    at += conocidos["KNOB_MAP_WIRE"]
    eq_cut = at
    at += 2
    at += 1                                 # IR largo de la cabina 1
    knob_main = at
    at += 4
    fx_tone = at
    at += 5
    mtap = at
    at += 1 + conocidos["FX_TIME_INSTANCES"] * conocidos["MTAP_UNIT_WIRE"]
    division = at
    at += bloques
    bpm = at
    at += 2
    prefijo = at
    dyneq = at
    at += conocidos["DYNEQ_WIRE_LEN"]
    nam_cal = at
    at += conocidos["NAM_CAL_WIRE_LEN"]
    eq_cut_ext = at
    at += conocidos["EQ_CUT_EXT_WIRE_LEN"]
    fx_tone_ext = at
    at += 3                                 # duck, movimiento del freeze, extras del reverb
    fijo = at

    esperado = {
        "OPENRIG_BLOCK_COUNT": bloques,
        "OPENRIG_STATE_CAB_MIC_OFFSET": cab_mic,
        "OPENRIG_STATE_EQ_EXT_OFFSET": eq_ext,
        "OPENRIG_STATE_KNOB_MAP_OFFSET": knob_map,
        "OPENRIG_STATE_EQ_CUT_OFFSET": eq_cut,
        "OPENRIG_STATE_KNOB_MAIN_OFFSET": knob_main,
        "OPENRIG_STATE_FX_TONE_OFFSET": fx_tone,
        "OPENRIG_STATE_MTAP_OFFSET": mtap,
        "OPENRIG_STATE_DIVISION_OFFSET": division,
        "OPENRIG_STATE_BPM_OFFSET": bpm,
        "OPENRIG_STATE_PREFIX_LENGTH": prefijo,
        "OPENRIG_STATE_DYNEQ_OFFSET": dyneq,
        "OPENRIG_STATE_NAM_CAL_OFFSET": nam_cal,
        "OPENRIG_STATE_EQ_CUT_EXT_OFFSET": eq_cut_ext,
        "OPENRIG_STATE_FX_TONE_EXT_OFFSET": fx_tone_ext,
        "OPENRIG_STATE_FIXED_LENGTH": fijo,
    }
    de_la_placa = defines(proto)
    for nombre, valor in esperado.items():
        try:
            actual = int(de_la_placa[nombre], 0)
        except (KeyError, ValueError):
            sin_verificar.append(f"la placa no define {nombre}")
            continue
        if actual != valor:
            rompelo(f"{nombre}: la placa usa {actual} y el firmware de la etiqueta exige {valor}")
    anota(f"volcado 0x73: parte fija de {fijo} bytes, {bloques} bloques")


def comprueba_ping_y_acuses(lectura: Lectura, proto: str) -> None:
    main = lectura.texto(FW + "main.c") or ""
    if not main:
        sin_verificar.append("no se pudo leer main.c para la respuesta a PING")
        return
    cuerpo = re.search(r"send_ping_reply\(void\)\s*\{(.*?)\n\}", main, re.S)
    declarado = re.search(r"uint8_t msg\[(\d+)\]", cuerpo.group(1)) if cuerpo else None
    if cuerpo and declarado:
        anota(f"la respuesta a PING (0x41) mide {int(declarado.group(1))} bytes")
    else:
        sin_verificar.append("no se pudo medir la respuesta a PING (0x41)")
    if 0x41 not in constantes_enum(proto, "OpenRigPedalCommand").values():
        avisa_de("la placa no parsea la respuesta a PING (0x41): sin CPU, temperatura ni versión")
    if "sysex_append_slot_hi" in main:
        anota("los acuses de slot pueden llevar un byte extra; la placa solo lee el estado")

    entrada = re.search(r"sub == 5u.*?if \(i < g_midi_map_count\) \{(.*?)\n\s*\}", main, re.S)
    if not entrada:
        sin_verificar.append("no se pudo medir la entrada del mapa MIDI (0x76)")
        return
    bytes_entrada = len(re.findall(r"r\[n\+\+\]\s*=", entrada.group(1)))
    anota(f"cada entrada del mapa MIDI que manda el pedal mide {bytes_entrada} bytes")
    if 3 + bytes_entrada < 9:
        rompelo(f"la placa exige 9 bytes para leer una entrada del mapa y el pedal manda {3 + bytes_entrada}")


def comprueba_tono(lectura: Lectura, ui: str) -> None:
    """Los bits del byte de flags del tono (0x3F) y la máscara del intervalo del Shimmer Plate."""
    fx = lectura.texto(FW + "fx.h") or ""
    if not fx:
        sin_verificar.append("no se pudo leer fx.h para los flags del tono")
        return

    del_firmware = defines(fx)
    de_la_placa = defines(ui)
    pares = (
        ("FX_TONE_FLAG_KILL_DRY", "OPENRIG_TONE_FLAG_KILL_DRY"),
        ("FX_TONE_FLAG_GATE_SC", "OPENRIG_TONE_FLAG_GATE_SC"),
        ("FX_TONE_EQ_LO_SLOPE_SH", "OPENRIG_TONE_EQ_LO_SLOPE_SH"),
        ("FX_TONE_EQ_HI_SLOPE_SH", "OPENRIG_TONE_EQ_HI_SLOPE_SH"),
        ("FX_TONE_FLAG_COMP_NO_HISS", "OPENRIG_TONE_FLAG_NO_HISS"),
    )
    faltan = [placa for _, placa in pares if placa not in de_la_placa]
    if faltan:
        sin_verificar.append("la placa no define los bits del tono: " + ", ".join(faltan))
        return

    distintos = []
    for nombre_fw, nombre_placa in pares:
        esperado = evalua(del_firmware.get(nombre_fw, ""), {})
        actual = evalua(de_la_placa[nombre_placa], {})
        if esperado is None or actual is None:
            sin_verificar.append(f"no se pudo evaluar {nombre_fw} / {nombre_placa}")
        elif esperado != actual:
            distintos.append(f"{nombre_placa}: la placa usa {actual:#04x} y el firmware {esperado:#04x}")

    # El intervalo del Shimmer Plate vive en los bits 0..1 del byte 7 del tono.
    mascara_fw = evalua(del_firmware.get("REV_EXT_SHIM_MASK", ""), {})
    mascara = re.search(r"OPENRIG_TONE_REV_EXT_INDEX\]\s*&\s*(0x[0-9A-Fa-f]+)U?", ui)
    if mascara_fw is None or mascara is None:
        sin_verificar.append("no se pudo leer la máscara del intervalo del Shimmer")
    elif evalua(mascara.group(1), {}) != mascara_fw:
        distintos.append(f"la placa usa la máscara {mascara.group(1)} para el intervalo del Shimmer y el "
                         f"firmware {mascara_fw:#04x}")

    if distintos:
        for linea in distintos:
            rompelo(linea)
    else:
        anota("tono (0x3F): los bits de los flags y la máscara del Shimmer son los del firmware")


def comprueba_catalogo(lectura: Lectura, catalogo: str) -> None:
    texto = lectura.texto(DOCS + "sysex-catalog.json")
    if not texto:
        sin_verificar.append("no se pudo leer el catálogo de la etiqueta")
        return
    datos = json.loads(texto.lstrip("\ufeff"))
    modelos_fw = sum(len(categoria["models"]) for categoria in datos["categories"])
    categorias_fw = len(datos["categories"])
    modelos_placa = len(re.findall(r"^\s*\{ \d+, \d+, \"", catalogo, re.M))
    nombres = re.search(r"names\[\]\s*=\s*\{(.*?)\n\s*\};", catalogo, re.S)
    categorias_placa = len(re.findall(r"\{\s*\d+,\s*\"", nombres.group(1))) if nombres else 0
    anota(f"catálogo: el firmware tiene {modelos_fw} modelos en {categorias_fw} categorías; la placa, "
          f"{modelos_placa} en {categorias_placa}")
    if modelos_placa != modelos_fw or categorias_placa != categorias_fw:
        avisa_de("el catálogo de la placa no es el de la etiqueta: regenéralo con tools/gen_catalog.py --tag")


def main() -> int:
    analizador = argparse.ArgumentParser(description="Comprueba la compatibilidad con el firmware del pedal.")
    analizador.add_argument("--tag", help="etiqueta a comprobar (por defecto, la fijada)")
    analizador.add_argument("--repo", help="ruta del clon (por defecto, la del fichero de la etiqueta)")
    analizador.add_argument("--strict", action="store_true", help="salir 1 también si algo quedó sin verificar")
    argumentos = analizador.parse_args()

    if not PIN_FILE.is_file():
        print(f"falta {PIN_FILE}", file=sys.stderr)
        return 2
    pin = json.loads(PIN_FILE.read_text(encoding="utf-8"))
    repo = ROOT / (argumentos.repo or pin["repo"])
    tag = argumentos.tag or pin["tag"]
    print(f"== check_compat · etiqueta {tag} de {pin['repo']}")

    if not (repo / ".git").exists():
        print(f"no hay clon en {repo}: sin nada que comprobar")
        return 1 if argumentos.strict else 0

    proto = tablero(MAIN / "openex" / "openrig_protocol.h")
    router = tablero(MAIN / "openex" / "openrig_router.c")
    ui = tablero(MAIN / "openex" / "openrig_ui.c")
    catalogo = tablero(MAIN / "openex" / "openrig_catalog.c")
    lectura = Lectura(repo, tag)

    comprueba_version(lectura, pin)
    comprueba_comandos(lectura, proto)
    comprueba_respuestas(lectura, proto)
    comprueba_features(lectura, proto)
    comprueba_parametros(lectura, proto, router)
    comprueba_midi(lectura, router, ui)
    comprueba_tono(lectura, ui)
    comprueba_volcado(lectura, proto)
    comprueba_ping_y_acuses(lectura, proto)
    comprueba_catalogo(lectura, catalogo)

    for titulo, lista in (("ROMPE", rompe), ("AVISO", avisa), ("INFO", info), ("SIN VERIFICAR", sin_verificar)):
        if not lista:
            continue
        print(f"\n{titulo} ({len(lista)})")
        for linea in lista:
            print(f"  - {linea}")

    if rompe:
        print("\nLa etiqueta rompe algo que la placa da por hecho.")
        return 1
    if argumentos.strict and sin_verificar:
        print("\nQueda algo sin verificar y se pidió --strict.")
        return 1
    print("\nNada de lo que la placa da por hecho ha cambiado en esta etiqueta.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
