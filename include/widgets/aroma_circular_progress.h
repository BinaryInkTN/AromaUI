#ifndef AROMA_CIRCULAR_PROGRESS_H
#define AROMA_CIRCULAR_PROGRESS_H

/* Deprecated compatibility names.  AromaUI now has one progress widget with
 * linear and circular forms; new code should use aroma_progressbar.h. */
#include "aroma_progressbar.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline AromaNode *aroma_circular_progress_create(AromaNode *parent,
                                                        int x, int y,
                                                        int size,
                                                        int thickness)
{
    return aroma_progressbar_create_circular(parent, x, y, size, thickness);
}
static inline void aroma_circular_progress_set_progress(AromaNode *node,
                                                        float value)
{
    aroma_progressbar_set_progress(node, value);
}
static inline float aroma_circular_progress_get_progress(AromaNode *node)
{
    return aroma_progressbar_get_progress(node);
}
static inline void aroma_circular_progress_set_indeterminate(AromaNode *node,
                                                             bool indeterminate)
{
    aroma_progressbar_set_indeterminate(node, indeterminate);
}
static inline bool aroma_circular_progress_is_indeterminate(AromaNode *node)
{
    return aroma_progressbar_is_indeterminate(node);
}
static inline void aroma_circular_progress_set_colors(AromaNode *node,
                                                      uint32_t track_color,
                                                      uint32_t indicator_color)
{
    aroma_progressbar_set_colors(node, track_color, indicator_color);
}
static inline void aroma_circular_progress_destroy(AromaNode *node)
{
    aroma_progressbar_destroy(node);
}

#ifdef __cplusplus
}
#endif
#endif
