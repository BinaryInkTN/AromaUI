#ifndef AROMA_SEGMENTED_H
#define AROMA_SEGMENTED_H

#include "aroma_common.h"
#include "aroma_font.h"
#include "aroma_node.h"
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define AROMA_SEGMENTED_MAX 8
#define AROMA_SEGMENT_LABEL_MAX 32

#ifndef AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
#define AROMA_NAVIGATION_SELECT_CALLBACK_DEFINED
typedef void (*AromaNavigationSelectCallback)(AromaNode *node, int index,
                                              void *user_data);
#endif

typedef struct AromaSegmented AromaSegmented;

/* Single-select segmented control (the original AromaUI shape). */
AromaNode *aroma_segmented_create(AromaNode *parent, int x, int y, int width,
                                  int height, const char **labels, int count);

/* Extended form used by Material and other themed surfaces.  A single
 * implementation backs both entry points; multi_select is a behavior flag,
 * not a separate widget type. */
AromaNode *aroma_segmented_create_ex(AromaNode *parent, int x, int y, int width,
                                     int height, const char *const *labels,
                                     int count, bool multi_select);

void aroma_segmented_set_icon(AromaNode *seg_node, int index,
                              const char *icon, AromaFont *icon_font);
void aroma_segmented_set_item_selected(AromaNode *seg_node, int index,
                                       bool selected);
bool aroma_segmented_is_item_selected(AromaNode *seg_node, int index);

void aroma_segmented_set_selected(AromaNode *seg_node, int index);
int aroma_segmented_get_selected(AromaNode *seg_node);

void aroma_segmented_set_on_change(AromaNode *seg_node,
                                   AromaNavigationSelectCallback callback,
                                   void *user_data);

void aroma_segmented_set_font(AromaNode *seg_node, AromaFont *font);

bool aroma_segmented_setup_events(AromaNode *seg_node,
                                  void (*on_redraw_callback)(void *),
                                  void *user_data);

void aroma_segmented_draw(AromaNode *seg_node, size_t window_id);
void aroma_segmented_destroy(AromaNode *seg_node);
#ifdef __cplusplus
}
#endif
#endif
