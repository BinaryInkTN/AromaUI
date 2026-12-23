#ifndef AROMA_TEXTBOX_H
#define AROMA_TEXTBOX_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_TEXTBOX_MAX_LENGTH 512
#define AROMA_TEXTBOX_CURSOR_BLINK_RATE 500

typedef enum AromaTextboxVariant {
    AROMA_TEXTBOX_FILLED = 0,
    AROMA_TEXTBOX_OUTLINED
} AromaTextboxVariant;

typedef struct AromaTextbox AromaTextbox;

AromaNode *aroma_textbox_create(AromaNode *parent, int x, int y, int width,
                                int height);
AromaNode *aroma_textbox_create_ex(AromaNode *parent, int x, int y, int width,
                                   int height, const char *label,
                                   AromaTextboxVariant variant);

void aroma_textbox_set_text(AromaNode *node, const char *text);
void aroma_textbox_set_text_ex(AromaNode *node, const char *text);
const char *aroma_textbox_get_text(AromaNode *node);
const char *aroma_textbox_get_text_ex(AromaNode *node);
void aroma_textbox_set_label(AromaNode *node, const char *label);
void aroma_textbox_set_placeholder(AromaNode *node, const char *placeholder);
void aroma_textbox_set_placeholder_ex(AromaNode *node, const char *placeholder);
void aroma_textbox_set_supporting_text(AromaNode *node, const char *text);
void aroma_textbox_set_error(AromaNode *node, bool error,
                             const char *error_text);
bool aroma_textbox_has_error(AromaNode *node);
void aroma_textbox_set_max_length(AromaNode *node, int max_length);
void aroma_textbox_set_prefix(AromaNode *node, const char *prefix);
void aroma_textbox_set_suffix(AromaNode *node, const char *suffix);
void aroma_textbox_set_password(AromaNode *node, bool password);
bool aroma_textbox_is_password(AromaNode *node);
void aroma_textbox_set_disabled(AromaNode *node, bool disabled);
void aroma_textbox_set_font(AromaNode *node, AromaFont *font);
void aroma_textbox_set_icon_font(AromaNode *node, AromaFont *font);
void aroma_textbox_set_leading_icon(AromaNode *node, const char *icon,
                                    AromaFont *icon_font);
void aroma_textbox_set_trailing_icon(AromaNode *node, const char *icon,
                                     AromaFont *icon_font);
void aroma_textbox_set_on_trailing_click(AromaNode *node,
                                         void (*callback)(void *),
                                         void *user_data);
void aroma_textbox_set_on_change(AromaNode *node,
                                 bool (*callback)(AromaNode *, const char *,
                                                  void *),
                                 void *user_data);
void aroma_textbox_set_on_submit(AromaNode *node,
                                 bool (*callback)(AromaNode *, const char *,
                                                  void *),
                                 void *user_data);
void aroma_textbox_set_on_text_changed(
    AromaNode *node, bool (*callback)(AromaNode *, const char *, void *),
    void *user_data);
void aroma_textbox_set_on_focus_changed(
    AromaNode *node, bool (*callback)(AromaNode *, bool, void *),
    void *user_data);

void aroma_textbox_set_focused(AromaNode *node, bool focused);
void aroma_textbox_set_focused_ex(AromaNode *node, bool focused);
bool aroma_textbox_is_focused(AromaNode *node);
bool aroma_textbox_is_focused_ex(AromaNode *node);
AromaNode *aroma_textbox_get_focused(void);

void aroma_textbox_on_click(AromaNode *node, int mouse_x, int mouse_y);
void aroma_textbox_on_char(AromaNode *node, char character);
void aroma_textbox_on_backspace(AromaNode *node);
void aroma_textbox_on_delete(AromaNode *node);

bool aroma_textbox_setup_events(
    AromaNode *node, void (*on_redraw_callback)(void *),
    bool (*on_text_changed_callback)(AromaNode *, const char *, void *),
    void *user_data);
bool aroma_textbox_setup_events_ex(AromaNode *node,
                                   void (*on_redraw_callback)(void *),
                                   void *user_data);

void aroma_textbox_draw(AromaNode *node, size_t window_id);
void aroma_textbox_destroy(AromaNode *node);

void aroma_textbox_enable_virtual_keyboard(AromaNode *node, bool enable);
bool aroma_textbox_is_virtual_keyboard_enabled(AromaNode *node);
void aroma_textbox_show_virtual_keyboard(AromaNode *node);
void aroma_textbox_hide_virtual_keyboard(AromaNode *node);

#ifdef __cplusplus
}
#endif
#endif
