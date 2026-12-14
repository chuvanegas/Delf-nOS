// DelfinBT Control - control Bluetooth (BLE HID) para Android TV / Google TV
// y cajas Claro/Tigo/Movistar. El Flipper se empareja como un control y manda
// teclas HID (flechas, OK, volumen, media, power) segun un PERFIL elegido de la
// base de datos (/ext/apps_assets/delfin_bt/*.dbt). No clona el control fisico:
// se empareja desde Ajustes > Mandos y accesorios del equipo.
//
// Autor: Chu (DelfinOS)

#include <furi.h>
#include <furi_hal_bt.h>
#include <furi_hal_version.h>
#include <notification/notification_messages.h>
#include <furi_hal_usb_hid.h> // codigos HID (teclado/consumer/raton) + hid_asciimap
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/view.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/popup.h>
#include <storage/storage.h>
#include <bt/bt_service/bt.h>
#include <extra_profiles/hid_profile.h>

#define TAG "DelfinBT"

#define ASSETS_DIR "/ext/apps_assets/delfin_bt"
#define USER_DIR   "/ext/apps_data/delfin_bt"
#define KEYS_PATH  "/ext/apps_data/delfin_bt/delfinbt.keys"
#define DEV_NAME   "Delfin" // nombre con que se anuncia (debe ser < 8 chars)

#define MAXPROF 48 // maximo de perfiles listados

// ---- vistas ----
#define VIEW_MENU 0
#define VIEW_REMOTE 1
#define VIEW_MOUSE 2
#define VIEW_TEXT 3
#define VIEW_POPUP 4
#define VIEW_PAIR 5

// ---- eventos ----
#define EVT_STATUS 100u
#define EVT_READV 101u

// El firmware anuncia RAPIDO (cada 0,1 s) solo 30 s; despues pasa a cada 1-2,5 s y
// muchas TV / sticks ya no lo ven en su busqueda. En la pantalla Emparejar se
// reinicia el anuncio rapido cada 20 s hasta que la TV se conecta.
#define READV_MS 20000

// ---- estados (para el back) ----
typedef enum {
    ST_MENU,
    ST_REMOTE,
    ST_EXTRAS,
    ST_MOUSE,
    ST_KB,
    ST_PROFILES,
    ST_POPUP,
    ST_PAIR,
} AppState;

// ---- botones logicos ----
typedef enum {
    B_UP,
    B_DOWN,
    B_LEFT,
    B_RIGHT,
    B_OK,
    B_BACK,
    B_HOME,
    B_MENU,
    B_VOLUP,
    B_VOLDN,
    B_MUTE,
    B_PLAY,
    B_POWER,
    B_SEARCH,
    B_NEXT,
    B_PREV,
    B_COUNT,
} BtnId;

typedef enum { ACT_NONE = 0, ACT_KB = 1, ACT_CC = 2 } ActType;

typedef struct {
    ActType type;
    uint16_t code;
} Action;

// ---- indices del menu ----
#define IDX_CTRL 0u
#define IDX_EXTRAS 1u
#define IDX_KB 2u
#define IDX_MOUSE 3u
#define IDX_PROFILE 4u
#define IDX_RECONN 5u
#define IDX_FORGET 6u
#define IDX_PAIR 7u
#define IDX_BACKITEM 900u

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    Storage* storage;
    Bt* bt;
    FuriHalBleProfileBase* profile;
    BtStatus status;

    Submenu* submenu;
    TextInput* text_input;
    Popup* popup;
    View* remote_view;
    View* mouse_view;
    View* pair_view;
    NotificationApp* notif;
    char bt_name[32]; // nombre con que aparece en la TV
    FuriTimer* readv_timer;

    AppState state;

    // perfil activo
    char active_name[40];
    Action map[B_COUNT];

    // lista de perfiles (para el selector)
    char prof_path[MAXPROF][160];
    char prof_name[MAXPROF][64];
    uint8_t prof_n;

    char text_buf[64];
    int16_t mdx, mdy; // acumulador raton (no usado, reservado)
} DelfinBT;

typedef struct {
    DelfinBT* app;
} VModel;

static void menu_main(DelfinBT* app);
static void menu_cb(void* context, uint32_t index);
static void abrir_emparejar(DelfinBT* app);
static void text_done(void* context);

