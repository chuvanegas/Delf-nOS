/*
 * DelfinIA - Mando universal de DelfinOS para Flipper Zero.
 *
 * Eliges el equipo (Televisor, TV Android, Ventilador, Aire, Audio, Proyector,
 * Decodificador) y un BOTON (Encender, Volumen, Canal, Silencio, Home...).
 * La app recorre TODA la base IR de la SD (/ext/infrared/) probando marca por
 * marca. En pantalla ves marca + modelo + cuantas envio. Cuando el equipo
 * REACCIONA apretas OK: se PAUSA al instante y te deja GUARDAR el mando que
 * funciono (el .ir completo, con todos sus botones). El porton abre Sub-GHz.
 *
 * Textos sin tildes a proposito, para que se vean bien en todos los firmwares.
 */
#include <furi.h>
#include <string.h>
#include <ctype.h>
#include <gui/gui.h>
#include <gui/canvas.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <input/input.h>
#include <loader/loader.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <infrared.h>
#include <infrared_transmit.h>

#define VIEW_MENU 0
#define VIEW_POPUP 1
#define VIEW_TX 2

#define IR_DIR "/ext/infrared"
#define SAVE_DIR "/ext/infrared/DelfinOS_Guardados"

#define EVT_TX_DONE 1u
#define EVT_PAUSE 2u

#define TX_GAP_MS 140
#define RAW_MAX 2048
#define HIST 6

#define IDX_RESUME 100u
#define IDX_BACK 101u

#define ST_DEVICES 0
#define ST_BUTTONS 1
#define ST_TX 2
#define ST_PAUSED 3
#define ST_SAVED 4
#define ST_RESULT 5

// ---- Botones (cada uno con sus sinonimos de nombre en los .ir) ----
typedef struct {
    const char* label;
    bool exact; // true: el nombre del .ir debe ser IGUAL (asi "Up" no matchea "Vol_up")
    const char* syn[6]; // terminar con NULL
} Boton;

enum {
    P_POWER = 0,
    P_VOLUP,
    P_VOLDN,
    P_CHUP,
    P_CHDN,
    P_MUTE,
    P_HOME,
    P_OK,
    P_UP,
    P_DOWN,
    P_LEFT,
    P_RIGHT,
    P_BACK,
    P_MENU,
    P_SRC,
    P_PLAY,
    P_NETFLIX,
    P_YOUTUBE,
    P_SETTINGS,
    P_GUIDE,
    P_INFO,
    P_SPEED,
    P_OSC,
    P_TIMER,
    P_N
};

static const Boton BOTONES[P_N] = {
    [P_POWER] = {"Encender / Apagar", false, {"power", "pwr", "encend", "standby", NULL}},
    [P_VOLUP] = {"Volumen +", false, {"vol_up", "volume_up", "volup", "vol+", NULL}},
    [P_VOLDN] = {"Volumen -", false, {"vol_dn", "vol_down", "volume_down", "voldn", "vol-"}},
    [P_CHUP] = {"Canal +", false, {"ch_next", "ch_up", "channel_up", "chup", "prog_up"}},
    [P_CHDN] = {"Canal -", false, {"ch_prev", "ch_down", "channel_down", "chdn", "prog_down"}},
    [P_MUTE] = {"Silencio", false, {"mute", "silen", "mut", NULL, NULL}},
    [P_HOME] = {"Home / Inicio", false, {"home", "inicio", "smart", "hub", NULL}},
    [P_OK] = {"OK / Aceptar", true, {"ok", "enter", "select", "centro", NULL}},
    [P_UP] = {"Arriba", true, {"up", "nav_up", "arriba", "key_up", NULL}},
    [P_DOWN] = {"Abajo", true, {"down", "nav_down", "abajo", "key_down", NULL}},
    [P_LEFT] = {"Izquierda", true, {"left", "nav_left", "izquierda", "key_left", NULL}},
    [P_RIGHT] = {"Derecha", true, {"right", "nav_right", "derecha", "key_right", NULL}},
    [P_BACK] = {"Atras / Volver", false, {"back", "return", "atras", "exit", NULL}},
    [P_MENU] = {"Menu", false, {"menu", NULL, NULL, NULL, NULL}},
    [P_SRC] = {"Fuente / Entrada", false, {"source", "input", "fuente", "av", NULL}},
    [P_PLAY] = {"Play / Pausa", false, {"play_pause", "play", "pause", "pausa", NULL}},
    [P_NETFLIX] = {"Netflix", false, {"netflix", NULL, NULL, NULL, NULL}},
    [P_YOUTUBE] = {"YouTube", false, {"youtube", "you_tube", NULL, NULL, NULL}},
    [P_SETTINGS] = {"Ajustes", false, {"setting", "setup", "config", "ajuste", NULL}},
    [P_GUIDE] = {"Guia / EPG", false, {"guide", "guia", "epg", NULL, NULL}},
    [P_INFO] = {"Info", false, {"info", "display", NULL, NULL, NULL}},
    [P_SPEED] = {"Velocidad", false, {"speed", "veloc", "fan_speed", NULL, NULL}},
    [P_OSC] = {"Oscilar", false, {"swing", "oscil", "rotate", "sweep", NULL}},
    [P_TIMER] = {"Temporizador", false, {"timer", "temporiz", "sleep", NULL, NULL}},
};

