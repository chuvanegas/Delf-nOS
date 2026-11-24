/*
 * DelfinIA - asistente / lanzador para Flipper Zero.
 * Eliges lo que quieres hacer (inicios rapidos) y abre la mejor app del sistema.
 * Usa apps de fabrica (Infrared, Sub-GHz, NFC, RFID, iButton) para funcionar en
 * cualquier firmware de la web: oficial, Momentum, Unleashed, RogueMaster, DelfinOS.
 * Multi-idioma: Espanol / English (boton al inicio del menu).
 * Textos sin tildes a proposito, para que se vean bien en todos los firmwares.
 */
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <loader/loader.h>

#define TAG "DelfinIA"
#define VIEW_MENU 0
#define ID_LANG 999u

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    uint8_t lang; // 0 = Espanol, 1 = English
} DelfinIA;

typedef struct {
    const char* app; // app de fabrica a abrir (igual en todos los firmwares)
    const char* es; // etiqueta en espanol
    const char* en; // etiqueta en ingles
} Accion;

// Inicios rapidos universales: cada uno abre una app de fabrica.
static const Accion ACCIONES[] = {
    {"Infrared", "Prender/apagar TV", "Turn TV on/off"},
    {"Infrared", "Aire acondicionado", "Air conditioner"},
    {"Infrared", "Ventilador", "Fan"},
    {"Infrared", "Proyector / Audio", "Projector / Audio"},
    {"Sub-GHz", "Abrir porton / garaje", "Open gate / garage"},
    {"Sub-GHz", "Puerta de carro", "Car door"},
    {"Sub-GHz", "Capturar senal radio", "Capture radio signal"},
    {"NFC", "Leer tarjeta NFC", "Read NFC card"},
    {"125 kHz RFID", "Tarjeta RFID 125 kHz", "RFID 125 kHz card"},
    {"iButton", "Llave iButton", "iButton key"},
};

#define N_ACCIONES (sizeof(ACCIONES) / sizeof(ACCIONES[0]))

static void delfinia_submenu_callback(void* context, uint32_t index) {
    DelfinIA* app = context;

    if(index == ID_LANG) {
        app->lang ^= 1u;
        // reconstruir con callback real
        submenu_reset(app->submenu);
        submenu_set_header(
            app->submenu, app->lang ? "DelfinIA - choose" : "DelfinIA - elige");
        submenu_add_item(
            app->submenu,
            app->lang ? "Language: English" : "Idioma: Espanol",
            ID_LANG,
            delfinia_submenu_callback,
            app);
        for(size_t i = 0; i < N_ACCIONES; i++) {
            submenu_add_item(
                app->submenu,
                app->lang ? ACCIONES[i].en : ACCIONES[i].es,
                (uint32_t)i,
                delfinia_submenu_callback,
                app);
        }
        submenu_set_selected_item(app->submenu, ID_LANG);
        return;
    }

    if(index >= N_ACCIONES) return;
    Loader* loader = furi_record_open(RECORD_LOADER);
    loader_start(loader, ACCIONES[index].app, NULL, NULL);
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
    app->lang = 0; // Espanol por defecto

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();

    // construccion inicial con el callback real
    submenu_set_header(app->submenu, "DelfinIA - elige");
    submenu_add_item(
        app->submenu, "Idioma: Espanol", ID_LANG, delfinia_submenu_callback, app);
    for(size_t i = 0; i < N_ACCIONES; i++) {
        submenu_add_item(
            app->submenu, ACCIONES[i].es, (uint32_t)i, delfinia_submenu_callback, app);
    }

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, delfinia_back_callback);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);

    view_dispatcher_run(app->view_dispatcher);

    view_dispatcher_remove_view(app->view_dispatcher, VIEW_MENU);
    submenu_free(app->submenu);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
