#ifndef AROMA_SLIDER_H
#define AROMA_SLIDER_H

#include "aroma_common.h"
#include "aroma_node.h"
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct AromaSlider AromaSlider;

typedef void (*AromaSliderRangeCallback)(AromaNode *node, float start_value,
                                         float end_value, void *user_data);

/* Single-value slider. */
AromaNode *aroma_slider_create(AromaNode *parent, int x, int y, int width,
                               int height, int min_value, int max_value,
                               int initial_value);

/* Range form of the same widget. */
AromaNode *aroma_slider_create_range(AromaNode *parent, int x, int y,
                                     int width, int height, float min_value,
                                     float max_value, float start_value,
                                     float end_value);

void aroma_slider_set_value(AromaNode *node, int value);
int aroma_slider_get_value(AromaNode *node);

void aroma_slider_set_range(AromaNode *node, float start_value,
                            float end_value);
void aroma_slider_get_range(AromaNode *node, float *start_value,
                            float *end_value);
void aroma_slider_set_step(AromaNode *node, float step);
void aroma_slider_set_ticks(AromaNode *node, int tick_count);

void aroma_slider_set_on_change(AromaNode *node,
                                bool (*callback)(AromaNode *, void *),
                                void *user_data);
void aroma_slider_set_on_range_change(AromaNode *node,
                                      AromaSliderRangeCallback callback,
                                      void *user_data);

void aroma_slider_draw(AromaNode *node, size_t window_id);
void aroma_slider_on_click(AromaNode *node, int mouse_x, int mouse_y);
void aroma_slider_on_mouse_move(AromaNode *node, int mouse_x, int mouse_y,
                                bool is_pressed);
void aroma_slider_on_mouse_release(AromaNode *node);
void aroma_slider_destroy(AromaNode *node);
bool aroma_slider_setup_events(AromaNode *node,
                               void (*on_redraw_callback)(void *),
                               void *user_data);

#ifdef __cplusplus
}
#endif
#endif