// ---- Dispositivos (equipo + carpetas de la base + botones que ofrece) ----
#define MAX_BOT 14
typedef struct {
    const char* label;
    const char* folders[3]; // terminar con NULL
    int8_t botones[MAX_BOT]; // terminar con -1
    const char* launch; // si no es NULL: abre esta app (porton = Sub-GHz)
} Dispositivo;

static const Dispositivo DISPOSITIVOS[] = {
    {"Televisor",
     {"Televisores", NULL, NULL},
     {P_POWER, P_VOLUP, P_VOLDN, P_CHUP, P_CHDN, P_MUTE, P_SRC, P_MENU, P_INFO, -1},
     NULL},
    {"TV Android / Google",
     {"Televisores", "Dispositivos_Streaming", NULL},
     {P_POWER,
      P_HOME,
      P_OK,
      P_UP,
      P_DOWN,
      P_LEFT,
      P_RIGHT,
      P_BACK,
      P_NETFLIX,
      P_YOUTUBE,
      P_PLAY,
      P_SETTINGS,
      P_VOLUP,
      -1},
     NULL},
    {"TV Box / Streaming",
     {"Dispositivos_Streaming", NULL, NULL},
     {P_POWER, P_HOME, P_OK, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_BACK, P_PLAY, P_NETFLIX, P_YOUTUBE, -1},
     NULL},
    {"Ventilador",
     {"Ventiladores", NULL, NULL},
     {P_POWER, P_SPEED, P_OSC, P_TIMER, -1},
     NULL},
    {"Aire acondicionado",
     {"Aires_Acondicionados", NULL, NULL},
     {P_POWER, P_TIMER, -1},
     NULL},
    {"Audio / barra de sonido",
     {"Barras_de_Sonido", "Receptores_AV", NULL},
     {P_POWER, P_VOLUP, P_VOLDN, P_MUTE, P_SRC, P_PLAY, -1},
     NULL},
    {"Proyector",
     {"Proyectores", NULL, NULL},
     {P_POWER, P_SRC, P_MENU, P_UP, P_DOWN, P_OK, -1},
     NULL},
    {"Decodificador (cable)",
     {"Decodificadores_Cable", NULL, NULL},
     {P_POWER, P_CHUP, P_CHDN, P_VOLUP, P_VOLDN, P_GUIDE, P_OK, P_MENU, -1},
     NULL},
    {"Porton / garaje (radio)", {NULL, NULL, NULL}, {-1}, "Sub-GHz"},
};
#define N_DISPOSITIVOS (sizeof(DISPOSITIVOS) / sizeof(DISPOSITIVOS[0]))

// Lo que se muestra mientras transmite (modelo de la vista de progreso).
typedef struct {
    char header[32];
    char marca[28];
    char modelo[42];
    uint32_t sent;
} TxModel;

