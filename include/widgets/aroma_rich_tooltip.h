#ifndef AROMA_RICH_TOOLTIP_H
#define AROMA_RICH_TOOLTIP_H

/* Deprecated compatibility names for the extended tooltip. */
#include "aroma_tooltip.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline AromaNode *aroma_rich_tooltip_create(AromaNode *parent, int x,
                                                   int y, int width,
                                                   const char *title,
                                                   const char *text)
{
    return aroma_tooltip_create_ex(parent, x, y, width, title, text);
}
static inline void aroma_rich_tooltip_set_title(AromaNode *node,
                                                const char *title)
{
    aroma_tooltip_set_title(node, title);
}
static inline void aroma_rich_tooltip_set_text(AromaNode *node,
                                               const char *text)
{
    aroma_tooltip_set_text(node, text);
}
static inline void aroma_rich_tooltip_set_font(AromaNode *node, AromaFont *font)
{
    aroma_tooltip_set_font(node, font);
}
static inline void aroma_rich_tooltip_set_anchor(AromaNode *node, int x, int y,
                                                 int width, int height,
                                                 AromaTooltipPlacement placement)
{
    aroma_tooltip_set_anchor(node, x, y, width, height, placement);
}
static inline bool aroma_rich_tooltip_add_action(AromaNode *node,
                                                 const char *label,
                                                 void (*callback)(void *),
                                                 void *user_data)
{
    return aroma_tooltip_add_action(node, label, callback, user_data);
}
static inline void aroma_rich_tooltip_set_dismiss_on_outside(AromaNode *node,
                                                             bool dismiss)
{
    aroma_tooltip_set_dismiss_on_outside(node, dismiss);
}
static inline void aroma_rich_tooltip_set_on_dismiss(AromaNode *node,
                                                     void (*callback)(void *),
                                                     void *user_data)
{
    aroma_tooltip_set_on_dismiss(node, callback, user_data);
}
static inline void aroma_rich_tooltip_show(AromaNode *node)
{
    aroma_tooltip_show_now(node);
}
static inline void aroma_rich_tooltip_hide(AromaNode *node)
{
    aroma_tooltip_hide(node);
}
static inline bool aroma_rich_tooltip_is_visible(AromaNode *node)
{
    return aroma_tooltip_is_visible(node);
}
static inline bool aroma_rich_tooltip_setup_events(
    AromaNode *node, void (*on_redraw_callback)(void *), void *user_data)
{
    return aroma_tooltip_setup_events(node, on_redraw_callback, user_data);
}
static inline void aroma_rich_tooltip_destroy(AromaNode *node)
{
    aroma_tooltip_destroy(node);
}

#ifdef __cplusplus
}
#endif
#endif
