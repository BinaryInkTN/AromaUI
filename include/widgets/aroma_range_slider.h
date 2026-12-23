#ifndef AROMA_RANGE_SLIDER_H
#define AROMA_RANGE_SLIDER_H

/* Deprecated compatibility names.  AromaUI now has one slider widget with
 * single-value and range modes; new code should use aroma_slider.h. */
#include "aroma_slider.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef AromaSliderRangeCallback AromaRangeSliderCallback;

static inline AromaNode *aroma_range_slider_create(
    AromaNode *parent, int x, int y, int width, int height, float min_value,
    float max_value, float start_value, float end_value)
{
    return aroma_slider_create_range(parent, x, y, width, height, min_value,
                                     max_value, start_value, end_value);
}
static inline void aroma_range_slider_set_range(AromaNode *node,
                                                float start_value,
                                                float end_value)
{
    aroma_slider_set_range(node, start_value, end_value);
}
static inline void aroma_range_slider_get_range(AromaNode *node,
                                                float *start_value,
                                                float *end_value)
{
    aroma_slider_get_range(node, start_value, end_value);
}
static inline void aroma_range_slider_set_step(AromaNode *node, float step)
{
    aroma_slider_set_step(node, step);
}
static inline void aroma_range_slider_set_ticks(AromaNode *node, int ticks)
{
    aroma_slider_set_ticks(node, ticks);
}
static inline void aroma_range_slider_set_on_change(
    AromaNode *node, AromaRangeSliderCallback callback, void *user_data)
{
    aroma_slider_set_on_range_change(node, callback, user_data);
}
static inline bool aroma_range_slider_setup_events(
    AromaNode *node, void (*on_redraw_callback)(void *), void *user_data)
{
    return aroma_slider_setup_events(node, on_redraw_callback, user_data);
}
static inline void aroma_range_slider_destroy(AromaNode *node)
{
    aroma_slider_destroy(node);
}

#ifdef __cplusplus
}
#endif
#endif