// =================== BLE / envio de teclas ===================

static void send_action(DelfinBT* app, Action a) {
    if(!app->profile || a.type == ACT_NONE) return;
    if(a.type == ACT_KB) {
        ble_profile_hid_kb_press(app->profile, a.code);
        furi_delay_ms(15);
        ble_profile_hid_kb_release(app->profile, a.code);
    } else {
        ble_profile_hid_consumer_key_press(app->profile, a.code);
        furi_delay_ms(15);
        ble_profile_hid_consumer_key_release_all(app->profile);
    }
}

static void send_btn(DelfinBT* app, BtnId b) {
    if(b < B_COUNT) send_action(app, app->map[b]);
}

static void type_text(DelfinBT* app, const char* s) {
    if(!app->profile) return;
    for(size_t i = 0; s[i]; i++) {
        uint8_t c = (uint8_t)s[i];
        if(c >= 128) continue;
        uint16_t code = hid_asciimap[c];
        if(!code) continue;
        ble_profile_hid_kb_press(app->profile, code);
        furi_delay_ms(10);
        ble_profile_hid_kb_release_all(app->profile);
        furi_delay_ms(10);
    }
}

static const char* status_txt(BtStatus s) {
    switch(s) {
    case BtStatusConnected:
        return "Conectado";
    case BtStatusAdvertising:
        return "Buscame en la TV";
    case BtStatusOff:
        return "Sin anunciar";
    default:
        return "No disp.";
    }
}

static void status_cb(BtStatus status, void* context) {
    DelfinBT* app = context;
    BtStatus antes = app->status;
    app->status = status;
    if(status == BtStatusConnected && antes != BtStatusConnected && app->notif)
        notification_message(app->notif, &sequence_success);
    view_dispatcher_send_custom_event(app->vd, EVT_STATUS);
}

// Vuelve a anunciarse de cero (igual que la app oficial "Bluetooth Remote"):
// corta la conexion, para el anuncio y lo arranca otra vez. Antes solo se llamaba a
// "empezar a anunciar" y, si ya estaba anunciando, no pasaba nada.
// (ver reanunciar_rapido para mantenerlo visible sin cortar nada)
// olvidar = true: ademas borra los emparejamientos guardados (si la TV ya no lo
// reconoce, hay que borrarlo tambien en la TV).
static void reanunciar(DelfinBT* app, bool olvidar) {
    if(!app->profile) return;
    bt_disconnect(app->bt);
    furi_delay_ms(200); // el 2do nucleo guarda las claves
    furi_hal_bt_stop_advertising();
    if(olvidar) bt_forget_bonded_devices(app->bt);
    furi_hal_bt_start_advertising();
    app->status = bt_get_status(app->bt);
}

// Vuelve al anuncio RAPIDO sin desconectar nada (solo si no hay TV conectada).
static void reanunciar_rapido(DelfinBT* app) {
    if(!app->profile || app->status == BtStatusConnected) return;
    furi_hal_bt_stop_advertising();
    furi_hal_bt_start_advertising();
    app->status = bt_get_status(app->bt);
}

static void readv_timer_cb(void* context) {
    DelfinBT* app = context;
    view_dispatcher_send_custom_event(app->vd, EVT_READV);
}

// =================== base de datos de perfiles ===================

// Mapa por defecto (Android TV) por si no hay archivos en la SD.
static void cargar_default(DelfinBT* app) {
    snprintf(app->active_name, sizeof(app->active_name), "Android TV (por defecto)");
    for(int i = 0; i < B_COUNT; i++) {
        app->map[i].type = ACT_NONE;
        app->map[i].code = 0;
    }
    app->map[B_UP] = (Action){ACT_KB, 0x52};
    app->map[B_DOWN] = (Action){ACT_KB, 0x51};
    app->map[B_LEFT] = (Action){ACT_KB, 0x50};
    app->map[B_RIGHT] = (Action){ACT_KB, 0x4F};
    app->map[B_OK] = (Action){ACT_KB, 0x28};
    app->map[B_BACK] = (Action){ACT_KB, 0x29};
    app->map[B_HOME] = (Action){ACT_CC, 0x223};
    app->map[B_MENU] = (Action){ACT_CC, 0x40};
    app->map[B_VOLUP] = (Action){ACT_CC, 0xE9};
    app->map[B_VOLDN] = (Action){ACT_CC, 0xEA};
    app->map[B_MUTE] = (Action){ACT_CC, 0xE2};
    app->map[B_PLAY] = (Action){ACT_CC, 0xCD};
    app->map[B_POWER] = (Action){ACT_CC, 0x30};
    app->map[B_SEARCH] = (Action){ACT_CC, 0x221};
    app->map[B_NEXT] = (Action){ACT_CC, 0xB5};
    app->map[B_PREV] = (Action){ACT_CC, 0xB6};
}