// Historial de archivos probados (para poder guardar el que funciono).
typedef struct {
    char path[160];
    char marca[28];
    char modelo[42];
} Hist;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    View* tx_view;
    Storage* storage;

    FuriThread* worker;
    volatile bool stop;
    volatile bool paused;
    uint8_t state;
    uint8_t dev;
    uint8_t btn;
    uint32_t sent;

    Hist hist[HIST];
    uint8_t hist_n;
    uint8_t hist_head;
} DelfinIA;

static void menu_cb(void* context, uint32_t index);
static void menu_dispositivos(DelfinIA* app);
static void menu_botones(DelfinIA* app);
static void menu_paused(DelfinIA* app);

// ---------- utilidades ----------

static bool coincide(const char* nombre, uint8_t btn) {
    char b[48];
    size_t i = 0;
    for(; nombre[i] && i < sizeof(b) - 1; i++) b[i] = (char)tolower((unsigned char)nombre[i]);
    b[i] = 0;
    bool exact = BOTONES[btn].exact;
    for(int s = 0; s < 6; s++) {
        const char* syn = BOTONES[btn].syn[s];
        if(!syn) break;
        if(exact) {
            if(strcmp(b, syn) == 0) return true;
        } else {
            if(strstr(b, syn)) return true;
        }
    }
    return false;
}

static void tx_progress(DelfinIA* app, const char* marca, const char* modelo) {
    with_view_model(
        app->tx_view,
        TxModel * m,
        {
            snprintf(m->header, sizeof(m->header), "%s", BOTONES[app->btn].label);
            snprintf(m->marca, sizeof(m->marca), "%s", marca ? marca : "");
            snprintf(m->modelo, sizeof(m->modelo), "%s", modelo ? modelo : "");
            m->sent = app->sent;
        },
        true);
}

// Espera mientras esta en pausa; devuelve false si hay que parar.
static bool tx_gate(DelfinIA* app) {
    while(app->paused && !app->stop) furi_delay_ms(30);
    return !app->stop;
}

static void tx_gap(DelfinIA* app) {
    for(uint32_t t = 0; t < TX_GAP_MS && !app->stop; t += 20) furi_delay_ms(20);
}

static void registrar_hist(DelfinIA* app, const char* path, const char* marca, const char* modelo) {
    uint8_t i = (uint8_t)(app->hist_head % HIST);
    snprintf(app->hist[i].path, sizeof(app->hist[i].path), "%s", path);
    snprintf(app->hist[i].marca, sizeof(app->hist[i].marca), "%s", marca ? marca : "");
    snprintf(app->hist[i].modelo, sizeof(app->hist[i].modelo), "%s", modelo ? modelo : "");
    app->hist_head = (uint8_t)((app->hist_head + 1) % HIST);
    if(app->hist_n < HIST) app->hist_n++;
}

// ---------- transmision ----------

