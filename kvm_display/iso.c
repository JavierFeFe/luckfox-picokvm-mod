#include "iso.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include "casilla.h"
#include "lvgl/lvgl.h"

#define P (LV_PART_MAIN | LV_STATE_DEFAULT)

/* El disco virtual que ve el equipo: el fichero que tiene puesto, o vacío. */
#ifndef LUN
#define LUN "/sys/kernel/config/usb_gadget/kvm/functions/mass_storage.usb0/lun.0/file"
#endif
#ifndef SOCKET
#define SOCKET "/var/run/kvm_imagenes.sock"
#endif

#define MAX_IMAGENES 201     /* kvm_app manda hasta 100 por carpeta, y la montada desde la web */
#define CABECERA_ALTO 54
#define FILA_ALTO 86        /* ver casilla.h: que quepa el dedo */
#define CARPETA_ALTO 86
#define BOTON_ALTO 96
#define REFRESCO_MS 3000    /* la lista abierta sigue lo que se haga en la web */
#define INACTIVA_MS 60000   /* sin tocar la lista, se vuelve a la principal */
#define ESPERA_S 30         /* montar puede rehacer el USB, que tarda unos segundos */

#define GRIS_FILA 0x1f1f1f
#define GRIS_PULSADA 0x3a3a3a
#define GRIS_TEXTO 0xb4b4b4
#define AZUL 0x0080ff
#define AZUL_PULSADO 0x0060c0
#define ROJO 0xd93636

/* ---- Petición a kvm_app, en su propio hilo: LVGL no puede esperar ---- */

enum { LIBRE, PIDIENDO, RESPONDIDA };
static atomic_int estado = LIBRE;
static char peticion[320];
static char *respuesta; /* NULL si no contesta; la libera quien la recoge */

static char *preguntar(const char *texto)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return NULL;
    struct timeval t = {.tv_sec = ESPERA_S};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    strncpy(a.sun_path, SOCKET, sizeof a.sun_path - 1);
    char *todo = NULL;
    size_t usado = 0;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 &&
        send(fd, texto, strlen(texto), MSG_NOSIGNAL) == (ssize_t)strlen(texto)) {
        char trozo[2048];
        ssize_t n;
        while ((n = read(fd, trozo, sizeof trozo)) > 0) {
            char *mas = realloc(todo, usado + n + 1);
            if (!mas)
                break;
            todo = mas;
            memcpy(todo + usado, trozo, n);
            usado += n;
            todo[usado] = '\0';
        }
    }
    close(fd);
    return todo;
}

static void *hilo(void *nada)
{
    (void)nada;
    respuesta = preguntar(peticion);
    atomic_store(&estado, RESPONDIDA);
    return NULL;
}

/* ---- Datos ---- */

typedef struct {
    char carpeta[8]; /* "storage" (memoria interna) o "sd" */
    bool montada;
    long long bytes;
    char nombre[256];
} imagen_t;

static imagen_t imagenes[MAX_IMAGENES];
static int cuantas;
static char sd[8];      /* la microSD: "ok", "none" (no hay) o "fail" (no se puede leer) */
static char carpeta[8]; /* la que se está viendo; vacía, los dos botones para elegirla */
static bool repintar;   /* se ha cambiado de carpeta */
static char *ultima_lista; /* para no rehacer la lista si no ha cambiado */

static char orden[320]; /* montar o expulsar, a la espera de que acabe la petición en curso */
static bool en_orden;   /* la petición en curso es una orden y no la lista */
static bool pedir_ya;
static uint32_t ultima_vez;

/* ---- Objetos ---- */

static lv_obj_t *pantalla, *titulo, *lista;
static lv_obj_t *dialogo, *dialogo_titulo, *dialogo_nombre, *boton_no, *boton_si, *boton_si_texto;
static lv_timer_t *reloj;
static int elegida;
static bool forzar; /* el diálogo pregunta si se expulsa aunque el equipo la tenga bloqueada */

