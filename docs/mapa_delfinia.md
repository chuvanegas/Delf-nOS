# 🧠 Mapa de DelfínIA

Lo que puedes pedirle y qué app usa. El lanzador reconoce las **palabras** (gratis, sin internet); el Modo IA entiende cualquier forma de decirlo.

## 🎯 Acciones (dilo y lo hace)

### 🎛️ Control

| Dices… | Usa | Modo | Guardar |
|---|---|---|---|
| *«tv»* → Prender / apagar la TV | Infrarrojo → Mandos universales → TV | 🚀 manda sola | ✅ |
| *«aire»* → Aire acondicionado | Infrarrojo → Mandos universales → A/C (o app de tu marca: Samsung, Midea, Daikin, Mitsubishi, Hitachi, LG…) | 📂 abre lista | ✅ |
| *«ventilador»* → Ventilador | Infrarrojo → Mandos universales → Ventiladores | 🚀 manda sola | ✅ |
| *«proyector»* → Proyector / Audio / Cámaras | Infrarrojo → Mandos universales | 📂 abre lista | ✅ |
| *«porton»* → Abrir portón / garaje | Sub-GHz → Leer / Mando guardado | 📂 abre lista | ✅ |
| *«carro»* → Puerta de carro | Sub-GHz → Leer / Mando guardado | 📂 abre lista | ✅ |
| *«guardado»* → Otra señal guardada | IR Remote / Sub-GHz Remote (tus mandos guardados) | 📂 abre lista | — |

- Prender / apagar la TV: Prueba códigos de muchas marcas; al dar con la tuya, ofrece guardarla.
- Aire acondicionado: Hay apps por marca si el universal no alcanza.
- Abrir portón / garaje: Guarda la señal de TU control y la reenvía. Solo controles propios.
- Puerta de carro: ⚠️ Los autos modernos usan código rodante (cambia cada vez) y NO se puede clonar; solo funciona con mandos de código fijo o señales propias ya guardadas. Uso legal, equipos propios.

### 💳 Tarjetas

| Dices… | Usa | Modo | Guardar |
|---|---|---|---|
| *«nfc»* → Leer una tarjeta NFC | NFC → Leer | 📂 abre lista | ✅ |
| *«emular»* → Emular / usar una tarjeta guardada | NFC → Guardadas | 📂 abre lista | — |
| *«rfid»* → Tarjeta / llavero RFID 125 kHz | RFID 125 kHz → Leer | 📂 abre lista | ✅ |
| *«ibutton»* → Llave iButton (Dallas) | iButton → Leer | 📂 abre lista | ✅ |

- Leer una tarjeta NFC: Acerca la tarjeta cuando abra.

### 📡 Señales

| Dices… | Usa | Modo | Guardar |
|---|---|---|---|
| *«señal»* → Capturar / guardar una señal de radio | Sub-GHz → Leer | 📂 abre lista | ✅ |
| *«enviar señal»* → Enviar una señal guardada | Sub-GHz → Guardadas | 📂 abre lista | — |

### 📶 WiFi / Redes

| Dices… | Usa | Modo | Guardar |
|---|---|---|---|
| *«wifi»* → Escanear redes WiFi | Apps de WiFi (ESP32) | 📂 abre lista | — |

- Escanear redes WiFi: Necesita la placa ESP32. Sin ataques de bloqueo ni deauth masivo.

### 🔵 Bluetooth

| Dices… | Usa | Modo | Guardar |
|---|---|---|---|
| *«bluetooth»* → Herramientas Bluetooth | Apps de Bluetooth | 📂 abre lista | — |

## 📂 Todas las apps por categoría

- **⌨️ USB / BadUSB** — 41 apps
- **🎛️ Control (mandos a distancia)** — 76 apps
- **🎮 Juegos** — 56 apps
- **🎵 Multimedia** — 47 apps
- **💳 Tarjetas (NFC)** — 84 apps
- **💳 Tarjetas (RFID 125 kHz)** — 16 apps
- **💳 Tarjetas (iButton)** — 5 apps
- **📡 Señales de radio (Sub-GHz)** — 68 apps
- **🔌 Hardware / GPIO (incluye WiFi con ESP32)** — 227 apps
- **🔵 Bluetooth** — 29 apps
- **🧰 Herramientas y otros** — 257 apps

> El detalle completo app por app está en `catalogo/mapa_intenciones.json`.

**Reglas:** sin jammers ni bloqueo de señales; uso educativo y equipos propios.