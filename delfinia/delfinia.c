/*
 * DelfinIA - Mando universal de DelfinOS para Flipper Zero.
 *
 * UNA sola cosa, limpia: un mando. Eliges QUE queres controlar (Televisor,
 * Aire, Ventilador, Audio, Proyector, Decodificador) y la app prueba el
 * ENCENDIDO de TODAS las marcas de esa categoria, leyendo la base IR de la SD
 * (/ext/infrared/). Para el porton abre el modulo de radio (Sub-GHz).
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
#define TX_GAP_MS 120
#define RAW_MAX 2048

#define ST_MENU 0
#define ST_TX 1
#define ST_RESULT 2

// Un "mando" = una cosa que queres controlar.
typedef struct {
    const char* label; // lo que ve el usuario
    const char* folders[3]; // carpetas de la base (terminar con NULL) -> IR
    const char* launch; // si no es NULL: abre esta app (ej. porton = Sub-GHz)
} Mando;

static const Mando MANDOS[] = {
    {"Televisor", {"Televisores", NULL, NULL}, NULL},
    {"Aire acondicionado", {"Aires_Acondicionados", NULL, NULL}, NULL},
    {"Ventilador", {"Ventiladores", NULL, NULL}, NULL},
    {"Audio / barra de sonido", {"Barras_de_Sonido", "Receptores_AV", NULL}, NULL},
    {"Proyector", {"Proyectores", NULL, NULL}, NULL},
    {"Decodificador (cable)", {"Decodificadores_Cable", NULL, NULL}, NULL},
    {"Porton / garaje", {NULL, NULL, NULL}, "Sub-GHz"},
};
#define N_MANDOS (sizeof(MANDOS) / sizeof(MANDOS[0]))

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    Storage* storage;

    FuriThread* worker;
    volatile bool stop;
    uint8_t state;
    uint8_t sel;
    uint32_t sent;
} DelfinIA;

static bool es_power(const char* n) {
    char b[48];
    size_t i = 0;
    for(; n[i] && i < sizeof(b) - 1; i++) b[i] = (char)tolower((unsigned char)n[i]);
    b[i] = 0;
    return strstr(b, "power") || strstr(b, "pwr") || strstr(b, "encend") ||
           strstr(b, "standby") || strstr(b, "on/off") || strstr(b, "on_off") ||
           strstr(b, "onoff");
}

// Parsea un .ir a mano y transmite SOLO las senales de encendido.
static void power_desde_archivo(DelfinIA* app, const char* path) {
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
        if(!es_power(furi_string_get_cstr(name))) continue;

        if(strcmp(furi_string_get_cstr(type), "parsed") == 0) {
            if(!flipper_format_read_string(ff, "protocol", proto)) continue;
            InfraredProtocol p = infrared_get_protocol_by_name(furi_string_get_cstr(proto));
            if(p == InfraredProtocolUnknown) continue;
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
            uint32_t cnt = 0;
            if(flipper_format_get_value_count(ff, "data", &cnt) && cnt > 0 && cnt <= RAW_MAX) {
                uint32_t* timings = malloc(cnt * sizeof(uint32_t));
                if(timings && flipper_format_read_uint32(ff, "data", timings, (uint16_t)cnt)) {
                    infrared_send_raw_ext(timings, cnt, true, duty, freq);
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

static void power_en_carpeta(DelfinIA* app, const char* path) {
    if(app->stop) return;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, path)) {
        FileInfo info;
        char name[80];
        while(!app->stop && storage_dir_read(dir, &info, name, sizeof(name))) {
            if(name[0] == '.') continue;
            FuriString* child = furi_string_alloc_printf("%s/%s", path, name);
            if(info.flags & FSF_DIRECTORY) {
                power_en_carpeta(app, furi_string_get_cstr(child));
            } else {
                size_t l = strlen(name);
                if(l > 3 && strcmp(name + l - 3, ".ir") == 0) {
                    power_desde_archivo(app, furi_string_get_cstr(child));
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
    const Mando* m = &MANDOS[app->sel];
    for(int i = 0; i < 3 && m->folders[i] && !app->stop; i++) {
        FuriString* base = furi_string_alloc_printf("%s/%s", IR_DIR, m->folders[i]);
        power_en_carpeta(app, furi_string_get_cstr(base));
        furi_string_free(base);
    }
    view_dispatcher_send_custom_event(app->view_dispatcher, EVT_TX_DONE);
    return 0;
}

static void menu_cb(void* context, uint32_t index);

static void construir_menu(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Que queres controlar?");
    for(uint32_t i = 0; i < N_MANDOS; i++) {
        submenu_add_item(app->submenu, MANDOS[i].label, i, menu_cb, app);
    }
}

static void menu_cb(void* context, uint32_t index) {
    DelfinIA* app = context;
    if(index >= N_MANDOS) return;
    const Mando* m = &MANDOS[index];

    if(m->launch) {
        Loader* loader = furi_record_open(RECORD_LOADER);
        loader_start(loader, m->launch, NULL, NULL);
        furi_record_close(RECORD_LOADER);
        view_dispatcher_stop(app->view_dispatcher);
        return;
    }

    app->sel = (uint8_t)index;
    app->stop = false;
    app->state = ST_TX;
    popup_reset(app->popup);
    popup_set_header(app->popup, m->label, 64, 8, AlignCenter, AlignTop);
    popup_set_text(
        app->popup,
        "Apunta al equipo.\nProbando todas las\nmarcas... BACK = parar",
        64,
        28,
        AlignCenter,
        AlignTop);
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);
    app->worker = furi_thread_alloc_ex("delfiniaTX", 8192, tx_worker, app);
    furi_thread_start(app->worker);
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
            popup_set_header(app->popup, "Sin mandos", 64, 10, AlignCenter, AlignTop);
            popup_set_text(
                app->popup,
                "Instala la base IR:\ncopia /infrared a la\nSD. BACK = volver",
                64,
                28,
                AlignCenter,
                AlignTop);
        } else {
            popup_set_header(app->popup, "Listo", 64, 14, AlignCenter, AlignTop);
            char t[64];
            snprintf(t, sizeof(t), "Probe %lu senales.\nBACK = volver", (unsigned long)app->sent);
            popup_set_text(app->popup, t, 64, 34, AlignCenter, AlignTop);
        }
        app->state = ST_RESULT;
        return true;
    }
    return false;
}

static bool back_cb(void* context) {
    DelfinIA* app = context;
    if(app->state == ST_TX) {
        app->stop = true; // el worker termina y manda EVT_TX_DONE
        return true;
    }
    if(app->state == ST_RESULT) {
        app->state = ST_MENU;
        view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
        return true;
    }
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

int32_t delfinia_app(void* p) {
    UNUSED(p);
    DelfinIA* app = malloc(sizeof(DelfinIA));
    memset(app, 0, sizeof(DelfinIA));
    app->state = ST_MENU;

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->view_dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->popup = popup_alloc();

    construir_menu(app);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, back_cb);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_cb);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_POPUP, popup_get_view(app->popup));
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);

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
