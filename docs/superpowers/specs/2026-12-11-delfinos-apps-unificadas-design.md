# DelfínOS — todas las apps de RogueMaster, Momentum y Unleashed (diseño)

Fecha: 2026-12-11 · Aprobado por Chu en el chat ("monta todo acá", "agrega las apps de los demás repos").

## Intención

DelfínOS (firmware de Flipper Zero en español, base RogueMaster rama `420`) tiene
que traer **todas** las apps de RogueMaster, Momentum y Unleashed, **sin repetir
ninguna**, y de juegos **solo los básicos**. Sin modificar cómo funciona ninguna app.

## Lo que ya existe (y se conserva)

`firmware/aplicar_delfinos.py` ya convierte RogueMaster en DelfínOS: traducción del
sistema y de las apps, fuentes con tildes y ñ, animaciones, marca DelfínOS, apps
propias (DelfinIA 3.3, DelfinBT, Biblia RV1909, Placa AIO). El workflow
`Compilar DelfínOS` compila ES y EN y publica en Releases. Todo eso queda igual.

## Problemas encontrados en la cosecha actual (build v1.3: solo 11 apps nuevas)

1. Momentum se leía desde `Momentum-Firmware/applications`, pero sus apps externas
   viven en el repo aparte `Next-Flip/Momentum-Apps` (submódulo) → no entraba ninguna.
2. De `xMasterX/all-the-plugins` (las apps de Unleashed) solo se leía
   `apps_source_code`; faltaban `base_pack` y `non_catalog_apps`.
3. Tope de 250 apps por build.
4. Repetidos detectados solo por appid o nombre de carpeta; RogueMaster renombra
   muchas apps (p. ej. `esp32_wifi_marauder` = `wifi_marauder`).

Medido el 2026-12-11: comparando el código, **casi todas** las apps de Momentum y
Unleashed ya están dentro de RogueMaster con otro nombre. Las realmente nuevas son
pocas (p. ej. Sub-GHz Editor, SubGHz Signal Generator, [RPC] GPS, FM Radio
controller, NRF24 Channel Scan de Momentum).

## Objetivos

- Fuentes de apps, en este orden de prioridad (ante repetidos gana la primera):
  RogueMaster (base) > Momentum-Apps > all-the-plugins (Unleashed:
  `apps_source_code`, `base_pack`, `non_catalog_apps`) > flipperzero-good-faps >
  catálogo oficial de Flipper (`flipper-application-catalog`, cada app en su commit) >
  Momentum-Firmware > Unleashed-Firmware > Xtreme > Oficial.
  (Chu pidió "todas las fuentes"; el catálogo oficial y good-faps se sumaron después.)
- Sin tope de cantidad.
- **Repetida** = mismo appid, o mismo nombre visible normalizado, o código con
  parecido ≥ 0,75 (líneas de `.c/.h` compartidas / máximo de líneas de las dos).
  Parecido entre 0,40 y 0,75 entra, pero se marca "parecida a X" en el informe.
- **Juegos**: se quita toda app con categoría `Games` (o `*/Games`) salvo estos 10
  appids: `snake`, `tetris`, `flappy_bird`, `2048_improved`, `arkanoid`,
  `tictactoe`, `minesweeper`, `solitaire`, `sudoku`, `pong`
  (lista en `firmware/juegos_basicos.txt`). De las otras fuentes no entra ningún juego.
- **Informe** `informe_apps.md` en cada build (artefacto): apps nuevas y de dónde,
  repetidas y de cuál eran copia, juegos quitados, apps que no compilaron.
- Las apps nuevas que no compilan sobre RogueMaster no entran al paquete pero
  quedan listadas en el informe (no se pierden en silencio).
- Español e inglés traen las mismas apps.

## No-objetivos / se mantiene

- La regla fija de DelfínOS de no traer jammers, BLE spam ni fuerza bruta de
  garajes sigue (las quita `quitar_inhibidores`); los detectores se quedan.
- No se modifica el código de ninguna app (solo la traducción de textos que ya
  hacía la tubería).
- DelfinIA se compila desde `delfinia/` (versión 3.3). El `.fap` 3.2 subido al chat
  es una versión anterior de la misma app y no se agrega aparte (sería repetida).

## Enfoque

Lógica de selección en un módulo nuevo y probado, `firmware/cosecha.py`;
`aplicar_delfinos.py` lo usa. La prueba de compilación de las apps cosechadas pasa
a un script compartido `firmware/probar_cosecha.sh` que usan los pasos ES y EN del
workflow. El workflow gana la opción `publicar` (por defecto sí) para poder
compilar de prueba sin crear un Release.
