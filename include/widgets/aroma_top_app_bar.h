#ifndef AROMA_TOP_APP_BAR_H
#define AROMA_TOP_APP_BAR_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AromaTopAppBarVariant {
    AROMA_TOP_APP_BAR_SMALL = 0,
    AROMA_TOP_APP_BAR_CENTER,
    AROMA_TOP_APP_BAR_MEDIUM,
    AROMA_TOP_APP_BAR_LARGE
} AromaTopAppBarVariant;

AromaNode *aroma_top_app_bar_create(AromaNode *parent, int x, int y,
                                    int width, int height,
                                    const char *title,
                                    AromaTopAppBarVariant variant);
void aroma_top_app_bar_set_title(AromaNode *bar, const char *title);
void aroma_top_app_bar_set_subtitle(AromaNode *bar, const char *subtitle);
void aroma_top_app_bar_set_font(AromaNode *bar, AromaFont *font);
void aroma_top_app_bar_set_leading_icon(AromaNode *bar, const char *icon,
                                        AromaFont *icon_font);
void aroma_top_app_bar_set_on_leading_click(AromaNode *bar,
                                            void (*callback)(void *),
                                            void *user_data);
bool aroma_top_app_bar_add_action(AromaNode *bar, const char *icon,
                                  AromaFont *icon_font,
                                  void (*callback)(void *),
                                  void *user_data);
void aroma_top_app_bar_clear_actions(AromaNode *bar);
/* Negative offsets are clamped to zero; range <= 0 leaves the bar expanded. */
void aroma_top_app_bar_set_scroll(AromaNode *bar, int scroll_offset,
                                  int scroll_range);
void aroma_top_app_bar_set_colors(AromaNode *bar, uint32_t background,
                                  uint32_t foreground);
bool aroma_top_app_bar_setup_events(AromaNode *bar,
                                    void (*on_redraw_callback)(void *),
                                    void *user_data);
void aroma_top_app_bar_destroy(AromaNode *bar);

#ifdef __cplusplus
}
#endif

#endif