static BtnId btn_from_key(const char* k) {
    if(!strcmp(k, "up")) return B_UP;
    if(!strcmp(k, "down")) return B_DOWN;
    if(!strcmp(k, "left")) return B_LEFT;
    if(!strcmp(k, "right")) return B_RIGHT;
    if(!strcmp(k, "ok")) return B_OK;
    if(!strcmp(k, "back")) return B_BACK;
    if(!strcmp(k, "home")) return B_HOME;
    if(!strcmp(k, "menu")) return B_MENU;
    if(!strcmp(k, "volup")) return B_VOLUP;
    if(!strcmp(k, "voldn")) return B_VOLDN;
    if(!strcmp(k, "mute")) return B_MUTE;
    if(!strcmp(k, "play")) return B_PLAY;
    if(!strcmp(k, "power")) return B_POWER;
    if(!strcmp(k, "search")) return B_SEARCH;
    if(!strcmp(k, "next")) return B_NEXT;
    if(!strcmp(k, "prev")) return B_PREV;
    return B_COUNT;
}

// Lee un archivo .dbt y arma el mapa activo. Devuelve true si cargo algo.
static bool cargar_perfil(DelfinBT* app, const char* path) {
    File* f = storage_file_alloc(app->storage);
    if(!storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(f);
        return false;
    }
    uint64_t sz = storage_file_size(f);
    if(sz == 0 || sz > 8000) sz = 8000;
    char* buf = malloc((size_t)sz + 1);
    if(!buf) {
        storage_file_close(f);
        storage_file_free(f);
        return false;
    }
    uint16_t rd = storage_file_read(f, buf, (uint16_t)sz);
    buf[rd] = 0;
    storage_file_close(f);
    storage_file_free(f);

    // reinicia mapa
    for(int i = 0; i < B_COUNT; i++) app->map[i] = (Action){ACT_NONE, 0};
    app->active_name[0] = 0;

    // parsea linea por linea
    char key[24];
    char typ[8];
    char* line = buf;
    while(line && *line) {
        char* nl = strchr(line, '\n');
        if(nl) *nl = 0;
        // name:
        if(!strncmp(line, "name:", 5)) {
            const char* v = line + 5;
            while(*v == ' ') v++;
            snprintf(app->active_name, sizeof(app->active_name), "%s", v);
        } else if(line[0] != '#' && strchr(line, ':')) {
            unsigned code = 0;
            // formato "boton: tipo 0xNN"
            if(sscanf(line, "%23[^:]: %7s 0x%x", key, typ, &code) == 3 ||
               sscanf(line, "%23[^:]: %7s %u", key, typ, &code) == 3) {
                BtnId b = btn_from_key(key);
                if(b < B_COUNT) {
                    ActType t = ACT_NONE;
                    if(!strcmp(typ, "kb"))
                        t = ACT_KB;
                    else if(!strcmp(typ, "cc"))
                        t = ACT_CC;
                    if(t != ACT_NONE) {
                        app->map[b].type = t;
                        app->map[b].code = (uint16_t)code;
                    }
                }
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    free(buf);
    if(app->active_name[0] == 0) snprintf(app->active_name, sizeof(app->active_name), "Perfil");
    return true;
}

// Escanea una carpeta por archivos .dbt y los suma a la lista.
static void escanear_dir(DelfinBT* app, const char* dir) {
    File* d = storage_file_alloc(app->storage);
    if(storage_dir_open(d, dir)) {
        FileInfo info;
        char name[64];
        while(app->prof_n < MAXPROF && storage_dir_read(d, &info, name, sizeof(name))) {
            if(name[0] == '.') continue;
            if(info.flags & FSF_DIRECTORY) continue;
            size_t ln = strlen(name);
            if(ln < 5 || strcmp(name + ln - 4, ".dbt") != 0) continue;
            snprintf(app->prof_path[app->prof_n], 160, "%s/%s", dir, name);
            // nombre bonito: lee la linea name: del archivo
            char nombre[64] = {0};
            File* f = storage_file_alloc(app->storage);
            if(storage_file_open(f, app->prof_path[app->prof_n], FSAM_READ, FSOM_OPEN_EXISTING)) {
                char hb[160];
                uint16_t r = storage_file_read(f, hb, sizeof(hb) - 1);
                hb[r] = 0;
                char* p = strstr(hb, "name:");
                if(p) {
                    p += 5;
                    while(*p == ' ') p++;
                    char* e = strchr(p, '\n');
                    if(e) *e = 0;
                    snprintf(nombre, sizeof(nombre), "%s", p);
                }
                storage_file_close(f);
            }
            storage_file_free(f);
            if(nombre[0] == 0) snprintf(nombre, sizeof(nombre), "%s", name);
            snprintf(app->prof_name[app->prof_n], 64, "%s", nombre);
            app->prof_n++;
        }
    }
    storage_dir_close(d);
    storage_file_free(d);
}

static void escanear_perfiles(DelfinBT* app) {
    app->prof_n = 0;
    escanear_dir(app, ASSETS_DIR);
    escanear_dir(app, USER_DIR "/profiles");
}

// =================== menus ===================

static void menu_main(DelfinBT* app) {
    submenu_reset(app->submenu);
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "BT: %s", status_txt(app->status));
    submenu_set_header(app->submenu, hdr);
    submenu_add_item(app->submenu, "Emparejar con la TV", IDX_PAIR, menu_cb, app);
    submenu_add_item(app->submenu, "Control (navegar)", IDX_CTRL, menu_cb, app);
    submenu_add_item(app->submenu, "Botones extra", IDX_EXTRAS, menu_cb, app);
    submenu_add_item(app->submenu, "Teclado: escribir", IDX_KB, menu_cb, app);
    submenu_add_item(app->submenu, "Raton / puntero", IDX_MOUSE, menu_cb, app);
    char pl[48];
    snprintf(pl, sizeof(pl), "Perfil: %s", app->active_name);
    submenu_add_item(app->submenu, pl, IDX_PROFILE, menu_cb, app);
    submenu_add_item(app->submenu, "Reconectar (anunciar)", IDX_RECONN, menu_cb, app);
    submenu_add_item(app->submenu, "Olvidar emparejamiento", IDX_FORGET, menu_cb, app);
    app->state = ST_MENU;
    view_dispatcher_switch_to_view(app->vd, VIEW_MENU);
}

// Botones extra (taps)
typedef struct {
    const char* label;
    BtnId btn;
} ExtraItem;
static const ExtraItem EXTRAS[] = {
    {"Power (apagar/prender)", B_POWER},
    {"Home (inicio)", B_HOME},
    {"Menu", B_MENU},
    {"Buscar / Asistente", B_SEARCH},
    {"Play / Pausa", B_PLAY},
    {"Silenciar", B_MUTE},
    {"Siguiente >>", B_NEXT},
    {"Anterior <<", B_PREV},
    {"Atras", B_BACK},
};
#define N_EXTRAS (sizeof(EXTRAS) / sizeof(EXTRAS[0]))

static void menu_extras(DelfinBT* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Botones extra (OK=enviar)");
    for(uint32_t i = 0; i < N_EXTRAS; i++)
        submenu_add_item(app->submenu, EXTRAS[i].label, i, menu_cb, app);
    submenu_add_item(app->submenu, "Volver", IDX_BACKITEM, menu_cb, app);
    app->state = ST_EXTRAS;
    view_dispatcher_switch_to_view(app->vd, VIEW_MENU);
}

static void menu_profiles(DelfinBT* app) {
    escanear_perfiles(app);
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Elegi tu equipo");
    for(uint8_t i = 0; i < app->prof_n; i++)
        submenu_add_item(app->submenu, app->prof_name[i], i, menu_cb, app);
    if(app->prof_n == 0)
        submenu_add_item(app->submenu, "(sin perfiles en SD)", IDX_BACKITEM, menu_cb, app);
    submenu_add_item(app->submenu, "Volver", IDX_BACKITEM, menu_cb, app);
    app->state = ST_PROFILES;
    view_dispatcher_switch_to_view(app->vd, VIEW_MENU);
}

// callback real del submenu (todos los submenus usan menu_cb)
static void menu_cb(void* context, uint32_t index) {
    DelfinBT* app = context;
    switch(app->state) {
    case ST_MENU:
        if(index == IDX_CTRL) {
            app->state = ST_REMOTE;
            with_view_model(app->remote_view, VModel * m, { m->app = app; }, true);
            view_dispatcher_switch_to_view(app->vd, VIEW_REMOTE);
        } else if(index == IDX_EXTRAS) {
            menu_extras(app);
        } else if(index == IDX_KB) {
            app->text_buf[0] = 0;
            text_input_set_header_text(app->text_input, "Escribi y OK para enviar");
            text_input_set_result_callback(
                app->text_input, text_done, app, app->text_buf, sizeof(app->text_buf), true);
            app->state = ST_KB;
            view_dispatcher_switch_to_view(app->vd, VIEW_TEXT);
        } else if(index == IDX_MOUSE) {
            app->state = ST_MOUSE;
            with_view_model(app->mouse_view, VModel * m, { m->app = app; }, true);
            view_dispatcher_switch_to_view(app->vd, VIEW_MOUSE);
        } else if(index == IDX_PROFILE) {
            menu_profiles(app);
        } else if(index == IDX_PAIR) {
            abrir_emparejar(app);
        } else if(index == IDX_RECONN) {
            reanunciar(app, false);
            abrir_emparejar(app);
        } else if(index == IDX_FORGET) {
            reanunciar(app, true);
            abrir_emparejar(app);
        }
        break;
    case ST_EXTRAS:
        if(index == IDX_BACKITEM)
            menu_main(app);
        else if(index < N_EXTRAS)
            send_btn(app, EXTRAS[index].btn);
        break;
    case ST_PROFILES:
        if(index == IDX_BACKITEM || index >= app->prof_n) {
            menu_main(app);
        } else {
            cargar_perfil(app, app->prof_path[index]);
            menu_main(app);
        }
        break;
    default:
        break;
    }
}

// =================== vista CONTROL (navegacion) ===================

static void draw_key(Canvas* c, int x, int y, int w, int h, const char* t) {
    canvas_draw_rframe(c, x, y, w, h, 3);
    canvas_draw_str_aligned(c, x + w / 2, y + h / 2, AlignCenter, AlignCenter, t);
}

static void remote_draw(Canvas* canvas, void* model) {
    VModel* vm = model;
    DelfinBT* app = vm->app;
    if(!app) return;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Control TV");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 7, AlignRight, AlignCenter, status_txt(app->status));
    canvas_draw_line(canvas, 0, 13, 127, 13);

    // D-pad (cruz) a la izquierda
    int cx = 24, cy = 40;
    draw_key(canvas, cx - 6, cy - 21, 13, 13, "^"); // up
    draw_key(canvas, cx - 6, cy + 8, 13, 13, "v"); // down
    draw_key(canvas, cx - 21, cy - 6, 13, 13, "<"); // left
    draw_key(canvas, cx + 8, cy - 6, 13, 13, ">"); // right
    canvas_draw_rbox(canvas, cx - 6, cy - 6, 13, 13, 3); // OK relleno
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str_aligned(canvas, cx, cy, AlignCenter, AlignCenter, "OK");
    canvas_set_color(canvas, ColorBlack);

    // leyenda de "mantener" a la derecha
    int x = 56;
    canvas_draw_str(canvas, x, 24, "Manten:");
    canvas_draw_str(canvas, x, 35, "^Vol+  v Vol-");
    canvas_draw_str(canvas, x, 46, "<Mute  > Home");
    canvas_draw_str(canvas, x, 57, "OK=Play  Atras=Sali");
}

static bool remote_input(InputEvent* e, void* context) {
    DelfinBT* app = context;
    bool shortp = (e->type == InputTypeShort);
    bool repeat = (e->type == InputTypeRepeat);
    bool longp = (e->type == InputTypeLong);

    if(e->key == InputKeyBack) {
        if(longp) {
            menu_main(app); // mantener Atras = salir al menu
            return true;
        }
        if(shortp) {
            send_btn(app, B_BACK); // Atras corto = Back en la TV
            return true;
        }
        return true;
    }
    if(e->key == InputKeyUp) {
        if(shortp || repeat)
            send_btn(app, B_UP);
        else if(longp)
            send_btn(app, B_VOLUP);
        return true;
    }
    if(e->key == InputKeyDown) {
        if(shortp || repeat)
            send_btn(app, B_DOWN);
        else if(longp)
            send_btn(app, B_VOLDN);
        return true;
    }
    if(e->key == InputKeyLeft) {
        if(shortp || repeat)
            send_btn(app, B_LEFT);
        else if(longp)
            send_btn(app, B_MUTE);
        return true;
    }
    if(e->key == InputKeyRight) {
        if(shortp || repeat)
            send_btn(app, B_RIGHT);
        else if(longp)
            send_btn(app, B_HOME);
        return true;
    }
    if(e->key == InputKeyOk) {
        if(shortp)
            send_btn(app, B_OK);
        else if(longp)
            send_btn(app, B_PLAY);
        return true;
    }
    return true;
}

// =================== vista EMPAREJAR ===================

static void abrir_emparejar(DelfinBT* app) {
    reanunciar_rapido(app);
    app->state = ST_PAIR;
    with_view_model(app->pair_view, VModel * m, { m->app = app; }, true);
    view_dispatcher_switch_to_view(app->vd, VIEW_PAIR);
}

static void pair_draw(Canvas* canvas, void* model) {
    VModel* vm = model;
    DelfinBT* app = vm->app;
    if(!app) return;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    if(!app->profile) {
        canvas_draw_str(canvas, 2, 10, "Bluetooth no inicio");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 26, "Activa Bluetooth en");
        canvas_draw_str(canvas, 2, 36, "Ajustes del Flipper y");
        canvas_draw_str(canvas, 2, 46, "abri la app de nuevo.");
        return;
    }
    if(app->status == BtStatusConnected) {
        canvas_draw_str_aligned(canvas, 64, 14, AlignCenter, AlignCenter, "Conectado!");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, "La TV ya te reconoce.");
        canvas_draw_str_aligned(canvas, 64, 44, AlignCenter, AlignCenter, "OK = usar el control");
        canvas_draw_str_aligned(canvas, 64, 56, AlignCenter, AlignCenter, "Atras = menu");
        return;
    }
    canvas_draw_str(canvas, 2, 9, "Emparejar");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 5, AlignRight, AlignCenter, status_txt(app->status));
    canvas_draw_line(canvas, 0, 12, 127, 12);
    canvas_draw_str(canvas, 2, 21, "TV: Ajustes > Bluetooth /");
    canvas_draw_str(canvas, 2, 30, "Accesorios > Agregar:");
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignCenter, app->bt_name);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 53, "Pide codigo? OK aca");
    canvas_draw_str(canvas, 2, 62, "OK=anunciar  <=olvidar");
}

