/*
 * DelfinIA v1.0 - Constructor de mandos universal de DelfinOS (Flipper Zero).
 *
 * Idea: armar TU control, boton por boton. Elegis el equipo, le pones un
 * nombre al mando, y por cada boton (Power, Vol+, Home, Netflix...) la app
 * prueba TODAS las marcas de la base IR de la SD. Cuando el equipo reacciona
 * apretas OK: se pausa y podes PROBAR de nuevo el codigo exacto para confirmar
 * cual fue, y GUARDARLO en tu mando. Asi vas sumando solo los botones que
 * funcionan. Despues en "Mis mandos" podes renombrar o borrar.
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
#include <gui/modules/text_input.h>
#include <gui/elements.h>
#include <input/input.h>
#include "delfinia_icons.h"
#include <loader/loader.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <infrared.h>
#include <infrared_transmit.h>
#include <infrared_worker.h>

#define VIEW_MENU 0
#define VIEW_POPUP 1
#define VIEW_TX 2
#define VIEW_TEXT 3
#define VIEW_REMOTE 4

#define IR_DIR "/ext/infrared"
#define SAVE_DIR "/ext/infrared/DelfinOS_Guardados"
// Base universal: por tipo de equipo y marca, TODOS los codigos conocidos de cada
// boton (Home, Netflix, flechas...) sin repetir. Se prueba antes que la base completa.
// Sirve para teles con control Bluetooth (LG Magic Remote, Samsung SmartRemote...):
// el control no se puede leer, pero la tele igual entiende los codigos IR de su marca.
#define UNI_DIR "/ext/infrared/DelfinOS_Universal"
#define VISTOS_N 2048 // codigos ya enviados en esta busqueda (no se mandan dos veces)
#define NOMBRES_N 16 // nombres distintos de un mismo boton dentro de un archivo

#define EVT_TX_DONE 1u
#define EVT_PAUSE 2u
#define EVT_RX_GOT 3u
#define EVT_REMOTE_OK 4u
#define EVT_REMOTE_DEL 5u

#define DELFINIA_VER "3.5"
#define TX_GAP_MS 140
#define RAW_MAX 2048
#define HIST 6
#define MAXREM 40
#define MAXHITS 60 // maximo de marcas que se listan tras filtrar (memoria acotada)

// estados
enum {
    ST_HOME = 0,
    ST_DEVICES,
    ST_TARGET,
    ST_TEXT,
    ST_BTNACT,
    ST_BRANDS,
    ST_BUTTONS,
    ST_TX,
    ST_PAUSED,
    ST_CAND,
    ST_PROBED,
    ST_SAVED,
    ST_LEARN,
    ST_LEARN_GOT,
    ST_MYREMOTES,
    ST_REMOTE_ACT,
    ST_REMOTE_BTNS,
    ST_CONFIRM_DEL,
    ST_CONFIRM_DELBTN,
    ST_RESULT,
};

// indices de menu (altos para no chocar con indices de listas)
#define IDX_RESUME 1000u
#define IDX_BACK 1001u
#define IDX_NEWNAME 1002u
#define IDX_VOLVER 1003u
#define IDX_PROBAR 1004u
#define IDX_SAVEBTN 1005u
#define IDX_SAVEFULL 1006u
#define IDX_RENAME 1007u
#define IDX_DELETE 1008u
#define IDX_YES 1009u
#define IDX_NEWFUNC 1010u
#define IDX_ALLBRANDS 1011u
#define IDX_SEARCH 1012u
#define IDX_CLEARSEARCH 1013u
#define IDX_USE 1014u

#define TXM_NEW 0
#define TXM_RENAME 1
#define TXM_CUSTOM 2
#define TXM_SEARCH 3

#define MAXSIG 64 // botones (senales) que se listan dentro de un mando guardado

// ---- Botones ----
typedef struct {
    const char* label;
    const char* canon; // nombre estandar con el que se guarda (lo entiende el Flipper)
    bool exact; // true: el nombre del .ir debe ser IGUAL (asi "Up" no matchea "Vol_up")
    const char* syn[6];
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
    P_ON,
    P_OFF,
    P_BRIGHTUP,
    P_BRIGHTDN,
    P_WHITE,
    P_MODE,
    P_PRIME,
    P_DISNEY,
    P_HBO,
    P_SPOTIFY,
    P_APPLETV,
    P_GPLAY,
    P_ASSIST,
    P_REC,
    P_REW,
    P_FWD,
    P_N
};

static const Boton BOTONES[P_N] = {
    [P_POWER] = {"Encender / Apagar", "Power", false, {"power", "pwr", "encend", "standby", NULL}},
    [P_VOLUP] = {"Volumen +", "Vol_up", false, {"vol_up", "volume_up", "volup", "vol+", NULL}},
    [P_VOLDN] = {"Volumen -", "Vol_dn", false, {"vol_dn", "vol_down", "volume_down", "voldn", "vol-"}},
    [P_CHUP] = {"Canal +", "Ch_next", false, {"ch_next", "ch_up", "channel_up", "chup", "prog_up"}},
    [P_CHDN] = {"Canal -", "Ch_prev", false, {"ch_prev", "ch_down", "channel_down", "chdn", "prog_down"}},
    [P_MUTE] = {"Silencio", "Mute", false, {"mute", "silen", "mut", NULL, NULL}},
    [P_HOME] = {"Home / Inicio", "Home", false, {"home", "inicio", "smart", "hub", NULL}},
    [P_OK] = {"OK / Aceptar", "Ok", true, {"ok", "enter", "select", "centro", NULL}},
    [P_UP] = {"Arriba", "Up", true, {"up", "nav_up", "arriba", "key_up", NULL}},
    [P_DOWN] = {"Abajo", "Down", true, {"down", "nav_down", "abajo", "key_down", NULL}},
    [P_LEFT] = {"Izquierda", "Left", true, {"left", "nav_left", "izquierda", "key_left", NULL}},
    [P_RIGHT] = {"Derecha", "Right", true, {"right", "nav_right", "derecha", "key_right", NULL}},
    [P_BACK] = {"Atras / Volver", "Back", false, {"back", "return", "atras", "exit", NULL}},
    [P_MENU] = {"Menu", "Menu", false, {"menu", NULL, NULL, NULL, NULL}},
    [P_SRC] = {"Fuente / Entrada", "Source", false, {"source", "input", "fuente", "av", NULL}},
    [P_PLAY] = {"Play / Pausa", "Play_pause", false, {"play_pause", "play", "pause", "pausa", NULL}},
    [P_NETFLIX] = {"Netflix", "Netflix", false, {"netflix", NULL, NULL, NULL, NULL}},
    [P_YOUTUBE] = {"YouTube", "YouTube", false, {"youtube", "you_tube", NULL, NULL, NULL}},
    [P_SETTINGS] = {"Ajustes", "Setup", false, {"setting", "setup", "config", "ajuste", NULL}},
    [P_GUIDE] = {"Guia / EPG", "Guide", false, {"guide", "guia", "epg", NULL, NULL}},
    [P_INFO] = {"Info", "Info", false, {"info", "display", NULL, NULL, NULL}},
    [P_SPEED] = {"Velocidad", "Speed", false, {"speed", "veloc", "fan_speed", NULL, NULL}},
    [P_OSC] = {"Oscilar", "Swing", false, {"swing", "oscil", "rotate", "sweep", NULL}},
    [P_TIMER] = {"Temporizador", "Timer", false, {"timer", "temporiz", "sleep", NULL, NULL}},
    [P_ON] = {"Encender (ON)", "On", true, {"on", "encender", NULL, NULL, NULL}},
    [P_OFF] = {"Apagar (OFF)", "Off", true, {"off", "apagar", NULL, NULL, NULL}},
    [P_BRIGHTUP] = {"Brillo +", "Bright_up", false, {"bright_up", "brightness_up", "bright+", "bri_up", "brillo"}},
    [P_BRIGHTDN] = {"Brillo -", "Bright_dn", false, {"bright_down", "brightness_down", "bright-", "dim", "bri_dn"}},
    [P_WHITE] = {"Blanco", "White", false, {"white", "blanco", NULL, NULL, NULL}},
    [P_MODE] = {"Modo / Efecto", "Mode", false, {"mode", "flash", "fade", "jump", "smooth"}},
    [P_PRIME] = {"Prime Video", "Prime_video", false, {"prime", "prime_video", "amazon", "primevideo", NULL}},
    [P_DISNEY] = {"Disney+", "Disney_plus", false, {"disney", "disney+", "disney_plus", "disneyplus", NULL}},
    [P_HBO] = {"HBO Max / Max", "Hbo_max", false, {"hbo", "hbo_max", "max", "hbomax", NULL}},
    [P_SPOTIFY] = {"Spotify", "Spotify", false, {"spotify", "music", NULL, NULL, NULL}},
    [P_APPLETV] = {"Apple TV", "Apple_tv", false, {"apple", "apple_tv", "appletv", "itunes", NULL}},
    [P_GPLAY] = {"Google TV / Play", "Google_tv", false, {"google_tv", "google_play", "play_store", "gtv", NULL}},
    [P_ASSIST] = {"Asistente / Voz", "Assistant", false, {"assistant", "voice", "mic", "voz", "google_assistant"}},
    [P_REC] = {"Grabar / REC", "Record", false, {"record", "rec", "grabar", NULL, NULL}},
    [P_REW] = {"Retroceder <<", "Rewind", false, {"rewind", "rew", "backward", "atras_rapido", NULL}},
    [P_FWD] = {"Adelantar >>", "Forward", false, {"forward", "fwd", "fast_forward", "adelante", NULL}},
};

// ---- Dispositivos ----
#define MAX_BOT 26
typedef struct {
    const char* label;
    const char* folders[3];
    int8_t botones[MAX_BOT];
    const char* launch;
} Dispositivo;

static const Dispositivo DISPOSITIVOS[] = {
    {"Televisor",
     {"Televisores", NULL, NULL},
     {P_POWER,  P_VOLUP,    P_VOLDN, P_CHUP,    P_CHDN,  P_MUTE,  P_HOME,  P_BACK,
      P_MENU,   P_OK,       P_UP,    P_DOWN,    P_LEFT,  P_RIGHT, P_SRC,   P_INFO,
      P_SETTINGS, P_GUIDE,  P_PLAY,  P_NETFLIX, P_PRIME, P_DISNEY, P_YOUTUBE, P_HBO,
      -1},
     NULL},
    {"TV Android / Google",
     {"Televisores", "Dispositivos_Streaming", NULL},
     {P_POWER,  P_HOME,    P_OK,      P_UP,      P_DOWN,   P_LEFT,
      P_RIGHT,  P_BACK,    P_MENU,    P_VOLUP,   P_VOLDN,  P_MUTE,
      P_SRC,    P_ASSIST,  P_NETFLIX, P_PRIME,   P_DISNEY, P_YOUTUBE,
      P_HBO,    P_SPOTIFY, P_GPLAY,   P_SETTINGS, P_PLAY,  -1},
     NULL},
    {"TV Box / Streaming",
     {"Dispositivos_Streaming", NULL, NULL},
     {P_POWER,  P_HOME,    P_OK,      P_UP,      P_DOWN,    P_LEFT,
      P_RIGHT,  P_BACK,    P_ASSIST,  P_NETFLIX, P_PRIME,   P_DISNEY,
      P_YOUTUBE, P_HBO,    P_SPOTIFY, P_APPLETV, P_PLAY,    P_REW,
      P_FWD,    -1},
     NULL},
    {"Ventilador", {"Ventiladores", NULL, NULL}, {P_POWER, P_SPEED, P_OSC, P_TIMER, -1}, NULL},
    {"Aire acondicionado", {"Aires_Acondicionados", NULL, NULL}, {P_POWER, P_TIMER, -1}, NULL},
    {"Audio / parlante / barra",
     {"Barras_de_Sonido", "Parlantes", "Receptores_AV"},
     {P_POWER, P_VOLUP, P_VOLDN, P_MUTE, P_SRC, P_PLAY, P_REW, P_FWD, -1},
     NULL},
    {"Proyector",
     {"Proyectores", NULL, NULL},
     {P_POWER, P_SRC, P_MENU, P_UP, P_DOWN, P_OK, -1},
     NULL},
    {"Decodificador (cable)",
     {"Decodificadores_Cable", NULL, NULL},
     {P_POWER, P_CHUP, P_CHDN, P_VOLUP, P_VOLDN, P_GUIDE, P_OK, P_MENU, -1},
     NULL},
    {"Luces / Tira / Aviso LED",
     {"Iluminacion_LED", NULL, NULL},
     {P_POWER, P_ON, P_OFF, P_BRIGHTUP, P_BRIGHTDN, P_WHITE, P_MODE, P_SPEED, -1},
     NULL},
    {"DVD / Blu-Ray / CD",
     {"Reproductores_DVD", "BluRay", "Reproductores_CD"},
     {P_POWER, P_PLAY, P_REW, P_FWD, P_OK, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_MENU, P_SRC, -1},
     NULL},
    {"Aspiradora / Robot",
     {"Aspiradoras", "Limpiavidrios", "Colectores_de_Polvo"},
     {P_POWER, P_ON, P_OFF, P_SPEED, P_MODE, P_TIMER, P_OK, P_UP, P_DOWN, P_LEFT, P_RIGHT, -1},
     NULL},
    {"Calentador / Chimenea",
     {"Calentadores", "Chimeneas", NULL},
     {P_POWER, P_ON, P_OFF, P_MODE, P_TIMER, P_UP, P_DOWN, P_SPEED, -1},
     NULL},
    {"Humidificador / Purificador",
     {"Humidificadores", "Purificadores_de_Aire", NULL},
     {P_POWER, P_ON, P_OFF, P_SPEED, P_MODE, P_TIMER, -1},
     NULL},
    {"Juguete a control (IR)",
     {"Juguetes_a_Control", NULL, NULL},
     {P_POWER, P_ON, P_OFF, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_OK, P_SPEED, -1},
     NULL},
    {"Monitor / Pantalla",
     {"Monitores", "Pantallas_Tactiles", "Sintonizadores_TV"},
     {P_POWER, P_SRC, P_MENU, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_OK, P_BRIGHTUP, P_BRIGHTDN, -1},
     NULL},
    {"Otros equipos (por marca)",
     {"Varios", "Varios_por_marca", NULL},
     {P_POWER, P_ON, P_OFF, P_OK, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_MENU, P_PLAY, -1},
     NULL},
    {"Porton / garaje (abre Sub-GHz)", {NULL, NULL, NULL}, {-1}, "subghz"},
};
#define N_DISPOSITIVOS (sizeof(DISPOSITIVOS) / sizeof(DISPOSITIVOS[0]))

// Lo que se muestra mientras transmite.
typedef struct {
    char header[32];
    char marca[28];
    char modelo[42];
    uint32_t sent;
} TxModel;

// Historial de archivos probados (para re-probar o guardar el que funciono).
typedef struct {
    char path[160];
    char marca[28];
    char modelo[42];
    char sig[36]; // nombre de la senal que coincidio en ese archivo
    uint16_t nth; // cual de las senales con ese nombre (un archivo puede tener varias)
    bool uni; // vino de la base universal
} Hist;

// Una senal IR cargada desde un archivo.
typedef struct {
    bool ok;
    bool raw;
    InfraredProtocol p;
    char protocol[24];
    uint8_t addr[4];
    uint8_t alen;
    uint8_t cmd[4];
    uint8_t clen;
    uint32_t freq;
    float duty;
    uint32_t* data;
    uint32_t cnt;
} Senal;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Popup* popup;
    View* tx_view;
    TextInput* text_input;
    Storage* storage;

    FuriThread* worker;
    volatile bool stop;
    volatile bool paused;
    uint8_t state;
    uint8_t dev;
    uint8_t btn;
    uint32_t sent;

    // nombre con el que se guarda el boton leido (canon del boton, o libre si es
    // una funcion nueva escaneada)
    char save_name[64];
    bool learn_custom; // true: funcion nueva (nombre libre), false: boton estandar
    // recepcion IR (leer el control real)
    InfraredWorker* ir_rx;
    Senal cap; // senal capturada del control real
    volatile bool cap_busy;

    char target[64]; // nombre del mando que se esta armando
    char text_buf[64];
    uint8_t text_mode;

    Hist hist[HIST];
    uint8_t hist_n;
    uint8_t hist_head;
    uint8_t cand; // candidato elegido
    uint32_t* vistos; // huellas de lo ya enviado en esta busqueda (tabla hash)
    bool hay_base; // se encontro alguna base para este equipo
    uint16_t vistos_n;

    char remotes[MAXREM][64];
    uint8_t remote_n;
    uint8_t sel_remote;

    char btns[MAXSIG][40]; // nombres de botones dentro del mando que se esta usando
    uint8_t btn_n;
    View* remote_view; // vista "mando" con botones tipo pastilla + iconos
    uint8_t rsel; // boton seleccionado en la vista mando
    uint8_t rtop; // primer boton visible (scroll)
    uint8_t del_idx; // boton a borrar (confirmacion)
    bool adding_to_remote; // true: estamos agregando un boton a un mando guardado

    char marca_filtro[64]; // marca elegida para buscar; vacio = todas
    char marca_hits[MAXHITS][64]; // marcas mostradas tras filtrar (pocas, en RAM fija)
    uint8_t hit_n; // cuantas marcas se muestran ahora
    char marca_busq[32]; // texto del buscador de marcas; vacio = sin filtro
} DelfinIA;

static void menu_cb(void* context, uint32_t index);
static void menu_home(DelfinIA* app);
static void menu_dispositivos(DelfinIA* app);
static void menu_target(DelfinIA* app);
static void menu_boton_accion(DelfinIA* app);
static void menu_marcas(DelfinIA* app);
static void menu_botones(DelfinIA* app);
static void menu_learn_got(DelfinIA* app);
static void iniciar_captura(DelfinIA* app);
static void detener_captura(DelfinIA* app);
static void menu_paused(DelfinIA* app);
static void menu_cand(DelfinIA* app);
static void menu_myremotes(DelfinIA* app);
static void menu_remote_act(DelfinIA* app);
static void menu_remote_buttons(DelfinIA* app);
static void menu_confirm_del(DelfinIA* app);
static void menu_confirm_del_btn(DelfinIA* app);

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

static void popup_msg(DelfinIA* app, const char* titulo, const char* texto, uint8_t estado) {
    popup_reset(app->popup);
    popup_set_header(app->popup, titulo, 64, 8, AlignCenter, AlignTop);
    popup_set_text(app->popup, texto, 64, 26, AlignCenter, AlignTop);
    app->state = estado;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);
}

// Carga una senal concreta (por nombre) de un archivo .ir.
static void cargar_senal(
    DelfinIA* app,
    const char* path,
    const char* signame,
    uint16_t nth,
    Senal* out) {
    memset(out, 0, sizeof(*out));
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    if(!flipper_format_buffered_file_open_existing(ff, path)) {
        flipper_format_free(ff);
        return;
    }
    FuriString* name = furi_string_alloc();
    FuriString* type = furi_string_alloc();
    FuriString* proto = furi_string_alloc();

    uint16_t visto = 0;
    while(flipper_format_read_string(ff, "name", name)) {
        if(!flipper_format_read_string(ff, "type", type)) break;
        if(strcmp(furi_string_get_cstr(name), signame) != 0) continue;
        if(visto++ < nth) continue; // no es esta: es otra con el mismo nombre

        if(strcmp(furi_string_get_cstr(type), "parsed") == 0) {
            if(!flipper_format_read_string(ff, "protocol", proto)) break;
            InfraredProtocol p = infrared_get_protocol_by_name(furi_string_get_cstr(proto));
            if(p == InfraredProtocolUnknown || !infrared_is_protocol_valid(p)) break;
            uint8_t alen = infrared_get_protocol_address_length(p);
            uint8_t clen = infrared_get_protocol_command_length(p);
            if(alen == 0 || alen > 4) alen = 4;
            if(clen == 0 || clen > 4) clen = 4;
            if(!flipper_format_read_hex(ff, "address", out->addr, alen)) break;
            if(!flipper_format_read_hex(ff, "command", out->cmd, clen)) break;
            out->raw = false;
            out->p = p;
            snprintf(out->protocol, sizeof(out->protocol), "%s", furi_string_get_cstr(proto));
            out->alen = alen;
            out->clen = clen;
            out->ok = true;
            break;
        } else {
            uint32_t freq = 38000;
            float duty = 0.33f;
            flipper_format_read_uint32(ff, "frequency", &freq, 1);
            flipper_format_read_float(ff, "duty_cycle", &duty, 1);
            uint32_t cnt = 0;
            if(flipper_format_get_value_count(ff, "data", &cnt) && cnt > 0 && cnt <= RAW_MAX) {
                uint32_t* d = malloc(cnt * sizeof(uint32_t));
                if(d && flipper_format_read_uint32(ff, "data", d, (uint16_t)cnt)) {
                    if(freq < INFRARED_MIN_FREQUENCY || freq > INFRARED_MAX_FREQUENCY) freq = 38000;
                    if(duty <= 0.0f || duty > 1.0f) duty = 0.33f;
                    out->raw = true;
                    out->freq = freq;
                    out->duty = duty;
                    out->data = d;
                    out->cnt = cnt;
                    out->ok = true;
                } else if(d) {
                    free(d);
                }
            }
            break;
        }
    }
    furi_string_free(name);
    furi_string_free(type);
    furi_string_free(proto);
    flipper_format_buffered_file_close(ff);
    flipper_format_free(ff);
}

// Envia la senal 'veces' tramas seguidas. Un control real repite mientras lo
// aprietas; una sola trama a muchos TV (sobre todo Power) no les alcanza.
static void enviar_senal_veces(Senal* s, uint8_t veces) {
    if(!s->ok || veces == 0) return;
    if(s->raw) {
        for(uint8_t i = 0; i < veces; i++) {
            infrared_send_raw_ext(s->data, s->cnt, true, s->freq, s->duty);
            if(i + 1 < veces) furi_delay_ms(35);
        }
    } else {
        InfraredMessage m = {
            .protocol = s->p,
            .address = (uint32_t)s->addr[0] | ((uint32_t)s->addr[1] << 8) |
                       ((uint32_t)s->addr[2] << 16) | ((uint32_t)s->addr[3] << 24),
            .command = (uint32_t)s->cmd[0] | ((uint32_t)s->cmd[1] << 8) |
                       ((uint32_t)s->cmd[2] << 16) | ((uint32_t)s->cmd[3] << 24),
            .repeat = false,
        };
        infrared_send(&m, veces); // el 2do parametro = cuantas tramas manda
    }
}

static void enviar_senal(Senal* s) {
    if(!s->ok) return;
    if(s->raw) {
        infrared_send_raw_ext(s->data, s->cnt, true, s->freq, s->duty);
    } else {
        InfraredMessage m = {
            .protocol = s->p,
            .address = (uint32_t)s->addr[0] | ((uint32_t)s->addr[1] << 8) |
                       ((uint32_t)s->addr[2] << 16) | ((uint32_t)s->addr[3] << 24),
            .command = (uint32_t)s->cmd[0] | ((uint32_t)s->cmd[1] << 8) |
                       ((uint32_t)s->cmd[2] << 16) | ((uint32_t)s->cmd[3] << 24),
            .repeat = false,
        };
        infrared_send(&m, 1);
    }
}

// ---------- progreso en vivo ----------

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

static bool tx_gate(DelfinIA* app) {
    while(app->paused && !app->stop) furi_delay_ms(30);
    return !app->stop;
}

static void tx_gap(DelfinIA* app) {
    for(uint32_t t = 0; t < TX_GAP_MS && !app->stop; t += 20) furi_delay_ms(20);
}

static void registrar_hist(
    DelfinIA* app,
    const char* path,
    const char* marca,
    const char* modelo,
    const char* sig,
    uint16_t nth,
    bool uni) {
    uint8_t i = (uint8_t)(app->hist_head % HIST);
    app->hist[i].nth = nth;
    app->hist[i].uni = uni;
    snprintf(app->hist[i].path, sizeof(app->hist[i].path), "%s", path);
    snprintf(app->hist[i].marca, sizeof(app->hist[i].marca), "%s", marca ? marca : "");
    snprintf(app->hist[i].modelo, sizeof(app->hist[i].modelo), "%s", modelo ? modelo : "");
    snprintf(app->hist[i].sig, sizeof(app->hist[i].sig), "%s", sig ? sig : "");
    app->hist_head = (uint8_t)((app->hist_head + 1) % HIST);
    if(app->hist_n < HIST) app->hist_n++;
}

// ---------- brute force (worker) ----------

// Huella de un codigo (FNV-1a) para no mandar dos veces el mismo en una busqueda.
static uint32_t huella(uint32_t h, const void* d, size_t n) {
    const uint8_t* p = d;
    for(size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

// true si ese codigo ya se envio en esta busqueda; si no, lo anota.
static bool ya_enviado(DelfinIA* app, uint32_t h) {
    if(!app->vistos) return false;
    if(h == 0) h = 1;
    for(uint32_t k = 0; k < VISTOS_N; k++) {
        uint32_t* c = &app->vistos[(h + k) & (VISTOS_N - 1)];
        if(*c == h) return true;
        if(*c == 0) {
            if(app->vistos_n < VISTOS_N * 3 / 4) {
                *c = h;
                app->vistos_n++;
            }
            return false;
        }
    }
    return false;
}

// Envia todas las senales del archivo que sean el boton buscado, saltando las que
// ya se mandaron en esta busqueda (la base universal y la completa se pisan mucho).
// uni = true: archivo de la base universal (todas las senales son de la misma marca,
// asi que en la lista "Reacciono?" se distinguen por protocolo y direccion).
static void enviar_desde_archivo(
    DelfinIA* app,
    const char* path,
    const char* marca,
    const char* modelo,
    bool uni) {
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    if(!flipper_format_buffered_file_open_existing(ff, path)) {
        flipper_format_free(ff);
        return;
    }
    FuriString* name = furi_string_alloc();
    FuriString* type = furi_string_alloc();
    FuriString* proto = furi_string_alloc();
    // cuantas veces aparecio cada nombre (para volver a encontrar la N-esima)
    uint32_t nom_h[NOMBRES_N];
    uint16_t nom_c[NOMBRES_N];
    uint8_t nom_n = 0;
    char etiqueta[42];

    while(!app->stop && flipper_format_read_string(ff, "name", name)) {
        if(!flipper_format_read_string(ff, "type", type)) break;
        const char* nm = furi_string_get_cstr(name);
        if(!coincide(nm, app->btn)) continue;

        uint32_t hn = huella(2166136261u, nm, strlen(nm));
        uint16_t nth = 0;
        uint8_t j = 0;
        for(; j < nom_n; j++)
            if(nom_h[j] == hn) break;
        if(j < nom_n) {
            nth = nom_c[j]++;
        } else if(nom_n < NOMBRES_N) {
            nom_h[nom_n] = hn;
            nom_c[nom_n] = 1;
            nom_n++;
        }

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
            uint32_t h = huella(2166136261u, &p, sizeof(p));
            h = huella(h, a, sizeof(a));
            h = huella(h, c, sizeof(c));
            if(ya_enviado(app, h)) continue;

            if(!tx_gate(app)) break;
            if(uni) {
                snprintf(
                    etiqueta,
                    sizeof(etiqueta),
                    "%s %02X%02X #%u",
                    furi_string_get_cstr(proto),
                    a[0],
                    a[1],
                    (unsigned)(nth + 1));
                modelo = etiqueta;
            }
            registrar_hist(app, path, marca, modelo, nm, nth, uni);
            tx_progress(app, marca, modelo);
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
            if(freq < INFRARED_MIN_FREQUENCY || freq > INFRARED_MAX_FREQUENCY) freq = 38000;
            if(duty <= 0.0f || duty > 1.0f) duty = 0.33f;
            uint32_t cnt = 0;
            if(flipper_format_get_value_count(ff, "data", &cnt) && cnt > 0 && cnt <= RAW_MAX) {
                uint32_t* timings = malloc(cnt * sizeof(uint32_t));
                if(timings && flipper_format_read_uint32(ff, "data", timings, (uint16_t)cnt)) {
                    uint32_t h = huella(2166136261u, &freq, sizeof(freq));
                    h = huella(h, timings, cnt * sizeof(uint32_t));
                    if(!ya_enviado(app, h) && tx_gate(app)) {
                        if(uni) {
                            snprintf(
                                etiqueta, sizeof(etiqueta), "RAW #%u", (unsigned)(nth + 1));
                            modelo = etiqueta;
                        }
                        registrar_hist(app, path, marca, modelo, nm, nth, uni);
                        tx_progress(app, marca, modelo);
                        infrared_send_raw_ext(timings, cnt, true, freq, duty);
                        app->sent++;
                        tx_gap(app);
                    }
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

// Profundidad maxima de recursion (protege la pila del hilo con bases enormes)
#define DELFINIA_MAX_DEPTH 8

// Marcas de TV mas conocidas: en "No me se la marca" se prueban PRIMERO estas
// (para que el TV responda rapido) y al final las raras. Match sin importar
// mayusculas/minusculas; solo afecta el ORDEN, no el resultado.
// Primero las globales grandes (Olimpo y muchos TV colombianos usan chasis
// Samsung/LG), luego las regionales LatAm/Colombia, luego el resto.
static const char* const MARCAS_POP[] = {
    // globales mas comunes
    "samsung", "lg",        "sony",     "tcl",      "hisense",  "panasonic",
    "philips", "vizio",     "sharp",    "toshiba",  "roku",
    // regionales LatAm / Colombia
    "kalley",  "challenger","sankey",   "caixun",   "bgh",      "noblex",
    "kennex",  "daewoo",    "aiwa",     "zenith",   "goldstar", "admiral",
    "lloyd",   "coby",      "hyundai",
    // resto de comunes
    "sanyo",   "hitachi",   "jvc",      "rca",      "insignia", "haier",
    "element", "sceptre",   "onn",      "aoc",      "pioneer",  "magnavox",
    "sylvania","emerson",   "skyworth", "konka",    "changhong","westinghouse",
    NULL};

// Devuelve true si 'hay' contiene a 'buscar' sin importar mayus/minus.
static bool contiene_ci(const char* hay, const char* buscar) {
    size_t lb = strlen(buscar);
    if(lb == 0) return false;
    for(const char* p = hay; *p; p++) {
        size_t i = 0;
        while(i < lb && p[i] && tolower((unsigned char)p[i]) == buscar[i]) i++;
        if(i == lb) return true;
    }
    return false;
}

// Recorre una carpeta en dos fases: primero LEE todas las entradas y CIERRA el
// directorio, y recien despues envia los .ir y recursa las subcarpetas. Asi solo
// hay un descriptor de directorio abierto a la vez y la pila no crece con el
// numero de archivos (clave con la base IR de 12.000+ controles).
static void enviar_en_carpeta_d(DelfinIA* app, const char* path, const char* marca, int depth) {
    if(app->stop || depth > DELFINIA_MAX_DEPTH) return;

    File* dir = storage_file_alloc(app->storage);
    if(!storage_dir_open(dir, path)) {
        storage_file_free(dir);
        return;
    }

    // Arena compacta: guarda los nombres de subcarpetas en UN solo buffer
    // ("Samsung\0LG\0Sony\0..."), en vez de cientos de allocs por separado.
    // Con 716 marcas en Televisores esto gasta ~10 KB en vez de ~35 KB y no
    // fragmenta el heap (era la causa del reinicio).
    char* arena = NULL;
    size_t arena_len = 0, arena_cap = 0, nsub = 0;
    FileInfo info;
    char name[96];

    while(!app->stop && storage_dir_read(dir, &info, name, sizeof(name))) {
        if(name[0] == '.') continue;
        if(info.flags & FSF_DIRECTORY) {
            size_t need = strlen(name) + 1;
            if(arena_len + need > arena_cap) {
                size_t nc = arena_cap ? arena_cap * 2 : 256;
                while(nc < arena_len + need) nc *= 2;
                char* t = realloc(arena, nc);
                if(!t) continue; // sin memoria: se salta esta subcarpeta
                arena = t;
                arena_cap = nc;
            }
            memcpy(arena + arena_len, name, need);
            arena_len += need;
            nsub++;
        } else {
            size_t l = strlen(name);
            if(l > 3 && strcmp(name + l - 3, ".ir") == 0) {
                // Enviar el .ir al vuelo (el dir sigue abierto: 2 handles como mucho)
                char modelo[42];
                size_t ml = l - 3;
                if(ml >= sizeof(modelo)) ml = sizeof(modelo) - 1;
                memcpy(modelo, name, ml);
                modelo[ml] = 0;
                tx_progress(app, marca ? marca : "(raiz)", modelo);
                FuriString* child = furi_string_alloc_printf("%s/%s", path, name);
                enviar_desde_archivo(
                    app, furi_string_get_cstr(child), marca ? marca : "(raiz)", modelo, false);
                furi_string_free(child);
            }
        }
    }
    // Cerramos el directorio ANTES de recursar: deja 0 handles abiertos aqui.
    storage_dir_close(dir);
    storage_file_free(dir);

    // Recursar subcarpetas. En el nivel 0 ("No me se la marca") se prueban
    // primero las marcas conocidas (MARCAS_POP) y despues el resto en orden.
    if(nsub > 0) {
        size_t* off = malloc(nsub * sizeof(size_t));
        uint8_t* hecho = calloc(nsub, 1);
        if(off && hecho) {
            size_t o = 0;
            for(size_t i = 0; i < nsub; i++) {
                off[i] = o;
                o += strlen(arena + o) + 1;
            }
            // Pase 1: marcas populares primero (solo en el nivel superior)
            if(depth == 0) {
                for(int k = 0; MARCAS_POP[k] && !app->stop; k++) {
                    for(size_t i = 0; i < nsub && !app->stop; i++) {
                        if(hecho[i]) continue;
                        if(!contiene_ci(arena + off[i], MARCAS_POP[k])) continue;
                        hecho[i] = 1;
                        FuriString* c = furi_string_alloc_printf("%s/%s", path, arena + off[i]);
                        enviar_en_carpeta_d(
                            app, furi_string_get_cstr(c), marca ? marca : (arena + off[i]), depth + 1);
                        furi_string_free(c);
                    }
                }
            }
            // Pase 2: el resto en orden natural
            for(size_t i = 0; i < nsub && !app->stop; i++) {
                if(hecho[i]) continue;
                FuriString* c = furi_string_alloc_printf("%s/%s", path, arena + off[i]);
                enviar_en_carpeta_d(
                    app, furi_string_get_cstr(c), marca ? marca : (arena + off[i]), depth + 1);
                furi_string_free(c);
            }
        } else {
            // Sin memoria para el indice: recursar en orden simple
            const char* p = arena;
            for(size_t i = 0; i < nsub && !app->stop; i++) {
                size_t l = strlen(p);
                FuriString* c = furi_string_alloc_printf("%s/%s", path, p);
                enviar_en_carpeta_d(app, furi_string_get_cstr(c), marca ? marca : p, depth + 1);
                furi_string_free(c);
                p += l + 1;
            }
        }
        if(off) free(off);
        if(hecho) free(hecho);
    }
    if(arena) free(arena);
}

static void enviar_en_carpeta(DelfinIA* app, const char* path, const char* marca) {
    enviar_en_carpeta_d(app, path, marca, 0);
}

// Compara nombres de marca ignorando mayusculas y todo lo que no sea letra o
// numero ("LG" == "lg" == "L.G."), igual que al armar la base universal.
static bool misma_marca(const char* a, const char* b) {
    for(;;) {
        while(*a && !isalnum((unsigned char)*a)) a++;
        while(*b && !isalnum((unsigned char)*b)) b++;
        if(!*a || !*b) return *a == *b;
        if(tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
}

// Base universal de una categoria: <UNI_DIR>/<Categoria>/<Marca>.ir.
// marca != NULL: solo el archivo de esa marca. marca == NULL: todas, primero
// "Universal" (las listas de los firmwares), luego las marcas conocidas y al final el resto.
// Lee <path>/_botones/<Boton>.txt (marcas que TIENEN ese boton, una por linea) y las
// deja en 'arena' separadas por \0. Asi "Todas" abre solo esas marcas, no cientos de
// archivos que no tienen el boton. Devuelve false si no hay indice (base vieja).
static bool leer_indice(DelfinIA* app, const char* path, char** arena, size_t* n) {
    FuriString* f = furi_string_alloc_printf("%s/_botones/%s.txt", path, BOTONES[app->btn].canon);
    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, furi_string_get_cstr(f), FSAM_READ, FSOM_OPEN_EXISTING);
    furi_string_free(f);
    if(ok) {
        uint64_t sz = storage_file_size(file);
        if(sz > 32768) sz = 32768;
        char* buf = malloc((size_t)sz + 1);
        size_t rd = buf ? storage_file_read(file, buf, (uint16_t)sz) : 0;
        if(buf) {
            buf[rd] = 0;
            // "LG\nSony\n" -> "LG\0Sony\0", sin lineas vacias
            size_t w = 0;
            *n = 0;
            for(size_t i = 0; i < rd; i++) {
                char c = buf[i];
                if(c == '\r') continue;
                if(c == '\n') {
                    if(w > 0 && buf[w - 1] != 0) {
                        buf[w++] = 0;
                        (*n)++;
                    }
                } else {
                    buf[w++] = c;
                }
            }
            if(w > 0 && buf[w - 1] != 0) {
                buf[w++] = 0;
                (*n)++;
            }
            *arena = buf;
        } else {
            ok = false;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

// Devuelve cuantos archivos de marca encontro (0 = esa marca no esta en la universal).
static size_t enviar_universal(DelfinIA* app, const char* path, const char* marca) {
    char* arena = NULL; // "LG\0Samsung\0..." (sin ".ir")
    size_t arena_len = 0, arena_cap = 0, n = 0;
    if(marca || !leer_indice(app, path, &arena, &n)) {
        // sin indice (base vieja) o con marca elegida: listar los <Marca>.ir de la carpeta
        File* dir = storage_file_alloc(app->storage);
        if(storage_dir_open(dir, path)) {
            FileInfo info;
            char name[96];
            while(!app->stop && storage_dir_read(dir, &info, name, sizeof(name))) {
                if(name[0] == '.' || (info.flags & FSF_DIRECTORY)) continue;
                size_t l = strlen(name);
                if(l <= 3 || strcmp(name + l - 3, ".ir") != 0) continue;
                name[l - 3] = 0;
                if(marca && !misma_marca(name, marca)) continue;
                size_t need = l - 2;
                if(arena_len + need > arena_cap) {
                    size_t nc = arena_cap ? arena_cap * 2 : 512;
                    while(nc < arena_len + need) nc *= 2;
                    char* t = realloc(arena, nc);
                    if(!t) continue;
                    arena = t;
                    arena_cap = nc;
                }
                memcpy(arena + arena_len, name, need);
                arena_len += need;
                n++;
            }
        }
        storage_dir_close(dir);
        storage_file_free(dir);
    }
    if(n == 0) {
        if(arena) free(arena);
        return 0;
    }

    size_t* off = malloc(n * sizeof(size_t));
    uint8_t* hecho = calloc(n, 1);
    if(off && hecho) {
        size_t o = 0;
        for(size_t i = 0; i < n; i++) {
            off[i] = o;
            o += strlen(arena + o) + 1;
        }
        // pase 0: "Universal"; pase 1: marcas populares; pase 2: el resto
        for(int pase = 0; pase < 3 && !app->stop; pase++) {
            for(int k = 0; (pase != 1 || MARCAS_POP[k]) && !app->stop; k++) {
                for(size_t i = 0; i < n && !app->stop; i++) {
                    if(hecho[i]) continue;
                    const char* m = arena + off[i];
                    if(pase == 0 && !misma_marca(m, "Universal")) continue;
                    if(pase == 1 && !misma_marca(m, MARCAS_POP[k])) continue;
                    hecho[i] = 1;
                    tx_progress(app, m, "revisando...");
                    FuriString* f = furi_string_alloc_printf("%s/%s.ir", path, m);
                    enviar_desde_archivo(app, furi_string_get_cstr(f), m, "Universal", true);
                    furi_string_free(f);
                }
                if(pase != 1) break; // pases 0 y 2 recorren una sola vez
            }
        }
    }
    if(off) free(off);
    if(hecho) free(hecho);
    free(arena);
    return n;
}

static int32_t tx_worker(void* ctx) {
    DelfinIA* app = ctx;
    const Dispositivo* d = &DISPOSITIVOS[app->dev];
    bool filtrar = app->marca_filtro[0] != 0;
    // Tabla de lo ya enviado: asi la base completa no repite lo que ya probo la universal.
    app->vistos = calloc(VISTOS_N, sizeof(uint32_t));
    app->vistos_n = 0;

    app->hay_base = false;
    bool con_universal[3] = {false, false, false};

    // 1) Base universal (si esta en la SD): todos los codigos de la marca, sin repetir.
    for(int i = 0; i < 3 && d->folders[i] && !app->stop; i++) {
        FuriString* base = furi_string_alloc_printf("%s/%s", UNI_DIR, d->folders[i]);
        if(storage_common_exists(app->storage, furi_string_get_cstr(base))) {
            app->hay_base = true;
            size_t n = enviar_universal(
                app, furi_string_get_cstr(base), filtrar ? app->marca_filtro : NULL);
            // con marca elegida que no esta en la universal (p.ej. un mando propio),
            // se busca igual en la base completa
            con_universal[i] = !filtrar || n > 0;
        }
        furi_string_free(base);
    }

    // 2) Base completa (mando por mando), SOLO si esa categoria no esta en la universal:
    //    la universal ya trae todos sus codigos, recorrerla otra vez solo hacia lento.
    for(int i = 0; i < 3 && d->folders[i] && !app->stop; i++) {
        if(con_universal[i]) continue;
        FuriString* base;
        if(filtrar) {
            // solo la carpeta de la marca elegida (si existe en esta categoria)
            base = furi_string_alloc_printf(
                "%s/%s/%s", IR_DIR, d->folders[i], app->marca_filtro);
            if(storage_common_exists(app->storage, furi_string_get_cstr(base))) {
                app->hay_base = true;
                enviar_en_carpeta(app, furi_string_get_cstr(base), app->marca_filtro);
            }
        } else {
            base = furi_string_alloc_printf("%s/%s", IR_DIR, d->folders[i]);
            if(storage_common_exists(app->storage, furi_string_get_cstr(base))) app->hay_base = true;
            enviar_en_carpeta(app, furi_string_get_cstr(base), NULL);
        }
        furi_string_free(base);
    }
    if(app->vistos) {
        free(app->vistos);
        app->vistos = NULL;
    }
    view_dispatcher_send_custom_event(app->view_dispatcher, EVT_TX_DONE);
    return 0;
}

static void detener_worker(DelfinIA* app) {
    app->paused = false;
    app->stop = true;
    if(app->worker) {
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
        app->worker = NULL;
    }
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
    snprintf(l, sizeof(l), "Probados: %lu", (unsigned long)m->sent);
    canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignTop, l);
    canvas_draw_str_aligned(canvas, 64, 54, AlignCenter, AlignTop, "OK = reacciono / pausar");
}

static bool tx_input(InputEvent* event, void* context) {
    DelfinIA* app = context;
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        app->paused = true;
        view_dispatcher_send_custom_event(app->view_dispatcher, EVT_PAUSE);
        return true;
    }
    return false;
}

// ---------- guardar ----------

static bool escribir_senal(DelfinIA* app, const char* nombre_boton, Senal* s) {
    if(!s->ok) return false;
    storage_common_mkdir(app->storage, SAVE_DIR);
    char path[200];
    snprintf(path, sizeof(path), "%s/%s.ir", SAVE_DIR, app->target);
    bool existe = storage_common_exists(app->storage, path);

    FlipperFormat* ff = flipper_format_file_alloc(app->storage);
    bool ok;
    if(existe) {
        ok = flipper_format_file_open_append(ff, path);
    } else {
        ok = flipper_format_file_open_always(ff, path);
        if(ok) flipper_format_write_header_cstr(ff, "IR signals file", 1);
    }
    if(ok) {
        flipper_format_write_comment_cstr(ff, "DelfinIA");
        flipper_format_write_string_cstr(ff, "name", nombre_boton);
        if(s->raw) {
            flipper_format_write_string_cstr(ff, "type", "raw");
            flipper_format_write_uint32(ff, "frequency", &s->freq, 1);
            flipper_format_write_float(ff, "duty_cycle", &s->duty, 1);
            flipper_format_write_uint32(ff, "data", s->data, (uint16_t)s->cnt);
        } else {
            flipper_format_write_string_cstr(ff, "type", "parsed");
            flipper_format_write_string_cstr(ff, "protocol", s->protocol);
            flipper_format_write_hex(ff, "address", s->addr, s->alen);
            flipper_format_write_hex(ff, "command", s->cmd, s->clen);
        }
    }
    flipper_format_free(ff);
    return ok;
}

static void guardar_boton(DelfinIA* app, uint8_t idx) {
    Hist* h = &app->hist[idx];
    Senal s;
    cargar_senal(app, h->path, h->sig, h->nth, &s);
    bool ok = s.ok && escribir_senal(app, BOTONES[app->btn].canon, &s);
    if(s.data) free(s.data);

    detener_worker(app);
    char t[160];
    if(ok) {
        snprintf(t, sizeof(t), "'%s' en el mando\n\"%s\".\nBACK = otro boton", BOTONES[app->btn].canon, app->target);
        popup_msg(app, "Boton guardado!", t, ST_SAVED);
    } else {
        popup_msg(app, "No se pudo", "No pude leer/escribir.\nBACK = volver", ST_SAVED);
    }
}

// Desde la base universal, "mando completo" = todos los botones de esa marca que
// usan el MISMO protocolo y direccion que el codigo que funciono (la misma familia de
// control). Un boton por nombre: el mas comun, que en la base universal va primero.
static bool guardar_familia(DelfinIA* app, Hist* h, char* dst, size_t dst_len) {
    Senal ref;
    cargar_senal(app, h->path, h->sig, h->nth, &ref);
    if(ref.data) free(ref.data);
    if(!ref.ok || ref.raw) return false;

    storage_common_mkdir(app->storage, SAVE_DIR);
    snprintf(dst, dst_len, "%s/%s_%s_%02X%02X.ir", SAVE_DIR, h->marca, ref.protocol, ref.addr[0], ref.addr[1]);
    for(int n = 2; storage_common_exists(app->storage, dst) && n <= 9; n++)
        snprintf(
            dst, dst_len, "%s/%s_%s_%02X%02X_%d.ir", SAVE_DIR, h->marca, ref.protocol, ref.addr[0], ref.addr[1], n);

    FlipperFormat* in = flipper_format_buffered_file_alloc(app->storage);
    FlipperFormat* out = flipper_format_file_alloc(app->storage);
    bool ok = flipper_format_buffered_file_open_existing(in, h->path) &&
              flipper_format_file_open_always(out, dst) &&
              flipper_format_write_header_cstr(out, "IR signals file", 1);
    uint16_t escritos = 0;
    if(ok) {
        FuriString* name = furi_string_alloc();
        FuriString* type = furi_string_alloc();
        FuriString* proto = furi_string_alloc();
        uint32_t ya[MAXSIG];
        uint8_t ya_n = 0;
        while(flipper_format_read_string(in, "name", name)) {
            if(!flipper_format_read_string(in, "type", type)) break;
            if(strcmp(furi_string_get_cstr(type), "parsed") != 0) continue;
            if(!flipper_format_read_string(in, "protocol", proto)) continue;
            if(strcmp(furi_string_get_cstr(proto), ref.protocol) != 0) continue;
            uint8_t a[4] = {0}, c[4] = {0};
            if(!flipper_format_read_hex(in, "address", a, ref.alen)) continue;
            if(!flipper_format_read_hex(in, "command", c, ref.clen)) continue;
            if(memcmp(a, ref.addr, ref.alen) != 0) continue;
            const char* nm = furi_string_get_cstr(name);
            uint32_t hn = huella(2166136261u, nm, strlen(nm));
            bool repetido = false;
            for(uint8_t k = 0; k < ya_n; k++)
                if(ya[k] == hn) repetido = true;
            if(repetido || ya_n >= MAXSIG) continue;
            ya[ya_n++] = hn;
            flipper_format_write_comment_cstr(out, "DelfinIA (base universal)");
            flipper_format_write_string_cstr(out, "name", nm);
            flipper_format_write_string_cstr(out, "type", "parsed");
            flipper_format_write_string_cstr(out, "protocol", ref.protocol);
            flipper_format_write_hex(out, "address", a, ref.alen);
            flipper_format_write_hex(out, "command", c, ref.clen);
            escritos++;
        }
        furi_string_free(name);
        furi_string_free(type);
        furi_string_free(proto);
    }
    flipper_format_buffered_file_close(in);
    flipper_format_free(in);
    flipper_format_free(out);
    return ok && escritos > 0;
}

static void guardar_completo(DelfinIA* app, uint8_t idx) {
    Hist* h = &app->hist[idx];
    if(h->uni) {
        char dst[220];
        bool ok = guardar_familia(app, h, dst, sizeof(dst));
        detener_worker(app);
        if(ok) {
            const char* corto = strrchr(dst, '/');
            char t[160];
            snprintf(t, sizeof(t), "Mando completo:\n%.100s\nBACK = otro boton", corto ? corto + 1 : dst);
            popup_msg(app, "Guardado!", t, ST_SAVED);
        } else {
            popup_msg(app, "No se pudo", "Usa 'Guardar este\nboton'. BACK = volver", ST_SAVED);
        }
        return;
    }
    storage_common_mkdir(app->storage, SAVE_DIR);
    char dst[220];
    snprintf(dst, sizeof(dst), "%s/%s_%s.ir", SAVE_DIR, h->marca, h->modelo);
    FS_Error e = storage_common_copy(app->storage, h->path, dst);
    for(int n = 2; e == FSE_EXIST && n <= 9; n++) {
        snprintf(dst, sizeof(dst), "%s/%s_%s_%d.ir", SAVE_DIR, h->marca, h->modelo, n);
        e = storage_common_copy(app->storage, h->path, dst);
    }
    detener_worker(app);
    char t[160];
    if(e == FSE_OK) {
        snprintf(t, sizeof(t), "Mando completo:\n%s_%s\nBACK = otro boton", h->marca, h->modelo);
        popup_msg(app, "Guardado!", t, ST_SAVED);
    } else {
        popup_msg(app, "No se pudo", "Revisa la SD.\nBACK = volver", ST_SAVED);
    }
}

static void probar_candidato(DelfinIA* app, uint8_t idx) {
    Hist* h = &app->hist[idx];
    Senal s;
    cargar_senal(app, h->path, h->sig, h->nth, &s);
    if(s.ok) {
        for(int k = 0; k < 2 && !app->stop; k++) {
            enviar_senal(&s);
            furi_delay_ms(160);
        }
    }
    if(s.data) free(s.data);
    char t[160];
    snprintf(t, sizeof(t), "%s / %s\nReacciono? BACK y\n'Guardar este boton'", h->marca, h->modelo);
    popup_msg(app, "Enviado", t, ST_PROBED);
}

// ---------- listar guardados ----------

static void listar_remotes(DelfinIA* app) {
    app->remote_n = 0;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, SAVE_DIR)) {
        FileInfo info;
        char name[96];
        while(app->remote_n < MAXREM && storage_dir_read(dir, &info, name, sizeof(name))) {
            if(name[0] == '.') continue;
            if(info.flags & FSF_DIRECTORY) continue;
            size_t l = strlen(name);
            if(l > 3 && strcmp(name + l - 3, ".ir") == 0) {
                size_t ml = l - 3;
                if(ml >= 64) ml = 63;
                memcpy(app->remotes[app->remote_n], name, ml);
                app->remotes[app->remote_n][ml] = 0;
                app->remote_n++;
            }
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

// Lee los nombres de los botones (campos "name") que tiene un mando guardado,
// para poder probarlos sin salir de la app.
static void listar_senales(DelfinIA* app, const char* path) {
    app->btn_n = 0;
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    if(flipper_format_buffered_file_open_existing(ff, path)) {
        FuriString* name = furi_string_alloc();
        while(app->btn_n < MAXSIG && flipper_format_read_string(ff, "name", name)) {
            snprintf(app->btns[app->btn_n], sizeof(app->btns[0]), "%s", furi_string_get_cstr(name));
            app->btn_n++;
        }
        furi_string_free(name);
        flipper_format_buffered_file_close(ff);
    }
    flipper_format_free(ff);
}

// Borra el boton numero 'target' (0..n-1) de un mando guardado, reescribiendo
// el .ir sin ese bloque. Va por POSICION porque los nombres pueden repetirse.
static bool borrar_senal_idx(DelfinIA* app, uint8_t target) {
    char path[200];
    snprintf(path, sizeof(path), "%s/%s.ir", SAVE_DIR, app->remotes[app->sel_remote]);
    File* f = storage_file_alloc(app->storage);
    if(!storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(f);
        return false;
    }
    uint64_t sz = storage_file_size(f);
    if(sz == 0 || sz > 200000) {
        storage_file_close(f);
        storage_file_free(f);
        return false;
    }
    char* buf = malloc((size_t)sz + 1);
    if(!buf) {
        storage_file_close(f);
        storage_file_free(f);
        return false;
    }
    size_t got = 0;
    while(got < sz) { // leer en bloques (count es de 16 bits)
        size_t pedir = sz - got;
        if(pedir > 4096) pedir = 4096;
        size_t r = storage_file_read(f, buf + got, (uint16_t)pedir);
        if(r == 0) break;
        got += r;
    }
    buf[got] = 0;
    storage_file_close(f);

    char* out = malloc(got + 1);
    if(!out) {
        free(buf);
        storage_file_free(f);
        return false;
    }
    size_t oi = 0;
    int block = -1; // -1 = cabecera (antes del primer "name:")
    bool skip = false;
    char* p = buf;
    while(*p) {
        char* nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) + 1 : strlen(p);
        if(strncmp(p, "name:", 5) == 0) {
            block++;
            skip = (block == (int)target);
        }
        if(!skip) {
            memcpy(out + oi, p, len);
            oi += len;
        }
        p += len;
    }
    free(buf);

    bool ok = false;
    if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        size_t wr = 0;
        while(wr < oi) {
            size_t pedir = oi - wr;
            if(pedir > 4096) pedir = 4096;
            size_t w = storage_file_write(f, out + wr, (uint16_t)pedir);
            if(w == 0) break;
            wr += w;
        }
        ok = (wr == oi);
        storage_file_close(f);
    }
    free(out);
    storage_file_free(f);
    return ok;
}

// Transmite un boton guardado (por nombre) desde el mando que se esta usando.
static void enviar_boton_guardado(DelfinIA* app, const char* signame) {
    char path[200];
    snprintf(path, sizeof(path), "%s/%s.ir", SAVE_DIR, app->remotes[app->sel_remote]);
    Senal s;
    cargar_senal(app, path, signame, 0, &s);
    if(s.ok) enviar_senal_veces(&s, 6); // repetir para que el equipo responda
    if(s.data) free(s.data);
}

// ---------- iconos de botones (vista mando) ----------

static bool igual_ci(const char* a, const char* b) {
    size_t i = 0;
    for(; a[i] && b[i]; i++)
        if(tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return a[i] == 0 && b[i] == 0;
}

// Tabla de botones conocidos: nombre guardado -> icono + etiqueta linda.
static const struct {
    const char* k; // nombre con el que se guarda (canon)
    const Icon* i; // icono (NULL = sin icono, solo texto)
    const char* lbl; // etiqueta bonita a mostrar
} BTN_INFO[] = {
    {"power", &I_power, "Power"},         {"on", &I_power, "Encender"},
    {"off", &I_power, "Apagar"},          {"vol_up", &I_vol_up, "Vol +"},
    {"vol_dn", &I_vol_dn, "Vol -"},       {"mute", &I_mute, "Silencio"},
    {"ch_next", &I_ch_up, "Canal +"},     {"ch_prev", &I_ch_dn, "Canal -"},
    {"home", &I_home, "Home"},            {"ok", &I_ok, "OK"},
    {"up", &I_up, "Arriba"},              {"down", &I_down, "Abajo"},
    {"left", &I_left, "Izq"},             {"right", &I_right, "Der"},
    {"back", &I_back, "Atras"},           {"menu", &I_menu, "Menu"},
    {"source", &I_source, "Fuente"},      {"play_pause", &I_play, "Play"},
    {"netflix", &I_netflix, "Netflix"},   {"youtube", &I_youtube, "YouTube"},
    {"prime_video", &I_prime, "Prime"},   {"disney_plus", &I_disney, "Disney+"},
    {"hbo_max", &I_hbo, "HBO Max"},       {"spotify", &I_spotify, "Spotify"},
    {"apple_tv", &I_appletv, "Apple TV"}, {"google_tv", &I_google, "Google"},
    {"assistant", &I_assistant, "Voz"},   {"info", &I_info, "Info"},
    {"guide", &I_guide, "Guia"},          {"setup", &I_settings, "Ajustes"},
};

// Busca icono+etiqueta de un boton. Si no esta, icono NULL y etiqueta = nombre.
static void info_boton(const char* n, const Icon** ic, const char** lbl) {
    for(size_t j = 0; j < sizeof(BTN_INFO) / sizeof(BTN_INFO[0]); j++) {
        if(igual_ci(n, BTN_INFO[j].k)) {
            *ic = BTN_INFO[j].i;
            *lbl = BTN_INFO[j].lbl;
            return;
        }
    }
    *ic = NULL;
    *lbl = n;
}

// ---------- vista "mando" (pastillas + iconos) ----------

// Layout vertical (pantalla 64x128: ancho 64, alto 128).
#define RV_TOP 16 // y donde empieza la primera pastilla
#define RV_STEP 15
#define RV_PH 14 // alto de pastilla
#define RV_VIS 7 // pastillas visibles a la vez

typedef struct {
    DelfinIA* app;
} RemoteModel;

// Filas de la vista del mando: los N botones guardados y luego 2 acciones
// visibles (Agregar un boton / Borrar el mando completo). Un boton suelto se
// borra manteniendo pulsado OK sobre el (gesto), sin ocupar una fila.
typedef enum { ROW_BTN, ROW_ADD, ROW_DELM } RemoteRow;

static uint8_t remote_total(DelfinIA* app) {
    return (uint8_t)(app->btn_n + 2u); // botones + Agregar + Borrar mando
}

static RemoteRow remote_row_kind(DelfinIA* app, uint8_t idx) {
    uint8_t n = app->btn_n;
    if(idx < n) return ROW_BTN;
    if(idx == n) return ROW_ADD;
    return ROW_DELM;
}

static void remote_draw(Canvas* canvas, void* model) {
    RemoteModel* rm = model;
    DelfinIA* app = rm->app;
    if(!app) return;
    int W = canvas_width(canvas); // 64 en vertical
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    // titulo recortado para que entre en lo angosto
    char title[16];
    snprintf(title, sizeof(title), "%s", app->remotes[app->sel_remote]);
    canvas_draw_str(canvas, 2, 11, title);
    canvas_draw_line(canvas, 0, 14, W - 1, 14);

    uint8_t total = remote_total(app); // botones + Agregar/Borrar/Ajustes
    canvas_set_font(canvas, FontSecondary);
    int x0 = 2, w = W - 7, h = RV_PH; // deja hueco a la derecha para scrollbar
    for(uint8_t s = 0; s < RV_VIS; s++) {
        uint8_t idx = (uint8_t)(app->rtop + s);
        if(idx >= total) break;
        int y = RV_TOP + s * RV_STEP;
        bool sel = (idx == app->rsel);
        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, x0, y, w, h, 3);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rframe(canvas, x0, y, w, h, 3);
        }
        int cy = y + h / 2;
        if(idx < app->btn_n) {
            const Icon* ic;
            const char* lbl;
            info_boton(app->btns[idx], &ic, &lbl);
            int tx = x0 + 5;
            if(ic) {
                canvas_draw_icon(canvas, x0 + 2, y + 1, ic);
                tx = x0 + 17;
            }
            canvas_draw_str_aligned(canvas, tx, cy, AlignLeft, AlignCenter, lbl);
        } else {
            if(remote_row_kind(app, idx) == ROW_DELM) {
                // Fila de borrar mando: texto centrado a todo el ancho para
                // que "Borrar mando" entre completo en la pantalla angosta.
                canvas_draw_icon(canvas, x0 + 2, y + 1, &I_trash);
                canvas_draw_str_aligned(
                    canvas, x0 + w / 2 + 6, cy, AlignCenter, AlignCenter, "Borrar mando");
            } else {
                canvas_draw_icon(canvas, x0 + 2, y + 1, &I_add);
                canvas_draw_str_aligned(canvas, x0 + 17, cy, AlignLeft, AlignCenter, "Agregar");
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
    if(total > RV_VIS) elements_scrollbar(canvas, app->rsel, total);
}

static bool remote_input(InputEvent* event, void* context) {
    DelfinIA* app = context;
    uint8_t total = remote_total(app);
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort) {
            view_dispatcher_send_custom_event(app->view_dispatcher, EVT_REMOTE_OK);
            return true;
        }
        if(event->type == InputTypeLong) { // mantener OK = borrar ese boton
            view_dispatcher_send_custom_event(app->view_dispatcher, EVT_REMOTE_DEL);
            return true;
        }
        return true; // consume Repeat de OK (no reenvia muchas veces)
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key == InputKeyUp) {
        if(app->rsel > 0) app->rsel--;
        if(app->rsel < app->rtop) app->rtop = app->rsel;
        with_view_model(app->remote_view, RemoteModel * m, { m->app = app; }, true);
        return true;
    }
    if(event->key == InputKeyDown) {
        if(app->rsel + 1 < total) app->rsel++;
        if(app->rsel >= app->rtop + RV_VIS) app->rtop = (uint8_t)(app->rsel - (RV_VIS - 1));
        with_view_model(app->remote_view, RemoteModel * m, { m->app = app; }, true);
        return true;
    }
    return false; // Back y otras -> navegacion (back_cb)
}

// ---------- texto ----------

static void text_done_cb(void* ctx) {
    DelfinIA* app = ctx;
    if(app->text_mode == TXM_NEW) {
        if(app->text_buf[0] == 0)
            snprintf(app->target, sizeof(app->target), "MiMando");
        else
            snprintf(app->target, sizeof(app->target), "%s", app->text_buf);
        menu_botones(app);
    } else if(app->text_mode == TXM_CUSTOM) {
        if(app->text_buf[0] == 0)
            snprintf(app->save_name, sizeof(app->save_name), "Boton");
        else
            snprintf(app->save_name, sizeof(app->save_name), "%s", app->text_buf);
        app->learn_custom = true;
        iniciar_captura(app);
    } else if(app->text_mode == TXM_SEARCH) {
        // Guarda el texto en minusculas (contiene_ci compara asi) y re-filtra.
        size_t i = 0;
        for(; app->text_buf[i] && i < sizeof(app->marca_busq) - 1; i++)
            app->marca_busq[i] = (char)tolower((unsigned char)app->text_buf[i]);
        app->marca_busq[i] = 0;
        menu_marcas(app);
    } else {
        char oldp[200], newp[200];
        snprintf(oldp, sizeof(oldp), "%s/%s.ir", SAVE_DIR, app->remotes[app->sel_remote]);
        const char* nn = app->text_buf[0] ? app->text_buf : app->remotes[app->sel_remote];
        snprintf(newp, sizeof(newp), "%s/%s.ir", SAVE_DIR, nn);
        storage_common_rename(app->storage, oldp, newp);
        menu_myremotes(app);
    }
}

static void abrir_texto(DelfinIA* app, const char* header, const char* prefill) {
    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, header);
    if(prefill)
        snprintf(app->text_buf, sizeof(app->text_buf), "%s", prefill);
    else
        app->text_buf[0] = 0;
    text_input_set_result_callback(
        app->text_input,
        text_done_cb,
        app,
        app->text_buf,
        sizeof(app->text_buf),
        prefill ? false : true);
    app->state = ST_TEXT;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_TEXT);
}

// ---------- menus ----------

static void menu_home(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "DelfinIA - Mando universal");
    submenu_add_item(app->submenu, "Armar / usar un mando", 0, menu_cb, app);
    submenu_add_item(app->submenu, "Mis mandos (usar / borrar)", 1, menu_cb, app);
    app->state = ST_HOME;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_dispositivos(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Que queres controlar?");
    for(uint32_t i = 0; i < N_DISPOSITIVOS; i++)
        submenu_add_item(app->submenu, DISPOSITIVOS[i].label, i, menu_cb, app);
    app->state = ST_DEVICES;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_target(DelfinIA* app) {
    listar_remotes(app);
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Mando a armar");
    submenu_add_item(app->submenu, "+ Nombre nuevo...", IDX_NEWNAME, menu_cb, app);
    char lbl[96];
    for(uint8_t i = 0; i < app->remote_n; i++) {
        snprintf(lbl, sizeof(lbl), "Seguir: %s", app->remotes[i]);
        submenu_add_item(app->submenu, lbl, i, menu_cb, app);
    }
    submenu_add_item(app->submenu, "Volver", IDX_VOLVER, menu_cb, app);
    app->state = ST_TARGET;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_botones(DelfinIA* app) {
    const Dispositivo* d = &DISPOSITIVOS[app->dev];
    submenu_reset(app->submenu);
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "Mando: %s", app->target);
    submenu_set_header(app->submenu, hdr);
    for(int i = 0; i < MAX_BOT; i++) {
        int8_t b = d->botones[i];
        if(b < 0) break;
        submenu_add_item(app->submenu, BOTONES[b].label, (uint32_t)b, menu_cb, app);
    }
    submenu_add_item(app->submenu, "+ Funcion nueva (escanear)", IDX_NEWFUNC, menu_cb, app);
    app->state = ST_BUTTONS;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void iniciar_envio(DelfinIA* app) {
    // Libera los items del submenu de marcas ANTES de reservar el hilo, para
    // dejar el maximo de heap libre a la pila del worker.
    submenu_reset(app->submenu);
    app->hit_n = 0;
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

// ---------- leer / aprender (recepcion IR) ----------

static void detener_captura(DelfinIA* app) {
    if(app->ir_rx) {
        infrared_worker_rx_stop(app->ir_rx);
        infrared_worker_free(app->ir_rx);
        app->ir_rx = NULL;
    }
}

static void liberar_cap(DelfinIA* app) {
    if(app->cap.data) {
        free(app->cap.data);
        app->cap.data = NULL;
    }
    app->cap.ok = false;
    app->cap_busy = false;
}

// Corre en el hilo del worker IR: copia la senal recibida y avisa al hilo de GUI.
static void ir_rx_cb(void* ctx, InfraredWorkerSignal* sig) {
    DelfinIA* app = ctx;
    if(app->cap_busy) return;
    Senal* c = &app->cap;
    memset(c, 0, sizeof(*c));
    if(infrared_worker_signal_is_decoded(sig)) {
        const InfraredMessage* m = infrared_worker_get_decoded_signal(sig);
        if(!m || !infrared_is_protocol_valid(m->protocol)) return;
        uint8_t alen = infrared_get_protocol_address_length(m->protocol);
        uint8_t clen = infrared_get_protocol_command_length(m->protocol);
        if(alen == 0 || alen > 4) alen = 4;
        if(clen == 0 || clen > 4) clen = 4;
        for(int i = 0; i < 4; i++) {
            c->addr[i] = (uint8_t)((m->address >> (8 * i)) & 0xFF);
            c->cmd[i] = (uint8_t)((m->command >> (8 * i)) & 0xFF);
        }
        c->raw = false;
        c->p = m->protocol;
        c->alen = alen;
        c->clen = clen;
        snprintf(c->protocol, sizeof(c->protocol), "%s", infrared_get_protocol_name(m->protocol));
        c->ok = true;
    } else {
        const uint32_t* timings = NULL;
        size_t cnt = 0;
        infrared_worker_get_raw_signal(sig, &timings, &cnt);
        if(!timings || cnt == 0 || cnt > RAW_MAX) return;
        uint32_t* d = malloc(cnt * sizeof(uint32_t));
        if(!d) return;
        memcpy(d, timings, cnt * sizeof(uint32_t));
        c->raw = true;
        c->freq = 38000;
        c->duty = 0.33f;
        c->data = d;
        c->cnt = (uint32_t)cnt;
        c->ok = true;
    }
    app->cap_busy = true;
    view_dispatcher_send_custom_event(app->view_dispatcher, EVT_RX_GOT);
}

static void iniciar_captura(DelfinIA* app) {
    liberar_cap(app);
    app->state = ST_LEARN;
    char t[128];
    snprintf(
        t,
        sizeof(t),
        "Apunta tu control al\nborde de arriba y\naprieta: %s",
        app->save_name);
    popup_reset(app->popup);
    popup_set_header(app->popup, "Leyendo control...", 64, 2, AlignCenter, AlignTop);
    popup_set_text(app->popup, t, 64, 20, AlignCenter, AlignTop);
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_POPUP);

    app->ir_rx = infrared_worker_alloc();
    infrared_worker_rx_enable_signal_decoding(app->ir_rx, true);
    infrared_worker_rx_enable_blink_on_receiving(app->ir_rx, true);
    infrared_worker_rx_set_received_signal_callback(app->ir_rx, ir_rx_cb, app);
    infrared_worker_rx_start(app->ir_rx);
}

static void menu_learn_got(DelfinIA* app) {
    submenu_reset(app->submenu);
    char hdr[64];
    if(app->cap.raw)
        snprintf(hdr, sizeof(hdr), "Senal leida (RAW)");
    else
        snprintf(hdr, sizeof(hdr), "Leido: %s", app->cap.protocol);
    submenu_set_header(app->submenu, hdr);
    char lbl[96];
    snprintf(lbl, sizeof(lbl), "Guardar '%s'", app->save_name);
    submenu_add_item(app->submenu, lbl, IDX_SAVEBTN, menu_cb, app);
    submenu_add_item(app->submenu, "Leer de nuevo", IDX_RESUME, menu_cb, app);
    submenu_add_item(app->submenu, "Volver", IDX_VOLVER, menu_cb, app);
    app->state = ST_LEARN_GOT;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_boton_accion(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, BOTONES[app->btn].label);
    submenu_add_item(app->submenu, "Buscar marca (automatico)", 0, menu_cb, app);
    submenu_add_item(app->submenu, "Leer de mi control", 1, menu_cb, app);
    submenu_add_item(app->submenu, "Volver", IDX_VOLVER, menu_cb, app);
    app->state = ST_BTNACT;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

// Busca marcas (subcarpetas) del dispositivo que CONTIENEN el texto del
// buscador y las agrega directo al menu, guardando solo unas pocas en RAM fija
// (marca_hits). Sin texto de busqueda NO lista cientos de marcas (eso reservaba
// ~32KB y reiniciaba el Flipper por falta de memoria): ofrece solo "Buscar por
// nombre" y "Todas".
static void menu_marcas(DelfinIA* app) {
    const Dispositivo* d = &DISPOSITIVOS[app->dev];
    bool filtro = app->marca_busq[0] != 0;
    app->hit_n = 0;
    bool truncado = false;

    if(filtro) {
        // r = 0: carpetas de marca de la base completa; r = 1: <Marca>.ir de la universal
        for(int r = 0; r < 2 && !truncado; r++)
        for(int i = 0; i < 3 && d->folders[i] && !truncado; i++) {
            FuriString* base =
                furi_string_alloc_printf("%s/%s", r ? UNI_DIR : IR_DIR, d->folders[i]);
            File* dir = storage_file_alloc(app->storage);
            if(storage_dir_open(dir, furi_string_get_cstr(base))) {
                FileInfo info;
                char name[64];
                while(storage_dir_read(dir, &info, name, sizeof(name))) {
                    if(name[0] == '.') continue;
                    if(r == 0 && !(info.flags & FSF_DIRECTORY)) continue;
                    if(r == 1) {
                        size_t l = strlen(name);
                        if((info.flags & FSF_DIRECTORY) || l <= 3 || strcmp(name + l - 3, ".ir") != 0)
                            continue;
                        name[l - 3] = 0;
                    }
                    if(!contiene_ci(name, app->marca_busq)) continue;
                    bool dup = false;
                    for(uint8_t k = 0; k < app->hit_n; k++)
                        if(misma_marca(app->marca_hits[k], name)) {
                            dup = true;
                            break;
                        }
                    if(dup) continue;
                    if(app->hit_n >= MAXHITS) {
                        truncado = true;
                        break;
                    }
                    snprintf(app->marca_hits[app->hit_n], 64, "%s", name);
                    app->hit_n++;
                }
            }
            storage_dir_close(dir);
            storage_file_free(dir);
            furi_string_free(base);
        }
    }

    submenu_reset(app->submenu);
    if(filtro) {
        char hdr[64];
        snprintf(hdr, sizeof(hdr), "Buscar: \"%s\"", app->marca_busq);
        submenu_set_header(app->submenu, hdr);
    } else {
        submenu_set_header(app->submenu, "Marca v" DELFINIA_VER " (escribi o Todas)");
    }
    submenu_add_item(app->submenu, "Buscar por nombre...", IDX_SEARCH, menu_cb, app);
    if(filtro)
        submenu_add_item(app->submenu, "Ver todas (quitar filtro)", IDX_CLEARSEARCH, menu_cb, app);
    else
        submenu_add_item(app->submenu, "No se la marca / Todas", IDX_ALLBRANDS, menu_cb, app);
    for(uint8_t i = 0; i < app->hit_n; i++)
        submenu_add_item(app->submenu, app->marca_hits[i], (uint32_t)i, menu_cb, app);
    if(filtro && app->hit_n == 0)
        submenu_add_item(app->submenu, "(nada con ese nombre)", IDX_CLEARSEARCH, menu_cb, app);
    if(truncado) submenu_add_item(app->submenu, "(afina mas la busqueda)", IDX_CLEARSEARCH, menu_cb, app);
    app->state = ST_BRANDS;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_paused(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Reacciono? Elegi cual");
    submenu_add_item(app->submenu, "Seguir probando", IDX_RESUME, menu_cb, app);
    char lbl[96];
    for(uint8_t k = 0; k < app->hist_n; k++) {
        uint8_t idx = (uint8_t)((app->hist_head + HIST - 1 - k) % HIST);
        snprintf(lbl, sizeof(lbl), "%s / %s", app->hist[idx].marca, app->hist[idx].modelo);
        submenu_add_item(app->submenu, lbl, idx, menu_cb, app);
    }
    submenu_add_item(app->submenu, "Volver (parar)", IDX_BACK, menu_cb, app);
    app->state = ST_PAUSED;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_cand(DelfinIA* app) {
    Hist* h = &app->hist[app->cand];
    submenu_reset(app->submenu);
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "%s / %s", h->marca, h->modelo);
    submenu_set_header(app->submenu, hdr);
    submenu_add_item(app->submenu, "Probar SOLO este codigo", IDX_PROBAR, menu_cb, app);
    char lbl[64];
    snprintf(lbl, sizeof(lbl), "Guardar este boton (%s)", BOTONES[app->btn].canon);
    submenu_add_item(app->submenu, lbl, IDX_SAVEBTN, menu_cb, app);
    // "Mando COMPLETO" solo al armar; al agregar a un mando no tiene sentido.
    if(!app->adding_to_remote)
        submenu_add_item(app->submenu, "Guardar mando COMPLETO", IDX_SAVEFULL, menu_cb, app);
    submenu_add_item(app->submenu, "Volver", IDX_VOLVER, menu_cb, app);
    app->state = ST_CAND;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_myremotes(DelfinIA* app) {
    listar_remotes(app);
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Mis mandos (abri para usar)");
    for(uint8_t i = 0; i < app->remote_n; i++)
        submenu_add_item(app->submenu, app->remotes[i], i, menu_cb, app);
    if(app->remote_n == 0)
        submenu_add_item(app->submenu, "(vacio todavia)", IDX_VOLVER, menu_cb, app);
    submenu_add_item(app->submenu, "Volver", IDX_VOLVER, menu_cb, app);
    app->state = ST_MYREMOTES;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_remote_act(DelfinIA* app) {
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, app->remotes[app->sel_remote]);
    submenu_add_item(app->submenu, "Usar (probar botones)", IDX_USE, menu_cb, app);
    submenu_add_item(app->submenu, "Renombrar", IDX_RENAME, menu_cb, app);
    submenu_add_item(app->submenu, "Borrar", IDX_DELETE, menu_cb, app);
    submenu_add_item(app->submenu, "Volver", IDX_VOLVER, menu_cb, app);
    app->state = ST_REMOTE_ACT;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

// Vista "mando": pastillas con icono por boton. Al tocar uno lo transmite y se
// queda en la vista (podes apretar Vol+ varias veces o cambiar de boton). El
// ultimo item "Agregar boton" lee uno nuevo de tu control y lo suma al mando.
static void menu_remote_buttons(DelfinIA* app) {
    app->adding_to_remote = false;
    app->rsel = 0;
    app->rtop = 0;
    with_view_model(app->remote_view, RemoteModel * m, { m->app = app; }, true);
    app->state = ST_REMOTE_BTNS;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_REMOTE);
}

// Recarga los botones del mando y vuelve a la vista (tras agregar uno nuevo).
static void volver_al_mando(DelfinIA* app) {
    char path[200];
    snprintf(path, sizeof(path), "%s/%s.ir", SAVE_DIR, app->remotes[app->sel_remote]);
    listar_senales(app, path);
    menu_remote_buttons(app);
}

// Botones comunes que se pueden agregar a un mando guardado (mapean a iconos).
static void menu_confirm_del(DelfinIA* app) {
    submenu_reset(app->submenu);
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "Borrar TODO el mando '%s'?", app->remotes[app->sel_remote]);
    submenu_set_header(app->submenu, hdr);
    submenu_add_item(app->submenu, "SI, borrar el mando", IDX_YES, menu_cb, app);
    submenu_add_item(app->submenu, "No", IDX_VOLVER, menu_cb, app);
    app->state = ST_CONFIRM_DEL;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_confirm_del_btn(DelfinIA* app) {
    submenu_reset(app->submenu);
    char hdr[80];
    const char* nom = app->del_idx < app->btn_n ? app->btns[app->del_idx] : "boton";
    snprintf(hdr, sizeof(hdr), "Borrar boton '%s'?", nom);
    submenu_set_header(app->submenu, hdr);
    submenu_add_item(app->submenu, "SI, borrar boton", IDX_YES, menu_cb, app);
    submenu_add_item(app->submenu, "No", IDX_VOLVER, menu_cb, app);
    app->state = ST_CONFIRM_DELBTN;
    view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_MENU);
}

static void menu_cb(void* context, uint32_t index) {
    DelfinIA* app = context;
    switch(app->state) {
    case ST_HOME:
        if(index == 0)
            menu_dispositivos(app);
        else
            menu_myremotes(app);
        break;
    case ST_DEVICES: {
        if(index >= N_DISPOSITIVOS) return;
        app->dev = (uint8_t)index;
        const Dispositivo* d = &DISPOSITIVOS[index];
        if(d->launch) {
            // DelfinIA es una app corriendo, asi que el loader esta "bloqueado":
            // un arranque normal devolveria AppStarted sin abrir nada (se quedaba
            // colgado). El arranque DETACHED deja la orden en cola y abre Sub-GHz
            // justo cuando DelfinIA se cierra.
            Loader* loader = furi_record_open(RECORD_LOADER);
            loader_start_detached_with_gui_error(loader, d->launch, NULL);
            furi_record_close(RECORD_LOADER);
            view_dispatcher_stop(app->view_dispatcher);
            return;
        }
        // Agregando a un mando: saltar el nombre, ir directo a los botones.
        if(app->adding_to_remote)
            menu_botones(app);
        else
            menu_target(app);
        break;
    }
    case ST_TARGET:
        if(index == IDX_NEWNAME) {
            app->text_mode = TXM_NEW;
            abrir_texto(app, "Nombre del mando", NULL);
        } else if(index == IDX_VOLVER) {
            menu_dispositivos(app);
        } else if(index < app->remote_n) {
            snprintf(app->target, sizeof(app->target), "%s", app->remotes[index]);
            menu_botones(app);
        }
        break;
    case ST_BUTTONS:
        if(index == IDX_NEWFUNC) {
            app->text_mode = TXM_CUSTOM;
            abrir_texto(app, "Nombre de la funcion", NULL);
        } else if(index < P_N) {
            app->btn = (uint8_t)index;
            menu_boton_accion(app);
        }
        break;
    case ST_BTNACT:
        if(index == 0) {
            snprintf(app->save_name, sizeof(app->save_name), "%s", BOTONES[app->btn].canon);
            app->learn_custom = false;
            app->marca_busq[0] = 0; // sin filtro al empezar
            menu_marcas(app);
        } else if(index == 1) {
            snprintf(app->save_name, sizeof(app->save_name), "%s", BOTONES[app->btn].canon);
            app->learn_custom = false;
            iniciar_captura(app);
        } else if(index == IDX_VOLVER) {
            menu_botones(app);
        }
        break;
    case ST_BRANDS:
        if(index == IDX_SEARCH) {
            app->text_mode = TXM_SEARCH;
            abrir_texto(app, "Marca (ej: LG, Samsung)", NULL);
        } else if(index == IDX_CLEARSEARCH) {
            app->marca_busq[0] = 0;
            menu_marcas(app);
        } else if(index == IDX_ALLBRANDS) {
            app->marca_filtro[0] = 0; // todas
            iniciar_envio(app);
        } else if(index < app->hit_n) {
            snprintf(app->marca_filtro, sizeof(app->marca_filtro), "%s", app->marca_hits[index]);
            iniciar_envio(app);
        }
        break;
    case ST_LEARN_GOT:
        if(index == IDX_SAVEBTN) {
            bool ok = escribir_senal(app, app->save_name, &app->cap);
            liberar_cap(app);
            char t[220];
            if(ok) {
                snprintf(
                    t,
                    sizeof(t),
                    "'%s' en el mando\n\"%s\".\nBACK = otro boton",
                    app->save_name,
                    app->target);
                popup_msg(app, "Boton guardado!", t, ST_SAVED);
            } else {
                popup_msg(app, "No se pudo", "Revisa la SD.\nBACK = volver", ST_SAVED);
            }
        } else if(index == IDX_RESUME) {
            iniciar_captura(app);
        } else if(index == IDX_VOLVER) {
            liberar_cap(app);
            if(app->adding_to_remote)
                volver_al_mando(app);
            else
                menu_botones(app);
        }
        break;
    case ST_PAUSED:
        if(index == IDX_RESUME) {
            app->paused = false;
            app->state = ST_TX;
            view_dispatcher_switch_to_view(app->view_dispatcher, VIEW_TX);
        } else if(index == IDX_BACK) {
            detener_worker(app);
            menu_botones(app);
        } else if(index < HIST) {
            app->cand = (uint8_t)index;
            menu_cand(app);
        }
        break;
    case ST_CAND:
        if(index == IDX_PROBAR)
            probar_candidato(app, app->cand);
        else if(index == IDX_SAVEBTN)
            guardar_boton(app, app->cand);
        else if(index == IDX_SAVEFULL)
            guardar_completo(app, app->cand);
        else if(index == IDX_VOLVER)
            menu_paused(app);
        break;
    case ST_MYREMOTES:
        if(index == IDX_VOLVER)
            menu_home(app);
        else if(index < app->remote_n) {
            app->sel_remote = (uint8_t)index;
            menu_remote_act(app);
        }
        break;
    case ST_REMOTE_ACT:
        if(index == IDX_USE) {
            char path[200];
            snprintf(path, sizeof(path), "%s/%s.ir", SAVE_DIR, app->remotes[app->sel_remote]);
            listar_senales(app, path);
            menu_remote_buttons(app);
        } else if(index == IDX_RENAME) {
            app->text_mode = TXM_RENAME;
            abrir_texto(app, "Nuevo nombre", app->remotes[app->sel_remote]);
        } else if(index == IDX_DELETE) {
            menu_confirm_del(app);
        } else if(index == IDX_VOLVER) {
            menu_myremotes(app);
        }
        break;
    case ST_CONFIRM_DELBTN:
        if(index == IDX_YES) {
            borrar_senal_idx(app, app->del_idx);
            volver_al_mando(app); // recarga la lista sin ese boton
        } else {
            menu_remote_buttons(app);
        }
        break;
    case ST_CONFIRM_DEL:
        if(index == IDX_YES) {
            char path[200];
            snprintf(path, sizeof(path), "%s/%s.ir", SAVE_DIR, app->remotes[app->sel_remote]);
            storage_common_remove(app->storage, path);
            menu_myremotes(app);
        } else {
            menu_remote_act(app);
        }
        break;
    default:
        break;
    }
}

static bool custom_event_cb(void* context, uint32_t event) {
    DelfinIA* app = context;
    if(event == EVT_REMOTE_OK) {
        if(app->state != ST_REMOTE_BTNS) return true;
        RemoteRow k = remote_row_kind(app, app->rsel);
        if(k == ROW_BTN) {
            // Transmite el boton elegido (varias tramas) y se queda en la vista.
            enviar_boton_guardado(app, app->btns[app->rsel]);
        } else if(k == ROW_ADD) {
            // "Agregar boton": elegi aparato -> boton -> Buscar marca o Leer.
            app->adding_to_remote = true;
            snprintf(app->target, sizeof(app->target), "%s", app->remotes[app->sel_remote]);
            menu_dispositivos(app);
        } else {
            // "Borrar mando": confirma y borra el mando completo.
            menu_confirm_del(app);
        }
        return true;
    }
    if(event == EVT_REMOTE_DEL) {
        if(app->state != ST_REMOTE_BTNS) return true;
        if(app->rsel < app->btn_n) {
            app->del_idx = app->rsel;
            menu_confirm_del_btn(app);
        }
        return true;
    }
    if(event == EVT_PAUSE) {
        if(app->state == ST_TX) menu_paused(app);
        return true;
    }
    if(event == EVT_RX_GOT) {
        if(app->state != ST_LEARN) return true; // BACK u otro estado: ignorar
        detener_captura(app);
        if(app->cap.ok)
            menu_learn_got(app);
        else {
            liberar_cap(app);
            iniciar_captura(app);
        }
        return true;
    }
    if(event == EVT_TX_DONE) {
        if(!app->worker) return true;
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
        app->worker = NULL;
        if(!app->hay_base) {
            popup_msg(
                app,
                "Sin base",
                "Falta la base IR en\n/ext/infrared. BACK",
                ST_RESULT);
        } else if(app->sent == 0) {
            char t[96];
            snprintf(
                t,
                sizeof(t),
                "No hay codigos de\n'%s' para este\nequipo. BACK",
                BOTONES[app->btn].canon);
            popup_msg(app, "Sin codigos", t, ST_RESULT);
        } else {
            char t[120];
            snprintf(
                t,
                sizeof(t),
                "Probe TODOS: %lu codigos\nde '%s' (sin repetir).\nNo reacciono? BACK",
                (unsigned long)app->sent,
                BOTONES[app->btn].canon);
            popup_msg(app, "Termino", t, ST_RESULT);
        }
        return true;
    }
    return false;
}

static bool back_cb(void* context) {
    DelfinIA* app = context;
    switch(app->state) {
    case ST_HOME:
        view_dispatcher_stop(app->view_dispatcher);
        return true;
    case ST_DEVICES:
        if(app->adding_to_remote)
            volver_al_mando(app); // veniamos de "Agregar" en un mando
        else
            menu_home(app);
        return true;
    case ST_TARGET:
        menu_dispositivos(app);
        return true;
    case ST_TEXT:
        if(app->text_mode == TXM_NEW)
            menu_target(app);
        else if(app->text_mode == TXM_CUSTOM)
            menu_botones(app);
        else if(app->text_mode == TXM_SEARCH)
            menu_marcas(app);
        else
            menu_myremotes(app);
        return true;
    case ST_BUTTONS:
        if(app->adding_to_remote)
            menu_dispositivos(app);
        else
            menu_target(app);
        return true;
    case ST_BTNACT:
        menu_botones(app);
        return true;
    case ST_BRANDS:
        app->hit_n = 0;
        menu_boton_accion(app);
        return true;
    case ST_LEARN:
        detener_captura(app);
        liberar_cap(app);
        if(app->adding_to_remote)
            volver_al_mando(app);
        else
            menu_botones(app);
        return true;
    case ST_LEARN_GOT:
        liberar_cap(app);
        if(app->adding_to_remote)
            volver_al_mando(app);
        else
            menu_botones(app);
        return true;
    case ST_TX:
    case ST_PAUSED:
        detener_worker(app);
        menu_botones(app);
        return true;
    case ST_CAND:
        menu_paused(app);
        return true;
    case ST_PROBED:
        menu_cand(app);
        return true;
    case ST_SAVED:
        if(app->adding_to_remote)
            volver_al_mando(app);
        else
            menu_botones(app);
        return true;
    case ST_RESULT:
        if(DISPOSITIVOS[app->dev].launch)
            menu_dispositivos(app);
        else
            menu_botones(app);
        return true;
    case ST_MYREMOTES:
        menu_home(app);
        return true;
    case ST_REMOTE_ACT:
        menu_myremotes(app);
        return true;
    case ST_REMOTE_BTNS:
        menu_remote_act(app);
        return true;
    case ST_CONFIRM_DELBTN:
        menu_remote_buttons(app);
        return true;
    case ST_CONFIRM_DEL:
        menu_remote_act(app);
        return true;
    default:
        view_dispatcher_stop(app->view_dispatcher);
        return true;
    }
}

int32_t delfinia_app(void* p) {
    UNUSED(p);
    DelfinIA* app = malloc(sizeof(DelfinIA));
    if(!app) return 0; // sin memoria: salir limpio en vez de crashear
    memset(app, 0, sizeof(DelfinIA));
    snprintf(app->target, sizeof(app->target), "MiMando");

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->view_dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->popup = popup_alloc();
    app->text_input = text_input_alloc();
    app->tx_view = view_alloc();
    view_set_context(app->tx_view, app);
    view_allocate_model(app->tx_view, ViewModelTypeLocking, sizeof(TxModel));
    view_set_draw_callback(app->tx_view, tx_draw);
    view_set_input_callback(app->tx_view, tx_input);
    app->remote_view = view_alloc();
    view_set_context(app->remote_view, app);
    view_allocate_model(app->remote_view, ViewModelTypeLocking, sizeof(RemoteModel));
    view_set_draw_callback(app->remote_view, remote_draw);
    view_set_input_callback(app->remote_view, remote_input);
    // Vertical: se sostiene el Flipper parado y el emisor IR (borde de arriba)
    // queda apuntando al aparato, con la pantalla legible (como el mando nativo).
    view_set_orientation(app->remote_view, ViewOrientationVertical);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, back_cb);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_cb);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_MENU, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_POPUP, popup_get_view(app->popup));
    view_dispatcher_add_view(app->view_dispatcher, VIEW_TX, app->tx_view);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_REMOTE, app->remote_view);
    view_dispatcher_add_view(app->view_dispatcher, VIEW_TEXT, text_input_get_view(app->text_input));

    menu_home(app);
    view_dispatcher_run(app->view_dispatcher);

    detener_worker(app);
    detener_captura(app);
    liberar_cap(app);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_MENU);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_POPUP);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_TX);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_REMOTE);
    view_dispatcher_remove_view(app->view_dispatcher, VIEW_TEXT);
    submenu_free(app->submenu);
    popup_free(app->popup);
    view_free(app->tx_view);
    view_free(app->remote_view);
    text_input_free(app->text_input);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
