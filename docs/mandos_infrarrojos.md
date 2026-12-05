# Mandos infrarrojos (base de control remoto)

DelfínOS trae una base enorme de **mandos a distancia por infrarrojo** en español:
televisores, aires acondicionados, ventiladores, barras de sonido, proyectores,
decodificadores, y muchas categorías más. Son datos de la tarjeta SD, así que
funcionan en **cualquier firmware** sin recompilar nada.

- **Mandos totales:** ~8.900 (crece con el tiempo).
- **Idioma:** categorías en español.
- **Fuente:** [Flipper-IRDB](https://github.com/UberGuidoZ/Flipper-IRDB) (licencia CC0, dominio público).

## Instalar en la SD (una sola vez)

1. Descargá `delfinos-mandos-es.zip` desde la sección **Releases** del repo
   (tag `mandos-v1`).
2. Descomprimilo en la PC.
3. Abrí **qFlipper → pestaña de archivos**.
4. Arrastrá la carpeta `infrared` dentro de `/ext/` de la SD
   (se fusiona con lo que ya haya; no borra nada).

> También podés copiar la carpeta directamente a la SD con un lector de tarjetas.

## Usar en el Flipper

- **Mando de un equipo concreto:** `Infrarrojo → Guardado` → elegís la categoría en
  español (ej: *Televisores*) → marca → modelo → botones.
- **Universal (probar todos):** `Infrarrojo → Mandos universales` prueba en ráfaga los
  códigos de encendido/volumen de muchas marcas a la vez. Útil cuando no sabés la marca.

## Agrandar la base (fácil)

La base se reconstruye sola desde GitHub:

1. Agregá tus archivos `.ir` dentro de `mandos_extra/`, usando las **mismas categorías en
   español** (ej: `mandos_extra/Televisores/MiTV.ir`).
2. Hacé *commit* y *push* a `main`.
3. La GitHub Action **“Base de mandos IR (español)”** clona la fuente, suma tus mandos,
   reempaqueta el ZIP y publica una descarga nueva.

También podés reconstruirla a mano desde la pestaña **Actions → “Base de mandos IR (español)”
→ Run workflow**. Así, cuando Flipper-IRDB agrega mandos nuevos, tu base los toma al
reconstruir.

## Formato de un `.ir`

```
Filetype: IR signals file
Version: 1
#
name: Power
type: parsed
protocol: NEC
address: 04 00 00 00
command: 08 00 00 00
```

(Los hay `parsed` —protocolo conocido— y `raw` —tiempos crudos—. Ambos funcionan.)