static bool pair_input(InputEvent* e, void* context) {
    DelfinBT* app = context;
    if(e->type != InputTypeShort) return e->key != InputKeyBack;
    if(e->key == InputKeyOk) {
        if(app->status == BtStatusConnected) {
            app->state = ST_REMOTE;
            with_view_model(app->remote_view, VModel * m, { m->app = app; }, true);
            view_dispatcher_switch_to_view(app->vd, VIEW_REMOTE);
        } else {
            reanunciar(app, false);
            with_view_model(app->pair_view, VModel * m, { m->app = app; }, true);
        }
        return true;
    }
    if(e->key == InputKeyLeft) {
        reanunciar(app, true);
        with_view_model(app->pair_view, VModel * m, { m->app = app; }, true);
        return true;
    }
    return false; // Atras lo maneja back_cb
}

// =================== vista RATON ===================

static void mouse_draw(Canvas* canvas, void* model) {
    VModel* vm = model;
    DelfinBT* app = vm->app;
    if(!app) return;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Raton");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 7, AlignRight, AlignCenter, status_txt(app->status));
    canvas_draw_line(canvas, 0, 13, 127, 13);
    canvas_draw_str(canvas, 4, 26, "Flechas = mover puntero");
    canvas_draw_str(canvas, 4, 38, "OK = click izquierdo");
    canvas_draw_str(canvas, 4, 50, "OK (manten) = click der.");
    canvas_draw_str(canvas, 4, 62, "Atras (manten) = salir");
}

