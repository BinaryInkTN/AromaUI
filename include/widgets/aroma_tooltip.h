#ifndef AROMA_TOOLTIP_H
#define AROMA_TOOLTIP_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum AromaTooltipPlacement {
    AROMA_TOOLTIP_TOP = 0,
    AROMA_TOOLTIP_BOTTOM,
    AROMA_TOOLTIP_LEFT,
    AROMA_TOOLTIP_RIGHT
} AromaTooltipPlacement;

/* Legacy position names. */
#define TOOLTIP_POSITION_TOP AROMA_TOOLTIP_TOP
#define TOOLTIP_POSITION_BOTTOM AROMA_TOOLTIP_BOTTOM
#define TOOLTIP_POSITION_LEFT AROMA_TOOLTIP_LEFT
#define TOOLTIP_POSITION_RIGHT AROMA_TOOLTIP_RIGHT
typedef AromaTooltipPlacement AromaTooltipPosition;

typedef struct AromaTooltip AromaTooltip;

/* Original single-line tooltip entry point. */
AromaNode *aroma_tooltip_create(AromaNode *parent, const char *text, int x, int y,
                                AromaTooltipPosition position);

/* Extended form with a title, width, actions and anchored placement. */
AromaNode *aroma_tooltip_create_ex(AromaNode *parent, int x, int y, int width,
                                   const char *title, const char *text);
void aroma_tooltip_set_title(AromaNode *node, const char *title);
void aroma_tooltip_set_text(AromaNode *node, const char *text);
void aroma_tooltip_set_font(AromaNode *node, AromaFont *font);
void aroma_tooltip_set_anchor(AromaNode *node, int x, int y, int width,
                              int height, AromaTooltipPlacement placement);
bool aroma_tooltip_add_action(AromaNode *node, const char *label,
                              void (*callback)(void *), void *user_data);
void aroma_tooltip_set_dismiss_on_outside(AromaNode *node, bool dismiss);
void aroma_tooltip_set_on_dismiss(AromaNode *node, void (*callback)(void *),
                                  void *user_data);

void aroma_tooltip_show(AromaNode *node, int delay_ms);
void aroma_tooltip_show_now(AromaNode *node);
void aroma_tooltip_hide(AromaNode *node);
bool aroma_tooltip_is_visible(AromaNode *node);
bool aroma_tooltip_setup_events(AromaNode *node,
                                void (*on_redraw_callback)(void *),
                                void *user_data);
void aroma_tooltip_draw(AromaNode *node, size_t window_id);
void aroma_tooltip_destroy(AromaNode *node);
#ifdef __cplusplus
}
#endif
#endif
