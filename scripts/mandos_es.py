#!/usr/bin/env python3
"""Arma la base de mandos IR de DelfinOS en espanol, lista para la SD.

Uso:  python3 mandos_es.py <origen_Flipper-IRDB> <destino_infrared> [mandos_extra]

- Renombra las categorias de nivel superior al espanol (ASCII, sin tildes:
  el navegador de archivos del Flipper no dibuja acentos).
- Copia tal cual las marcas/modelos de abajo.
- Si se pasa 'mandos_extra', fusiona esos .ir encima (tus propios mandos).
"""
import os, shutil, sys

MAP = {
 "ACs":"Aires_Acondicionados","Air_Purifiers":"Purificadores_de_Aire",
 "Audio_and_Video_Receivers":"Receptores_AV","Bidet":"Bidet","Blu-Ray":"Blu-Ray",
 "CCTV":"CCTV","CD_Players":"Reproductores_CD","Cable_Boxes":"Decodificadores_Cable",
 "Cameras":"Camaras","Car_Multimedia":"Multimedia_Auto","Clocks":"Relojes",
 "Computers":"Computadores","Consoles":"Consolas","Converters":"Conversores",
 "DVB-T":"DVB-T","DVD_Players":"Reproductores_DVD","Digital_Signs":"Carteles_Digitales",
 "Dust_Collectors":"Aspiradores_Polvo","Fans":"Ventiladores","Fireplaces":"Chimeneas",
 "Handicap_Ceiling_Lifts":"Elevadores_Techo","Head_Units":"Radios_Auto",
 "Heaters":"Calefactores","Humidifiers":"Humidificadores","KVM":"KVM",
 "LED_Lighting":"Iluminacion_LED","Laserdisc":"Laserdisc","MiniDisc":"MiniDisc",
 "Miscellaneous":"Varios","Monitors":"Monitores","Multimedia":"Multimedia",
 "Picture_Frames":"Marcos_Digitales","Projectors":"Proyectores",
 "SoundBars":"Barras_de_Sonido","Speakers":"Parlantes",
 "Streaming_Devices":"Dispositivos_Streaming","TV_Tuner":"Sintonizadores_TV",
 "TVs":"Televisores","Touchscreen_Displays":"Pantallas_Tactiles","Toys":"Juguetes",
 "Universal_TV_Remotes":"Mandos_Universales_TV","VCR":"VCR",
 "Vacuum_Cleaners":"Aspiradoras","Videoconferencing":"Videoconferencia",
 "Whiteboards":"Pizarras","Window_cleaners":"Limpia_Ventanas","_Converted_":"_Convertidos_",
}

def main():
    if len(sys.argv) < 3:
        print(__doc__); sys.exit(1)
    src, dst = sys.argv[1], sys.argv[2]
    extra = sys.argv[3] if len(sys.argv) > 3 else None
    shutil.rmtree(dst, ignore_errors=True)
    os.makedirs(dst, exist_ok=True)

    cats = ir = 0
    for eng in sorted(os.listdir(src)):
        sp = os.path.join(src, eng)
        if not os.path.isdir(sp) or eng.startswith("."):
            continue
        es = MAP.get(eng, eng)
        shutil.copytree(sp, os.path.join(dst, es), dirs_exist_ok=True)
        cats += 1

    if extra and os.path.isdir(extra):
        for root, _, files in os.walk(extra):
            rel = os.path.relpath(root, extra)
            if rel == ".":
                continue
            for f in files:
                if f.endswith(".ir"):
                    d = os.path.join(dst, rel)
                    os.makedirs(d, exist_ok=True)
                    shutil.copy2(os.path.join(root, f), os.path.join(d, f))

    for _, _, files in os.walk(dst):
        ir += sum(1 for f in files if f.endswith(".ir"))
    print(f"categorias: {cats}  mandos .ir: {ir}")

if __name__ == "__main__":
    main()