static bool lanzar(const char *texto)
{
    int libre = LIBRE;
    if (!atomic_compare_exchange_strong(&estado, &libre, PIDIENDO))
        return false;
    snprintf(peticion, sizeof peticion, "%s", texto);
    pthread_t h;
    if (pthread_create(&h, NULL, hilo, NULL) != 0) {
        atomic_store(&estado, LIBRE);
        return false;
    }
    pthread_detach(h);
    return true;
}

static lv_obj_t *etiqueta(lv_obj_t *padre, const char *texto, const lv_font_t *fuente, uint32_t color)
{
    lv_obj_t *l = lv_label_create(padre);
    lv_label_set_text(l, texto);
    lv_obj_set_style_text_font(l, fuente, P);
    lv_obj_set_style_text_color(l, lv_color_hex(color), P);
    return l;
}

/* Un bloque liso, sin borde ni desplazamiento. */
static lv_obj_t *bloque(lv_obj_t *padre, int ancho, int alto, uint32_t color, int radio)
{
    lv_obj_t *b = lv_obj_create(padre);
    lv_obj_set_size(b, ancho, alto);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), P);
    lv_obj_set_style_bg_opa(b, 255, P);
    lv_obj_set_style_border_width(b, 0, P);
    lv_obj_set_style_radius(b, radio, P);
    lv_obj_set_style_pad_all(b, 0, P);
    lv_obj_set_style_shadow_width(b, 0, P);
    return b;
}

static lv_obj_t *boton(lv_obj_t *padre, int x, int y, int ancho, int alto, uint32_t color, lv_event_cb_t al_tocar)
{
    lv_obj_t *b = bloque(padre, ancho, alto, color, 10);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style_bg_color(b, lv_color_hex(GRIS_PULSADA), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, al_tocar, LV_EVENT_CLICKED, NULL);
    return b;
}

