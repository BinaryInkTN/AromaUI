#ifndef AROMA_NAVIGATION_BAR_H
#define AROMA_NAVIGATION_BAR_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_NAVIGATION_BAR_MAX 5

#ifndef AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
#define AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
typedef void (*AromaNavigationSelectCallback)(AromaNode *node, int index,
                                              void *user_data);
#endif

AromaNode *aroma_navigation_bar_create(AromaNode *parent, int x, int y,
                                       int width, int height,
                                       const char *const *labels, int count);
void aroma_navigation_bar_set_icon(AromaNode *bar, int index,
                                   const char *icon, AromaFont *icon_font);
void aroma_navigation_bar_set_selected(AromaNode *bar, int index);
int aroma_navigation_bar_get_selected(AromaNode *bar);
void aroma_navigation_bar_set_badge(AromaNode *bar, int index, int count);
void aroma_navigation_bar_set_badge_dot(AromaNode *bar, int index, bool dot);
void aroma_navigation_bar_set_on_select(AromaNode *bar,
                                        AromaNavigationSelectCallback callback,
                                        void *user_data);
void aroma_navigation_bar_set_font(AromaNode *bar, AromaFont *font);
void aroma_navigation_bar_set_icon_font(AromaNode *bar, AromaFont *icon_font);
bool aroma_navigation_bar_setup_events(AromaNode *bar,
                                       void (*on_redraw_callback)(void *),
                                       void *user_data);
void aroma_navigation_bar_destroy(AromaNode *bar);

#ifdef __cplusplus
}
#endif

#endif
