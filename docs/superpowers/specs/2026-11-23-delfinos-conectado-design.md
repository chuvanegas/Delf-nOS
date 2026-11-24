# DelfínOS Conectado — Diseño

Fecha: 2026-11-23 · Estado: borrador para aprobación

## Intención y porqué

Hoy DelfínOS (base RogueMaster) se instala y usa, pero para actualizar apps o
el firmware hay que pasar por qFlipper/celular, y no hay forma de preguntar ni
buscar información desde el propio Flipper. El dueño quiere que el Flipper sea
más autónomo y "como un teléfono": que avise cuándo hay apps por actualizar y
las actualice solo, y poder hacer consultas sencillas sin costo.

El Flipper Zero no tiene internet propio (ni WiFi ni TLS). Todo lo conectado
pasa por una **placa ESP32** unida por los pines GPIO, que hace el WiFi+HTTPS y
habla con el Flipper por un cable interno (UART). Se usará el firmware
**FlipperHTTP** en la ESP32 (ya probado en el ecosistema, compatible con
RogueMaster), que da GET/POST genéricos sobre HTTPS desde las apps `.fap`.

## Objetivos

- **Catálogo web siempre actualizado (continuo, prioridad #0):** un robot
  automático busca apps nuevas en el ecosistema (catálogo oficial de Flipper +
  RogueMaster/Momentum/Unleashed + búsqueda en GitHub por `application.fam`),
  las compara con el catálogo y agrega lo nuevo. Requiere que la web se sirva
  desde un sitio que el robot pueda escribir (ver "Hosting del catálogo").
- **Tienda/Actualizador DelfínOS (prioridad #1):** app `.fap` que lista las apps
  de DelfínOS, marca las que tienen actualización ("⬆️ N por actualizar"),
  instala/actualiza por WiFi, y avisa si hay firmware nuevo. **Al conectar a
  internet, chequea solo** y muestra alerta de sistema y/o apps; permite
  actualizar **una por una** o **"Actualizar todo"**.
- **DelfínIA — asistente (prioridad #2):** app `.fap` que entiende lo que el
  usuario quiere y **responde** o **actúa**:
  - **Consultas:** "cosas sencillas" con APIs públicas gratis (Wikipedia,
    DuckDuckGo, Open-Meteo, Wiktionary) a **costo $0**.
  - **Acciones (lanzador inteligente):** "prender la TV", "leer NFC", "clonar
    RFID" → elige la mejor app con un **mapa de intenciones → app** curado y la
    **lanza** (vía el servicio `loader` del Flipper), pasándole el archivo/acción
    cuando aplica. Acciones universales (prender/apagar TV) se ejecutan solas;
    otras (leer una tarjeta) abren la app lista y el usuario confirma.
  - **Dos cerebros:** 🆓 palabras clave (offline, $0, frases que definimos) y, si
    no entiende, 🧠 Modo IA (Claude) opcional para cualquier forma de decirlo.
    El Modo IA queda apagado por defecto.
  - **Multi-firmware:** DelfínIA se compila para máxima compatibilidad (SDK
    oficial con `ufbt`) para que corra en el **oficial, Momentum, Unleashed,
    RogueMaster y DelfínOS**. 13 de 15 acciones son **universales** (usan apps de
    fábrica: Infrarrojo, Sub-GHz, NFC, RFID, iButton) y funcionan igual en
    cualquier firmware; las que dependen de apps extra (WiFi, Bluetooth) se usan
    solo si están instaladas, y si no, DelfínIA lo avisa. Se distribuye como
    `.fap` (por la Tienda y como descarga directa).
- **Firmware OTA completo (prioridad #3, futuro):** bajar el `.tgz` de ~30 MB por
  WiFi a la SD y aplicarlo desde el Flipper.

## No-objetivos

- No sustituye a qFlipper para el flasheo de firmware en la fase #1 (modo "avisar").
- No se construye un modelo de IA dentro del Flipper ni de la ESP32: imposible
  por RAM/flash; la inteligencia vive fuera (APIs o Claude).
- Nada de jammers ni señales de bloqueo, en ninguna parte.

## Anti-objetivos (qué sería un fracaso aunque "funcione")

- Que la clave de la API de Claude termine en el dispositivo o la placa (se puede
  extraer). Debe vivir solo en el servidor del dueño.
- Que el modo de consultas sencillas cueste dinero: su camino por defecto es $0.
- Que una actualización de firmware deje el Flipper inservible.

## Restricciones

- Pantalla 128×64 monocromo; respuestas cortas y con scroll.
- Teclear en el Flipper es lento (teclado con cruceta).
- Enlace Flipper↔ESP32 por UART: suficiente para apps `.fap` y JSON; lento para
  transferir 30 MB (de ahí que el firmware OTA completo sea fase #3).
- El dueño despliega en su servidor; el asistente prepara el código y él lo pega.
  El asistente nunca accede al servidor ni maneja la clave.

## Arquitectura (compartida por las tres apps)

```
 App .fap (Flipper) ──UART──► ESP32 (FlipperHTTP, WiFi+HTTPS) ──► internet
   • Tienda/Consultas-gratis → APIs públicas / catálogo DelfínOS (sin clave) → $0
   • Consultas Modo IA        → servidor del dueño (proxy con la clave) → Claude
```

- **Sin secreto → sin servidor:** la Tienda y el modo de consultas gratis llaman
  directo a APIs públicas y al catálogo (GitHub Releases / `apps.json`). No hay
  clave que esconder, así que no necesitan el servidor del dueño.
- **Con secreto → proxy:** solo el Modo IA pasa por un pequeño proxy en el
  servidor del dueño, que guarda la clave de Claude, pone el prompt (español,
  ~60 palabras, sin formato) y llama a la API.

## Enfoques considerados

1. **Companion en celular/PC (descartado como base):** el Flipper manda por USB
   a un programa que hace todo. Sencillo, pero el Flipper no queda autónomo y no
   da la experiencia "tienda que avisa". Útil solo como respaldo del Modo IA.
2. **ESP32 + FlipperHTTP (elegido):** el Flipper queda autónomo por WiFi; encaja
   con RogueMaster; reutilizable por las tres apps. Requiere la placa.
3. **IA dentro del dispositivo (imposible):** 256 KB de RAM no sostienen ni el
   modelo más pequeño; descartado por hardware.

**Elegido: enfoque 2.** El 1 queda como respaldo opcional del Modo IA.

## Decisiones tomadas (del asistente, a confirmar por el dueño)

- **Orden de construcción:** ① Tienda/Actualizador → ② Consultas → ③ Firmware OTA.
- **Firmware fase #1 = modo A (avisar):** la tienda detecta versión nueva y avisa;
  el flasheo de ~30 MB se hace por qFlipper/celular. Las **apps** sí se actualizan
  completas desde el Flipper. El OTA completo (modo B) es la fase #3.
- **Consultas por defecto $0:** Wikipedia, DuckDuckGo, Open-Meteo, Wiktionary,
  conversiones. Sin clave ni servidor.
- **Modo IA opcional, apagado por defecto:** Claude vía proxy; modelo **Haiku 5.5**
  (el más barato; fracciones de centavo por consulta). Se enciende solo si el
  dueño pone su clave. Puede incluir búsqueda web de la API cuando esté encendido.
- **Entrada de texto:** lista de consultas rápidas + teclado para texto libre.
- **Detección de "pendiente por actualizar":** el catálogo publica la última
  versión de cada app; la tienda compara con la versión instalada en la SD.

## Hosting del catálogo (define si la web se actualiza sola)

Hoy el catálogo que ve la web es un **Artifact de claude.ai**, que **solo el
asistente puede republicar**: un robot no puede actualizarlo. Para el objetivo
#0 (web siempre al día) hay que servirlo donde un GitHub Actions pueda escribir:

- **A) GitHub Pages** (gratis): la carpeta `catalogo/` se publica como sitio y
  lee su propio `apps.json`; un cron de Actions actualiza `apps.json` y Pages
  redepliega. Requiere repo público (o GitHub de pago si privado).
- **B) Servidor del dueño:** el cron deja `apps.json` actualizado y el servidor
  lo sirve. Funciona con repo privado.

**Decidido: opción B (servidor del dueño).** El repo sigue privado; un GitHub
Actions deja `apps.json` actualizado y el servidor del dueño lo sirve. El robot
de descubrimiento mete lo nuevo en la lista **"En pruebas"** (no directo a
"Estable"), para revisión y traducción antes de publicarlo como estable.

**Hardware confirmado:** el dueño ya tiene la placa ESP32, así que el camino
Flipper→ESP32→internet se puede probar de verdad durante el desarrollo.

## Repositorio y publicación

- El repo se mueve a una **organización propia de GitHub** (no al perfil personal
  del dueño), para que el proyecto público quede separado de sus otras apps. Se
  hace **público** y se protege `main` (sin force-push ni borrado).
- La web (catálogo + documentación + instalador) se sirve con **GitHub Pages**
  (gratis al ser público) bajo la organización. Un GitHub Actions actualiza el
  `apps.json` para que el catálogo esté siempre al día.

## Instalador web (parte del sitio en Pages)

Un **botón "⚡ Instalar"** que flashea el Flipper **desde el navegador** por
WebUSB/WebSerial, **sin redirigir a Flipper Lab**. Reutiliza el código de
flasheo ya probado del fork `v2.momentum-fw.dev` (instalador de Momentum/Flipper).
Lee los `.tgz` de DelfínOS desde Releases. Es el "instalar desde GitHub" real.

**Multi-firmware + multi-idioma:** el instalador no se limita a DelfínOS. Deja
elegir **qué firmware** (oficial, Momentum, Unleashed, RogueMaster, DelfínOS) y
en **qué idioma** (🇪🇸 Español / 🇬🇧 English) instalarlo — algo que no existe en
ningún instalador. Lo habilita que la tubería de traducción (`aplicar_delfinos.py`)
es base-agnóstica: puede traducir cualquier firmware de Flipper al español. El
inglés de cada firmware es su release oficial; el español se **genera**
recompilando con la traducción (igual que RogueMaster → DelfínOS). La lista está
en `instalador/firmwares.json` (con variantes `es`/`en` por firmware y su estado);
resumen legible en `docs/firmwares_mapa.md`. El idioma no se cambia en caliente
(los textos están compilados): elegir idioma = instalar la build de ese idioma.

## Orden de construcción (acordado)

0. **Web + backend del catálogo** (no necesita Flipper ni ESP32): sitio en Pages
   con documentación + **instalador web** + catálogo; índice de versiones por app
   + robot de descubrimiento (GitHub Actions). Es prerrequisito de la Tienda (la
   app necesita saber la última versión de cada cosa para marcar "pendiente").
1. **Tienda/Actualizador `.fap`** (usa la ESP32): chequeo al conectar, alertas,
   actualizar una a una o todo; aviso de firmware (modo A).
2. **Consultas `.fap`**: gratis con APIs públicas + Modo IA opcional (Haiku).
3. **Firmware OTA completo** (modo B): futuro.

## Lo que queda para la fase de plan / al constructor

- Formato exacto del índice de versiones que publica el catálogo (y de dónde:
  Releases vs servidor del dueño).
- Protocolo app↔ESP32 concreto (comandos FlipperHTTP) y manejo de respuestas
  largas en la pantalla (paginado/scroll).
- Lista inicial de APIs gratis por categoría y sus endpoints.
- Diseño de las pantallas (menús, tarjeta de app, pantalla de respuesta).
- Código del proxy (fase del Modo IA) para que el dueño lo pegue en su servidor.

## Dependencias de hardware/servicios

- Placa ESP32 (WiFi Dev Board oficial del Flipper o ESP32 genérico) con FlipperHTTP.
- Catálogo DelfínOS (ya existe: `apps.json` + GitHub Releases).
- (Solo Modo IA) servidor del dueño + clave de API de Anthropic.
