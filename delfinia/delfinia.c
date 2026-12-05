/*
 * DelfinIA - Mando universal de DelfinOS para Flipper Zero.
 *
 * Eliges el equipo (Televisor, TV Android, Ventilador, Aire, Audio, Proyector,
 * Decodificador) y tienes BOTONES reales: Encender/Apagar, Volumen +/-, Canal
 * +/-, Silencio, Home, etc. Cada boton se envia a TODAS las marcas de la base
 * IR de la SD (/ext/infrared/) automaticamente, sin entrar a ninguna carpeta.
 * El porton abre el modulo de radio (Sub-GHz).
 *
 * Textos sin tildes a proposito, para que se vean bien en todos los firmwares.
 */
#include <furi.h>
#include <string.h>
#include <ctype.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <loader/loader.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <infrared.h>
#include <infrared_transmit.h>

#define VIEW_MENU 0
#define VIEW_POPUP 1
#define IR_DIR "/ext/infrared"
#define EVT_TX_DONE 1u
#define TX_GAP_MS 110
#define RAW_MAX 2048

#define ST_DEVICES 0
#define ST_BUTTONS 1
#define ST_TX 2
#define ST_RESULT 3

// ---- Botones (cada uno con sus sinonimos de nombre en los .ir) ----
typedef struct {
    const char* label;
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
    P_MENU,
    P_SRC,
    P_SPEED,
    P_OSC,
    P_TIMER,
    P_N
};

static const Boton BOTONES[P_N] = {
    [P_POWER] = {"Encender / Apagar", {"power", "pwr", "encend", "standby", NULL}},
    [P_VOLUP] = {"Volumen +", {"vol_up", "volume_up", "volup", "vol+", NULL}},
    [P_VOLDN] = {"Volumen -", {"vol_dn", "vol_down", "volume_down", "voldn", "vol-"}},
    [P_CHUP] = {"Canal +", {"ch_next", "ch_up", "channel_up", "chup", "prog_up"}},
    [P_CHDN] = {"Canal -", {"ch_prev", "ch_down", "channel_down", "chdn", "prog_down"}},
    [P_MUTE] = {"Silencio", {"mute", "silen", "mut", NULL, NULL}},
    [P_HOME] = {"Home (Android TV)", {"home", "inicio", "smart", "hub", NULL}},
    [P_OK] = {"OK / Enter", {"ok", "enter", "select", "centro", NULL}},
    [P_MENU] = {"Menu", {"menu", NULL, NULL, NULL, NULL}},
    [P_SRC] = {"Fuente / Entrada", {"source", "input", "fuente", "av", NULL}},
    [P_SPEED] = {"Velocidad", {"speed", "veloc", "fan_speed", NULL, NULL}},
    [P_OSC] = {"Oscilar", {"swing", "oscil", "rotate", "sweep", NULL}},
    [P_TIMER] = {"Temporizador", {"timer", "temporiz", "sleep", NULL, NULL}},
};

// ---- Dispositivos (equipo + carpetas de la base + botones que ofrece) ----
typedef struct {
    const char* label;
    const char* folders[3]; // terminar con NULL
    int8_t botones[8]; // terminar con -1
    const char* launch; // si no es NULL: abre esta app (porton = Sub-GHz)
} Dispositivo;

static const Dispositivo DISPOSITIVOS[] = {
    {"Televisor",
     {"Televisores", NULL, NULL},
     {P_POWER, P_VOLUP, P_VOLDN, P_CHUP, P_CHDN, P_MUTE, P_HOME, -1},
     NULL},
    {"TV Android / Google",
     {"Televisores", "Dispositivos_Streaming", NULL},
     {P_POWER, P_HOME, P_OK, P_MENU, P_VOLUP, P_VOLDN, -1, -1},
     NULL},
    {"Ventilador",
     {"Ventiladores", NULL, NULL},
     {P_POWER, P_SPEED, P_OSC, P_TIMER, -1, -1, -1, -1},
     NULL},
    {"Aire acondicionado",
     {"Aires_Acondicionados", NULL, NULL},
     {P_POWER, -1, -1, -1, -1, -1, -1, -1},
     NULL},
    {"Audio / barra de sonido",
     {"Barras_de_Sonido", "Receptores_AV", NULL},
     {P_POWER, P_VOLUP, P_VOLDN, P_MUTE, P_SRC, -1, -1, -1},
     NULL},
    {"Proyector",
     {"Proyectores", NULL, NULL},
     {P_POWER, P_SRC, P_MENU, -1, -1, -1, -1, -1},
     NULL},
    {"Decodificador (cable)",
     {"Decodificadores_Cable", NULL, NULL},
     {P_POWER, P_CHUP, P_CHDN, P_VOLUP, P_VOLDN, P_MENU, -1, -1},
     NULL},
    {"Porton / garaje (radio)", {NULL, NULL, NULL}, {-1}, "Sub-GHz"},
};
#define N_DISPOSITIVOS (sizeof(DISPOSITIVOS) / sizeof(DISPOSITIVOS[0]))

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    Storage* storage;

    FuriThread* worker;
    volatile bool stop;
    uint8_t state;
    uint8_t dev;
    uint8_t btn;
    uint32_t sent;
} DelfinIA;

