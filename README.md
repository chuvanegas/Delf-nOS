# DelfínOS 🐬

**El sistema operativo del Flipper Zero, en español, para todo el mundo hispanohablante.**
Basado en **RogueMaster** (rama `420`, la que más apps trae), con sus apps curadas,
traducidas y los menús en español. 100% pro, pensado para ser estable. Uso educativo
y de laboratorio.

> Creado por **Chu**.

---

## ⚡ Instalar DelfínOS

Descarga la última versión desde **[Releases](https://github.com/chuvanegas/Delf-nOS/releases/latest)**.
Hay dos archivos: `delfinos-X.Y-es.tgz` (español) y `delfinos-X.Y-en.tgz` (inglés).

Elige la forma que más te sirva:

### Opción A — con qFlipper (computadora, la más sencilla)
1. Instala **qFlipper** (gratis, oficial de Flipper) en tu PC/Mac.
2. Conecta tu Flipper Zero por USB.
3. En qFlipper: **⋮ → Install from file** y elige el `.tgz` que descargaste.
4. Espera a que termine y se reinicie. ¡Listo, ya tienes DelfínOS!

### Opción B — desde el navegador (sin instalar nada)
Instalador web de DelfínOS (WebUSB, **sin pasar por Flipper Lab**). Conectas el
Flipper por USB y se instala desde la página. *(Enlace en la página de DelfínOS.)*

### Opción C — con la app de Flipper en el celular
Copia el `.tgz` a la tarjeta SD (carpeta `/update/`) y aplícalo desde
**Settings → Firmware Update** en el propio Flipper.

> Si algo sale mal, el Flipper **no se daña**: siempre puedes recuperar con qFlipper.

---

### Solo mis apps (DelfinIA, Biblia, DelfinBT, Placa AIO)
Están aparte en el Release **[mis-apps](https://github.com/chuvanegas/Delf-nOS/releases/tag/mis-apps)**:
`delfinos-mis-apps.zip` trae la estructura de la SD (copias su contenido a la raíz de la
tarjeta) y cada `.fap` suelto. Se recompila solo cada vez que cambia una de las apps
(workflow **Compilar mis apps**).

---

## ✨ Qué trae

- **Base RogueMaster completa**, con todas sus apps (seguridad, Sub-GHz, NFC, RFID,
  infrarrojo, GPIO, Bluetooth, USB/BadUSB, radio FM…), **sin quitar ninguna** — solo traducidas.
- **Todas las apps de Momentum, Unleashed, el catálogo oficial de Flipper y las apps
  oficiales extra** que RogueMaster no tenía, **sin repetidas**
  (se comparan por id, por nombre y por código; ver `firmware/cosecha.py`).
- **Juegos: solo los básicos** — Snake, Tetris, Flappy Bird, 2048, Arkanoid, Tic Tac Toe,
  Buscaminas, Solitario, Sudoku y Pong (`firmware/juegos_basicos.txt`).
- Cada versión trae un **informe de apps** (`informe_apps-es.md`): qué entró, de dónde,
  qué estaba repetido y qué no compiló.
- **Sistema y menús en español**, con tildes y ñ, fuentes adaptadas y animaciones del delfín.
- **Catálogo de apps** curado (RogueMaster + catálogo oficial de Flipper + comunidad),
  **sin jammers**.
- Versión en **inglés** también disponible.

---

## 🚀 El invento: DelfínOS Conectado (en construcción)

La meta es que el Flipper sea autónomo y "como un teléfono", usando una placa **ESP32**
(WiFi) unida por los pines GPIO. Tres piezas, en este orden:

1. **🛒 Tienda / Actualizador.** Al conectarse a internet, el Flipper avisa solo:
   "🆕 nueva versión del sistema" o "⬆️ N apps por actualizar", y actualizas **una por
   una** o **todo de una vez** — sin depender de revisar la web.
2. **🔎 Consultas.** Buscar cosas sencillas (qué es X, clima, diccionario…) con APIs
   públicas **gratis ($0)**. Un **Modo IA** opcional (Claude) queda apagado por defecto.
3. **🔄 Actualización de firmware por WiFi** (fase futura).

El catálogo web se mantiene **siempre al día** con un robot que descubre apps nuevas del
ecosistema y las deja "en pruebas" para revisión. El diseño completo está en
[`documentos/superpoderes/especificaciones/`](documentos/superpoderes/especificaciones/).

> **Seguridad:** la clave de la API de Claude (solo para el Modo IA) vive en el servidor
> del dueño, **nunca** en el Flipper ni en la placa.

---

## 📂 Qué hay en este repo

| Carpeta | Qué es |
|---|---|
| `firmware/` | Convierte RogueMaster en DelfínOS: traducción, fuentes, animaciones, curado de juegos |
| `catalogo/` | Catálogo web de apps (listas **Estable** y **En pruebas**, panel de admin) |
| `traductor/` | Traductor web de apps al español |
| `herramientas/` | El motor de traducción y scripts por lotes |
| `servidor/` | Backend opcional para compilar apps desde la web |
| `glosario/`, `fuentes/`, `animaciones/`, `payloads/` | Recursos del sistema |
| `documentos/` | Diseño y documentación del invento |

---

## 🛠️ Compilar DelfínOS tú mismo

**En la nube (recomendado, sin Mac):** pestaña **Actions → Compilar DelfínOS → Run
workflow**. Clona RogueMaster, aplica DelfínOS y publica los `.tgz` (ES y EN) en Releases.

**A mano**, dentro de `firmware/`:

```bash
git clone --branch 420 --recurse-submodules https://github.com/RogueMaster/flipperzero-firmware-wPlugins.git ~/Documents/DelfinOS
python3 aplicar_delfinos.py ~/Documents/DelfinOS --con-apps   # español, con apps traducidas
./compilar_delfinos.sh ~/Documents/DelfinOS 0.3-es
```

Detalle en [`firmware/README.md`](firmware/README.md).

---

## ⚖️ Reglas fijas

- **Sin jammers** ni ataques indiscriminados: inhiben a terceros y son ilegales casi en
  todo el mundo. El catálogo y el servidor los rechazan.
- Uso **educativo y de laboratorio**; equipos propios o con autorización. Revisa las
  leyes de tu país.

## ✅ Pruebas

```bash
python3 -m pytest -q tests/
```