static bool mouse_input(InputEvent* e, void* context) {
    DelfinBT* app = context;
    bool act = (e->type == InputTypeShort || e->type == InputTypeRepeat);
    int8_t step = (e->type == InputTypeRepeat) ? 12 : 6;
    if(e->key == InputKeyBack) {
        if(e->type == InputTypeLong || e->type == InputTypeShort) menu_main(app);
        return true;
    }
    if(!app->profile) return true;
    if(e->key == InputKeyUp && act) ble_profile_hid_mouse_move(app->profile, 0, -step);
    if(e->key == InputKeyDown && act) ble_profile_hid_mouse_move(app->profile, 0, step);
    if(e->key == InputKeyLeft && act) ble_profile_hid_mouse_move(app->profile, -step, 0);
    if(e->key == InputKeyRight && act) ble_profile_hid_mouse_move(app->profile, step, 0);
    if(e->key == InputKeyOk) {
        if(e->type == InputTypeShort) {
            ble_profile_hid_mouse_press(app->profile, HID_MOUSE_BTN_LEFT);
            furi_delay_ms(20);
            ble_profile_hid_mouse_release(app->profile, HID_MOUSE_BTN_LEFT);
        } else if(e->type == InputTypeLong) {
            ble_profile_hid_mouse_press(app->profile, HID_MOUSE_BTN_RIGHT);
            furi_delay_ms(20);
            ble_profile_hid_mouse_release(app->profile, HID_MOUSE_BTN_RIGHT);
        }
    }
    return true;
}

