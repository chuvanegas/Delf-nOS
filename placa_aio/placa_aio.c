/*
 * Placa AIO - DelfinOS
 *
 * Asistente para la placa 3 en 1 (AIO Board v1.4 y similares):
 *   - ESP32-S2 con Marauder (WiFi)  -> por UART, pines 13/14 o 15/16
 *   - CC1101 externo (Sub-GHz)      -> por SPI, CS en pin 4 o pin 7
 *   - NRF24 (2.4 GHz)               -> por SPI, CS en pin 4 o pin 7
 *
 * Cada fabricante cablea distinto. Si el Flipper escucha el ESP32 en los
 * pines equivocados, WiFi Marauder muestra simbolos sin sentido (es ruido de
 * un pin vacio). Esta app prueba los dos canales, mira cual responde con
 * texto legible y guarda el ajuste en la configuracion del sistema (CFW), que
 * es la que usan WiFi Marauder, ESP Flasher, Evil Portal, etc.
 */

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/text_box.h>
#include <expansion/expansion.h>
#include <notification/notification_messages.h>
#include <lib/subghz/devices/devices.h>
#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>
#include <cfw/cfw.h>

#define TAG          "PlacaAIO"
#define BAUDIOS      115200
#define RX_TAM       4096
#define ESPERA_MS    1500
#define MUESTRA_TAM  40

typedef enum {
    VistaMenu,
    VistaLista,
    VistaTexto,
} Vista;

typedef enum {
    MenuAuto,
    MenuWifi,
    MenuSubghz,
    Menu5v,
    MenuManual,
    MenuGuia,
} MenuItem;

typedef enum {
    EvAuto = 100,
    EvWifi,
    EvSubghz,
} Evento;

typedef struct {
    bool ocupado;
    size_t total;
    size_t imprimibles;
    bool palabra; // aparecio una palabra de Marauder
    char muestra[MUESTRA_TAM];
} Sonda;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    Submenu* menu;
    VariableItemList* lista;
    TextBox* texto;
    FuriString* txt;
    NotificationApp* notif;
    Expansion* expansion;
    FuriStreamBuffer* rx;
    uint8_t* buf;
    Vista vista;
    bool ajustes_cambiados;
} App;

/* ------------------------------------------------------------------ */
/* Utilidades                                                          */

static const char* nombre_uart(FuriHalSerialId id) {
    return id == FuriHalSerialIdLpuart ? "15/16" : "13/14";
}

static const char* nombre_spi(SpiHandle h) {
    return h == SpiExtra ? "pin 7" : "pin 4";
}

static bool contiene(const uint8_t* buf, size_t n, const char* palabra) {
    size_t m = strlen(palabra);
    if(m == 0 || n < m) return false;
    for(size_t i = 0; i + m <= n; i++) {
        if(memcmp(buf + i, palabra, m) == 0) return true;
    }
    return false;
}

static bool es_imprimible(uint8_t c) {
    return (c >= 0x20 && c < 0x7F) || c == '\r' || c == '\n' || c == '\t';
}

static bool sonda_legible(const Sonda* s) {
    if(s->palabra) return true;
    return s->total >= 20 && (s->imprimibles * 100 >= s->total * 90);
}

static void sonda_describir(const Sonda* s, FuriString* out) {
    if(s->ocupado) {
        furi_string_cat_str(out, "ocupado por otra app");
    } else if(s->total == 0) {
        furi_string_cat_str(out, "sin datos");
    } else if(s->palabra) {
        furi_string_cat_str(out, "MARAUDER OK");
    } else if(sonda_legible(s)) {
        furi_string_cat_printf(out, "texto legible (%u bytes)", (unsigned)s->total);
    } else {
        furi_string_cat_printf(out, "basura (%u bytes)", (unsigned)s->total);
    }
}

/* ------------------------------------------------------------------ */
/* WiFi: probar un canal UART                                          */

static void rx_cb(FuriHalSerialHandle* h, FuriHalSerialRxEvent ev, void* ctx) {
    App* app = ctx;
    if(ev & FuriHalSerialRxEventData) {
        while(furi_hal_serial_async_rx_available(h)) {
            uint8_t b = furi_hal_serial_async_rx(h);
            furi_stream_buffer_send(app->rx, &b, 1, 0);
        }
    }
}

