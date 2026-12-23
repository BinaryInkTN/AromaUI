#ifndef AROMA_BUTTON_H
#define AROMA_BUTTON_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"
#include "aroma_logger.h"
#include "aroma_style.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct  AromaWindow AromaWindow;

#define AROMA_BUTTON_LABEL_MAX 64

typedef enum AromaButtonState {
    BUTTON_STATE_IDLE,
    BUTTON_STATE_HOVER,
    BUTTON_STATE_PRESSED,
    BUTTON_STATE_RELEASED
} AromaButtonState;

typedef enum AromaButtonType {
    BUTTON_TYPE_FILLED,
    BUTTON_TYPE_TONAL,
    BUTTON_TYPE_OUTLINED,
    BUTTON_TYPE_TEXT,
    BUTTON_TYPE_ELEVATED
} AromaButtonType;

/* FABs are a compact mode of the regular button widget. */
typedef enum AromaButtonFabSize {
    AROMA_BUTTON_FAB_SMALL = 0,
    AROMA_BUTTON_FAB_REGULAR,
    AROMA_BUTTON_FAB_LARGE
} AromaButtonFabSize;

typedef enum AromaButtonFabVariant {
    AROMA_BUTTON_FAB_PRIMARY = 0,
    AROMA_BUTTON_FAB_TONAL,
    AROMA_BUTTON_FAB_SURFACE
} AromaButtonFabVariant;

typedef struct  AromaButton {
    AromaRect rect;
    AromaFont* font;

    char label[AROMA_BUTTON_LABEL_MAX];
    AromaButtonState state;

    uint32_t idle_color;
    uint32_t hover_color;
    uint32_t pressed_color;
    uint32_t text_color;
    bool use_theme_colors;
    AromaButtonType type;
    float corner_radius;
    uint32_t shadow_color;
    float text_scale;
    float text_width;
    float text_x;
    float text_y;
    float line_height;

    bool (*on_click)(AromaNode*, void*);
    bool (*on_hover)(AromaNode*, void*);
    void* user_data;


    char icon[24];
    AromaFont* icon_font;
    int icon_padding;

    AromaRect text_bounds;
    bool layout_dirty;


    int active_pointer_id;

    /* FAB mode state. */
    bool is_fab;
    AromaButtonFabSize fab_size;
    AromaButtonFabVariant fab_variant;
    bool disabled;
    bool fab_custom_colors;
    uint32_t fab_background;
    uint32_t fab_foreground;
    void (*fab_on_click)(void*);
    void* fab_user_data;
    void* fab_ticker;
    float fab_hover_mix;
    float fab_press_mix;
    uint64_t fab_last_ms;
} AromaButton;

AromaNode* aroma_button_create(AromaNode* parent, const char* label, int x, int y, int width, int height);

/* Create a floating action button backed by the same implementation. */
AromaNode* aroma_button_create_fab(AromaNode* parent, int x, int y,
                                   AromaButtonFabSize size,
                                   AromaButtonFabVariant variant);
void aroma_button_set_fab_size(AromaNode* button_node, AromaButtonFabSize size);
void aroma_button_set_fab_variant(AromaNode* button_node, AromaButtonFabVariant variant);
void aroma_button_set_fab_on_click(AromaNode* button_node, void (*callback)(void*), void* user_data);
void aroma_button_set_disabled(AromaNode* button_node, bool disabled);
void aroma_button_set_fab_colors(AromaNode* button_node, uint32_t background, uint32_t foreground);

void aroma_button_set_label(AromaNode* button_node, const char* label);
void aroma_button_set_icon(AromaNode* button_node, const char* icon, AromaFont* icon_font);

void aroma_button_set_on_click(AromaNode* button_node, bool (*on_click)(AromaNode*, void*), void* user_data);

void aroma_button_set_on_hover(AromaNode* button_node, bool (*on_hover)(AromaNode*, void*), void* user_data);

void aroma_button_set_colors(AromaNode* button_node, uint32_t idle_color, uint32_t hover_color, uint32_t pressed_color, uint32_t text_color);

void aroma_button_set_type(AromaNode* button_node, AromaButtonType type);

AromaButtonType aroma_button_get_type(AromaNode* button_node);

void aroma_button_set_font(AromaNode* button_node, AromaFont* font);

void aroma_button_apply_style(AromaNode* button_node, const struct AromaStyle* style);

bool aroma_button_handle_mouse_event(AromaNode* button_node, int mouse_x, int mouse_y, bool is_clicked);

void aroma_button_draw(AromaNode* button_node, size_t window_id);

void aroma_button_destroy(AromaNode* button_node);

bool aroma_button_setup_events(AromaNode* button_node, void (*on_redraw_callback)(void*), void* user_data);

void aroma_ui_request_redraw(void* user_data);

#ifdef __cplusplus
}
#endif
#endif