// Parsea un .ir y transmite las senales cuyo nombre coincide con el boton.
static void enviar_desde_archivo(
    DelfinIA* app,
    const char* path,
    const char* marca,
    const char* modelo) {
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    if(!flipper_format_buffered_file_open_existing(ff, path)) {
        flipper_format_free(ff);
        return;
    }
    FuriString* name = furi_string_alloc();
    FuriString* type = furi_string_alloc();
    FuriString* proto = furi_string_alloc();
    bool registrado = false;

    while(!app->stop && flipper_format_read_string(ff, "name", name)) {
        if(!flipper_format_read_string(ff, "type", type)) break;
        if(!coincide(furi_string_get_cstr(name), app->btn)) continue;

        // Puerta de pausa/parada ANTES de enviar.
        if(!tx_gate(app)) break;
        if(!registrado) {
            registrar_hist(app, path, marca, modelo);
            registrado = true;
        }
        tx_progress(app, marca, modelo);

        if(strcmp(furi_string_get_cstr(type), "parsed") == 0) {
            if(!flipper_format_read_string(ff, "protocol", proto)) continue;
            InfraredProtocol p = infrared_get_protocol_by_name(furi_string_get_cstr(proto));
            if(p == InfraredProtocolUnknown || !infrared_is_protocol_valid(p)) continue;
            uint8_t alen = infrared_get_protocol_address_length(p);
            uint8_t clen = infrared_get_protocol_command_length(p);
            if(alen == 0 || alen > 4) alen = 4;
            if(clen == 0 || clen > 4) clen = 4;
            uint8_t a[4] = {0}, c[4] = {0};
            if(!flipper_format_read_hex(ff, "address", a, alen)) continue;
            if(!flipper_format_read_hex(ff, "command", c, clen)) continue;
            InfraredMessage m = {
                .protocol = p,
                .address = (uint32_t)a[0] | ((uint32_t)a[1] << 8) | ((uint32_t)a[2] << 16) |
                           ((uint32_t)a[3] << 24),
                .command = (uint32_t)c[0] | ((uint32_t)c[1] << 8) | ((uint32_t)c[2] << 16) |
                           ((uint32_t)c[3] << 24),
                .repeat = false,
            };
            infrared_send(&m, 1);
            app->sent++;
            tx_gap(app);
        } else {
            uint32_t freq = 38000;
            float duty = 0.33f;
            flipper_format_read_uint32(ff, "frequency", &freq, 1);
            flipper_format_read_float(ff, "duty_cycle", &duty, 1);
            // Fuera de rango el firmware hace furi_crash() (reinicio).
            if(freq < INFRARED_MIN_FREQUENCY || freq > INFRARED_MAX_FREQUENCY) freq = 38000;
            if(duty <= 0.0f || duty > 1.0f) duty = 0.33f;
            uint32_t cnt = 0;
            if(flipper_format_get_value_count(ff, "data", &cnt) && cnt > 0 && cnt <= RAW_MAX) {
                uint32_t* timings = malloc(cnt * sizeof(uint32_t));
                if(timings && flipper_format_read_uint32(ff, "data", timings, (uint16_t)cnt)) {
                    // Firma real: (timings, cnt, start_from_mark, FRECUENCIA, DUTY).
                    infrared_send_raw_ext(timings, cnt, true, freq, duty);
                    app->sent++;
                    tx_gap(app);
                }
                if(timings) free(timings);
            }
        }
    }
    furi_string_free(name);
    furi_string_free(type);
    furi_string_free(proto);
    flipper_format_buffered_file_close(ff);
    flipper_format_free(ff);
}

// Recorre una carpeta. 'marca' es la primera subcarpeta bajo la categoria.
static void enviar_en_carpeta(DelfinIA* app, const char* path, const char* marca) {
    if(app->stop) return;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, path)) {
        FileInfo info;
        char name[96];
        while(!app->stop && storage_dir_read(dir, &info, name, sizeof(name))) {
            if(name[0] == '.') continue;
            FuriString* child = furi_string_alloc_printf("%s/%s", path, name);
            if(info.flags & FSF_DIRECTORY) {
                enviar_en_carpeta(app, furi_string_get_cstr(child), marca ? marca : name);
            } else {
                size_t l = strlen(name);
                if(l > 3 && strcmp(name + l - 3, ".ir") == 0) {
                    char modelo[42];
                    size_t ml = l - 3;
                    if(ml >= sizeof(modelo)) ml = sizeof(modelo) - 1;
                    memcpy(modelo, name, ml);
                    modelo[ml] = 0;
                    enviar_desde_archivo(
                        app, furi_string_get_cstr(child), marca ? marca : "(raiz)", modelo);
                }
            }
            furi_string_free(child);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

static int32_t tx_worker(void* ctx) {
    DelfinIA* app = ctx;
    const Dispositivo* d = &DISPOSITIVOS[app->dev];
    for(int i = 0; i < 3 && d->folders[i] && !app->stop; i++) {
        FuriString* base = furi_string_alloc_printf("%s/%s", IR_DIR, d->folders[i]);
        enviar_en_carpeta(app, furi_string_get_cstr(base), NULL);
        furi_string_free(base);
    }
    view_dispatcher_send_custom_event(app->view_dispatcher, EVT_TX_DONE);
    return 0;
}

// ---------- vista de progreso ----------

static void tx_draw(Canvas* canvas, void* model) {
    TxModel* m = model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, m->header);
    canvas_set_font(canvas, FontSecondary);

    char l[52];
    snprintf(l, sizeof(l), "Marca: %s", m->marca);
    canvas_draw_str_aligned(canvas, 64, 17, AlignCenter, AlignTop, l);
    canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignTop, m->modelo);
    snprintf(l, sizeof(l), "Enviadas: %lu", (unsigned long)m->sent);
    canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignTop, l);

    canvas_draw_str_aligned(canvas, 64, 55, AlignCenter, AlignTop, "OK = pauso y guardo");
}

