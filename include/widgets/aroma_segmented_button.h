#ifndef AROMA_SEGMENTED_BUTTON_H
#define AROMA_SEGMENTED_BUTTON_H

/* Deprecated compatibility names.  AromaUI now has one segmented widget;
 * new code should use aroma_segmented.h. */
#include "aroma_segmented.h"

#define AROMA_SEGMENTED_BUTTON_MAX AROMA_SEGMENTED_MAX

#ifdef __cplusplus
extern "C" {
#endif

static inline AromaNode *aroma_segmented_button_create(
    AromaNode *parent, int x, int y, int width, int height,
    const char *const *labels, int count, bool multi_select)
{
    return aroma_segmented_create_ex(parent, x, y, width, height, labels,
                                     count, multi_select);
}
static inline void aroma_segmented_button_set_icon(AromaNode *node, int index,
                                                   const char *icon,
                                                   AromaFont *icon_font)
{
    aroma_segmented_set_icon(node, index, icon, icon_font);
}
static inline void aroma_segmented_button_set_selected(AromaNode *node,
                                                       int index,
                                                       bool selected)
{
    aroma_segmented_set_item_selected(node, index, selected);
}
static inline bool aroma_segmented_button_is_selected(AromaNode *node,
                                                      int index)
{
    return aroma_segmented_is_item_selected(node, index);
}
static inline int aroma_segmented_button_get_selected(AromaNode *node)
{
    return aroma_segmented_get_selected(node);
}
static inline void aroma_segmented_button_set_on_change(
    AromaNode *node, AromaNavigationSelectCallback callback, void *user_data)
{
    aroma_segmented_set_on_change(node, callback, user_data);
}
static inline void aroma_segmented_button_set_font(AromaNode *node,
                                                   AromaFont *font)
{
    aroma_segmented_set_font(node, font);
}
static inline bool aroma_segmented_button_setup_events(
    AromaNode *node, void (*on_redraw_callback)(void *), void *user_data)
{
    return aroma_segmented_setup_events(node, on_redraw_callback, user_data);
}
static inline void aroma_segmented_button_destroy(AromaNode *node)
{
    aroma_segmented_destroy(node);
}

#ifdef __cplusplus
}
#endif

#endif
