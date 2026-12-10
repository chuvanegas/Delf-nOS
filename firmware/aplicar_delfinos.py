#!/usr/bin/env python3
"""Convierte un firmware base de Flipper (RogueMaster, Momentum, Unleashed…) en DelfínOS.

Uso:
    python3 aplicar_delfinos.py ruta/al/firmware
    python3 aplicar_delfinos.py ruta/al/firmware --version mntm-012   # fija una etiqueta

Pasos, en orden:
  1. (opcional) cambia a la versión estable de Momentum indicada con --version
  2. aplica los parches de código de parches/*.patch (nombres del menú en español)
  3. traduce el sistema con el glosario (sin tocar claves de archivos, comparaciones
     ni nombres internos de apps)
  4. instala las fuentes con tildes y ñ
  5. agrega las animaciones de DelfínOS y traduce las burbujas del delfín

Se puede deshacer todo con:  git checkout -- . && git clean -fd assets applications
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

AQUI = Path(__file__).resolve().parent
RAIZ_DELFINOS = AQUI.parent
sys.path.insert(0, str(RAIZ_DELFINOS / "herramientas"))
sys.path.insert(0, str(RAIZ_DELFINOS / "fuentes"))
import delfin_traductor as dt  # noqa: E402
import u8g2_fuente as u  # noqa: E402

CARPETAS_SISTEMA = ["applications/main", "applications/services", "applications/settings", "applications/system"]
FUENTES = {  # nombre en el firmware -> nombre en u8g2_fuentes_es.c
    "u8g2_font_haxrcorp4089_tr": "u8g2_font_haxrcorp4089_es",
    "u8g2_font_helvB08_tr": "u8g2_font_helvB08_es",
    "u8g2_font_profont11_mr": "u8g2_font_profont11_es",
    "u8g2_font_5x7_tr": "u8g2_font_5x7_es",
}
ANIMACIONES = {"L1_DelfinOS_Salto_128x64": 10, "L1_DelfinOS_Logo_128x64": 8}  # nombre -> peso


def git(fw, *args, check=True):
    return subprocess.run(["git", "-C", str(fw), *args], check=check, capture_output=True, text=True)


def marca_delfinos(fw):
    """Pone la marca de DelfinOS donde la base mostraba la de RogueMaster:
    el logo de la pantalla de instalacion y el slideshow de bienvenida (firstboot)."""
    paso("5b", "Marca DelfinOS (logo de instalacion + bienvenida)")

    # 1) Logo de la pantalla de instalacion/actualizacion (I_Updating_Logo_62x15)
    logo = RAIZ_DELFINOS / "animaciones/logo_instalacion/Updating_Logo_62x15.png"
    destino = fw / "assets/icons/Update/Updating_Logo_62x15.png"
    if logo.exists() and destino.parent.exists():
        shutil.copy(logo, destino)
        for pack in (fw / "assets/packs").glob("*/Icons/Update/Updating_Logo_62x15.png"):
            shutil.copy(logo, pack)
        print("   ✓ logo de instalacion = DelfinOS")
    else:
        print("   ! no pude poner el logo de instalacion, se omite")

    # 1b) Icono grande de la pantalla de instalacion (I_Updating_32x40):
    #     el cuadro de la izquierda que mostraba el personaje de RogueMaster.
    icono = RAIZ_DELFINOS / "animaciones/logo_instalacion/Updating_32x40.png"
    dest_icono = fw / "assets/icons/Update/Updating_32x40.png"
    if icono.exists() and dest_icono.parent.exists():
        shutil.copy(icono, dest_icono)
        for pack in (fw / "assets/packs").glob("*/Icons/Update/Updating_32x40.png"):
            shutil.copy(icono, pack)
        print("   ✓ icono de instalacion (32x40) = delfin DelfinOS")
    else:
        print("   ! no pude poner el icono 32x40, se omite")

    # 2) Slideshow de bienvenida al primer arranque (firstboot)
    fb_src = RAIZ_DELFINOS / "animaciones/firstboot"
    fb_dst = fw / "assets/slideshow/firstboot"
    if fb_src.is_dir() and fb_dst.parent.exists():
        if fb_dst.exists():
            shutil.rmtree(fb_dst)
        shutil.copytree(fb_src, fb_dst)
        print("   ✓ bienvenida (firstboot) = DelfinOS")
    else:
        print("   ! no pude poner la bienvenida, se omite")

    # 3) Pantalla "ACTUALIZADO" que sale una vez al terminar de instalar
    #    (reemplaza el logo gigante ROGUEMASTER FIRMWARE - UPDATED).
    upd = RAIZ_DELFINOS / "animaciones/update_default/frame_00.png"
    upd_dst = fw / "assets/slideshow/update_default/frame_00.png"
    if upd.exists() and upd_dst.parent.exists():
        shutil.copy(upd, upd_dst)
        for pack in (fw / "assets/packs").glob("*/slideshow/update_default/frame_00.png"):
            shutil.copy(upd, pack)
        print("   ✓ pantalla post-instalacion = DelfinOS ACTUALIZADO")
    else:
        print("   ! no pude poner la pantalla de actualizacion, se omite")

    # 4) Creditos (CFW Settings): "RogueMaster Firmware / By RogueMaster" -> DelfinOS
    cred = fw / "applications/main/cfw_app/scenes/cfw_app_scene_misc_credits.c"
    if cred.exists():
        txt = cred.read_text(encoding="utf-8", errors="ignore")
        txt2 = txt.replace("RogueMaster Firmware", "DelfinOS").replace(
            "By RogueMaster", "Por Chu - basado en RogueMaster")
        if txt2 != txt:
            cred.write_text(txt2, encoding="utf-8")
            print("   ✓ creditos = DelfinOS (credita a RogueMaster como base)")

    # 5) Intro del primer arranque (first_start): el "Hey m8" del delfin.
    #    Lo reemplazamos por la bienvenida de DelfinOS (mismos frames que firstboot).
    fs_src = RAIZ_DELFINOS / "animaciones/firstboot"
    fs_dst = fw / "assets/slideshow/first_start"
    if fs_src.is_dir() and fs_dst.parent.exists():
        if fs_dst.exists():
            shutil.rmtree(fs_dst)
        shutil.copytree(fs_src, fs_dst)
        print("   ✓ intro de arranque (first_start) = DelfinOS")

    # 6) Pantalla "Info del firmware" (Ajustes -> Acerca de): rogue-master.net -> DelfinOS
    ab = fw / "applications/settings/about/about.c"
    if ab.exists():
        txt = ab.read_text(encoding="utf-8", errors="ignore")
        txt2 = txt.replace('"rogue-master.net"', '"DelfinOS - por Chu"')
        if txt2 != txt:
            ab.write_text(txt2, encoding="utf-8")
            print("   ✓ Acerca de = DelfinOS")

    # 7) URL del banner de la CLI (device_info / help): repo de RogueMaster -> DelfinOS
    cli = fw / "applications/services/cli/cli_main_commands.c"
    if cli.exists():
        txt = cli.read_text(encoding="utf-8", errors="ignore")
        txt2 = txt.replace(
            "https://github.com/RogueMaster/flipperzero-firmware-wPlugins",
            "https://github.com/chuvanegas/Delf-nOS")
        if txt2 != txt:
            cli.write_text(txt2, encoding="utf-8")
            print("   ✓ banner de CLI = DelfinOS")


def payloads_badusb(fw):
    """Copia los payloads de demostración (educativos, inofensivos) a la carpeta BadUSB."""
    origen = RAIZ_DELFINOS / "payloads"
    destino = fw / "applications/main/bad_usb/resources/badusb/DelfinOS"
    base = fw / "applications/main/bad_usb/resources/badusb"
    if not base.is_dir():
        return  # esta versión no trae payloads empacados; se saltan
    destino.mkdir(parents=True, exist_ok=True)
    n = 0
    for f in sorted(origen.glob("*.txt")):
        shutil.copy2(f, destino / f.name)
        n += 1
    print(f"   ✓ {n} payloads de demostración BadUSB (educativos)")


def paso(n, texto):
    print(f"\n[{n}] {texto}")


def cambiar_version(fw, version):
    paso(1, f"Fijando la versión base: {version}")
    git(fw, "fetch", "--tags", "origin")
    git(fw, "checkout", version)
    subprocess.run(["git", "-C", str(fw), "submodule", "update", "--init", "--recursive"], check=True)
    print("   ✓", git(fw, "log", "--oneline", "-1").stdout.strip())


def relajar_werror_apps(fw):
    """Solo en apps externas: degrada de error a aviso los warnings de truncado. Una
    traducción en español más larga que el texto original puede, en código de terceros,
    fluir hasta una salida de tamaño fijo (snprintf/strncpy) y disparar
    -Werror=format-truncation / stringop-*. En 949 apps eso es incontrolable caso por
    caso; el core del firmware conserva -Werror completo. El peor efecto es un texto
    recortado en pantalla, nunca un build roto."""
    paso("2b", "Relajando -Werror de truncado solo en apps externas")
    ruta = fw / "site_scons/extapps.scons"
    if not ruta.exists():
        print("   ! no encontré site_scons/extapps.scons, se omite")
        return
    txt = ruta.read_text(encoding="utf-8")
    if "-Wno-error=format-truncation" in txt:
        print("   = ya estaba aplicado")
        return
    flags = ('"-Wno-error=format-truncation",\n'
             '        "-Wno-error=stringop-truncation",\n'
             '        "-Wno-error=stringop-overflow",\n'
             '        "-Wno-error=array-bounds",\n'
             '        "-mword-relocations",')
    nuevo = txt.replace('"-mword-relocations",', flags, 1)
    if nuevo == txt:
        print("   ! no ubiqué el punto de inserción en extapps.scons, se omite")
        return
    ruta.write_text(nuevo, encoding="utf-8")
    print("   ✓ apps externas: truncación degradada a aviso (el core mantiene -Werror)")


def quitar_juegos(fw):
    """Elimina del firmware los juegos que no están en la lista de 'los mejores'.
    Lee firmware/juegos_fuera.txt (una carpeta de app por línea, relativa a la raíz
    del firmware) y borra cada una antes de compilar, así su .fap no entra en el
    paquete. Solo afecta a juegos; las demás apps de RogueMaster quedan intactas.
    Idempotente: si una carpeta ya no está, la salta."""
    lista = AQUI / "juegos_fuera.txt"
    if not lista.exists():
        return
    dirs = [l.strip() for l in lista.read_text(encoding="utf-8").splitlines() if l.strip() and not l.startswith("#")]
    paso("1b", f"Quitando {len(dirs)} juegos del firmware (se conservan los mejores)")
    quitados = 0
    for rel in dirs:
        d = fw / rel
        # seguridad: nunca salir de la carpeta del firmware
        if not d.resolve().is_relative_to(fw.resolve()):
            print(f"   ! ruta fuera del firmware, se omite: {rel}")
            continue
        if d.is_dir():
            shutil.rmtree(d)
            quitados += 1
    print(f"   ✓ {quitados} carpetas de juego eliminadas ({len(dirs)-quitados} ya no estaban)")


# Apps inhibidoras (jammers): bloquear señales es ilegal casi en todo el mundo y
# perjudica a terceros, así que DelfínOS no las trae. El detector de jammers se queda.
INHIBIDORES = [
    "applications/external/nrfjammer",
    "applications/external/fz_nrf24_jammer",
    "applications/external/ir_jammer",
]


# Patrones de apps prohibidas por ley/seguridad: jammers (bloquear señales),
# BLE spam (acoso por anuncios BLE) y fuerza bruta de garajes/puertas. Se busca
# en el nombre de carpeta y en el appid, NO en la descripción, para no borrar por
# error el DETECTOR de jammers (ese se queda).
BANNED_PAT = [
    "jammer", "ble_spam", "blespam", "sour_apple", "sourapple",
    "ble_spammer", "blespammer", "bruteforce", "brute_force", "subbrute",
]


def quitar_inhibidores(fw):
    import re
    paso("1c", "Quitando apps prohibidas (jammers, BLE spam, fuerza bruta)")
    quitados = 0
    # 1) lista explícita conocida
    for rel in INHIBIDORES:
        d = fw / rel
        if d.resolve().is_relative_to(fw.resolve()) and d.is_dir():
            shutil.rmtree(d)
            quitados += 1
            print(f"   ✓ fuera: {rel}")
    # 2) barrido por patrón (base-agnóstico: atrapa las de Unleashed u otras bases)
    for fam in fw.glob("applications/**/application.fam"):
        appdir = fam.parent
        base = appdir.name.lower()
        try:
            txt = fam.read_text(encoding="utf-8", errors="ignore")
        except Exception:
            txt = ""
        m = re.search(r'appid\s*=\s*["\']([^"\']+)["\']', txt)
        appid = (m.group(1).lower() if m else "")
        hay = base + " " + appid
        if "detect" in hay:  # NUNCA quitar detectores (el detector de jammers se queda)
            continue
        if any(p in hay for p in BANNED_PAT):
            if appdir.resolve().is_relative_to(fw.resolve()) and appdir.is_dir():
                shutil.rmtree(appdir)
                quitados += 1
                print(f"   ✓ prohibida fuera: {appdir.relative_to(fw)} (appid={appid or base})")
    print(f"   ✓ {quitados} apps prohibidas eliminadas (jammers/BLE spam/fuerza bruta)")


def _appids_y_carpetas(fw):
    """Devuelve (set de appids, set de nombres de carpeta) de todas las apps que
    ya tiene el firmware, para no copiar duplicados."""
    ids, carpetas = set(), set()
    for fam in fw.glob("applications/**/application.fam"):
        carpetas.add(fam.parent.name.lower())
        try:
            t = fam.read_text(encoding="utf-8", errors="ignore")
        except Exception:
            t = ""
        for m in re.finditer(r'appid\s*=\s*["\']([^"\']+)["\']', t):
            ids.add(m.group(1).lower())
    return ids, carpetas


# Repos de donde cosechar apps de la comunidad/firmwares que no tengamos. Cada fuente:
#   (url, rama, kind, [carpetas], etiqueta)
#   kind "pack": apps en <carpeta>/<app>/application.fam (clon shallow completo).
#   kind "fw"  : firmware; se hace sparse-checkout de applications/ y se recorre
#                applications/**/application.fam (ligero, solo esa carpeta).
# Orden = prioridad. all-the-plugins primero (agrega los repos individuales de la
# comunidad); luego los firmwares grandes para no dejar ninguno fuera. El dedupe
# contra la base (RogueMaster) evita duplicados, y el workflow descarta lo que no
# compile. Asi barremos "todo lo de Flipper" sin romper el build.
APP_SOURCES = [
    # Solo apps_source_code = apps del CATALOGO oficial de Flipper (pasaron revision
    # y se mantienen vivas). Se omite non_catalog_apps (cajon sin vetar/abandonadas).
    ("https://github.com/xMasterX/all-the-plugins.git", "dev", "pack",
     ["apps_source_code"], "all-the-plugins (catalogo)"),
    ("https://github.com/Next-Flip/Momentum-Firmware.git", "dev", "fw",
     ["applications"], "Momentum"),
    ("https://github.com/Flipper-XFW/Xtreme-Firmware.git", "dev", "fw",
     ["applications"], "Xtreme"),
    ("https://github.com/DarkFlippers/unleashed-firmware.git", "dev", "fw",
     ["applications"], "Unleashed"),
    ("https://github.com/flipperdevices/flipperzero-firmware.git", "dev", "fw",
     ["applications"], "Oficial"),
]
# Tope de apps nuevas por build (para no disparar el tiempo/disco de CI probando
# cientos de una vez). Si quedan mas, se traen en una segunda tanda.
MAX_HARVEST = 250


def traer_apps_faltantes(fw, sources=None):
    """Clona repos de apps de la comunidad y copia a applications/external SOLO
    las apps externas que NO tenemos ya (por appid y por carpeta). Respeta el
    filtro de prohibidas (jammers/BLE spam/fuerza bruta, conservando detectores),
    solo trae apptype EXTERNAL, y respeta MAX_HARVEST. Escribe la lista de lo
    copiado en .delfinos_added_apps.txt (name|appid) para que el workflow pruebe
    cada una y descarte las que no compilen."""
    import tempfile
    if sources is None:
        sources = APP_SOURCES
    paso("1d", "Cosechar apps de la comunidad que falten (dedupe + filtro de prohibidas)")
    ids, carpetas = _appids_y_carpetas(fw)
    added, lines = [], []
    saltadas_prohibidas = saltadas_juegos = tope = 0
    for url, branch, kind, roots, etiqueta in sources:
        if len(added) >= MAX_HARVEST:
            break
        tmp = Path(tempfile.mkdtemp(prefix="apps_"))
        repo = tmp / "r"
        if kind == "fw":
            # Firmware grande: traer SOLO applications/ (sparse, sin blobs de lo demas).
            ok = subprocess.run(
                ["git", "clone", "--filter=blob:none", "--no-checkout", "--depth", "1",
                 "--branch", branch, url, str(repo)], capture_output=True, text=True)
            if ok.returncode == 0:
                subprocess.run(["git", "-C", str(repo), "sparse-checkout", "init", "--cone"],
                               capture_output=True, text=True)
                subprocess.run(["git", "-C", str(repo), "sparse-checkout", "set"] + list(roots),
                               capture_output=True, text=True)
                ok = subprocess.run(["git", "-C", str(repo), "checkout"],
                                    capture_output=True, text=True)
            r = ok
            glob_pat = "**/application.fam"  # firmwares anidan apps en varias carpetas
        else:
            r = subprocess.run(
                ["git", "clone", "--depth", "1", "--branch", branch, url, str(repo)],
                capture_output=True, text=True)
            glob_pat = "*/application.fam"  # packs: <root>/<app>/application.fam (un nivel)
        if r.returncode != 0:
            print(f"   ! no pude clonar {etiqueta}: {r.stderr.strip()[:160]}")
            shutil.rmtree(tmp, ignore_errors=True)
            continue
        fams = []
        for root in (roots or ["."]):
            fams += sorted((repo / root).glob(glob_pat))
        print(f"   · {etiqueta}: {len(fams)} apps candidatas")
        for fam in fams:
            if len(added) >= MAX_HARVEST:
                tope += 1
                continue
            appdir = fam.parent
            name = appdir.name
            low = name.lower()
            try:
                t = fam.read_text(encoding="utf-8", errors="ignore")
            except Exception:
                t = ""
            if "EXTERNAL" not in t:  # solo apps externas
                continue
            m = re.search(r'appid\s*=\s*["\']([^"\']+)["\']', t)
            appid = (m.group(1).lower() if m else "")
            mc = re.search(r'fap_category\s*=\s*["\']([^"\']+)["\']', t)
            categoria = (mc.group(1).lower() if mc else "")
            hay = low + " " + appid
            # NADA de juegos: solo apps utiles. Se omite categoria Games.
            if categoria == "games" or categoria == "game":
                saltadas_juegos += 1
                continue
            if "detect" not in hay and any(p in hay for p in BANNED_PAT):
                saltadas_prohibidas += 1
                continue  # jammers/BLE spam/fuerza bruta: NO se copian
            if (appid and appid in ids) or low in carpetas:
                continue  # ya la tenemos
            dst = fw / "applications" / "external" / name
            if dst.exists():
                continue
            try:
                shutil.copytree(
                    appdir, dst,
                    ignore=shutil.ignore_patterns("dist", ".vscode", "__pycache__", "*.elf", ".git"))
            except Exception as e:
                print(f"   ! no copie {name}: {e}")
                continue
            if appid:
                ids.add(appid)
            carpetas.add(low)
            added.append(name)
            lines.append(f"{name}|{appid}")
        shutil.rmtree(tmp, ignore_errors=True)
    (fw / ".delfinos_added_apps.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    extra = f"; {tope}+ quedan para otra tanda (tope {MAX_HARVEST})" if tope else ""
    print(f"   ✓ {len(added)} apps utiles nuevas copiadas; {saltadas_juegos} juegos omitidos; "
          f"{saltadas_prohibidas} prohibidas omitidas{extra}")
    print("   · el workflow probara cada una y descartara las que no compilen")


def aplicar_parches(fw):
    paso(2, "Aplicando parches de código (opcionales)")
    for p in sorted((AQUI / "parches").glob("*.patch")):
        if git(fw, "apply", "--reverse", "--check", str(p), check=False).returncode == 0:
            print(f"   = {p.name} (ya estaba aplicado)")
            continue
        # Los parches se escribieron contra una base concreta; en otra base pueden no
        # aplicar. No es fatal: los nombres de menú también los cubre la traducción.
        if git(fw, "apply", "--check", str(p), check=False).returncode != 0:
            print(f"   ~ {p.name}: no aplica en esta base, se omite (la traducción cubre los menús)")
            continue
        r = git(fw, "apply", str(p), check=False)
        if r.returncode:
            print(f"   ~ {p.name}: no se pudo aplicar, se omite\n{r.stderr.strip()}")
            continue
        print(f"   ✓ {p.name}")


def traducir(fw, apps=False):
    paso(3, "Traduciendo el sistema al español")
    terminos, no_traducir = dt.cargar_glosario(RAIZ_DELFINOS / "glosario_es.json")
    protegidos = dt.nombres_de_apps(fw / "applications")
    no_traducir |= protegidos
    terminos = {k: v for k, v in terminos.items() if k not in protegidos}
    total = 0
    for c in CARPETAS_SISTEMA:
        n, archivos, _ = dt.traducir_carpeta(fw / c, terminos, no_traducir, fam_nombre=False,
                                             raiz_comparaciones=fw / "applications")
        total += n
        print(f"   ✓ {c}: {n} textos en {archivos} archivos")
    print(f"   Sistema: {total} textos")
    if apps:
        # Las apps externas (bundled de Momentum + las que descargaste) se traducen con lo que
        # haya en el glosario. Los textos aún no traducidos quedan en inglés, sin romper nada.
        for c in ("applications/external", "applications_user"):
            if not (fw / c).is_dir():
                continue
            n_app, n, archivos = 0, 0, 0
            for app in sorted(p for p in (fw / c).iterdir() if p.is_dir()):
                nn, na, _ = dt.traducir_carpeta(app, terminos, no_traducir, fam_nombre=True,
                                                raiz_comparaciones=app, conservador=True)
                if nn:
                    n_app += 1; n += nn; archivos += na
            print(f"   ✓ {c}: {n} textos en {archivos} archivos de {n_app} apps")


def preparar_fuentes(fw):
    """Revisa y prepara las fuentes ANTES de tocar nada, para no dejar la copia a medias."""
    ruta = fw / "lib/u8g2/u8g2_fonts.c"
    texto = ruta.read_text(encoding="latin-1")
    nuevas = (RAIZ_DELFINOS / "fuentes/u8g2_fuentes_es.c").read_text(encoding="latin-1")
    resumen = []
    for nombre_fw, nombre_es in FUENTES.items():
        datos = u.extraer_arreglo(nuevas, nombre_es)
        _, g_nuevo = u.decodificar(datos)
        _, g_fw = u.decodificar(u.extraer_arreglo(texto, nombre_fw))
        distintos = [chr(k) for k in g_fw if u._recortar(g_fw[k]) != g_nuevo.get(k)]
        if distintos:
            sys.exit(f"✗ {nombre_fw} de esta versión no coincide con la de DelfínOS ({''.join(distintos)[:20]}).\n"
                     "  Regenera las fuentes con fuentes/generar_fuentes.py o usa --version mntm-012")
        # El arreglo termina en el último literal "..." seguido de ; (los datos pueden tener ; dentro)
        patron = re.compile(r"const uint8_t " + re.escape(nombre_fw) +
                            r"\[\d+\][^=]*=\s*(?:\s*\"(?:[^\"\\]|\\.)*\")+\s*;")
        reemplazo = u.a_c(nombre_fw, datos).rstrip()
        texto, n = patron.subn(lambda _: reemplazo, texto, count=1)
        if n != 1:
            sys.exit(f"✗ No encontré {nombre_fw} en {ruta}")
        resumen.append(f"{nombre_fw}: {len(g_nuevo)} letras")
    return ruta, texto, resumen


def instalar_fuentes(fuentes):
    paso(4, "Instalando fuentes con tildes y ñ")
    ruta, texto, resumen = fuentes
    ruta.write_text(texto, encoding="latin-1")
    for r in resumen:
        print("   ✓", r)


SALUDO = {"es": "¡Hola! Soy\\nDelfínOS", "en": "Hi! I'm\\nDelfinOS"}


def animaciones(fw, idioma="es"):
    paso(5, "Animaciones y burbujas del delfín")
    destino = fw / "assets/dolphin/external"
    origen = RAIZ_DELFINOS / "animaciones/dolphin"
    for nombre in ANIMACIONES:
        if (destino / nombre).exists():
            shutil.rmtree(destino / nombre)
        shutil.copytree(origen / nombre, destino / nombre)
    # El saludo del salto va según el idioma (el meta trae el marcador DELFINOS_SALUDO).
    meta_salto = destino / "L1_DelfinOS_Salto_128x64" / "meta.txt"
    meta_salto.write_text(meta_salto.read_text(encoding="utf-8").replace("DELFINOS_SALUDO", SALUDO[idioma]),
                          encoding="utf-8")
    # Dejar en el escritorio SOLO las animaciones de DelfinOS: borrar las que
    # trae el firmware base (Pikachu, memes, personajes con textos corridos).
    for sub in destino.iterdir():
        if sub.is_dir() and sub.name not in ANIMACIONES:
            shutil.rmtree(sub, ignore_errors=True)
    # Reescribir el manifest desde cero con unicamente las nuestras.
    lineas = ["Filetype: Flipper Animation Manifest", "Version: 1", ""]
    for nombre, peso in ANIMACIONES.items():
        lineas += [
            f"Name: {nombre}",
            "Min butthurt: 0",
            "Max butthurt: 18",
            "Min level: 1",
            "Max level: 30",
            f"Weight: {peso}",
            "",
        ]
    manifiesto = destino / "manifest.txt"
    manifiesto.write_text("\n".join(lineas).rstrip("\n") + "\n", encoding="utf-8")
    print(f"   ✓ escritorio SOLO con {len(ANIMACIONES)} animaciones de DelfinOS (borradas las ajenas)")

    if idioma != "es":
        return
    burbujas = json.loads((RAIZ_DELFINOS / "animaciones/burbujas_es.json").read_text(encoding="utf-8"))
    n = 0
    for meta in sorted((fw / "assets/dolphin").glob("*/*/meta.txt")):
        textos = burbujas.get(meta.parent.name)
        if not textos:
            continue
        lineas = meta.read_text(encoding="utf-8").split("\n")
        idx = [i for i, l in enumerate(lineas) if l.startswith("Text: ")]
        if len(idx) != len(textos):
            print(f"   ! {meta.parent.name}: cambió el número de burbujas, se deja igual")
            continue
        for i, t in zip(idx, textos):
            lineas[i] = "Text: " + t.replace("\n", "\\n")
        meta.write_text("\n".join(lineas), encoding="utf-8")
        n += 1
    print(f"   ✓ burbujas traducidas en {n} animaciones")


def incluir_delfinia(fw):
    """Copia la app DelfinIA (mando universal) al arbol del firmware, en
    applications/external, para que se compile y quede PREINSTALADA en la SD
    (el updater empaqueta las .fap de external en /ext/apps). Se copia tal cual
    (ya esta en espanol y con los nombres de botones estandar), sin traducir."""
    paso("7", "Incluir la app DelfinIA (mando universal) preinstalada")
    src = RAIZ_DELFINOS / "delfinia"
    dst = fw / "applications/external/delfinia"
    if not (src / "application.fam").exists():
        print("   ! no encuentro la app delfinia, se omite")
        return
    # Copia recursiva: hay que llevar TAMBIEN la carpeta icons/ (fap_icon_assets),
    # si no el firmware genera delfinia_icons.h vacio y falla con 'I_power undeclared'.
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(
        src, dst,
        ignore=shutil.ignore_patterns("dist", ".vscode", "__pycache__", "*.elf", ".git"))
    n = sum(1 for _ in dst.rglob("*") if _.is_file())
    print(f"   ✓ DelfinIA copiada ({n} archivos, con icons/) -> saldra en Apps > Tools")


def incluir_delfin_bt(fw):
    """Copia la app DelfinBT (control Bluetooth BLE HID para Android/Google TV
    y cajas Claro/Tigo/Movistar) al arbol del firmware, en applications/external.
    Trae su banco de PERFILES (.dbt) en profiles_db/, que se empaqueta como
    fap_file_assets y se despliega en /ext/apps_assets/delfin_bt. Se copia
    recursivo (hay subcarpeta profiles_db) sin basura de build."""
    paso("7b", "Incluir la app DelfinBT (control Bluetooth) preinstalada")
    src = RAIZ_DELFINOS / "delfin_bt"
    dst = fw / "applications/external/delfin_bt"
    if not (src / "application.fam").exists():
        print("   ! no encuentro la app delfin_bt, se omite")
        return
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(
        src, dst,
        ignore=shutil.ignore_patterns("dist", ".vscode", "__pycache__", "*.elf", ".git"))
    n = sum(1 for _ in (dst / "profiles_db").glob("*.dbt")) if (dst / "profiles_db").is_dir() else 0
    print(f"   ✓ DelfinBT copiada (banco: {n} perfiles) -> saldra en Apps > Bluetooth")


def incluir_biblia(fw):
    """Copia la app Biblia RV1909 (Santa Biblia Reina-Valera 1909, dominio
    publico) al arbol del firmware, en applications/external, para que se
    compile y quede PREINSTALADA. Es un arbol con subcarpetas (src/ y files/
    con los binarios de los 66 libros ~4 MB), por eso se copia recursivo
    conservando la estructura. Ya esta en espanol; no se traduce."""
    paso("8", "Incluir la app Biblia RV1909 (Reina-Valera) preinstalada")
    src = RAIZ_DELFINOS / "biblia"
    dst = fw / "applications/external/biblia"
    if not (src / "application.fam").exists():
        print("   ! no encuentro la app biblia, se omite")
        return
    if dst.exists():
        shutil.rmtree(dst)
    # La app ya NO embebe los textos (fap_file_assets quitado) para que abra al
    # instante; no hace falta copiar files/ al arbol de la app.
    shutil.copytree(
        src, dst,
        ignore=shutil.ignore_patterns("dist", ".vscode", "__pycache__", "*.elf", ".git", "files"))
    # Desplegar los textos a los recursos de la SD en /ext/apps_data/bible/, que es
    # la ruta que la app busca PRIMERO. Asi funciona sin despliegue en caliente.
    textos = src / "files"
    res = None
    for cand in (fw / "assets/resources", fw / "assets" / "resources"):
        if cand.is_dir():
            res = cand
            break
    if res is None and (fw / "assets").is_dir():
        res = fw / "assets/resources"
        res.mkdir(parents=True, exist_ok=True)
    copiados = 0
    if res is not None:
        destb = res / "apps_data" / "bible"
        destb.mkdir(parents=True, exist_ok=True)
        for b in ("bible_text.bin", "verse_index.bin"):
            if (textos / b).exists():
                shutil.copy(textos / b, destb / b)
                copiados += 1
    n = sum(1 for _ in dst.rglob("*") if _.is_file())
    print(f"   ✓ Biblia RV1909 copiada ({n} archivos, .fap ligera) + {copiados} textos "
          f"desplegados a /ext/apps_data/bible/ -> saldra en Apps > Tools")


def instalar_base_ir(fw):
    """Copia el Super Diccionario IR (mandos_extra/infrared) a los recursos de
    la SD del firmware (assets/resources/infrared), para que DelfinOS venga con
    la base de 12.000+ controles PRECARGADA en /ext/infrared. DelfinIA y la app
    Infrared normal la encuentran de una. Es aditivo: no borra lo que ya trae
    el firmware, solo suma las carpetas por tipo de equipo (en espanol)."""
    paso("9", "Instalar la base IR mundial (mandos_extra/infrared) en la SD")
    src = RAIZ_DELFINOS / "mandos_extra" / "infrared"
    dst = fw / "assets" / "resources" / "infrared"
    if not src.is_dir():
        print("   ! no encuentro mandos_extra/infrared, se omite")
        return
    dst.mkdir(parents=True, exist_ok=True)
    copiados = 0
    for f in src.rglob("*"):
        if f.is_file():
            rel = f.relative_to(src)
            destino = dst / rel
            destino.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, destino)
            if f.suffix == ".ir":
                copiados += 1
    print(f"   ✓ Base IR instalada ({copiados} controles) -> SD /ext/infrared")


def incluir_placa_aio(fw):
    """Copia la app 'Placa AIO' (asistente de la placa 3 en 1: ESP32 + CC1101 +
    NRF24). Detecta en que pines estan el ESP32 (UART 13/14 o 15/16) y el
    CC1101 (CS pin 4 o 7) y los guarda en los ajustes CFW del sistema, que son
    los que leen WiFi Marauder, ESP Flasher y el driver del CC1101 externo.
    Usa la API cfw_settings de RogueMaster, por eso se compila dentro del
    firmware y no con ufbt."""
    paso("7b", "Incluir la app Placa AIO (asistente de la placa 3 en 1)")
    src = RAIZ_DELFINOS / "placa_aio"
    dst = fw / "applications/external/placa_aio"
    if not (src / "application.fam").exists():
        print("   ! no encuentro la app placa_aio, se omite")
        return
    if not (fw / "lib/cfw/settings.h").exists():
        print("   ! esta base no tiene lib/cfw (no es RogueMaster), se omite Placa AIO")
        return
    dst.mkdir(parents=True, exist_ok=True)
    copiados = 0
    for f in src.iterdir():
        if f.is_file() and f.suffix in (".fam", ".c", ".h", ".png"):
            shutil.copy(f, dst / f.name)
            copiados += 1
    print(f"   ✓ Placa AIO copiada ({copiados} archivos) -> saldra en Apps > GPIO")


def iconos_subghz(fw):
    """Reemplaza los iconos meme de RogueMaster en la pantalla de Sub-GHz 'Leer'
    (el Pikachu con audífonos / troll) por el delfín de DelfínOS.
    receiver.c usa I_Scanning_123x52 (radio interno) e I_Fishing_123x52 (externo).
    Hay que mantener el tamaño 123x52 o el símbolo compilado no coincide."""
    paso("8", "Iconos de Sub-GHz (quitar Pikachu de 'Leer')")
    src = RAIZ_DELFINOS / "animaciones/iconos_subghz"
    dst = fw / "assets/icons/SubGhz"
    n = 0
    for nombre in ("Scanning_123x52.png", "Fishing_123x52.png"):
        s = src / nombre
        if s.exists() and dst.is_dir():
            shutil.copy(s, dst / nombre)
            n += 1
    if n:
        print(f"   ✓ {n} iconos de Sub-GHz reemplazados por el delfín de DelfínOS")
    else:
        print("   ! no encontré los iconos de Sub-GHz, se omite")


def main():
    ap = argparse.ArgumentParser(description="Convierte Momentum en DelfínOS.")
    ap.add_argument("firmware", type=Path, help="carpeta del clon de Momentum (p. ej. ~/Documents/DelfinOS)")
    ap.add_argument("--version", help="etiqueta de Momentum a usar, p. ej. mntm-012")
    ap.add_argument("--con-apps", action="store_true",
                    help="traducir también las apps externas (usa el glosario; lo que falte queda en inglés)")
    ap.add_argument("--idioma", choices=["es", "en"], default="es",
                    help="es: DelfínOS en español (por defecto). en: DelfínOS en inglés "
                         "(logo, animaciones y nombres de DelfínOS, pero sin traducir los textos)")
    ap.add_argument("--sin-juegos", dest="sin_juegos", action="store_true",
                    help="recorta los juegos segun juegos_fuera.txt. Por defecto DelfínOS "
                         "CONSERVA todas las apps y juegos de la base ('de todo').")
    ap.add_argument("--sin-extra-apps", dest="sin_extra_apps", action="store_true",
                    help="no cosechar apps de la comunidad (por defecto SÍ trae las que falten).")
    a = ap.parse_args()
    fw = a.firmware.expanduser().resolve()
    if not (fw / "fbt").exists() or not (fw / "applications").is_dir():
        sys.exit(f"{fw} no parece un firmware base de Flipper (no encuentro fbt ni applications/).")
    if git(fw, "status", "--porcelain", "--untracked-files=no").stdout.strip():
        sys.exit("La copia tiene cambios sin guardar. Para empezar limpio:\n"
                 f"  cd {fw} && git checkout -- . && git clean -fd assets applications")
    if a.version:
        cambiar_version(fw, a.version)
    if a.sin_juegos:
        quitar_juegos(fw)
    else:
        paso("1b", "Conservando TODAS las apps y juegos de la base (modo 'de todo')")
    quitar_inhibidores(fw)
    if a.con_apps and not a.sin_extra_apps:
        traer_apps_faltantes(fw)
        quitar_inhibidores(fw)  # re-filtra por si la cosecha trajo algo prohibido
    fuentes = preparar_fuentes(fw)
    if a.idioma == "es":
        aplicar_parches(fw)
        traducir(fw, apps=a.con_apps)
    else:
        paso(2, "Idioma inglés: se omite la traducción (se mantiene el texto original)")
        paso(3, "DelfínOS en inglés: solo marca, fuentes y animaciones")
    if a.con_apps:
        relajar_werror_apps(fw)
    instalar_fuentes(fuentes)
    animaciones(fw, a.idioma)
    iconos_subghz(fw)
    marca_delfinos(fw)
    paso(6, "Payloads BadUSB de demostración")
    payloads_badusb(fw)
    incluir_delfinia(fw)
    incluir_delfin_bt(fw)
    # NOTA: DelfinBT enlaza el perfil BLE HID dentro de la propia FAP con
    # fap_libs=["ble_profile"] (igual que la app "Bluetooth Remote" oficial).
    # NO se toca targets/f7/api_symbols.csv: exportar ble_profile_hid* alli deja
    # referencias sin definir en el firmware (la lib solo se enlaza a las FAP),
    # lo que rompe el enlace del firmware (undefined reference to 'ble_profile_hid').
    incluir_biblia(fw)
    incluir_placa_aio(fw)
    # NOTA: la base IR mundial (12.000+ controles) NO se mete en el firmware.
    # El empaquetador de recursos de RogueMaster (fbt_resources.py) solo despliega
    # los .fap y los recursos propios de cada app; ignora assets/resources/infrared.
    # Ademas meter 12.000 archivos en el updater hace la instalacion lentisima y
    # puede corromper la SD. La base se entrega como zip aparte para copiar a
    # /ext/infrared en la SD (ver release). Dejamos la funcion por si una base
    # distinta a RogueMaster si despliega assets/resources, pero por defecto NO se llama.
    # instalar_base_ir(fw)
    marca = "es" if a.idioma == "es" else "en"
    print(f"\n✓ Listo (idioma: {a.idioma}). Ahora compila con:  ./compilar_delfinos.sh {fw} 0.1-{marca}")


if __name__ == "__main__":
    main()