static void enviar(FuriHalSerialHandle* h, const char* s) {
    furi_hal_serial_tx(h, (const uint8_t*)s, strlen(s));
    furi_hal_serial_tx_wait_complete(h);
}

static void sondear(App* app, FuriHalSerialId id, Sonda* s) {
    memset(s, 0, sizeof(Sonda));
    furi_stream_buffer_reset(app->rx);

    if(furi_hal_serial_control_is_busy(id)) {
        s->ocupado = true;
        return;
    }
    FuriHalSerialHandle* h = furi_hal_serial_control_acquire(id);
    if(!h) {
        s->ocupado = true;
        return;
    }

    furi_hal_serial_init(h, BAUDIOS);
    furi_hal_serial_async_rx_start(h, rx_cb, app, false);
    furi_delay_ms(30);
    // Marauder contesta a "help" con la lista de comandos (scanap, sniff...).
    enviar(h, "\n");
    furi_delay_ms(150);
    enviar(h, "help\n");
    furi_delay_ms(ESPERA_MS);

    furi_hal_serial_async_rx_stop(h);
    furi_hal_serial_deinit(h);
    furi_hal_serial_control_release(h);

    size_t n = furi_stream_buffer_receive(app->rx, app->buf, RX_TAM, 0);
    s->total = n;
    size_t m = 0;
    for(size_t i = 0; i < n; i++) {
        uint8_t c = app->buf[i];
        if(es_imprimible(c)) {
            s->imprimibles++;
            if(m < MUESTRA_TAM - 1 && c >= 0x20 && c < 0x7F) s->muestra[m++] = (char)c;
        }
    }
    s->muestra[m] = '\0';
    s->palabra = contiene(app->buf, n, "scanap") || contiene(app->buf, n, "Marauder") ||
                 contiene(app->buf, n, "stopscan") || contiene(app->buf, n, "sniffbeacon");
}