static bool tx_input(InputEvent* event, void* context) {
    DelfinIA* app = context;
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        app->paused = true;
        view_dispatcher_send_custom_event(app->view_dispatcher, EVT_PAUSE);
        return true;
    }
    return false; // BACK -> callback de navegacion
}

// ---------- guardar ----------

static void guardar_mando(DelfinIA* app, uint8_t idx) {
    Hist* h = &app->hist[idx];
    storage_common_mkdir(app->storage, SAVE_DIR);

    char dst[200];
    snprintf(dst, sizeof(dst), "%s/%s_%s.ir", SAVE_DIR, h->marca, h->modelo);
    FS_Error e = storage_common_copy(app->storage, h->path, dst);
    for(int n = 2; e == FSE_EXIST && n <= 9; n++) {
        snprintf(dst, sizeof(dst), "%s/%s_%s_%d.ir", SAVE_DIR, h->marca, h->modelo, n);
        e = storage_common_copy(app->storage, h->path, dst);
    }

    popup_reset(app->popup);
    if(e == FSE_OK) {
        popup_set_header(app->popup, "Guardado!", 64, 6, AlignCenter, AlignTop);
        char t[96];
        snprintf(
            t,
            sizeof(t),
            "Guardado/\nDelfinOS_Guardados/\n%s_%s\nBACK = volver",
            h->marca,
            h->modelo);
        popup_set_text(app->popup, t, 64, 20, AlignCenter, AlignTop);
    } else {
        popup_set_header(app->popup, "No se pudo", 64, 14, AlignCenter, AlignTop);
        popup_set_text(app->popup, "Revisa la SD.\nBACK = volver", 64, 32, AlignCenter, AlignTop);
    }
    app->state = ST_SAVED;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);
}

// ---------- menus ----------

