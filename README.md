# DelfínOS 🐬

**El sistema operativo del Flipper Zero, en español, para todo el mundo.** Basado en RogueMaster (rama `420`, la que más trae), con las mejores apps curadas, traducidas y probadas. Uso educativo y de laboratorio.

Este repo tiene **todo**: la app web, el sistema (firmware), el compilador y el traductor.

---

## 1. 🌐 La app web

| Carpeta | Qué es |
|---|---|
| `index.html` | Sitio de DelfínOS: instalador (Flipper Lab), idioma ES/EN, donación y panel de administrador |
| `catalogo/` | Catálogo de **629 apps** curadas (Momentum + oficial + comunidad, sin jammers). Listas **Estable** y **En pruebas**, agregar desde GitHub, aviso de duplicados, pasar a estable y botón **Compilar** |
| `traductor/` | Traductor web de apps: cargas una app y te la devuelve en español, validando formato y que quepa en pantalla |

El catálogo y el panel de admin son privados (solo el dueño). Para que el botón Compilar funcione hay que servir la web desde tu servidor (ver §3).

## 2. 📟 El sistema (firmware)

Convierte una copia del firmware base (RogueMaster) en DelfínOS. Lo más fácil es dejar que lo compile GitHub Actions en la nube (ver abajo). A mano, dentro de `firmware/`:

```bash
git clone --branch 420 --recurse-submodules https://github.com/RogueMaster/flipperzero-firmware-wPlugins.git ~/Documents/DelfinOS
python3 aplicar_delfinos.py ~/Documents/DelfinOS --con-apps   # español
python3 aplicar_delfinos.py ~/Documents/DelfinOS --idioma en  # inglés
./compilar_delfinos.sh ~/Documents/DelfinOS 0.1-es
```

**En la nube (recomendado, sin Mac):** pestaña **Actions → Compilar DelfínOS → Run workflow**. Clona RogueMaster, aplica DelfínOS y publica los `.tgz` (español e inglés) en Releases.

**Automático:** el flujo **Vigilar RogueMaster** revisa todos los días la rama `420`. Si hay cambios, traduce con Claude solo los textos nuevos (lo ya traducido sale del glosario), guarda el glosario en este repo, anota la versión en `estado/roguemaster_420.txt` y lanza la compilación con esa misma versión. Necesita el secreto `ANTHROPIC_API_KEY` en *Settings → Secrets and variables → Actions*; sin él compila igual y lo nuevo queda en inglés. Los textos que no pasan la validación quedan en `glosario/apps_revisar.json` para revisarlos a mano.

Hace: traducción del sistema, fuentes con tildes y ñ, animaciones del delfín, nombres de menú en español y payloads BadUSB educativos. Detalle en `firmware/README.md`. Usa `glosario_es.json`, `glosario/`, `fuentes/`, `animaciones/` y `payloads/`.

## 3. 🔨 El compilador (servidor)

`servidor/` es el backend que hace que **compilar sea 100% web**: recibe el enlace de GitHub de una app, la clona, la compila con `ufbt` y devuelve el `.fap` y los errores.

```bash
cd servidor && docker build -t delfinos-build . && docker run -d -p 8000:8000 delfinos-build
```

Pon su URL en la constante `SERVIDOR` de `catalogo/index.html` y sirve la web desde tu servidor; así el botón **Compilar** valida y crea apps desde el navegador. Detalle en `servidor/README.md`.

> Compilar un `.fap` necesita el toolchain ARM (`ufbt`): no cabe dentro de un navegador. Por eso el compilador es un servidor que la web llama.

## 4. 🈺 El traductor

- **Web:** `traductor/`.
- **En la Mac / por lotes:** `herramientas/clonar_app.py` (clona de GitHub, traduce, avisa si ya existe), `herramientas/traducir_con_claude.py` (traduce con Claude por lotes), `herramientas/delfin_traductor.py` (el motor, sin tocar claves ni nombres internos).

---

## El pipeline completo
**Encuentras una app en GitHub → la agregas a «En pruebas» (pegando el link) → el sistema avisa si ya existe → la compilas y validas desde la web → si funciona, la pasas a «Estable» → la gente instala DelfínOS desde la web.**

## Reglas fijas
- **Sin jammers** ni ataque indiscriminado: inhiben a terceros y son ilegales casi en todo el mundo. El catálogo y el servidor los rechazan.
- Uso **educativo y de laboratorio**; equipos propios o con autorización. Revisa las leyes de tu país.

## Pruebas
```bash
python3 -m pytest -q tests/
```