/* Devuelve true si encontro el ESP32 y guardo el canal. */
static bool detectar_wifi(App* app, FuriString* out) {
    Sonda a, b;
    bool otg_encendido_aqui = false;

    for(int intento = 0; intento < 2; intento++) {
        sondear(app, FuriHalSerialIdUsart, &a);
        sondear(app, FuriHalSerialIdLpuart, &b);

        bool la = sonda_legible(&a), lb = sonda_legible(&b);
        if(la || lb || intento == 1) break;

        // Nadie contesto: puede que la placa necesite 5V (pin 1). Probamos una vez.
        if(!furi_hal_power_is_otg_enabled()) {
            furi_hal_power_enable_otg();
            otg_encendido_aqui = true;
            furi_delay_ms(2500); // el ESP32 tarda en arrancar
        } else {
            break;
        }
    }

    furi_string_cat_str(out, "WIFI (ESP32 Marauder)\n");
    furi_string_cat_str(out, " Pines 13/14: ");
    sonda_describir(&a, out);
    furi_string_cat_str(out, "\n Pines 15/16: ");
    sonda_describir(&b, out);
    furi_string_cat_str(out, "\n");

    int elegido = -1; // 0 = 13/14, 1 = 15/16
    if(a.palabra != b.palabra) {
        elegido = a.palabra ? 0 : 1;
    } else if(sonda_legible(&a) != sonda_legible(&b)) {
        elegido = sonda_legible(&a) ? 0 : 1;
    } else if(a.palabra && b.palabra) {
        elegido = 0;
    }

    if(elegido >= 0) {
        FuriHalSerialId id = elegido == 0 ? FuriHalSerialIdUsart : FuriHalSerialIdLpuart;
        const Sonda* s = elegido == 0 ? &a : &b;
        cfw_settings.uart_esp_channel = id;
        cfw_settings_save();
        furi_string_cat_printf(
            out,
            "-> GUARDADO: ESP32 en pines %s\n"
            "   WiFi Marauder ya lo usa.\n",
            nombre_uart(id));
        if(s->muestra[0]) furi_string_cat_printf(out, "   Dice: \"%s\"\n", s->muestra);
        if(otg_encendido_aqui) {
            furi_string_cat_str(
                out,
                "   Ojo: necesito 5V en pin 1.\n"
                "   Activalo aqui antes de\n"
                "   usar WiFi Marauder.\n");
        }
        return true;
    }

    if(otg_encendido_aqui) furi_hal_power_disable_otg();

    furi_string_cat_str(out, "-> No encontre el ESP32.\n");
    if(a.total > 0 || b.total > 0) {
        furi_string_cat_str(
            out,
            "   Llegan datos pero ilegibles:\n"
            "   el ESP32 no tiene Marauder\n"
            "   o es otro firmware. Grabalo\n"
            "   con 'Flipper Dev Board' (S2).\n");
    } else {
        furi_string_cat_str(
            out,
            "   1) Placa bien encajada,\n"
            "      pin 1 con pin 1.\n"
            "   2) Toca RT en la placa.\n"
            "   3) Activa 5V y reintenta.\n");
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Sub-GHz: buscar el CC1101 externo en CS pin 4 o pin 7               */

static bool cc1101_en(SpiHandle h) {
    SpiHandle previo = cfw_settings.spi_cc1101_handle;
    cfw_settings.spi_cc1101_handle = h;
    const SubGhzDevice* dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_EXT_NAME);
    bool ok = dev && subghz_devices_is_connect(dev);
    cfw_settings.spi_cc1101_handle = previo;
    return ok;
}

static bool detectar_subghz(App* app, FuriString* out) {
    UNUSED(app);
    subghz_devices_init();
    bool en4 = cc1101_en(SpiDefault);
    bool en7 = cc1101_en(SpiExtra);
    subghz_devices_deinit();

    furi_string_cat_str(out, "SUB-GHZ (CC1101 externo)\n");
    furi_string_cat_printf(out, " CS pin 4: %s\n", en4 ? "ENCONTRADO" : "no responde");
    furi_string_cat_printf(out, " CS pin 7: %s\n", en7 ? "ENCONTRADO" : "no responde");

    if(en4 || en7) {
        SpiHandle h = en4 ? SpiDefault : SpiExtra;
        if(en4 && en7) h = cfw_settings.spi_cc1101_handle;
        cfw_settings.spi_cc1101_handle = h;
        cfw_settings_save();
        furi_string_cat_printf(
            out,
            "-> GUARDADO: CC1101 en %s\n"
            "   En Sub-GHz: Config >\n"
            "   Radio Settings > Module\n"
            "   > External (veras 'Ext').\n"
            "   Switch de la placa: RX para\n"
            "   leer, TX para enviar.\n",
            nombre_spi(h));
        return true;
    }

    furi_string_cat_str(
        out,
        "-> No encontre el CC1101.\n"
        "   Si tu placa tiene selector\n"
        "   de radio, ponlo en CC1101.\n"
        "   Revisa que este encajada.\n");
    return false;
}

/* ------------------------------------------------------------------ */
/* Guia                                                                */

static const char* GUIA =
    "PLACA 3 EN 1 - DelfinOS\n"
    "\n"
    "Lleva 3 radios:\n"
    "- ESP32-S2: WiFi (Marauder)\n"
    "- CC1101 (modulo rojo E07):\n"
    "  Sub-GHz con mas alcance\n"
    "- NRF24 (A01): 2.4 GHz\n"
    "\n"
    "1) Apaga el Flipper antes de\n"
    "   poner o quitar la placa.\n"
    "   Pin 1 con pin 1.\n"
    "2) Antenas: la de WiFi en\n"
    "   'WIFI', la de 433 en el\n"
    "   conector del CC1101.\n"
    "3) Abre esta app > Asistente\n"
    "   automatico. Guarda solo\n"
    "   los pines correctos.\n"
    "\n"
    "WIFI\n"
    "GPIO > ESP32 > WiFi Marauder\n"
    "> scanap, espera, BACK,\n"
    "> list -a. Usalo solo en\n"
    "tus redes o con permiso.\n"
    "Si ves simbolos raros: corre\n"
    "el asistente otra vez.\n"
    "Grabar Marauder: placa a la\n"
    "compu por USB, fzeeflasher\n"
    ".com > Flipper Dev Board >\n"
    "ERASE > PROGRAM.\n"
    "Si no conecta: mantener BT,\n"
    "tocar RT, soltar BT.\n"
    "\n"
    "SUB-GHZ EXTERNO\n"
    "Sub-GHz > Config > Radio\n"
    "Settings > Module: External.\n"
    "Switch RX = leer,\n"
    "Switch TX = enviar.\n"
    "\n"
    "NRF24\n"
    "Apps de GPIO (NRF24 Scanner,\n"
    "Mousejacker...). Si no lo\n"
    "ve, cambia 'NRF24 CS' en\n"
    "Ajustes manuales.\n"
    "\n"
    "Tus controles guardados no\n"
    "se tocan: esta app solo\n"
    "cambia los pines.\n";

/* ------------------------------------------------------------------ */
/* Pantallas                                                           */

static void mostrar_texto(App* app) {
    text_box_reset(app->texto);
    text_box_set_font(app->texto, TextBoxFontText);
    text_box_set_text(app->texto, furi_string_get_cstr(app->txt));
    app->vista = VistaTexto;
    view_dispatcher_switch_to_view(app->vd, VistaTexto);
}

static void mostrar_espera(App* app, const char* que) {
    furi_string_printf(app->txt, "Buscando %s...\n\nNo quites la placa.", que);
    mostrar_texto(app);
}

static void menu_cb(void* ctx, uint32_t index);

static void armar_menu(App* app) {
    submenu_reset(app->menu);
    submenu_set_header(app->menu, "Placa AIO 3 en 1");
    submenu_add_item(app->menu, "Asistente automatico", MenuAuto, menu_cb, app);
    submenu_add_item(app->menu, "Detectar WiFi (ESP32)", MenuWifi, menu_cb, app);
    submenu_add_item(app->menu, "Detectar Sub-GHz (CC1101)", MenuSubghz, menu_cb, app);
    submenu_add_item(
        app->menu,
        furi_hal_power_is_otg_enabled() ? "5V en pin 1: ENCENDIDO" : "5V en pin 1: apagado",
        Menu5v,
        menu_cb,
        app);
    submenu_add_item(app->menu, "Ajustes manuales", MenuManual, menu_cb, app);
    submenu_add_item(app->menu, "Guia de uso", MenuGuia, menu_cb, app);
}

static void ir_menu(App* app) {
    if(app->ajustes_cambiados) {
        cfw_settings_save();
        app->ajustes_cambiados = false;
    }
    armar_menu(app);
    app->vista = VistaMenu;
    view_dispatcher_switch_to_view(app->vd, VistaMenu);
}

/* Ajustes manuales */

static const char* const TXT_UART[] = {"13/14", "15/16"};
static const char* const TXT_SPI[] = {"pin 4", "pin 7"};

static void cambio_uart(VariableItem* it) {
    App* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    cfw_settings.uart_esp_channel = i == 0 ? FuriHalSerialIdUsart : FuriHalSerialIdLpuart;
    variable_item_set_current_value_text(it, TXT_UART[i]);
    app->ajustes_cambiados = true;
}

static void cambio_cc1101(VariableItem* it) {
    App* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    cfw_settings.spi_cc1101_handle = i == 0 ? SpiDefault : SpiExtra;
    variable_item_set_current_value_text(it, TXT_SPI[i]);
    app->ajustes_cambiados = true;
}

static void cambio_nrf24(VariableItem* it) {
    App* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    cfw_settings.spi_nrf24_handle = i == 0 ? SpiDefault : SpiExtra;
    variable_item_set_current_value_text(it, TXT_SPI[i]);
    app->ajustes_cambiados = true;
}

static void mostrar_manual(App* app) {
    VariableItemList* l = app->lista;
    variable_item_list_reset(l);
    VariableItem* it;
    uint8_t i;

    it = variable_item_list_add(l, "WiFi ESP32 UART", 2, cambio_uart, app);
    i = cfw_settings.uart_esp_channel == FuriHalSerialIdLpuart ? 1 : 0;
    variable_item_set_current_value_index(it, i);
    variable_item_set_current_value_text(it, TXT_UART[i]);

    it = variable_item_list_add(l, "CC1101 CS", 2, cambio_cc1101, app);
    i = cfw_settings.spi_cc1101_handle == SpiExtra ? 1 : 0;
    variable_item_set_current_value_index(it, i);
    variable_item_set_current_value_text(it, TXT_SPI[i]);

    it = variable_item_list_add(l, "NRF24 CS", 2, cambio_nrf24, app);
    i = cfw_settings.spi_nrf24_handle == SpiExtra ? 1 : 0;
    variable_item_set_current_value_index(it, i);
    variable_item_set_current_value_text(it, TXT_SPI[i]);

    app->vista = VistaLista;
    view_dispatcher_switch_to_view(app->vd, VistaLista);
}

/* ------------------------------------------------------------------ */
/* Eventos                                                             */

static void menu_cb(void* ctx, uint32_t index) {
    App* app = ctx;
    switch(index) {
    case MenuAuto:
        mostrar_espera(app, "WiFi y Sub-GHz");
        view_dispatcher_send_custom_event(app->vd, EvAuto);
        break;
    case MenuWifi:
        mostrar_espera(app, "el ESP32");
        view_dispatcher_send_custom_event(app->vd, EvWifi);
        break;
    case MenuSubghz:
        mostrar_espera(app, "el CC1101");
        view_dispatcher_send_custom_event(app->vd, EvSubghz);
        break;
    case Menu5v:
        if(furi_hal_power_is_otg_enabled()) {
            furi_hal_power_disable_otg();
        } else {
            furi_hal_power_enable_otg();
        }
        armar_menu(app);
        submenu_set_selected_item(app->menu, Menu5v);
        break;
    case MenuManual:
        mostrar_manual(app);
        break;
    case MenuGuia:
        furi_string_set(app->txt, GUIA);
        mostrar_texto(app);
        break;
    default:
        break;
    }
}

static bool custom_cb(void* ctx, uint32_t ev) {
    App* app = ctx;
    bool ok = false;
    furi_string_reset(app->txt);
    switch(ev) {
    case EvAuto: {
        bool w = detectar_wifi(app, app->txt);
        furi_string_cat_str(app->txt, "\n");
        bool s = detectar_subghz(app, app->txt);
        ok = w || s;
        furi_string_cat_str(app->txt, "\nNRF24: ver Ajustes manuales\nsi una app no lo detecta.\n");
        break;
    }
    case EvWifi:
        ok = detectar_wifi(app, app->txt);
        break;
    case EvSubghz:
        ok = detectar_subghz(app, app->txt);
        break;
    default:
        return false;
    }
    furi_string_cat_str(app->txt, "\n[BACK] volver");
    notification_message(app->notif, ok ? &sequence_success : &sequence_error);
    mostrar_texto(app);
    return true;
}

static bool back_cb(void* ctx) {
    App* app = ctx;
    if(app->vista != VistaMenu) {
        ir_menu(app);
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */

int32_t placa_aio_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    app->txt = furi_string_alloc();
    app->buf = malloc(RX_TAM);
    app->rx = furi_stream_buffer_alloc(RX_TAM, 1);
    app->notif = furi_record_open(RECORD_NOTIFICATION);

    // El servicio de modulos de expansion escucha el UART: lo pausamos.
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);

    app->gui = furi_record_open(RECORD_GUI);
    app->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, custom_cb);
    view_dispatcher_set_navigation_event_callback(app->vd, back_cb);

    app->menu = submenu_alloc();
    app->lista = variable_item_list_alloc();
    app->texto = text_box_alloc();
    view_dispatcher_add_view(app->vd, VistaMenu, submenu_get_view(app->menu));
    view_dispatcher_add_view(app->vd, VistaLista, variable_item_list_get_view(app->lista));
    view_dispatcher_add_view(app->vd, VistaTexto, text_box_get_view(app->texto));

    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);
    ir_menu(app);
    view_dispatcher_run(app->vd);

    if(app->ajustes_cambiados) cfw_settings_save();

    view_dispatcher_remove_view(app->vd, VistaMenu);
    view_dispatcher_remove_view(app->vd, VistaLista);
    view_dispatcher_remove_view(app->vd, VistaTexto);
    submenu_free(app->menu);
    variable_item_list_free(app->lista);
    text_box_free(app->texto);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_GUI);

    expansion_enable(app->expansion);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_NOTIFICATION);

    furi_stream_buffer_free(app->rx);
    free(app->buf);
    furi_string_free(app->txt);
    free(app);
    return 0;
}