// =================== teclado (texto) ===================

static void text_done(void* context) {
    DelfinBT* app = context;
    type_text(app, app->text_buf);
    menu_main(app);
}

// =================== navegacion / eventos ===================

static bool custom_event_cb(void* context, uint32_t event) {
    DelfinBT* app = context;
    if(event == EVT_READV) {
        if(app->state == ST_PAIR) {
            reanunciar_rapido(app);
            with_view_model(app->pair_view, VModel * m, { m->app = app; }, true);
        }
        return true;
    }
    if(event == EVT_STATUS) {
        if(app->state == ST_MENU) {
            menu_main(app);
        } else if(app->state == ST_REMOTE) {
            with_view_model(app->remote_view, VModel * m, { m->app = app; }, true);
        } else if(app->state == ST_MOUSE) {
            with_view_model(app->mouse_view, VModel * m, { m->app = app; }, true);
        } else if(app->state == ST_PAIR) {
            with_view_model(app->pair_view, VModel * m, { m->app = app; }, true);
        }
        return true;
    }
    return false;
}

static bool back_cb(void* context) {
    DelfinBT* app = context;
    switch(app->state) {
    case ST_MENU:
        view_dispatcher_stop(app->vd);
        return true;
    case ST_REMOTE:
    case ST_MOUSE:
    case ST_EXTRAS:
    case ST_PROFILES:
    case ST_KB:
    case ST_POPUP:
    case ST_PAIR:
        menu_main(app);
        return true;
    default:
        view_dispatcher_stop(app->vd);
        return true;
    }
}

