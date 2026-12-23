#ifndef AROMA_NAVIGATION_RAIL_H
#define AROMA_NAVIGATION_RAIL_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_NAVIGATION_RAIL_MAX 7

#ifndef AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
#define AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
typedef void (*AromaNavigationSelectCallback)(AromaNode *node, int index,
                                              void *user_data);
#endif

AromaNode *aroma_navigation_rail_create(AromaNode *parent, int x, int y,
                                        int width, int height,
                                        const char *const *labels, int count);
void aroma_navigation_rail_set_icon(AromaNode *rail, int index,
                                    const char *icon, AromaFont *icon_font);
void aroma_navigation_rail_set_selected(AromaNode *rail, int index);
int aroma_navigation_rail_get_selected(AromaNode *rail);
void aroma_navigation_rail_set_badge(AromaNode *rail, int index, int count);
void aroma_navigation_rail_set_badge_dot(AromaNode *rail, int index, bool dot);
void aroma_navigation_rail_set_on_select(AromaNode *rail,
                                         AromaNavigationSelectCallback callback,
                                         void *user_data);
void aroma_navigation_rail_set_menu_icon(AromaNode *rail, const char *icon,
                                         AromaFont *icon_font);
void aroma_navigation_rail_set_on_menu_click(AromaNode *rail,
                                             void (*callback)(void *),
                                             void *user_data);
void aroma_navigation_rail_set_font(AromaNode *rail, AromaFont *font);
void aroma_navigation_rail_set_icon_font(AromaNode *rail, AromaFont *icon_font);
void aroma_navigation_rail_set_expanded(AromaNode *rail, bool expanded);
bool aroma_navigation_rail_is_expanded(AromaNode *rail);
bool aroma_navigation_rail_setup_events(AromaNode *rail,
                                        void (*on_redraw_callback)(void *),
                                        void *user_data);
void aroma_navigation_rail_destroy(AromaNode *rail);

#ifdef __cplusplus
}
#endif

#endif
