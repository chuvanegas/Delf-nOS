# Publicar DelfínOS en Vercel

La web de DelfínOS es un sitio **estático** (un solo `index.html`, sin build).
Vercel lo detecta solo. No hace falta tocar ningún ajuste.

## Opción A — Importar el repo (recomendada, auto-deploy)

1. Entra en https://vercel.com y pulsa **Add New… → Project**.
2. **Import Git Repository** → elige `chuvanegas/Delf-nOS`.
   - Si es la primera vez, Vercel te pedirá instalar su app de GitHub; dale acceso a ese repo.
3. En la pantalla de configuración, deja todo por defecto:
   - **Framework Preset:** Other (o "No Framework").
   - **Root Directory:** `/` (la raíz).
   - **Build Command:** vacío. **Output Directory:** vacío.
4. Pulsa **Deploy**.

Cada `git push` a la rama `main` vuelve a publicar la web automáticamente.
La URL queda como `https://delf-nos.vercel.app` (o la que elijas).

## Opción B — Desde tu computadora con la CLI

```bash
npm i -g vercel
cd Delf-nOS
vercel         # primer deploy (preview)
vercel --prod  # publicar en producción
```

## Dominio propio (opcional)

En el proyecto de Vercel → **Settings → Domains** → añade tu dominio
(ej. `delfinos.app`) y sigue las instrucciones de DNS.

## Qué sirve

- `index.html` → la página DelfínOS (hero, instalador, emulador, catálogo, admin, donar).
- `clasico/index.html` → el landing anterior (respaldo), accesible en `/clasico`.
- `instalador/`, `catalogo/`, `traductor/` → páginas auxiliares existentes.

El botón **Instalar** abre Flipper Lab (`lab.flipper.net`) con el `.tgz` de DelfínOS
de la release **v0.8** en GitHub. Al salir una versión nueva, solo hay que cambiar
`VERSION` y las URLs de `PAQUETES` en `index.html`.