static void ver(lv_obj_t *o, bool si)
{
    if (si)
        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void tamano(char *texto, size_t tam, long long bytes)
{
    double mb = bytes / 1e6;
    if (mb >= 1000)
        snprintf(texto, tam, "%.1f GB", mb / 1000);
    else if (mb >= 10)
        snprintf(texto, tam, "%.0f MB", mb);
    else if (mb >= 0.1)
        snprintf(texto, tam, "%.1f MB", mb);
    else
        snprintf(texto, tam, "%lld B", bytes);
}

/* Texto de hasta `lineas` líneas; lo que no quepa, con puntos suspensivos. */
static void limitar(lv_obj_t *l, const char *texto, const lv_font_t *fuente, int ancho, int lineas)
{
    lv_point_t t;
    lv_txt_get_size(&t, texto, fuente, 0, 0, ancho, LV_TEXT_FLAG_NONE);
    int tope = lineas * lv_font_get_line_height(fuente);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_size(l, ancho, t.y < tope ? t.y : tope);
    lv_label_set_text(l, texto);
}

/* ---- Diálogo ---- */

/* `si` NULL: sin botones (trabajando). `no` NULL: un solo botón, para cerrar. */
static void abrir_dialogo(const char *titulo, const char *nombre, const char *no, const char *si, uint32_t color)
{
    lv_label_set_text(dialogo_titulo, titulo);
    lv_obj_update_layout(dialogo_titulo);
    int y = lv_obj_get_height(dialogo_titulo) + 16;
    limitar(dialogo_nombre, nombre, &lv_font_montserratMedium_16, 228,
            (240 - BOTON_ALTO - 8 - y) / lv_font_get_line_height(&lv_font_montserratMedium_16));
    lv_obj_align(dialogo_nombre, LV_ALIGN_TOP_MID, 0, y);
    ver(boton_no, no != NULL);
    ver(boton_si, si != NULL);
    if (si) {
        lv_label_set_text(boton_si_texto, si);
        lv_obj_set_style_bg_color(boton_si, lv_color_hex(color), P);
        lv_obj_set_x(boton_si, no ? 123 : 4);
        lv_obj_set_width(boton_si, no ? 113 : 232);
        lv_obj_center(boton_si_texto);
    }
    ver(dialogo, true);
}

static void fila_tocada(lv_event_t *e)
{
    elegida = (int)(intptr_t)lv_event_get_user_data(e);
    forzar = false;
    if (elegida < 0 || elegida >= cuantas)
        return;
    bool otra = false;
    char puesta[256] = "";
    FILE *f = fopen(LUN, "r");
    if (f) {
        otra = fscanf(f, "%255[^\n]", puesta) == 1;
        fclose(f);
    }
    if (imagenes[elegida].montada)
        abrir_dialogo("Eject this image?", imagenes[elegida].nombre, "Cancel", "Eject", ROJO);
    else
        abrir_dialogo(otra ? "Replace the mounted one?" : "Mount this image?",
                      imagenes[elegida].nombre, "Cancel", otra ? "Replace" : "Mount", AZUL);
}

static void dialogo_no(lv_event_t *e)
{
    (void)e;
    ver(dialogo, false);
}

static void dialogo_si(lv_event_t *e)
{
    (void)e;
    if (elegida < 0 || elegida >= cuantas) { /* el botón de cerrar un aviso */
        ver(dialogo, false);
        return;
    }
    imagen_t *i = &imagenes[elegida];
    const char *fin = forzar ? "\tforce\n" : "\n";
    if (i->montada)
        snprintf(orden, sizeof orden, "eject%s", fin);
    else
        snprintf(orden, sizeof orden, "mount\t%s\t%s%s", i->carpeta, i->nombre, fin);
    abrir_dialogo(i->montada ? "Ejecting..." : "Mounting...", i->nombre, NULL, NULL, 0);
}

static void avisar_fallo(const char *codigo)
{
    /* Linux bloquea el CD en cuanto lo ve: se ofrece soltarlo cortando el USB. */
    if (codigo && strcmp(codigo, "in_use") == 0 && !forzar) {
        forzar = true;
        abrir_dialogo("Locked by the computer",
                      "Force it? USB and network will drop for a few seconds.",
                      "Cancel", "Force", ROJO);
        return;
    }
    const char *texto = "Something went wrong. Try again.";
    if (!codigo)
        texto = "The KVM is not answering. Try again.";
    else if (strcmp(codigo, "in_use") == 0)
        texto = "The computer won't release the mounted image.";
    else if (strcmp(codigo, "gone") == 0)
        texto = "That image is no longer there.";
    elegida = -1;
    abrir_dialogo("Not done", texto, NULL, "OK", GRIS_PULSADA);
}

/* ---- Lista ---- */

static void aviso_de_lista(const char *texto)
{
    lv_obj_t *l = etiqueta(lista, texto, &lv_font_montserratMedium_16, GRIS_TEXTO);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, 226);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, P);
    lv_obj_set_style_pad_ver(l, 45, P);
}

