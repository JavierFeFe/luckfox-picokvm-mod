#ifndef ISO_H
#define ISO_H

/*
 * Imágenes de disco (ISO) para el equipo conectado.
 *
 * En la pantalla principal, la casilla «ISO»: azul y con el nombre de la imagen
 * si hay una montada. Al tocarla se elige entre la memoria interna y la microSD, y
 * se abre la lista de sus imágenes, con desplazamiento vertical; al tocar una se
 * monta, y al tocar la montada se expulsa, siempre confirmando antes.
 *
 * Todo lo hace kvm_app (imagenes.go), por un socket: aquí no se tocan ficheros. La
 * imagen montada se recuerda para el próximo arranque, como las de la web.
 */

#include "kvmui/gui_guider.h"

/* Crea la casilla ISO en la pantalla principal. */
void iso_crear_casilla(lv_ui *ui);

/* Pinta la casilla según la imagen montada (cada segundo). */
void iso_pintar(lv_ui *ui);

#endif
