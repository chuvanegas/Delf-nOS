# Instalador DelfínOS con tu marca (fork de momentum-fw.dev)

El instalador web que no manda a Flipper se hace **forkeando el instalador open-source de Momentum** (`Next-Flip/v2.momentum-fw.dev`, GPL-3.0) y cambiándole la fuente del firmware y la marca. El grabador WebSerial (`.vitepress/theme/composables/useSerialConnection.ts`) se queda igual: es el probado.

## El camino para dejarlo funcionando

1. **Forkea** `https://github.com/Next-Flip/v2.momentum-fw.dev` a tu cuenta (botón Fork en GitHub). Mantén la licencia GPL-3.0 y el crédito a Momentum (es obligatorio y justo).
2. **Pásame el nombre del fork** (p. ej. `chuvanegas/delfinos-web`). Lo conecto y **hago yo todos los cambios del rebrand** directamente en tu fork.
3. **Despliegas** en Vercel (gratis, como Momentum: ya trae `vercel.json`) o en tu servidor con Docker. Lo probamos con tu Flipper conectado.

## Los cambios del rebrand (lo que editaré en tu fork)

**a) Fuente del firmware → tus Releases.** El instalador lee un `directory.json`. Ya lo armé: `instalador/directory.json` (apunta a DelfínOS v0.1 es/en, con sus sha256). Se copia a `public/firmware/directory.json` del fork y se cambia en `scripts/releases.ts` la línea que baja `https://up.momentum-fw.dev/firmware/directory.json` por ese archivo.

**b) Que acepte los paquetes de DelfínOS.** En `.vitepress/theme/util.ts`, `getFirmwareDownloadUrl` exige que el nombre tenga `update-mntm-`. Hay que cambiarlo para que acepte los `.tgz` de DelfínOS (basta pedir que termine en `.tgz`).

**c) La marca.** Reemplazar "Momentum" → "DelfínOS", `momentum-fw.dev` → tu dominio, el logo y los colores (`public/`), los textos de `update.md` y de los idiomas (`.vitepress/i18n/`), y las imágenes `og`.

## Mientras tanto

Puedes instalar **DelfínOS v0.1** hoy:
- Por **Flipper Lab** (abre en el dominio de Flipper pero instala tu DelfínOS), o
- Bajando el `.tgz` del Release y en qFlipper → *Install from file*.

Release: https://github.com/chuvanegas/Delf-nOS/releases/tag/v0.1

> El `directory.json` de aquí ya sirve para cualquier instalador que siga el formato de Momentum. Cada vez que publiques una versión nueva (con el GitHub Action), actualiza este archivo con la nueva URL y sha256, o automatízalo en el build.
