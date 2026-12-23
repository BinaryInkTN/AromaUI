#ifndef AROMA_SEARCH_VIEW_H
#define AROMA_SEARCH_VIEW_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_SEARCH_VIEW_MAX_ITEMS 16

typedef void (*AromaSearchSelectCallback)(AromaNode *view, int index,
                                          const char *text, void *user_data);

AromaNode *aroma_search_view_create(AromaNode *parent, const char *placeholder);
void aroma_search_view_set_query(AromaNode *view, const char *query);
const char *aroma_search_view_get_query(AromaNode *view);
void aroma_search_view_set_placeholder(AromaNode *view, const char *placeholder);
bool aroma_search_view_add_suggestion(AromaNode *view, const char *text,
                                      const char *subtitle, const char *icon,
                                      AromaFont *icon_font);
void aroma_search_view_clear_suggestions(AromaNode *view);
void aroma_search_view_set_font(AromaNode *view, AromaFont *font);
void aroma_search_view_set_icon_font(AromaNode *view, AromaFont *icon_font);
void aroma_search_view_set_on_change(AromaNode *view,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data);
void aroma_search_view_set_on_submit(AromaNode *view,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data);
void aroma_search_view_set_on_select(AromaNode *view,
                                    AromaSearchSelectCallback callback,
                                    void *user_data);
void aroma_search_view_set_on_dismiss(AromaNode *view,
                                     void (*callback)(void *),
                                     void *user_data);
void aroma_search_view_show(AromaNode *view);
void aroma_search_view_hide(AromaNode *view);
bool aroma_search_view_is_open(AromaNode *view);
bool aroma_search_view_setup_events(AromaNode *view,
                                    void (*on_redraw_callback)(void *),
                                    void *user_data);
void aroma_search_view_destroy(AromaNode *view);

#ifdef __cplusplus
}
#endif

#endif