static void menu_dispositivos(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Que queres controlar?");
    for(uint32_t i = 0; i < N_DISPOSITIVOS; i++) {
        submenu_add_item(app->submenu, DISPOSITIVOS[i].label, i, menu_cb, app);
    }
    app->state = ST_DEVICES;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_botones(DelfinIA* app) {
    const Dispositivo* d = &DISPOSITIVOS[app->dev];
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, d->label);
    for(int i = 0; i < MAX_BOT; i++) {
        int8_t b = d->botones[i];
        if(b < 0) break;
        submenu_add_item(app->submenu, BOTONES[b].label, (uint32_t)b, menu_cb, app);
    }
    app->state = ST_BUTTONS;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_paused(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Reacciono? Guarda el mando");
    submenu_add_item(app->submenu, "Seguir probando", IDX_RESUME, menu_cb, app);
    char lbl[80];
    for(uint8_t k = 0; k < app->hist_n; k++) {
        uint8_t idx = (uint8_t)((app->hist_head + HIST - 1 - k) % HIST);
        snprintf(
            lbl, sizeof(lbl), "Guardar: %s / %s", app->hist[idx].marca, app->hist[idx].modelo);
        submenu_add_item(app->submenu, lbl, idx, menu_cb, app);
    }
    submenu_add_item(app->submenu, "Volver (parar)", IDX_BACK, menu_cb, app);
    app->state = ST_PAUSED;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void iniciar_envio(DelfinIA* app) {
    app->stop = false;
    app->paused = false;
    app->sent = 0;
    app->hist_n = 0;
    app->hist_head = 0;
    app->state = ST_TX;
    with_view_model(
        app->tx_view,
        TxModel * m,
        {
            snprintf(m->header, sizeof(m->header), "%s", BOTONES[app->btn].label);
            snprintf(m->marca, sizeof(m->marca), "buscando...");
            m->modelo[0] = 0;
            m->sent = 0;
        },
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_TX);
    app->worker = furi_thread_alloc_ex("delfiniaTX", 8192, tx_worker, app);
    furi_thread_start(app->worker);
}

static void menu_cb(void* context, uint32_t index) {
    DelfinIA* app = context;
    if(app->state == ST_DEVICES) {
        if(index >= N_DISPOSITIVOS) return;
        const Dispositivo* d = &DISPOSITIVOS[index];
        if(d->launch) {
            Loader* loader = furi_record_open(RECORD_LOADER);
            loader_start(loader, d->launch, NULL, NULL);
            furi_record_close(RECORD_LOADER);
            view_dispatcher_stop(app->view_dispatcher);
            return;
        }
        app->dev = (uint8_t)index;
        menu_botones(app);
    } else if(app->state == ST_BUTTONS) {
        if(index >= P_N) return;
        app->btn = (uint8_t)index;
        iniciar_envio(app);
    } else if(app->state == ST_PAUSED) {
        if(index == IDX_RESUME) {
            app->paused = false;
            app->state = ST_TX;
            view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_TX);
        } else if(index == IDX_BACK) {
            app->paused = false;
            app->stop = true; // el worker termina y manda EVT_TX_DONE
        } else if(index < HIST) {
            guardar_mando(app, (uint8_t)index);
        }
    }
}

static bool custom_event_cb(void* context, uint32_t event) {
    DelfinIA* app = context;
    if(event == EVT_PAUSE) {
        menu_paused(app);
        return true;
    }
    if(event == EVT_TX_DONE) {
        if(app->worker) {
            furi_thread_join(app->worker);
            furi_thread_free(app->worker);
            app->worker = NULL;
        }
        popup_reset(app->popup);
        if(app->sent == 0) {
            popup_set_header(app->popup, "Sin base", 64, 10, AlignCenter, AlignTop);
            popup_set_text(
                app->popup,
                "Falta la base IR.\nCopia /infrared a la\nSD. BACK = volver",
                64,
                28,
                AlignCenter,
                AlignTop);
        } else {
            popup_set_header(app->popup, "Listo", 64, 12, AlignCenter, AlignTop);
            char t[72];
            snprintf(
                t, sizeof(t), "Probe %lu codigos.\nBACK = otro boton", (unsigned long)app->sent);
            popup_set_text(app->popup, t, 64, 32, AlignCenter, AlignTop);
        }
        app->state = ST_RESULT;
        view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);
        return true;
    }
    return false;
}

static bool back_cb(void* context) {
    DelfinIA* app = context;
    switch(app->state) {
    case ST_TX:
        app->paused = false;
        app->stop = true; // el worker termina y manda EVT_TX_DONE
        return true;
    case ST_PAUSED:
        app->paused = false;
        app->stop = true;
        return true;
    case ST_SAVED:
        menu_paused(app); // vuelve al menu de pausa (sigue en pausa)
        return true;
    case ST_RESULT:
        menu_botones(app);
        return true;
    case ST_BUTTONS:
        menu_dispositivos(app);
        return true;
    default:
        view_dispatcher_stop(app->view_dispatcher);
        return true;
    }
}

int32_t delfinia_app(void* p) {
    UNUSED(p);
    DelfinIA* app = malloc(sizeof(DelfinIA));
    memset(app, 0, sizeof(DelfinIA));

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->view_dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->popup = popup_alloc();
    app->tx_view = view_alloc();
    view_set_context(app->tx_view, app);
    view_allocate_model(app->tx_view, ViewModelTypeLocking, sizeof(TxModel));
    view_set_draw_callback(app->tx_view, tx_draw);
    view_set_input_callback(app->tx_view, tx_input);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, back_cb);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_cb);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_POPUP, popup_get_view(app->popup));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_TX, app->tx_view);

    menu_dispositivos(app);

    view_dispatcher_run(app->view_dispatcher);

    app->paused = false;
    app->stop = true;
    if(app->worker) {
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
        app->worker = NULL;
    }
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_MENU);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_POPUP);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_TX);
    submenu_free(app->submenu);
    popup_free(app->popup);
    view_free(app->tx_view);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
