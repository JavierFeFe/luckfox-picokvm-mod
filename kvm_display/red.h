#ifndef RED_H
#define RED_H

/*
 * Red compartida por USB con el equipo conectado (la monta kvm_app con su
 * función NCM y /userdata/usbnet.sh con IP, DHCP y NAT).
 *
 * En la pantalla principal: arriba, la IP de eth0 en grande y, mientras la red
 * compartida funciona, la que tiene el equipo conectado; y abajo una
 * tercera casilla «NET», con el estilo de HDMI y USB: verde si la red
 * compartida funciona en modo puente, violeta si funciona en modo NAT, roja si está activada pero no funciona y sin fondo si se
 * ha desactivado a mano. Un toque en ella la desactiva o la vuelve a activar; una
 * pulsación larga cambia de modo.
 */

#include <stdbool.h>
#include <stddef.h>
#include "kvmui/gui_guider.h"

/* Lo que sale arriba mientras eth0 no tiene IP. */
/* En inglés, como los demás textos de la pantalla. */
#define RED_SIN_IP "Getting IP..."

/* IP de eth0; false si no tiene. */
bool red_ip_eth0(unsigned char ip[4]);

/* IP del equipo conectado por USB; false si aún no tiene. */
bool red_ip_equipo(char *ip, size_t tam);

/* Activada a mano, con enlace USB con el equipo y con cable en el KVM. */
bool red_compartida_activa(void);

/* Crea la casilla RED en la pantalla principal (x, y, ancho y alto). */
void red_crear_casilla(lv_ui *ui, int x, int y, int ancho, int alto);

/* Pinta la casilla según el estado (lo llama el temporizador de cada segundo). */
void red_pintar(lv_ui *ui);

/* Arriba, solo la IP en grande: oculta el logo y la hora y prepara la línea. */
void red_preparar_cabecera(lv_ui *ui);

/* Elige la fuente más grande en la que cabe la IP y la coloca, con la del equipo
 * debajo si la hay (cada segundo). */
void red_ajustar_ip(lv_ui *ui);

#endif
