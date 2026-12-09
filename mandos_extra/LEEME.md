# Base IR mundial de DelfínOS

`infrared/` contiene el **Súper Diccionario IR**: 12.221 controles únicos
(sin duplicados) de las bases públicas más grandes del Flipper, organizados
por tipo de equipo (en español) y marca.

Al compilar DelfínOS, `firmware/aplicar_delfinos.py` → `instalar_base_ir()`
copia esta carpeta a `assets/resources/infrared/` del firmware, para que
**DelfínOS venga con la base precargada** en la SD (`/ext/infrared`).
DelfinIA (Apps → Tools) y la app Infrared normal la usan directamente.

Fuentes: Lucaslhm, amec0e, UberGuidoZ, flipperdevices (oficial), FroggMaster,
honeer, shipcod3. Reorganizada para DelfínOS.
