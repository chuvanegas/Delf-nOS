# DelfínOS: apps unificadas — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Que DelfínOS traiga todas las apps de RogueMaster + Momentum + Unleashed sin repetidas y solo 10 juegos básicos.

**Architecture:** Módulo puro `firmware/cosecha.py` (leer manifiestos, normalizar nombres, huella de código, elegir nuevas, elegir juegos a quitar, informe). `aplicar_delfinos.py` lo llama. Workflow con script compartido de prueba de compilación.

**Tech Stack:** Python 3.12 (stdlib), pytest, GitHub Actions, fbt.

**Spec:** `docs/superpowers/specs/2026-12-11-delfinos-apps-unificadas-design.md`

## Global Constraints

- Prioridad: RogueMaster > Momentum-Apps > all-the-plugins > Momentum-FW > Unleashed-FW > Xtreme > Oficial.
- Repetida: mismo appid, mismo nombre normalizado, o parecido de código ≥ 0.75; 0.40–0.75 = "parecida".
- Juegos básicos: `snake tetris flappy_bird 2048_improved arkanoid tictactoe minesweeper solitaire sudoku pong`.
- Solo apptypes `EXTERNAL` y `MENUEXTERNAL`; app = carpeta con `application.fam` a un nivel de la raíz de la fuente.
- Se conservan `quitar_inhibidores` y todo lo demás de `aplicar_delfinos.py`.

## Review Focus

- `application.fam` con varias `App(...)` (plugins + app): la carpeta se juzga por su primera app EXTERNAL/MENUEXTERNAL.
- Carpeta destino ya existente con otra app: se copia como `<carpeta>_<sufijo fuente>`.
- Manifiesto sin `fap_category` o con comillas simples: no debe romper la lectura.
- Carpetas sin `.c` (huella vacía): parecido 0, nunca repetida por código.
- Un juego básico ausente en la base: el informe lo avisa, no falla.

---

### Task 1: `firmware/cosecha.py` con pruebas

**Files:** Create `firmware/cosecha.py`, `firmware/juegos_basicos.txt`, `tests/test_cosecha.py`

**Interfaces (Produces):**
- `App(appid: str, nombre: str, categoria: str, carpeta: Path, fuente: str)` (dataclass frozen)
- `leer_manifiesto(fam: Path, fuente: str) -> App | None`
- `apps_en(raiz: Path, fuente: str) -> list[App]` (`raiz/*/application.fam`)
- `normalizar_nombre(nombre: str) -> str`
- `es_juego(app: App) -> bool`
- `huella(carpeta: Path) -> frozenset[int]`; `parecido(a, b) -> float`
- `elegir_nuevas(base: list[App], candidatas: list[App], prohibida: Callable[[App], bool]) -> Seleccion`
  con `Seleccion.nuevas: list[App]`, `.repetidas: list[tuple[App, str]]`, `.parecidas: list[tuple[App, str]]`, `.juegos: list[App]`, `.prohibidas: list[App]`
- `juegos_a_quitar(base: list[App], basicos: set[str]) -> list[App]`
- `informe_md(sel: Seleccion, juegos_quitados: list[App], faltan_basicos: list[str], fallidas: list[str]) -> str`

- [ ] Tests: lectura de manifiesto (comillas simples, varias App, tipo no externo → None); `normalizar_nombre("[ESP32] WiFi Marauder v1.2") == normalizar_nombre("ESP32 WiFi-Marauder")`; repetida por appid, por nombre y por código (copia con otro appid y nombre); parecida 0.4–0.75 entra y queda en `.parecidas`; juegos y prohibidas no entran; dos candidatas iguales de distinta fuente → entra solo la primera; `juegos_a_quitar` respeta la lista.
- [ ] Implementar, correr `python3 -m pytest -q tests/`, commit.

### Task 2: Integrar en `aplicar_delfinos.py`

**Files:** Modify `firmware/aplicar_delfinos.py`; delete `firmware/juegos_fuera.txt` (lo reemplaza `juegos_basicos.txt`).

- [ ] `APP_SOURCES` con las fuentes de la spec (Momentum-Apps `dev` raíz `.`; all-the-plugins `dev` raíces `apps_source_code base_pack non_catalog_apps`), sin `MAX_HARVEST`.
- [ ] `traer_apps_faltantes` usa `cosecha.elegir_nuevas`; destino ocupado → sufijo; escribe `.delfinos_added_apps.txt` (`carpeta|appid`) e `informe_apps.md` en la raíz del firmware.
- [ ] `dejar_solo_juegos_basicos(fw)` reemplaza `quitar_juegos`, corre por defecto; `--todos-los-juegos` lo desactiva.
- [ ] Verificar contra los clones reales de RM/Momentum-Apps/all-the-plugins (sin compilar): cantidad de nuevas, repetidas y juegos; commit.

### Task 3: Workflow y documentación

**Files:** Create `firmware/probar_cosecha.sh`; Modify `.github/workflows/build.yml`, `README.md`, `firmware/README.md`, `docs/juegos_quitados.md`.

- [ ] `probar_cosecha.sh <fw>`: compila cada `fap_<appid>` de `.delfinos_added_apps.txt`, quita las que fallan del árbol y las agrega a `informe_apps.md` bajo "No compilaron".
- [ ] `build.yml`: EN también cosecha (`--con-apps` no traduce en EN), ambos usan el script, input `publicar` (bool, default true), artefacto incluye `informe_apps-*.md`.
- [ ] Docs actualizados; commit; push; disparar workflow con `publicar=false` y revisar resultado.
