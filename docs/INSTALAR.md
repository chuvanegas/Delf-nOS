# Guía de instalación de DelfínOS

Tres cosas que podés instalar. Lo del **control remoto** (base de mandos + app DelfinIA)
funciona en cualquier firmware, así que lo podés usar ya, sin esperar a la v0.4.

> Necesitás **qFlipper** (app oficial de escritorio) y el cable USB-C del Flipper.

---

## 1) El control remoto (lo más pedido)

Son dos piezas: la **base de mandos** (los códigos) y la **app DelfinIA** (que los usa sola).

### 1.1 Instalar la base de mandos (una vez)

1. Descargá **`delfinos-mandos-es.zip`**:
   https://github.com/chuvanegas/Delf-nOS/releases/tag/mandos-v1
2. Descomprimilo en la PC (queda una carpeta `infrared`).
3. Conectá el Flipper y abrí **qFlipper**.
4. Click en la pestaña de **archivos** (el ícono de carpeta).
5. Entrá a **`/ext/`** y **arrastrá** ahí la carpeta `infrared`.
   - Si pregunta por fusionar/sobrescribir, aceptá: no borra nada tuyo.
6. Listo. En el Flipper: **Infrarrojo → Guardado** → vas a ver las categorías en español
   (*Televisores, Aires_Acondicionados, Ventiladores, Barras_de_Sonido…*).

### 1.2 Instalar la app DelfinIA (una vez)

1. Descargá **`delfinia-release.fap`**:
   https://github.com/chuvanegas/Delf-nOS/releases/tag/delfinia-v0.4
2. En qFlipper → pestaña de archivos → entrá a **`/ext/apps/Tools/`**
   (si no existe `Tools`, creala o usá `/ext/apps/`).
3. Arrastrá ahí el archivo `delfinia-release.fap`.
4. En el Flipper: **Apps → Tools → DelfinIA**.

### 1.3 Cómo se usa

- **Un equipo concreto:** `Infrarrojo → Guardado` → categoría → marca → modelo → botones.
- **No sabés la marca (automático):** abrí **DelfinIA** → elegí la categoría (ej. *Televisores*)
  → apuntá al equipo → la app **prueba el encendido de todas las marcas** hasta que reacciona.
  Apretá **BACK** para parar cuando se apague/encienda.

### 1.4 Agrandar la base (opcional)

Poné tus propios `.ir` en la carpeta **`mandos_extra/`** del repo (misma categoría en español,
ej. `mandos_extra/Televisores/MiTV.ir`), hacé *commit* y una GitHub Action reconstruye el ZIP sola.

---

## 2) El firmware DelfínOS

### Ahora mismo: v0.3 (instalable)

### v0.4 (en camino): logos DelfínOS en la instalación + pantalla de bienvenida propia + textos corregidos

Cuando esté publicada aparecerá en: https://github.com/chuvanegas/Delf-nOS/releases

**Instalar el firmware (método confiable):**

1. Descargá el `.tgz` de la versión que quieras desde *Releases*.
2. Abrí **qFlipper** con el Flipper conectado.
3. Menú de actualización → **Install from file** (instalar desde archivo) → elegí el `.tgz`.
4. Esperá a que termine y el Flipper reinicie.

> Si qFlipper tarda mucho o muestra "Unknown Error" al final: suele ser cosmético: la actualización
> ya se aplicó en el equipo (los recursos son grandes). Si el Flipper arranca con DelfínOS, quedó bien.

---

## Orden recomendado para probar todo

1. Base `mandos-v1` → `/ext/infrared/`
2. App `delfinia-release.fap` → `/ext/apps/Tools/`
3. Abrís DelfinIA y elegís una categoría 🎉

Fuente de los mandos: [Flipper-IRDB](https://github.com/UberGuidoZ/Flipper-IRDB) (licencia CC0).
