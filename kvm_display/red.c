#include "red.h"

#include <net/if.h>
#include <net/if_arp.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "lvgl/lvgl.h"

LV_FONT_DECLARE(lv_font_Alatsi_Regular_42)

/* Franja de arriba de la pantalla principal (las casillas empiezan en y=133). */
#define FRANJA_ALTO 128
#define ANCHO_UTIL 236
/* Donde empieza lo del equipo conectado, cuando se enseña. */
#define EQUIPO_Y 64

/* Corte a mano: existe mientras la red compartida está cortada. Lo aplica
 * /userdata/usbnet.sh (iptables -I FORWARD -i usb0 -j DROP). */
#define FLAG "/userdata/lan-virtual.off"
#define PUENTE_IP "/tmp/puente.ip"

/* Modo de la red: NAT si existe esa marca (modo elegido a mano) o AUTO (el router no le da
 * IP al equipo); si no, puente. CAMBIO: mientras usbnet.sh cambia de modo. */
#define NAT "/userdata/lan-nat.on"
#define AUTO "/tmp/usbnet.auto"
#define CAMBIO "/tmp/usbnet.cambio"
#define RED_NAT "172.30.30." /* las IP que da usbnet.sh en modo NAT */
/* Lo que dice el equipo al pedir la IP: lo escribe `puente` o, sin el modo
 * puente, usbnet.sh. */
#define EQUIPO_NOMBRE "/tmp/equipo.nombre"

/* Verde: funciona, en modo puente. Violeta: funciona, en modo NAT. Rojo:
 * activada pero sin enlace USB con el equipo o sin cable en el KVM. Sin fondo (el
 * de las casillas inactivas de HDMI y USB): desactivada a mano. */
#define COLOR_PUENTE 0x18a84a
#define COLOR_NAT 0x9b3df0
#define COLOR_NO_FUNCIONA 0xd93636
#define COLOR_DESACTIVADA 0x101010

bool red_ip_eth0(unsigned char ip[4])
{
#ifdef RED_PRUEBA_SIN_IP
    // Solo para ver en pantalla el aviso de «sin IP» sin quitársela al KVM.
    (void)ip;
    return false;
#endif
    struct ifreq r;
    memset(&r, 0, sizeof r);
    strncpy(r.ifr_name, "eth0", IFNAMSIZ - 1);
    r.ifr_addr.sa_family = AF_INET;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return false;
    int ok = ioctl(fd, SIOCGIFADDR, &r) == 0;
    close(fd);
    if (!ok)
        return false;
    memcpy(ip, &((struct sockaddr_in *)&r.ifr_addr)->sin_addr, 4);
    return true;
}

/* ¿Interfaz levantada y con enlace? Se pregunta al kernel y no a
 * /sys/class/net: la entrada de usb0 cuelga del dispositivo USB y se queda
 * apuntando a una ruta que ya no existe tras una reconexión. */
static bool con_enlace(const char *nombre)
{
    struct ifreq r;
    memset(&r, 0, sizeof r);
    strncpy(r.ifr_name, nombre, IFNAMSIZ - 1);
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return false;
    int ok = ioctl(fd, SIOCGIFFLAGS, &r) == 0;
    close(fd);
    return ok && (r.ifr_flags & (IFF_UP | IFF_RUNNING)) == (IFF_UP | IFF_RUNNING);
}

/* La IP que usa el equipo, de la tabla de vecinos de usb0. No de las
 * concesiones de udhcpd: su fichero solo se escribe cada dos horas. Al caer el
 * enlace USB el kernel borra los vecinos, así que no queda la de otro equipo.
 * En modo puente manda la que da el router (PUENTE_IP, del programa `puente`):
 * en la tabla puede quedar además la 172.30.30.x de antes. */
bool red_ip_equipo(char *ip, size_t tam)
{
    FILE *f = fopen(PUENTE_IP, "r");
    if (f) {
        char formato[8];
        snprintf(formato, sizeof formato, "%%%zus", tam - 1);
        bool leida = fscanf(f, formato, ip) == 1;
        fclose(f);
        if (leida)
            return true;
    }
    f = fopen("/proc/net/arp", "r");
    if (!f)
        return false;
    char linea[160], dir[16], dev[16];
    unsigned int estado;
    bool hay = false;
    while (!hay && fgets(linea, sizeof linea, f)) {
        if (sscanf(linea, "%15s %*s %x %*s %*s %15s", dir, &estado, dev) == 3 &&
            (estado & ATF_COM) && strcmp(dev, "usb0") == 0) {
            snprintf(ip, tam, "%s", dir);
            hay = true;
        }
    }
    fclose(f);
    return hay;
}

/* Cómo se llama el equipo, o «Computer» si no lo ha dicho (la BIOS no lo dice). */
static void nombre_equipo(char *nombre, size_t tam)
{
    snprintf(nombre, tam, "Computer");
    FILE *f = fopen(EQUIPO_NOMBRE, "r");
    if (!f)
        return;
    char leido[64];
    if (fscanf(f, "%63s", leido) == 1)
        snprintf(nombre, tam, "%s", leido);
    fclose(f);
}

