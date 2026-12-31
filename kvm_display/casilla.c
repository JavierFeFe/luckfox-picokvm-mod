#include "casilla.h"

#define P (LV_PART_MAIN | LV_STATE_DEFAULT)

lv_obj_t *casilla_crear(lv_obj_t *padre, int x, int y)
{
    lv_obj_t *c = lv_obj_create(padre);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, CASILLA_ANCHO, CASILLA_TOQUE_ALTO);
    lv_obj_set_scrollbar_mode(c, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(c, 0, P);
    lv_obj_set_style_radius(c, 12, P);
    lv_obj_set_style_bg_opa(c, 255, P);
    lv_obj_set_style_bg_color(c, lv_color_hex(CASILLA_APAGADA), P);
    lv_obj_set_style_bg_grad_dir(c, LV_GRAD_DIR_NONE, P);
    lv_obj_set_style_pad_all(c, 0, P);
    lv_obj_set_style_shadow_width(c, 0, P);
    return c;
}

void casilla_icono(lv_obj_t *img)
{
    lv_obj_set_pos(img, (CASILLA_ANCHO - 64) / 2, 2);
    /* Los iconos del firmware son grises: no se ven sobre los colores. */
    lv_obj_set_style_img_recolor(img, lv_color_white(), P);
    lv_obj_set_style_img_recolor_opa(img, 255, P);
    lv_obj_set_style_img_opa(img, 255, P);
    lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
}

static lv_obj_t *linea(lv_obj_t *casilla, const char *texto, int y, const lv_font_t *fuente)
{
    lv_obj_t *l = lv_label_create(casilla);
    lv_label_set_text(l, texto);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(l, 5, y);
    lv_obj_set_size(l, CASILLA_ANCHO - 10, lv_font_get_line_height(fuente));
    lv_obj_set_style_text_color(l, lv_color_white(), P);
    lv_obj_set_style_text_font(l, fuente, P);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, P);
    lv_obj_set_style_bg_opa(l, 0, P);
    lv_obj_set_style_pad_all(l, 0, P);
    return l;
}

lv_obj_t *casilla_textos(lv_obj_t *casilla, const char *nombre)
{
    linea(casilla, nombre, 62, &lv_font_montserratMedium_18);
    return linea(casilla, "", 83, &lv_font_montserratMedium_14);
}

static void indicador(lv_obj_t *casilla, lv_obj_t *img, lv_obj_t *texto, int x)
{
    int alto = lv_font_get_line_height(&lv_font_montserratMedium_16);
    lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(casilla, x, CASILLA_INFO_Y);
    lv_obj_set_size(casilla, CASILLA_ANCHO, CASILLA_INFO_ALTO);
    lv_obj_clear_flag(casilla, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_font(texto, &lv_font_montserratMedium_16, P);
    lv_obj_set_pos(texto, 0, (CASILLA_INFO_ALTO - alto) / 2);
    lv_obj_set_size(texto, CASILLA_ANCHO, alto);
}

void casilla_colocar_info(lv_ui *ui)
{
    lv_label_set_text(ui->Main_HDMI_Headline, "HDMI"); /* la plantilla trae un salto de línea */
    indicador(ui->Main_HDMI_Cont, ui->Main_HDMI_Img, ui->Main_HDMI_Headline, CASILLA_X1);
    indicador(ui->Main_USB_Cont, ui->Main_USB_Img, ui->Main_USB_Headline, CASILLA_X2);
}
