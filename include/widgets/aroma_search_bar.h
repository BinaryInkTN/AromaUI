#ifndef AROMA_SEARCH_BAR_H
#define AROMA_SEARCH_BAR_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

AromaNode *aroma_search_bar_create(AromaNode *parent, int x, int y,
                                   int width, int height,
                                   const char *placeholder);
void aroma_search_bar_set_text(AromaNode *search, const char *text);
const char *aroma_search_bar_get_text(AromaNode *search);
void aroma_search_bar_set_placeholder(AromaNode *search, const char *placeholder);
void aroma_search_bar_set_font(AromaNode *search, AromaFont *font);
void aroma_search_bar_set_leading_icon(AromaNode *search, const char *icon,
                                       AromaFont *icon_font);
void aroma_search_bar_set_trailing_icon(AromaNode *search, const char *icon,
                                        AromaFont *icon_font);
void aroma_search_bar_set_on_change(AromaNode *search,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data);
void aroma_search_bar_set_on_submit(AromaNode *search,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data);
void aroma_search_bar_set_on_trailing_click(AromaNode *search,
                                            void (*callback)(void *),
                                            void *user_data);
void aroma_search_bar_set_focused(AromaNode *search, bool focused);
bool aroma_search_bar_is_focused(AromaNode *search);
bool aroma_search_bar_setup_events(AromaNode *search,
                                   void (*on_redraw_callback)(void *),
                                   void *user_data);
void aroma_search_bar_destroy(AromaNode *search);

#ifdef __cplusplus
}
#endif

#endif