static bool activada_a_mano(void)
{
    return access(FLAG, F_OK) != 0;
}

bool red_compartida_activa(void)
{
    return activada_a_mano() && (con_enlace("usb0") || access(CAMBIO, F_OK) == 0) && con_enlace("eth0");
}

static bool modo_nat(void)
{
    return access(NAT, F_OK) == 0 || access(AUTO, F_OK) == 0;
}

static uint32_t color_modo(void)
{
    return modo_nat() ? COLOR_NAT : COLOR_PUENTE;
}

static void crear(const char *fichero)
{
    FILE *f = fopen(fichero, "w");
    if (f)
        fclose(f);
}

static void cambiar_a_mano(void)
{
    if (activada_a_mano())
        crear(FLAG);
    else
        unlink(FLAG);
}

/* usbnet.sh lo aplica en su siguiente vuelta (2 s). Elegir puente estando en
 * NAT automático es volver a probarlo. */
static void cambiar_modo(void)
{
    if (modo_nat()) {
        unlink(NAT);
        unlink(AUTO);
    } else {
        crear(NAT);
    }
}

void red_pintar(lv_ui *ui)
{
    if (!ui->Main_RED_Cont)
        return;
    uint32_t color = !activada_a_mano()     ? COLOR_DESACTIVADA
                     : red_compartida_activa() ? color_modo()
                                               : COLOR_NO_FUNCIONA;
    lv_obj_set_style_bg_color(ui->Main_RED_Cont, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
}

/* Un toque en la casilla activa o desactiva la red compartida; una pulsación
 * larga cambia entre puente y NAT (desactivada, no hace nada: no se vería). Si se
 * desliza para cambiar de página, el gesto de la pantalla (events_init.c) espera a
 * que se suelte el dedo y LVGL no manda LV_EVENT_SHORT_CLICKED, que tampoco llega
 * tras una pulsación larga. */
static void casilla_red_evento(lv_event_t *e)
{
    lv_event_code_t que = lv_event_get_code(e);
    if (que == LV_EVENT_SHORT_CLICKED)
        cambiar_a_mano();
    else if (que == LV_EVENT_LONG_PRESSED && activada_a_mano())
        cambiar_modo();
    else
        return;
    red_pintar(lv_event_get_user_data(e));
    red_ajustar_ip(lv_event_get_user_data(e));
}

/* Mismo estilo que las casillas HDMI y USB de setup_scr_Main.c. */
void red_crear_casilla(lv_ui *ui, int x, int y, int ancho, int alto)
{
    ui->Main_RED_Cont = lv_obj_create(ui->Main);
    lv_obj_set_pos(ui->Main_RED_Cont, x, y);
    lv_obj_set_size(ui->Main_RED_Cont, ancho, alto);
    lv_obj_set_scrollbar_mode(ui->Main_RED_Cont, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(ui->Main_RED_Cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui->Main_RED_Cont, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(ui->Main_RED_Cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(ui->Main_RED_Cont, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->Main_RED_Cont, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui->Main_RED_Cont, lv_color_hex(0x101010), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_grad_dir(ui->Main_RED_Cont, LV_GRAD_DIR_NONE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(ui->Main_RED_Cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(ui->Main_RED_Cont, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->Main_RED_Img = lv_img_create(ui->Main_RED_Cont);
    lv_img_set_src(ui->Main_RED_Img, &_net_alpha_64x64);
    lv_obj_set_pos(ui->Main_RED_Img, (ancho - 64) / 2, 0);
    lv_obj_set_size(ui->Main_RED_Img, 64, 64);
    /* El icono del firmware es gris y no se ve sobre el verde ni el violeta. */
    lv_obj_set_style_img_recolor(ui->Main_RED_Img, lv_color_white(), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_img_recolor_opa(ui->Main_RED_Img, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_img_opa(ui->Main_RED_Img, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(ui->Main_RED_Img, LV_OBJ_FLAG_CLICKABLE);

    ui->Main_RED_Headline = lv_label_create(ui->Main_RED_Cont);
    lv_label_set_text(ui->Main_RED_Headline, "NET");
    lv_label_set_long_mode(ui->Main_RED_Headline, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(ui->Main_RED_Headline, 0, 64);
    lv_obj_set_size(ui->Main_RED_Headline, ancho, 18);
    lv_obj_set_style_text_color(ui->Main_RED_Headline, lv_color_hex(0xffffff), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui->Main_RED_Headline, &lv_font_montserratMedium_18, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_align(ui->Main_RED_Headline, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->Main_RED_Headline, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(ui->Main_RED_Headline, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_add_event_cb(ui->Main_RED_Cont, casilla_red_evento, LV_EVENT_ALL, ui);
    red_pintar(ui);
}

static lv_obj_t *linea_equipo(lv_ui *ui, const char *texto, int y, const lv_font_t *fuente, uint32_t color)
{
    lv_obj_t *l = lv_label_create(ui->Main);
    lv_label_set_text(l, texto);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(l, 0, y);
    lv_obj_set_size(l, 240, lv_font_get_line_height(fuente));
    lv_obj_set_style_text_font(l, fuente, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(l, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
    return l;
}

/* Arriba, la IP de eth0 (la escribe update.c en Main_Date_Label), con la
 * fuente más grande en la que quepa: Abel 48, Alatsi 42, Montserrat 32 o 18. El
 * logo y la línea grande de la hora se ocultan. */
void red_preparar_cabecera(lv_ui *ui)
{
    if (ui->Main_Logo_Img)
        lv_obj_add_flag(ui->Main_Logo_Img, LV_OBJ_FLAG_HIDDEN);
    if (ui->Main_Clock_Label)
        lv_obj_add_flag(ui->Main_Clock_Label, LV_OBJ_FLAG_HIDDEN);
    if (ui->Main_Date_Label) {
        lv_label_set_long_mode(ui->Main_Date_Label, LV_LABEL_LONG_CLIP);
        // Hasta que update.c escriba la IP (la plantilla trae una fecha).
        lv_label_set_text(ui->Main_Date_Label, RED_SIN_IP);
    }
    ui->Main_Equipo_Titulo = linea_equipo(ui, "Computer", EQUIPO_Y, &lv_font_montserratMedium_18, 0xffffff);
    lv_obj_set_pos(ui->Main_Equipo_Titulo, 2, EQUIPO_Y);
    lv_obj_set_width(ui->Main_Equipo_Titulo, ANCHO_UTIL);
    lv_label_set_long_mode(ui->Main_Equipo_Titulo, LV_LABEL_LONG_DOT);
    ui->Main_Equipo_IP = linea_equipo(ui, "", EQUIPO_Y + 24, &lv_font_montserratMedium_32, COLOR_PUENTE);
    red_ajustar_ip(ui);
}

/* Enseña el nombre y la IP del equipo (o que aún no la tiene) mientras se comparte la red; devuelve el alto que le
 * queda a la del KVM. */
static int pintar_equipo(lv_ui *ui)
{
    static char puesto[64]; /* el texto de la etiqueta no vale: lleva los puntos suspensivos */
    char ip[16], nombre[64];
    if (red_compartida_activa()) {
        /* Al cambiar de modo, la IP anterior se sigue viendo unos segundos: solo vale
         * la que es del modo de ahora. */
        if (!red_ip_equipo(ip, sizeof ip) || (strncmp(ip, RED_NAT, strlen(RED_NAT)) == 0) != modo_nat())
            snprintf(ip, sizeof ip, RED_SIN_IP);
        static uint32_t color = COLOR_PUENTE;
        if (color != color_modo()) {
            color = color_modo();
            lv_obj_set_style_text_color(ui->Main_Equipo_IP, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
        }
        if (strcmp(lv_label_get_text(ui->Main_Equipo_IP), ip) != 0)
            lv_label_set_text(ui->Main_Equipo_IP, ip);
        nombre_equipo(nombre, sizeof nombre);
        if (strcmp(puesto, nombre) != 0) {
            strcpy(puesto, nombre);
            lv_label_set_text(ui->Main_Equipo_Titulo, nombre);
        }
        lv_obj_clear_flag(ui->Main_Equipo_Titulo, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(ui->Main_Equipo_IP, LV_OBJ_FLAG_HIDDEN);
        return EQUIPO_Y;
    }
    lv_obj_add_flag(ui->Main_Equipo_Titulo, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->Main_Equipo_IP, LV_OBJ_FLAG_HIDDEN);
    return FRANJA_ALTO;
}

void red_ajustar_ip(lv_ui *ui)
{
    static const lv_font_t *fuentes[] = {
        &lv_font_Abel_regular_48, &lv_font_Alatsi_Regular_42, &lv_font_montserratMedium_32,
        &lv_font_montserratMedium_18,
    };
    lv_obj_t *l = ui->Main_Date_Label;
    if (!l)
        return;
    const char *texto = lv_label_get_text(l);
    const lv_font_t *f = fuentes[sizeof fuentes / sizeof fuentes[0] - 1];
    lv_point_t t;
    for (size_t i = 0; i < sizeof fuentes / sizeof fuentes[0]; i++) {
        lv_txt_get_size(&t, texto, fuentes[i], 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (t.x <= ANCHO_UTIL) {
            f = fuentes[i];
            break;
        }
    }
    lv_txt_get_size(&t, texto, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (lv_obj_get_style_text_font(l, LV_PART_MAIN) != f)
        lv_obj_set_style_text_font(l, f, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_pos(l, 0, (pintar_equipo(ui) - t.y) / 2);
    lv_obj_set_size(l, 240, t.y);
}
