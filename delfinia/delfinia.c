/*
 * DelfinIA - asistente / lanzador para Flipper Zero.
 * - Inicios rapidos: abre la mejor app de fabrica (funciona en cualquier firmware).
 * - IR auto-enviar: "Prender TV" manda codigos de power de marcas comunes (NEC,
 *   Samsung, Sony, RC5, RC6) sin abrir otra app.
 * - Multi-idioma: Espanol / English.
 * Textos sin tildes a proposito, para que se vean bien en todos los firmwares.
 */
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <loader/loader.h>
#include <infrared.h>
#include <infrared_transmit.h>

#define TAG "DelfinIA"
#define VIEW_MENU 0
#define VIEW_POPUP 1
#define ID_LANG 999u

typedef struct {
    InfraredProtocol protocol;
    uint32_t address;
    uint32_t command;
} IrCode;

// Codigos de "power" de TVs comunes (universal reducido). Se envian en rafaga.
static const IrCode TV_POWER[] = {
    {InfraredProtocolNEC, 0x04, 0x08},
    {InfraredProtocolNEC, 0x00, 0x02},
    {InfraredProtocolNEC, 0x40, 0x12},
    {InfraredProtocolSamsung32, 0x07, 0x02},
    {InfraredProtocolSIRC, 0x01, 0x15},
    {InfraredProtocolRC5, 0x00, 0x0C},
    {InfraredProtocolRC6, 0x00, 0x0C},
};
#define TV_POWER_N (sizeof(TV_POWER) / sizeof(TV_POWER[0]))

typedef struct {
    const char* app; // si no es NULL: abre esta app de fabrica
    const IrCode* ir; // si no es NULL: envia estos codigos IR
    size_t ir_n;
    const char* es;
    const char* en;
} Accion;

static const Accion ACCIONES[] = {
    {NULL, TV_POWER, TV_POWER_N, "Prender/apagar TV", "Turn TV on/off"},
    {"Infrared", NULL, 0, "Aire acondicionado", "Air conditioner"},
    {"Infrared", NULL, 0, "Ventilador", "Fan"},
    {"Infrared", NULL, 0, "Proyector / Audio", "Projector / Audio"},
    {"Sub-GHz", NULL, 0, "Abrir porton / garaje", "Open gate / garage"},
    {"Sub-GHz", NULL, 0, "Puerta de carro", "Car door"},
    {"Sub-GHz", NULL, 0, "Capturar senal radio", "Capture radio signal"},
    {"NFC", NULL, 0, "Leer tarjeta NFC", "Read NFC card"},
    {"125 kHz RFID", NULL, 0, "Tarjeta RFID 125 kHz", "RFID 125 kHz card"},
    {"iButton", NULL, 0, "Llave iButton", "iButton key"},
};
#define N_ACCIONES (sizeof(ACCIONES) / sizeof(ACCIONES[0]))

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    uint8_t lang; // 0 = Espanol, 1 = English
} DelfinIA;

static void delfinia_rebuild_menu(DelfinIA* app, void (*cb)(void*, uint32_t)) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, app->lang ? "DelfinIA - choose" : "DelfinIA - elige");
    submenu_add_item(
        app->submenu, app->lang ? "Language: English" : "Idioma: Espanol", ID_LANG, cb, app);
    for(size_t i = 0; i < N_ACCIONES; i++) {
        submenu_add_item(
            app->submenu, app->lang ? ACCIONES[i].en : ACCIONES[i].es, (uint32_t)i, cb, app);
    }
}

static void delfinia_send_ir(const IrCode* codes, size_t n) {
    for(size_t i = 0; i < n; i++) {
        InfraredMessage msg = {
            .protocol = codes[i].protocol,
            .address = codes[i].address,
            .command = codes[i].command,
            .repeat = false,
        };
        infrared_send(&msg, 1);
        furi_delay_ms(120);
    }
}

static void delfinia_submenu_callback(void* context, uint32_t index) {
    DelfinIA* app = context;

    if(index == ID_LANG) {
        app->lang ^= 1u;
        delfinia_rebuild_menu(app, delfinia_submenu_callback);
        submenu_set_selected_item(app->submenu, ID_LANG);
        return;
    }
    if(index >= N_ACCIONES) return;
    const Accion* a = &ACCIONES[index];

    if(a->ir) {
        // Mostrar aviso y enviar los codigos IR.
        popup_reset(app->popup);
        popup_set_header(
            app->popup, app->lang ? "Sending..." : "Enviando...", 64, 20, AlignCenter, AlignTop);
        popup_set_text(
            app->popup,
            app->lang ? "Point at the TV" : "Apunta a la TV",
            64,
            38,
            AlignCenter,
            AlignTop);
        view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);
        delfinia_send_ir(a->ir, a->ir_n);
        view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
        return;
    }

    // Accion normal: abrir la app de fabrica.
    Loader* loader = furi_record_open(RECORD_LOADER);
    loader_start(loader, a->app, NULL, NULL);
    furi_record_close(RECORD_LOADER);
    view_dispatcher_stop(app->view_dispatcher);
}

static bool delfinia_back_callback(void* context) {
    DelfinIA* app = context;
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

int32_t delfinia_app(void* p) {
    UNUSED(p);
    DelfinIA* app = malloc(sizeof(DelfinIA));
    app->lang = 0;

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->popup = popup_alloc();

    delfinia_rebuild_menu(app, delfinia_submenu_callback);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, delfinia_back_callback);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_POPUP, popup_get_view(app->popup));
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);

    view_dispatcher_run(app->view_dispatcher);

    view_dispatcher_remove_view(app->view_dispatcher, VIEW_MENU);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_POPUP);
    submenu_free(app->submenu);
    popup_free(app->popup);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
