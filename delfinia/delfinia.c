/*
 * DelfinIA - asistente / lanzador para Flipper Zero.
 * Eliges lo que quieres hacer y abre la mejor app del sistema.
 * Usa apps de fabrica (Infrared, Sub-GHz, NFC, RFID, iButton) para funcionar
 * en cualquier firmware: oficial, Momentum, Unleashed, RogueMaster, DelfinOS.
 * Textos sin tildes a proposito, para que se vean bien en todos los firmwares.
 */
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <loader/loader.h>

#define TAG "DelfinIA"

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
} DelfinIA;

typedef struct {
    const char* label; // lo que ve el usuario
    const char* app; // nombre de la app de fabrica a abrir
} Accion;

// Acciones universales: cada una abre una app que existe en todo firmware.
static const Accion ACCIONES[] = {
    {"Prender/apagar TV", "Infrared"},
    {"Aire acondicionado", "Infrared"},
    {"Ventilador", "Infrared"},
    {"Proyector / Audio", "Infrared"},
    {"Abrir porton / garaje", "Sub-GHz"},
    {"Puerta de carro", "Sub-GHz"},
    {"Capturar senal radio", "Sub-GHz"},
    {"Leer tarjeta NFC", "NFC"},
    {"Tarjeta RFID 125 kHz", "125 kHz RFID"},
    {"Llave iButton", "iButton"},
};

#define N_ACCIONES (sizeof(ACCIONES) / sizeof(ACCIONES[0]))
#define VIEW_MENU 0

static void delfinia_submenu_callback(void* context, uint32_t index) {
    DelfinIA* app = context;
    if(index >= N_ACCIONES) return;

    Loader* loader = furi_record_open(RECORD_LOADER);
    loader_start(loader, ACCIONES[index].app, NULL, NULL);
    furi_record_close(RECORD_LOADER);

    // DelfinIA se cierra para dejar en pantalla la app que abrio.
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

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();

    submenu_set_header(app->submenu, "DelfinIA - elige");
    for(size_t i = 0; i < N_ACCIONES; i++) {
        submenu_add_item(
            app->submenu, ACCIONES[i].label, (uint32_t)i, delfinia_submenu_callback, app);
    }

    view_dispatcher_attach_to_gui(
        app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, delfinia_back_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);

    view_dispatcher_run(app->view_dispatcher);

    view_dispatcher_remove_view(app->view_dispatcher, VIEW_MENU);
    submenu_free(app->submenu);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);

    return 0;
}