// =================== main ===================

int32_t delfin_bt_app(void* p) {
    UNUSED(p);
    DelfinBT* app = malloc(sizeof(DelfinBT));
    if(!app) return 0;
    memset(app, 0, sizeof(DelfinBT));

    app->gui = furi_record_open(RECORD_GUI);
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(app->storage, USER_DIR);
    storage_common_mkdir(app->storage, USER_DIR "/profiles");

    // perfil inicial: Android TV por defecto (o el primero de la base)
    cargar_default(app);
    escanear_perfiles(app);
    for(uint8_t i = 0; i < app->prof_n; i++) {
        if(strstr(app->prof_path[i], "android_tv")) {
            cargar_perfil(app, app->prof_path[i]);
            break;
        }
    }

    // ---- GUI ----
    app->vd = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->text_input = text_input_alloc();
    app->popup = popup_alloc();
    app->remote_view = view_alloc();
    app->mouse_view = view_alloc();
    app->pair_view = view_alloc();

    // los submenus usan menu_cb: lo seteamos reemplazando el callback temporal
    // (se pasa menu_cb al agregar items). Rehacemos menu_main con el callback real.
    view_set_context(app->remote_view, app);
    view_allocate_model(app->remote_view, ViewModelTypeLocking, sizeof(VModel));
    view_set_draw_callback(app->remote_view, remote_draw);
    view_set_input_callback(app->remote_view, remote_input);

    view_set_context(app->mouse_view, app);
    view_allocate_model(app->mouse_view, ViewModelTypeLocking, sizeof(VModel));
    view_set_draw_callback(app->mouse_view, mouse_draw);
    view_set_input_callback(app->mouse_view, mouse_input);

    view_set_context(app->pair_view, app);
    view_allocate_model(app->pair_view, ViewModelTypeLocking, sizeof(VModel));
    view_set_draw_callback(app->pair_view, pair_draw);
    view_set_input_callback(app->pair_view, pair_input);

    text_input_set_result_callback(
        app->text_input, text_done, app, app->text_buf, sizeof(app->text_buf), true);

    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_navigation_event_callback(app->vd, back_cb);
    view_dispatcher_set_custom_event_callback(app->vd, custom_event_cb);
    view_dispatcher_add_view(app->vd, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->vd, VIEW_TEXT, text_input_get_view(app->text_input));
    view_dispatcher_add_view(app->vd, VIEW_POPUP, popup_get_view(app->popup));
    view_dispatcher_add_view(app->vd, VIEW_REMOTE, app->remote_view);
    view_dispatcher_add_view(app->vd, VIEW_MOUSE, app->mouse_view);
    view_dispatcher_add_view(app->vd, VIEW_PAIR, app->pair_view);
    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);

    // ---- BLE HID ----
    app->bt = furi_record_open(RECORD_BT);
    app->status = BtStatusOff;
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    bt_keys_storage_set_storage_path(app->bt, KEYS_PATH);
    BleProfileHidParams params = {.device_name_prefix = DEV_NAME, .mac_xor = 0x44};
    app->profile = bt_profile_start(app->bt, ble_profile_hid, &params);
    const char* fname = furi_hal_version_get_name_ptr();
    snprintf(app->bt_name, sizeof(app->bt_name), "%s %s", DEV_NAME, fname ? fname : "");
    if(app->profile) {
        // El aviso de estado se registra ANTES de anunciar: si no, se perdia el
        // "anunciando" y la pantalla quedaba en "BT apagado" aunque funcionara.
        bt_set_status_changed_callback(app->bt, status_cb, app);
        furi_hal_bt_start_advertising();
        app->status = bt_get_status(app->bt);
    }

    app->readv_timer = furi_timer_alloc(readv_timer_cb, FuriTimerTypePeriodic, app);
    furi_timer_start(app->readv_timer, READV_MS);

    // Se abre directo en "Emparejar": muestra el nombre a buscar en la TV.
    abrir_emparejar(app);
    view_dispatcher_run(app->vd);

    // ---- teardown ----
    furi_timer_stop(app->readv_timer);
    furi_timer_free(app->readv_timer);
    bt_set_status_changed_callback(app->bt, NULL, NULL);
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    bt_keys_storage_set_default_path(app->bt);
    if(app->profile) bt_profile_restore_default(app->bt);
    furi_record_close(RECORD_BT);

    view_dispatcher_remove_view(app->vd, VIEW_MENU);
    view_dispatcher_remove_view(app->vd, VIEW_TEXT);
    view_dispatcher_remove_view(app->vd, VIEW_POPUP);
    view_dispatcher_remove_view(app->vd, VIEW_REMOTE);
    view_dispatcher_remove_view(app->vd, VIEW_MOUSE);
    view_dispatcher_remove_view(app->vd, VIEW_PAIR);
    submenu_free(app->submenu);
    text_input_free(app->text_input);
    popup_free(app->popup);
    view_free(app->remote_view);
    view_free(app->mouse_view);
    view_free(app->pair_view);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
