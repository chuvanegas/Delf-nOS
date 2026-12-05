/*
 * DelfinIA - asistente / mando universal para Flipper Zero.
 *
 *  - Inicios rapidos: abre la mejor app de fabrica (funciona en cualquier firmware).
 *  - Mandos (base SD): lee las categorias reales de /ext/infrared/ (la base de
 *    DelfinOS en espanol) y, al elegir una (Televisores, Aires_Acondicionados,
 *    Ventiladores, ...), prueba el ENCENDIDO de todas las marcas de esa categoria
 *    hasta que el equipo reacciona. Es el "apaga/enciende todas las TV".
 *  - Multi-idioma: Espanol / English.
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

#define TAG "DelfinIA"
#define VIEW_MENU 0
#define VIEW_POPUP 1
#define ID_LANG 999u
#define CAT_BASE 1000u
#define MAX_CAT 48
#define IR_DIR "/ext/infrared"
#define EVT_TX_DONE 1u
#define TX_GAP_MS 120

// ---- Inicios rapidos (abren apps de fabrica) ----
typedef struct {
    const char* app;
    const char* es;
    const char* en;
} Accion;

static const Accion ACCIONES[] = {
    {"Infrared", "Infrarrojo (Guardado)", "Infrared (Saved)"},
    {"Sub-GHz", "Abrir porton / garaje", "Open gate / garage"},
    {"NFC", "Leer tarjeta NFC", "Read NFC card"},
    {"125 kHz RFID", "Tarjeta RFID 125 kHz", "RFID 125 kHz card"},
    {"iButton", "Llave iButton", "iButton key"},
};
#define N_ACCIONES (sizeof(ACCIONES) / sizeof(ACCIONES[0]))

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    Storage* storage;
    uint8_t lang; // 0 = Espanol, 1 = English

    char cats[MAX_CAT][40];
    uint8_t n_cat;

    FuriThread* worker;
    volatile bool stop;
    volatile bool running;
    uint8_t sel_cat;
    uint32_t sent;
} DelfinIA;

// ¿el nombre de la senal parece "encendido"?
static bool es_power(const char* n) {
    char b[48];
    size_t i = 0;
    for(; n[i] && i < sizeof(b) - 1; i++) b[i] = (char)tolower((unsigned char)n[i]);
    b[i] = 0;
    return strstr(b, "power") || strstr(b, "pwr") || strstr(b, "encend") ||
           strstr(b, "standby") || strstr(b, "on/off") || strstr(b, "on_off") ||
           strstr(b, "onoff");
}

// Lee las categorias (carpetas) de /ext/infrared/ para el menu.
static void cargar_categorias(DelfinIA* app) {
    app->n_cat = 0;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, IR_DIR)) {
        FileInfo info;
        char name[64];
        while(app->n_cat < MAX_CAT && storage_dir_read(dir, &info, name, sizeof(name))) {
            if((info.flags & FSF_DIRECTORY) && name[0] != '.') {
                strncpy(app->cats[app->n_cat], name, sizeof(app->cats[0]) - 1);
                app->cats[app->n_cat][sizeof(app->cats[0]) - 1] = 0;
                app->n_cat++;
            }
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

#define RAW_MAX 2048

// Parsea un .ir a mano y transmite SOLO las senales tipo "power".
// (Los simbolos infrared_signal_* estan deshabilitados para apps externas,
//  asi que leemos con flipper_format y mandamos con infrared_send/_raw_ext.)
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
        // Solo nos interesan las senales de encendido; el resto se saltan
        // (el proximo read_string("name") avanza por el archivo).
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
            // raw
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

// Recorre una categoria (y subcarpetas) enviando power de cada .ir.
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
    FuriString* base = furi_string_alloc_printf("%s/%s", IR_DIR, app->cats[app->sel_cat]);
    power_en_carpeta(app, furi_string_get_cstr(base));
    furi_string_free(base);
    app->running = false;
    view_dispatcher_send_custom_event(app->view_dispatcher, EVT_TX_DONE);
    return 0;
}

static void delfinia_rebuild_menu(DelfinIA* app, void (*cb)(void*, uint32_t)) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, app->lang ? "DelfinIA" : "DelfinIA");
    submenu_add_item(
        app->submenu, app->lang ? "Language: English" : "Idioma: Espanol", ID_LANG, cb, app);
    for(size_t i = 0; i < N_ACCIONES; i++) {
        submenu_add_item(
            app->submenu, app->lang ? ACCIONES[i].en : ACCIONES[i].es, (uint32_t)i, cb, app);
    }
    if(app->n_cat == 0) {
        submenu_add_item(
            app->submenu,
            app->lang ? "(install IR base on SD)" : "(instala la base en la SD)",
            CAT_BASE + MAX_CAT,
            cb,
            app);
    } else {
        for(uint8_t i = 0; i < app->n_cat; i++) {
            char line[56];
            snprintf(line, sizeof(line), app->lang ? "Remotes: %s" : "Mandos: %s", app->cats[i]);
            submenu_add_item(app->submenu, line, CAT_BASE + i, cb, app);
        }
    }
}

static void iniciar_categoria(DelfinIA* app, uint8_t cat) {
    app->sel_cat = cat;
    app->stop = false;
    app->running = true;
    popup_reset(app->popup);
    popup_set_header(app->popup, app->cats[cat], 64, 10, AlignCenter, AlignTop);
    popup_set_text(
        app->popup,
        app->lang ? "Testing all brands...\nPoint at device\nBACK = stop" :
                    "Probando marcas...\nApunta al equipo\nBACK = parar",
        64,
        30,
        AlignCenter,
        AlignTop);
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);
    app->worker = furi_thread_alloc_ex("delfiniaTX", 8192, tx_worker, app);
    furi_thread_start(app->worker);
}

static void delfinia_submenu_callback(void* context, uint32_t index) {
    DelfinIA* app = context;

    if(index == ID_LANG) {
        app->lang ^= 1u;
        delfinia_rebuild_menu(app, delfinia_submenu_callback);
        submenu_set_selected_item(app->submenu, ID_LANG);
        return;
    }

    if(index >= CAT_BASE) {
        uint8_t cat = (uint8_t)(index - CAT_BASE);
        if(cat < app->n_cat) iniciar_categoria(app, cat);
        // si es el aviso "instala la base", no hace nada
        return;
    }

    if(index >= N_ACCIONES) return;
    Loader* loader = furi_record_open(RECORD_LOADER);
    loader_start(loader, ACCIONES[index].app, NULL, NULL);
    furi_record_close(RECORD_LOADER);
    view_dispatcher_stop(app->view_dispatcher);
}

static bool delfinia_custom_event(void* context, uint32_t event) {
    DelfinIA* app = context;
    if(event == EVT_TX_DONE) {
        if(app->worker) {
            furi_thread_join(app->worker);
            furi_thread_free(app->worker);
            app->worker = NULL;
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
        return true;
    }
    return false;
}

static bool delfinia_back_callback(void* context) {
    DelfinIA* app = context;
    if(app->running) {
        app->stop = true; // el worker termina y manda EVT_TX_DONE
        return true;
    }
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

int32_t delfinia_app(void* p) {
    UNUSED(p);
    DelfinIA* app = malloc(sizeof(DelfinIA));
    memset(app, 0, sizeof(DelfinIA));
    app->lang = 0;

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->view_dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->popup = popup_alloc();

    cargar_categorias(app);
    delfinia_rebuild_menu(app, delfinia_submenu_callback);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, delfinia_back_callback);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, delfinia_custom_event);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_POPUP, popup_get_view(app->popup));
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);

    view_dispatcher_run(app->view_dispatcher);

    // por si quedo algo corriendo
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
