#include <zephyr/kernel.h>
#include <stdio.h>
#include "output_arc.h"
#include "../assets/custom_fonts.h"

#if !IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
static void draw_usb_connected(lv_obj_t *canvas) {
    lv_draw_label_dsc_t label_dsc;
    init_label_dsc(&label_dsc, LVGL_FOREGROUND, &quinquefive_8, LV_TEXT_ALIGN_RIGHT);
    lv_canvas_draw_text(canvas, -18, 143, SCREEN_WIDTH-8, &label_dsc, "USB");
}
#endif

static void draw_ble_disconnected(lv_obj_t *canvas) {
    lv_draw_label_dsc_t label_dsc;
    init_label_dsc(&label_dsc, LVGL_FOREGROUND, &quinquefive_8, LV_TEXT_ALIGN_RIGHT);
    lv_canvas_draw_text(canvas, -18, 143, SCREEN_WIDTH-8, &label_dsc, "NULL");
}

static void draw_ble_connected(lv_obj_t *canvas, int profile_index) {
    char buf[8];
    lv_draw_label_dsc_t label_dsc;
    init_label_dsc(&label_dsc, LVGL_FOREGROUND, &quinquefive_8, LV_TEXT_ALIGN_RIGHT);
    snprintf(buf, sizeof(buf), "BLE%d", profile_index);
    lv_canvas_draw_text(canvas, -18, 143, SCREEN_WIDTH-8, &label_dsc, buf);
}

#if IS_ENABLED(CONFIG_ZMK_CG_TOGGLE)
static void draw_cg_swap_badge(lv_obj_t *canvas, const struct status_state *state) {
    lv_draw_label_dsc_t label_dsc;

    if (state->cg_save_error < 0) {
        init_label_dsc(&label_dsc, LVGL_FOREGROUND, &quinquefive_8, LV_TEXT_ALIGN_LEFT);
        lv_canvas_draw_text(canvas, 12, 143, 48, &label_dsc, "ERR");
        return;
    }

    if (state->cg_swap_enabled) {
        lv_draw_rect_dsc_t rect_dsc;
        init_rect_dsc(&rect_dsc, LVGL_FOREGROUND);
        rect_dsc.radius = 2;
        lv_canvas_draw_rect(canvas, 10, 140, 26, 13, &rect_dsc);

        init_label_dsc(&label_dsc, LVGL_BACKGROUND, &quinquefive_8, LV_TEXT_ALIGN_LEFT);
        lv_canvas_draw_text(canvas, 13, 143, 24, &label_dsc, "CG");
    } else {
        init_label_dsc(&label_dsc, LVGL_FOREGROUND, &quinquefive_8, LV_TEXT_ALIGN_LEFT);
        lv_canvas_draw_text(canvas, 12, 143, 48, &label_dsc, "STD");
    }
}
#endif

void draw_output_status(lv_obj_t *canvas, const struct status_state *state) {
    switch (state->selected_endpoint.transport) {
        case ZMK_TRANSPORT_USB:
            draw_usb_connected(canvas);
            break;
        case ZMK_TRANSPORT_BLE:
            draw_ble_connected(canvas, state->selected_endpoint.ble.profile_index);
            break;
        default:
            draw_ble_disconnected(canvas);
            break;
    }

#if IS_ENABLED(CONFIG_ZMK_CG_TOGGLE)
    draw_cg_swap_badge(canvas, state);
#endif
}