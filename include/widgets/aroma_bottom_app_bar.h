#ifndef AROMA_BOTTOM_APP_BAR_H
#define AROMA_BOTTOM_APP_BAR_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_BOTTOM_APP_BAR_ACTION_MAX 4

AromaNode *aroma_bottom_app_bar_create(AromaNode *parent, int x, int y,
                                       int width, int height);
bool aroma_bottom_app_bar_add_action(AromaNode *bar, const char *icon,
                                     AromaFont *icon_font,
                                     void (*callback)(void *),
                                     void *user_data);
void aroma_bottom_app_bar_clear_actions(AromaNode *bar);
void aroma_bottom_app_bar_set_fab(AromaNode *bar, const char *icon,
                                  AromaFont *icon_font,
                                  void (*callback)(void *),
                                  void *user_data);
void aroma_bottom_app_bar_set_fab_visible(AromaNode *bar, bool visible);
bool aroma_bottom_app_bar_is_fab_visible(AromaNode *bar);
void aroma_bottom_app_bar_set_colors(AromaNode *bar, uint32_t background,
                                     uint32_t foreground);
bool aroma_bottom_app_bar_setup_events(AromaNode *bar,
                                       void (*on_redraw_callback)(void *),
                                       void *user_data);
void aroma_bottom_app_bar_destroy(AromaNode *bar);

#ifdef __cplusplus
}
#endif

#endif
