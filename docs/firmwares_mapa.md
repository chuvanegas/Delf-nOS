# 🧩 Mapa de firmwares (instalador multi-firmware)

El instalador web de DelfínOS no instala solo DelfínOS: también te deja volver al
**oficial** o probar otros firmwares, todo por WebUSB desde el navegador (sin
Flipper Lab). Útil por si quieres regresar a cero o comparar.

| Firmware | Qué es | Instalación |
|---|---|---|
| 🐬 **DelfínOS (ES)** ⭐ | Nuestro sistema: RogueMaster en español, apps traducidas, juegos curados | Enlace fijo + sha256 (v0.3) |
| 🐬 **DelfinOS (EN)** | Lo mismo en inglés | Enlace fijo + sha256 (v0.3) |
| 📦 **Oficial** | Firmware de fábrica de Flipper Devices. Estable, sin apps extra. Para volver a cero | El robot fija la última versión |
| 🧡 **Momentum** | Muchas apps y personalización (base de la que partió DelfínOS) | El robot fija la última versión |
| 🔓 **Unleashed** | Sin restricciones de región (base de RogueMaster) | El robot fija la última versión |
| 😈 **RogueMaster** | La mayor cantidad de apps y extras (base de DelfínOS) | El robot fija la última versión |

## Cómo funciona

- El archivo [`instalador/firmwares.json`](../instalador/firmwares.json) es la lista
  que lee el instalador. DelfínOS trae el `.tgz` y su `sha256` fijos; para los demás,
  un robot (GitHub Actions) consulta la **última versión** de cada repo y fija el
  enlace del `.tgz`, calculando su `sha256` para que la instalación sea segura.
- El instalador flashea cualquier paquete de actualización `.tgz` de Flipper por
  WebUSB. Si algo sale mal, el Flipper **no se daña**: se recupera con qFlipper.

## Notas honestas

- Cambiar de firmware **reemplaza** el sistema del Flipper (tus archivos de la SD se
  conservan, pero las apps `.fap` deben coincidir con el firmware instalado).
- Los enlaces de los firmwares de terceros apuntan a sus **releases oficiales**; no
  los modificamos ni los redistribuimos alterados.