static lv_obj_t *crear_boton_de_lista(int alto, bool activo, lv_event_cb_t al_tocar, void *dato)
{
    lv_obj_t *f = bloque(lista, 228, alto, activo ? AZUL : GRIS_FILA, 10);
    lv_obj_set_style_bg_color(f, lv_color_hex(activo ? AZUL_PULSADO : GRIS_PULSADA), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(f, 10, P);
    lv_obj_set_style_pad_row(f, 4, P);
    lv_obj_set_flex_flow(f, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(f, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_add_event_cb(f, al_tocar, LV_EVENT_CLICKED, dato);
    return f;
}

static void crear_fila(int n)
{
    imagen_t *i = &imagenes[n];
    lv_obj_t *f = crear_boton_de_lista(FILA_ALTO, i->montada, fila_tocada, (void *)(intptr_t)n);
    lv_obj_t *nombre = etiqueta(f, "", &lv_font_montserratMedium_18, 0xffffff);
    limitar(nombre, i->nombre, &lv_font_montserratMedium_18, 208, 2);
    char t[64], b[24];
    tamano(b, sizeof b, i->bytes);
    snprintf(t, sizeof t, "%s%s", i->montada ? "Mounted - " : "", b);
    etiqueta(f, t, &lv_font_montserratMedium_14, i->montada ? 0xffffff : GRIS_TEXTO);
}

/* La lista se rehace en cada_poco: aquí se borraría el botón que se está tocando. */
static void carpeta_tocada(lv_event_t *e)
{
    snprintf(carpeta, sizeof carpeta, "%s", (const char *)lv_event_get_user_data(e));
    repintar = true;
}

/* Botón de una carpeta: azul y con el nombre de la imagen si la montada es suya. */
static void crear_carpeta(const char *cual, const char *nombre)
{
    int suyas = 0;
    const char *montada = NULL;
    for (int n = 0; n < cuantas; n++) {
        if (strcmp(imagenes[n].carpeta, cual) != 0)
            continue;
        suyas++;
        if (imagenes[n].montada)
            montada = imagenes[n].nombre;
    }
    char t[300];
    if (montada)
        snprintf(t, sizeof t, "%s", montada);
    else if (strcmp(cual, "sd") == 0 && strcmp(sd, "ok") != 0)
        snprintf(t, sizeof t, "%s", strcmp(sd, "fail") == 0 ? "Can't be read" : "No card");
    else if (suyas)
        snprintf(t, sizeof t, "%d %s", suyas, suyas == 1 ? "image" : "images");
    else
        snprintf(t, sizeof t, "No images");
    lv_obj_t *f = crear_boton_de_lista(CARPETA_ALTO, montada != NULL, carpeta_tocada, (void *)cual);
    etiqueta(f, nombre, &lv_font_montserratMedium_18, 0xffffff);
    lv_obj_t *l = etiqueta(f, "", &lv_font_montserratMedium_16, montada ? 0xffffff : GRIS_TEXTO);
    limitar(l, t, &lv_font_montserratMedium_16, 208, 1);
}

static void pintar_lista(void)
{
    lv_obj_clean(lista);
    if (!*carpeta) {
        lv_label_set_text(titulo, "ISO images");
        crear_carpeta("storage", "Internal memory");
        crear_carpeta("sd", "microSD card");
        return;
    }
    bool es_sd = strcmp(carpeta, "sd") == 0;
    lv_label_set_text(titulo, es_sd ? "microSD" : "Internal");
    int suyas = 0;
    for (int n = 0; n < cuantas; n++) {
        if (strcmp(imagenes[n].carpeta, carpeta) == 0) {
            crear_fila(n);
            suyas++;
        }
    }
    if (suyas)
        return;
    aviso_de_lista(!es_sd                      ? "No images. Upload them from the web page."
                   : strcmp(sd, "none") == 0   ? "No microSD card"
                   : strcmp(sd, "fail") == 0   ? "The microSD card can't be read"
                                               : "No images on the microSD card");
}

static void leer_lista(const char *texto)
{
    char *copia = strdup(texto), *resto = copia, *linea;
    if (!copia)
        return;
    cuantas = 0;
    while ((linea = strsep(&resto, "\n"))) {
        char *campo = strsep(&linea, "\t");
        if (!linea)
            continue;
        if (strcmp(campo, "sd") == 0) {
            snprintf(sd, sizeof sd, "%s", linea);
        } else if (strcmp(campo, "image") == 0 && cuantas < MAX_IMAGENES) {
            imagen_t *i = &imagenes[cuantas];
            char *donde = strsep(&linea, "\t"), *montada = strsep(&linea, "\t"), *bytes = strsep(&linea, "\t");
            if (!bytes || !linea)
                continue;
            snprintf(i->carpeta, sizeof i->carpeta, "%s", donde);
            i->montada = *montada == '1';
            i->bytes = atoll(bytes);
            snprintf(i->nombre, sizeof i->nombre, "%s", linea);
            cuantas++;
        }
    }
    free(copia);

    lv_coord_t y = lv_obj_get_scroll_y(lista);
    pintar_lista();
    lv_obj_update_layout(lista);
    lv_obj_scroll_to_y(lista, y, LV_ANIM_OFF);
}

static void recoger(void)
{
    char *r = respuesta;
    respuesta = NULL;
    atomic_store(&estado, LIBRE);
    ultima_vez = lv_tick_get();
    char codigo[24] = "";
    bool fallo = !r || sscanf(r, "error\t%23s", codigo) == 1 || !strstr(r, "ok\n");
    if (en_orden) {
        if (fallo)
            avisar_fallo(*codigo ? codigo : NULL);
        else
            ver(dialogo, false);
        pedir_ya = true;
    } else if (fallo) {
        free(ultima_lista);
        ultima_lista = NULL;
        cuantas = 0;
        lv_obj_clean(lista);
        aviso_de_lista("The KVM is not answering");
    } else if (!lv_obj_has_flag(dialogo, LV_OBJ_FLAG_HIDDEN)) {
        /* `elegida` es un puesto de la lista que se está viendo: no se cambia. */
    } else if (!ultima_lista || strcmp(ultima_lista, r) != 0) {
        leer_lista(r);
        free(ultima_lista);
        ultima_lista = r;
        r = NULL;
    }
    free(r);
}

/* ---- Pantalla ---- */

static void volver(void)
{
    lv_timer_pause(reloj);
    ver(dialogo, false);
    lv_scr_load_anim(guider_ui.Main, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 100, 0, false);
}

/* De la lista, a elegir carpeta; de ahí, a la principal. */
static void retroceder(void)
{
    if (!*carpeta) {
        volver();
        return;
    }
    carpeta[0] = '\0';
    repintar = true;
}

static bool trabajando(void)
{
    return *orden || (en_orden && atomic_load(&estado) != LIBRE);
}

static void cada_poco(lv_timer_t *t)
{
    (void)t;
    if (repintar) {
        repintar = false;
        if (ultima_lista) /* sin ella se sigue viendo «Loading...» o el fallo */
            pintar_lista();
        lv_obj_scroll_to_y(lista, 0, LV_ANIM_OFF);
    }
    if (atomic_load(&estado) == RESPONDIDA)
        recoger();
    if (*orden) {
        if (lanzar(orden)) {
            en_orden = true;
            orden[0] = '\0';
        }
        return;
    }
    if (trabajando())
        return;
    if (lv_disp_get_inactive_time(NULL) > INACTIVA_MS) {
        volver();
        return;
    }
    if (pedir_ya || lv_tick_elaps(ultima_vez) > REFRESCO_MS) {
        if (lanzar("list\n")) {
            en_orden = false;
            pedir_ya = false;
        }
    }
}

static void al_deslizar(lv_event_t *e)
{
    (void)e;
    if (lv_indev_get_gesture_dir(lv_indev_get_act()) != LV_DIR_RIGHT || !lv_obj_has_flag(dialogo, LV_OBJ_FLAG_HIDDEN))
        return;
    lv_indev_wait_release(lv_indev_get_act());
    retroceder();
}

static void atras(lv_event_t *e)
{
    (void)e;
    retroceder();
}

static void vaciar_lista(void)
{
    free(ultima_lista);
    ultima_lista = NULL;
    cuantas = 0;
    carpeta[0] = '\0';
    repintar = false;
    lv_label_set_text(titulo, "ISO images");
    lv_obj_clean(lista);
    lv_obj_scroll_to_y(lista, 0, LV_ANIM_OFF);
    aviso_de_lista("Loading...");
    pedir_ya = true;
}

static void crear_pantalla(void)
{
    pantalla = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(pantalla, lv_color_black(), P);
    lv_obj_clear_flag(pantalla, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(pantalla, al_deslizar, LV_EVENT_GESTURE, NULL);

    /* Toda la barra de arriba vuelve. */
    lv_obj_t *b = boton(pantalla, 0, 0, 240, CABECERA_ALTO, 0x000000, atras);
    lv_obj_align(etiqueta(b, LV_SYMBOL_LEFT, &lv_font_montserratMedium_32, 0xffffff), LV_ALIGN_LEFT_MID, 12, 0);
    titulo = etiqueta(b, "", &lv_font_montserratMedium_18, 0xffffff);
    lv_obj_center(titulo);

    lista = bloque(pantalla, 240, 240 - CABECERA_ALTO, 0x000000, 0);
    lv_obj_set_pos(lista, 0, CABECERA_ALTO);
    lv_obj_add_flag(lista, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(lista, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(lista, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_flex_flow(lista, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_left(lista, 4, P);
    lv_obj_set_style_pad_ver(lista, 4, P);
    lv_obj_set_style_pad_row(lista, 6, P);
    lv_obj_set_style_width(lista, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(lista, 1, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(lista, lv_color_hex(0x909090), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(lista, 255, LV_PART_SCROLLBAR);

    dialogo = bloque(pantalla, 240, 240, 0x000000, 0);
    dialogo_titulo = etiqueta(dialogo, "", &lv_font_montserratMedium_18, 0xffffff);
    lv_label_set_long_mode(dialogo_titulo, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(dialogo_titulo, 232);
    lv_obj_align(dialogo_titulo, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_set_style_text_align(dialogo_titulo, LV_TEXT_ALIGN_CENTER, P);
    dialogo_nombre = etiqueta(dialogo, "", &lv_font_montserratMedium_16, GRIS_TEXTO);
    lv_obj_set_style_text_align(dialogo_nombre, LV_TEXT_ALIGN_CENTER, P);
    boton_no = boton(dialogo, 4, 240 - BOTON_ALTO - 4, 113, BOTON_ALTO, GRIS_PULSADA, dialogo_no);
    lv_obj_center(etiqueta(boton_no, "Cancel", &lv_font_montserratMedium_18, 0xffffff));
    boton_si = boton(dialogo, 123, 240 - BOTON_ALTO - 4, 113, BOTON_ALTO, AZUL, dialogo_si);
    boton_si_texto = etiqueta(boton_si, "", &lv_font_montserratMedium_18, 0xffffff);
    ver(dialogo, false);

    reloj = lv_timer_create(cada_poco, 100, NULL);
}

static void casilla_tocada(lv_event_t *e)
{
    (void)e;
    if (!pantalla)
        crear_pantalla();
    vaciar_lista();
    lv_timer_resume(reloj);
    lv_scr_load_anim(pantalla, LV_SCR_LOAD_ANIM_MOVE_LEFT, 100, 0, false);
}

/* ---- Casilla de la pantalla principal ---- */

void iso_crear_casilla(lv_ui *ui)
{
    lv_obj_t *c = ui->Main_ISO_Cont = casilla_crear(ui->Main, CASILLA_X2, CASILLA_TOQUE_Y);
    /* Un disco: un aro ancho. El firmware no trae este icono. */
    lv_obj_t *d = bloque(c, 46, 46, 0x000000, LV_RADIUS_CIRCLE);
    lv_obj_set_pos(d, (CASILLA_ANCHO - 46) / 2, 11);
    lv_obj_set_style_bg_opa(d, 0, P);
    lv_obj_set_style_border_width(d, 16, P);
    lv_obj_set_style_border_color(d, lv_color_white(), P);
    lv_obj_clear_flag(d, LV_OBJ_FLAG_CLICKABLE);
    ui->Main_ISO_Estado = casilla_textos(c, "ISO");
    lv_obj_add_event_cb(c, casilla_tocada, LV_EVENT_SHORT_CLICKED, NULL);
    iso_pintar(ui);
}

void iso_pintar(lv_ui *ui)
{
    static char puesto[256] = "?"; /* el texto de la etiqueta lleva los puntos suspensivos */
    if (!ui->Main_ISO_Cont)
        return;
    char ruta[512] = "";
    FILE *f = fopen(LUN, "r");
    if (f) {
        if (fscanf(f, "%511[^\n]", ruta) != 1)
            ruta[0] = '\0';
        fclose(f);
    }
    const char *nombre = strrchr(ruta, '/');
    nombre = !*ruta                              ? "None"
             : strncmp(ruta, "/dev/", 5) == 0    ? "Web" /* montada desde el navegador o por URL */
             : nombre                            ? nombre + 1
                                                 : ruta;
    if (strcmp(puesto, nombre) == 0)
        return;
    snprintf(puesto, sizeof puesto, "%s", nombre);
    lv_label_set_text(ui->Main_ISO_Estado, puesto);
    lv_obj_set_style_bg_color(ui->Main_ISO_Cont, lv_color_hex(*ruta ? CASILLA_ACTIVA : CASILLA_APAGADA), P);
}
