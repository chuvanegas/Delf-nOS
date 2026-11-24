# 🧩 Instalador multi-firmware + multi-idioma

Un instalador que te deja elegir **qué firmware** y en **qué idioma** instalarlo, por
WebUSB desde el navegador (sin Flipper Lab). **Esto no existe en ningún lado** — lo
hace posible que nuestra tubería de traducción es base-agnóstica: puede traducir
**cualquier** firmware de Flipper al español.

## Cómo se usa
1. Eliges el **firmware** (DelfínOS, oficial, Momentum, Unleashed, RogueMaster).
2. Eliges el **idioma** (🇪🇸 Español / 🇬🇧 English).
3. Se instala esa combinación en tu Flipper.

## Estado por firmware e idioma

| Firmware | 🇬🇧 Inglés | 🇪🇸 Español |
|---|---|---|
| 🐬 **DelfínOS** ⭐ | ✅ listo (v0.3) | ✅ listo (v0.3) |
| 📦 **Oficial** | ✅ release oficial | ✅ listo (traducido) |
| 🧡 **Momentum** | ✅ release oficial | ✅ listo (traducido) |
| 🔓 **Unleashed** | ✅ release oficial | ✅ listo (traducido) |
| 😈 **RogueMaster** | ✅ release oficial | ✅ = DelfínOS |

> Nota: el español de **oficial** y **Unleashed** trae las apps de fábrica traducidas
> (no los paquetes grandes de apps externas, que sus releases arman aparte). Momentum
> y RogueMaster/DelfínOS sí traen su set completo.

- **✅ listo / oficial:** se instala ya.
- **🛠️ por generar:** compilamos la versión en español con la tubería de DelfínOS
  (`aplicar_delfinos.py`, que ya es base-agnóstica) y queda disponible.

## El motor del idioma

El idioma del Flipper se cambia **cambiando el firmware** (los textos están
compilados, no se traducen en caliente). Por eso "elegir idioma" = instalar la
build de ese idioma. Para el español de cada firmware, corremos la traducción al
compilar — igual que se hizo RogueMaster → DelfínOS.

La lista que lee el instalador está en
[`instalador/firmwares.json`](../instalador/firmwares.json).

## Notas honestas
- Cambiar de firmware **reemplaza** el sistema (los archivos de la SD se conservan).
- Si algo falla, el Flipper **no se daña**: se recupera con qFlipper.
- Los firmwares de terceros apuntan a sus **releases oficiales**; las versiones en
  español son recompilaciones traducidas, sin alterar su funcionamiento.