static bool coincide(const char* nombre, uint8_t btn) {
    char b[48];
    size_t i = 0;
    for(; nombre[i] && i < sizeof(b) - 1; i++) b[i] = (char)tolower((unsigned char)nombre[i]);
    b[i] = 0;
    for(int s = 0; s < 6; s++) {
        const char* syn = BOTONES[btn].syn[s];
        if(!syn) break;
        if(strstr(b, syn)) return true;
    }
    return false;
}

// Parsea un .ir y transmite las senales cuyo nombre coincide con el boton.
static void enviar_desde_archivo(DelfinIA* app, const char* path) {
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    if(!flipper_format_buffered_file_open_existing(ff, path)) {
        flipper_format_free(ff);
        return;
    }
    FuriString* name = furi_string_alloc();
    FuriString* type = furi_string_alloc();
    FuriString* proto = furi_string_alloc();

    while(!app->stop && flipper_format_read_string(ff, "name", name)) {
        if(!flipper_format_read_string(ff, "type", type)) break;
        if(!coincide(furi_string_get_cstr(name), app->btn)) continue;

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
            furi_delay_ms(TX_GAP_MS);
        } else {
            uint32_t freq = 38000;
            float duty = 0.33f;
            flipper_format_read_uint32(ff, "frequency", &freq, 1);
            flipper_format_read_float(ff, "duty_cycle", &duty, 1);
            // IMPORTANTE: fuera de rango el firmware hace furi_crash() (reinicio).
            if(freq < INFRARED_MIN_FREQUENCY || freq > INFRARED_MAX_FREQUENCY) freq = 38000;
            if(duty <= 0.0f || duty > 1.0f) duty = 0.33f;
            uint32_t cnt = 0;
            if(flipper_format_get_value_count(ff, "data", &cnt) && cnt > 0 && cnt <= RAW_MAX) {
                uint32_t* timings = malloc(cnt * sizeof(uint32_t));
                if(timings && flipper_format_read_uint32(ff, "data", timings, (uint16_t)cnt)) {
                    // Firma real: (timings, cnt, start_from_mark, FRECUENCIA, DUTY).
                    // Invertir frecuencia/duty hace furi_crash() y reinicia el Flipper.
                    infrared_send_raw_ext(timings, cnt, true, freq, duty);
                    app->sent++;
                    furi_delay_ms(TX_GAP_MS);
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

static void enviar_en_carpeta(DelfinIA* app, const char* path) {
    if(app->stop) return;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, path)) {
        FileInfo info;
        char name[80];
        while(!app->stop && storage_dir_read(dir, &info, name, sizeof(name))) {
            if(name[0] == '.') continue;
            FuriString* child = furi_string_alloc_printf("%s/%s", path, name);
            if(info.flags & FSF_DIRECTORY) {
                enviar_en_carpeta(app, furi_string_get_cstr(child));
            } else {
                size_t l = strlen(name);
                if(l > 3 && strcmp(name + l - 3, ".ir") == 0) {
                    enviar_desde_archivo(app, furi_string_get_cstr(child));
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
    app->sent = 0;
    const Dispositivo* d = &DISPOSITIVOS[app->dev];
    for(int i = 0; i < 3 && d->folders[i] && !app->stop; i++) {
        FuriString* base = furi_string_alloc_printf("%s/%s", IR_DIR, d->folders[i]);
        enviar_en_carpeta(app, furi_string_get_cstr(base));
        furi_string_free(base);
    }
    view_dispatcher_send_custom_event(app->view_dispatcher, EVT_TX_DONE);
    return 0;
}

static void menu_cb(void* context, uint32_t index);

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
    for(int i = 0; i < 8; i++) {
        int8_t b = d->botones[i];
        if(b < 0) break;
        submenu_add_item(app->submenu, BOTONES[b].label, (uint32_t)b, menu_cb, app);
    }
    app->state = ST_BUTTONS;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void iniciar_envio(DelfinIA* app) {
    app->stop = false;
    app->state = ST_TX;
    popup_reset(app->popup);
    popup_set_header(app->popup, BOTONES[app->btn].label, 64, 8, AlignCenter, AlignTop);
    popup_set_text(
        app->popup,
        "Apunta al equipo.\nEnviando a todas las\nmarcas... BACK = parar",
        64,
        26,
        AlignCenter,
        AlignTop);
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);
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
    }
}

static bool custom_event_cb(void* context, uint32_t event) {
    DelfinIA* app = context;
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
                t,
                sizeof(t),
                "Envie %lu codigos.\nBACK = otro boton",
                (unsigned long)app->sent);
            popup_set_text(app->popup, t, 64, 32, AlignCenter, AlignTop);
        }
        app->state = ST_RESULT;
        return true;
    }
    return false;
}

static bool back_cb(void* context) {
    DelfinIA* app = context;
    switch(app->state) {
    case ST_TX:
        app->stop = true; // el worker termina y manda EVT_TX_DONE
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

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, back_cb);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_cb);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_POPUP, popup_get_view(app->popup));

    menu_dispositivos(app);

    view_dispatcher_run(app->view_dispatcher);

    app->stop = true;
    if(app->worker) {
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
        app->worker = NULL;
    }
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_MENU);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_POPUP);
    submenu_free(app->submenu);
    popup_free(app->popup);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
