# Placa AIO 3 en 1 con DelfínOS

Guía para la **AIO Board v1.4** (y placas 3 en 1 parecidas) que lleva:

| Radio | Chip en la placa | Para qué | Cómo habla con el Flipper |
|---|---|---|---|
| WiFi | **ESP32-S2** (módulo tipo WROOM) | WiFi Marauder | UART: pines **13/14** o **15/16** |
| Sub-GHz externo | **CC1101** (EBYTE E07-433M20S, con amplificador) | Leer/enviar 433 MHz con más alcance | SPI, CS en **pin 4** o **pin 7** |
| 2.4 GHz | **NRF24** (A01) | Apps NRF24 de GPIO | SPI, CS en **pin 4** o **pin 7** |

> El chip WiFi **parece WROOM pero es ESP32-S2**. Grabarle firmware de ESP32 normal
> (WROOM) no funciona. El flasheador lo confirma: `Chip type ESP32-S2`.

## La app "Placa AIO" (Apps → GPIO → Placa AIO)

Cada fabricante cablea la placa distinto. Si el Flipper escucha el ESP32 en los pines
equivocados, **WiFi Marauder muestra símbolos sin sentido** (`~ffffxffx~`): es el ruido de
un pin vacío, no la placa rota.

La app:

1. **Asistente automático**: prueba el ESP32 en 13/14 y en 15/16 (le manda `help` y mira
   si contesta Marauder), busca el CC1101 en CS pin 4 y pin 7, y **guarda** lo que
   encuentra en los ajustes del sistema (CFW). WiFi Marauder, ESP Flasher, Evil Portal y el
   Sub-GHz externo leen esos ajustes.
2. Si nadie contesta, prueba una vez con **5V en el pin 1** (algunas placas lo necesitan).
3. **Ajustes manuales**: cambiar a mano UART del ESP32, CS del CC1101 y CS del NRF24.
4. **Guía de uso** dentro del Flipper.

No toca tus controles guardados (`infrared/`, `subghz/`, `nfc/`...). Solo cambia los pines.

El mismo ajuste se puede cambiar a mano en **CFW Settings → Protocols → GPIO Pins**
(`ESP32/8266 UART`, `CC1101 SPI`, `NRF24 SPI`).

## Grabar Marauder en el ESP32-S2

1. Placa sola a la compu por USB-C (sin el Flipper). Chrome → <https://fzeeflasher.com>.
2. **Select Board → FLIPPER DEVICES → Flipper Dev Board** (es la build S2 para Flipper).
   Versión: la última. Firmware: Marauder.
3. **ERASE**, luego **PROGRAM**. Esperar `FLASHING PROCESS COMPLETED!`.
4. Si no conecta: mantener **BT**, tocar **RT**, soltar **BT**.
5. Con la Mac, si no aparece el puerto: cable de datos (no solo de carga).

## Usar cada radio

- **WiFi**: GPIO → ESP32 → WiFi Marauder → `scanap` → BACK → `list -a`.
  Úsalo solo en tus redes o con permiso.
- **Sub-GHz externo**: Sub-GHz → Config → Radio Settings → Module → **External** (sale `Ext`).
  Switch de la placa: **RX** para leer, **TX** para enviar (maneja el amplificador del E07).
- **NRF24**: apps de GPIO (NRF24 Scanner, etc.). Si no lo detecta, cambiar `NRF24 CS`.

## Problemas conocidos

| Síntoma | Causa | Arreglo |
|---|---|---|
| Símbolos raros en WiFi Marauder | Pines UART equivocados | Placa AIO → Asistente |
| `~ffff...` aun con el asistente | Firmware equivocado en el ESP32 | Regrabar con *Flipper Dev Board* |
| ESP Flasher del Flipper: `Cannot connect... Error 2` | Pines UART o bootloader | Asistente, y BT+RT al grabar |
| qFlipper: `Operation timeout` al instalar | qFlipper tarda en verificar el paquete grande | Copiar la carpeta del update a la SD y abrir `update.fuf` desde el Flipper |

No ayudamos a usar el NRF24 ni ninguna radio como inhibidor (jammer): es ilegal casi en todo el mundo.
