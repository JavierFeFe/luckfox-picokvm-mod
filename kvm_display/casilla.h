#ifndef CASILLA_H
#define CASILLA_H

/*
 * Pantalla principal, debajo de las IP. La pantalla mide 27 mm (240 píxeles): lo
 * que se toca con el dedo tiene que rondar los 10 mm, unos 90 píxeles.
 *
 *     HDMI | USB     dos indicadores finos: solo informan
 *     NET  | ISO     dos botones cuadrados: se tocan (red.c, iso.c)
 */

#include "kvmui/gui_guider.h"

#define CASILLA_ANCHO 111
#define CASILLA_X1 6
#define CASILLA_X2 123
#define CASILLA_INFO_Y 100
#define CASILLA_INFO_ALTO 24
#define CASILLA_TOQUE_Y 130
#define CASILLA_TOQUE_ALTO 106

/* Fondo de una casilla que se toca cuando no está activa: que se vea que está. */
#define CASILLA_APAGADA 0x2a2a2a
#define CASILLA_ACTIVA 0x0080ff

/* Una casilla que se toca, vacía. */
lv_obj_t *casilla_crear(lv_obj_t *padre, int x, int y);

/* Pone centrado arriba en la casilla uno de los iconos de 64x64 del firmware, en blanco. */
void casilla_icono(lv_obj_t *img);

/* El nombre de la casilla (grande) y, debajo, cómo está (pequeño, con puntos
 * suspensivos si no cabe). Devuelve la etiqueta de esto último. */
lv_obj_t *casilla_textos(lv_obj_t *casilla, const char *nombre);

/* Deja las casillas HDMI y USB de setup_scr_Main.c en indicadores finos, sin icono. */
void casilla_colocar_info(lv_ui *ui);

#endif
