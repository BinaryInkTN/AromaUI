#ifndef AROMA_NAVIGATION_DRAWER_H
#define AROMA_NAVIGATION_DRAWER_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_NAVIGATION_DRAWER_MAX 12

#ifndef AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
#define AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
typedef void (*AromaNavigationSelectCallback)(AromaNode *node, int index,
                                              void *user_data);
#endif

typedef enum AromaNavigationDrawerVariant {
    AROMA_NAVIGATION_DRAWER_STANDARD = 0,
    AROMA_NAVIGATION_DRAWER_MODAL
} AromaNavigationDrawerVariant;

AromaNode *aroma_navigation_drawer_create(AromaNode *parent, int x, int y,
                                          int width, int height,
                                          AromaNavigationDrawerVariant variant,
                                          const char *const *labels, int count);
void aroma_navigation_drawer_set_header(AromaNode *drawer, const char *title,
                                        const char *subtitle);
void aroma_navigation_drawer_set_icon(AromaNode *drawer, int index,
                                      const char *icon, AromaFont *icon_font);
void aroma_navigation_drawer_set_selected(AromaNode *drawer, int index);
int aroma_navigation_drawer_get_selected(AromaNode *drawer);
void aroma_navigation_drawer_set_on_select(AromaNode *drawer,
                                           AromaNavigationSelectCallback callback,
                                           void *user_data);
void aroma_navigation_drawer_set_on_dismiss(AromaNode *drawer,
                                            void (*callback)(void *),
                                            void *user_data);
void aroma_navigation_drawer_set_font(AromaNode *drawer, AromaFont *font);
void aroma_navigation_drawer_set_icon_font(AromaNode *drawer,
                                           AromaFont *icon_font);
void aroma_navigation_drawer_show(AromaNode *drawer);
void aroma_navigation_drawer_hide(AromaNode *drawer);
bool aroma_navigation_drawer_is_open(AromaNode *drawer);
bool aroma_navigation_drawer_is_modal(AromaNode *drawer);
bool aroma_navigation_drawer_setup_events(AromaNode *drawer,
                                          void (*on_redraw_callback)(void *),
                                          void *user_data);
void aroma_navigation_drawer_destroy(AromaNode *drawer);

#ifdef __cplusplus
}
#endif

#endif
