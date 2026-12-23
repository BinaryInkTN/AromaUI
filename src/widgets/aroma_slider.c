#include "widgets/aroma_slider.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "core/aroma_node.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct AromaSlider {
    AromaRect rect;
    float min_value;
    float max_value;
    float start_value;
    float end_value;
    float step;
    int tick_count;
    int hover_thumb;
    int active_thumb;
    bool dragging;
    int active_pointer;
    float hover_mix[2];
    float press_mix[2];
    uint64_t last_ms;
    AromaSliderRangeCallback on_change;
    void *user_data;
    bool (*legacy_on_change)(AromaNode *, void *);
    void *legacy_user_data;
    bool is_range;
    AromaM3Ticker ticker;
} AromaSlider;

static void slider_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    m3_ticker_cancel(&slider->ticker);
}

static float slider_snap(AromaSlider *slider, float value)
{
    if (slider->max_value <= slider->min_value)
        return slider->min_value;
    value = m3_clampf(value, slider->min_value, slider->max_value);
    if (slider->step > 0.0f) {
        float steps = (value - slider->min_value) / slider->step;
        value = slider->min_value + roundf(steps) * slider->step;
        value = m3_clampf(value, slider->min_value, slider->max_value);
    }
    return value;
}

static void slider_update_accessibility(AromaNode *node, AromaSlider *slider)
{
    char value[AROMA_ACCESSIBILITY_VALUE_MAX];
    if (slider->is_range)
        snprintf(value, sizeof(value), "%.6g - %.6g", slider->start_value,
                 slider->end_value);
    else
        snprintf(value, sizeof(value), "%.6g", slider->start_value);
    aroma_node_set_accessibility_value(node, value);
    aroma_node_set_accessibility_range(node, slider->min_value,
                                       slider->max_value, slider->start_value,
                                       slider->step);
}

AromaNode *aroma_slider_create_range(AromaNode *parent, int x, int y,
                                     int width, int height,
                                     float min_value, float max_value,
                                     float start_value, float end_value)
{
    if (!parent)
        return NULL;
    if (max_value <= min_value)
        max_value = min_value + 1.0f;
    AromaSlider *slider =
        (AromaSlider *)aroma_widget_alloc(sizeof(AromaSlider));
    if (!slider)
        return NULL;
    memset(slider, 0, sizeof(*slider));
    slider->rect.x = m3_dp(x);
    slider->rect.y = m3_dp(y);
    slider->rect.width = width > 0 ? m3_dp(width) : m3_dp(200);
    slider->rect.height = height > 0 ? m3_dp(height) : m3_dp(48);
    slider->min_value = min_value;
    slider->max_value = max_value;
    slider->is_range = true;
    slider->hover_thumb = -1;
    slider->active_thumb = -1;
    slider->active_pointer = -1;
    slider->last_ms = aroma_time_now_ms();
    if (start_value > end_value) {
        float tmp = start_value;
        start_value = end_value;
        end_value = tmp;
    }
    slider->start_value = m3_clampf(start_value, min_value, max_value);
    slider->end_value = m3_clampf(end_value, min_value, max_value);
    if (slider->start_value > slider->end_value) {
        float tmp = slider->start_value;
        slider->start_value = slider->end_value;
        slider->end_value = tmp;
    }

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, slider);
    if (!node) {
        aroma_widget_free(slider);
        return NULL;
    }
    node->destroy_cb = slider_cleanup;
    aroma_node_set_draw_cb(node, aroma_slider_draw);
    aroma_node_set_accessibility_role(node, AROMA_ACCESSIBILITY_ROLE_SLIDER);
    slider_update_accessibility(node, slider);
    aroma_node_invalidate(node);
    return node;
}

/* Original single-value slider.  It uses the same implementation and layout
 * as the range slider with both ends pinned to one value. */
AromaNode *aroma_slider_create(AromaNode *parent, int x, int y, int width,
                               int height, int min_value, int max_value,
                               int initial_value)
{
    if (!parent || width <= 0 || height <= 0 || min_value >= max_value)
        return NULL;
    float initial = (float)initial_value;
    if (initial < (float)min_value) initial = (float)min_value;
    if (initial > (float)max_value) initial = (float)max_value;
    AromaNode *node = aroma_slider_create_range(
        parent, x, y, width, height, (float)min_value, (float)max_value,
        initial, initial);
    if (!node || !node->node_widget_ptr)
        return node;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    slider->is_range = false;
    slider->start_value = initial;
    slider->end_value = initial;
    slider->active_thumb = 0;
    slider_update_accessibility(node, slider);
    return node;
}

void aroma_slider_set_value(AromaNode *node, int value)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    float v = (float)value;
    if (v < slider->min_value) v = slider->min_value;
    if (v > slider->max_value) v = slider->max_value;
    if (!slider->is_range) {
        if (v == slider->start_value)
            return;
        slider->start_value = v;
        slider->end_value = v;
        slider->active_thumb = 0;
        slider_update_accessibility(node, slider);
        if (slider->legacy_on_change)
            slider->legacy_on_change(node, slider->legacy_user_data);
        aroma_node_invalidate(node);
        return;
    }
    slider->start_value = slider_snap(slider, v);
    slider->end_value = slider->start_value;
    slider_update_accessibility(node, slider);
    aroma_node_invalidate(node);
}

int aroma_slider_get_value(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return 0;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    return (int)lroundf(slider->start_value);
}

void aroma_slider_set_on_change(AromaNode *node,
                                bool (*callback)(AromaNode *, void *),
                                void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    slider->legacy_on_change = callback;
    slider->legacy_user_data = user_data;
}

void aroma_slider_set_range(AromaNode *node, float start_value,
                                  float end_value)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    if (start_value > end_value) {
        float tmp = start_value;
        start_value = end_value;
        end_value = tmp;
    }
    slider->start_value = slider_snap(slider, start_value);
    slider->end_value = slider_snap(slider, end_value);
    if (slider->start_value > slider->end_value) {
        float tmp = slider->start_value;
        slider->start_value = slider->end_value;
        slider->end_value = tmp;
    }
    slider_update_accessibility(node, slider);
    aroma_node_invalidate(node);
}

void aroma_slider_get_range(AromaNode *node, float *start_value,
                                  float *end_value)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    if (start_value)
        *start_value = slider->start_value;
    if (end_value)
        *end_value = slider->end_value;
}

void aroma_slider_set_step(AromaNode *node, float step)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    slider->step = step > 0.0f ? step : 0.0f;
    slider_update_accessibility(node, slider);
    aroma_node_invalidate(node);
}

void aroma_slider_set_ticks(AromaNode *node, int tick_count)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    slider->tick_count = tick_count > 1 ? tick_count : 0;
    aroma_node_invalidate(node);
}

void aroma_slider_set_on_range_change(AromaNode *node,
                                      AromaSliderRangeCallback callback,
                                      void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    slider->on_change = callback;
    slider->user_data = user_data;
}

static int slider_thumb_radius(AromaSlider *slider)
{
    int radius = slider->rect.height / 4;
    if (radius > m3_dp(12))
        radius = m3_dp(12);
    if (radius < m3_dp(8))
        radius = m3_dp(8);
    return radius;
}

static int slider_track_x(AromaSlider *slider)
{
    return slider->rect.x + slider_thumb_radius(slider);
}

static int slider_track_w(AromaSlider *slider)
{
    return slider->rect.width - slider_thumb_radius(slider) * 2;
}

static float slider_value_to_x(AromaSlider *slider, float value)
{
    if (slider->max_value <= slider->min_value)
        return (float)slider_track_x(slider);
    float t = (value - slider->min_value) / (slider->max_value - slider->min_value);
    return (float)slider_track_x(slider) + t * (float)slider_track_w(slider);
}

static float slider_x_to_value(AromaSlider *slider, int x)
{
    int tx = slider_track_x(slider);
    int tw = slider_track_w(slider);
    if (tw <= 0)
        return slider->min_value;
    float t = (float)(x - tx) / (float)tw;
    t = m3_clampf(t, 0.0f, 1.0f);
    return slider->min_value + t * (slider->max_value - slider->min_value);
}

static int slider_nearest_thumb(AromaSlider *slider, int x)
{
    if (!slider->is_range)
        return 0;
    float start_x = slider_value_to_x(slider, slider->start_value);
    float end_x = slider_value_to_x(slider, slider->end_value);
    float ds = fabsf((float)x - start_x);
    float de = fabsf((float)x - end_x);
    return de < ds ? 1 : 0;
}

static bool slider_event_inside(AromaSlider *slider, int x, int y)
{
    int pad = m3_dp(8);
    return m3_point_in_rect(x, y, slider->rect.x - pad, slider->rect.y - pad,
                            slider->rect.width + pad * 2,
                            slider->rect.height + pad * 2);
}

static void slider_update_value(AromaNode *node, AromaSlider *slider,
                               int thumb, int x, void *user_data)
{
    float v = slider_snap(slider, slider_x_to_value(slider, x));
    bool changed = false;
    if (!slider->is_range) {
        if (v != slider->start_value) {
            slider->start_value = v;
            slider->end_value = v;
            changed = true;
        }
    } else if (thumb == 0) {
        if (v > slider->end_value)
            v = slider->end_value;
        if (v != slider->start_value) {
            slider->start_value = v;
            changed = true;
        }
    } else {
        if (v < slider->start_value)
            v = slider->start_value;
        if (v != slider->end_value) {
            slider->end_value = v;
            changed = true;
        }
    }
    if (changed) {
        slider_update_accessibility(node, slider);
        if (slider->on_change)
            slider->on_change(node, slider->start_value, slider->end_value,
                              slider->user_data);
        if (slider->legacy_on_change)
            slider->legacy_on_change(node, slider->legacy_user_data);
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
    }
}

static bool slider_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSlider *slider =
        (AromaSlider *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);
    bool inside = slider_event_inside(slider, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (slider->dragging) {
            slider_update_value(event->target_node, slider, slider->active_thumb,
                               x, user_data);
            return true;
        }
        int hover = inside ? slider_nearest_thumb(slider, x) : -1;
        if (slider->hover_thumb != hover) {
            slider->hover_thumb = hover;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (slider->hover_thumb != -1) { slider->hover_thumb = -1; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (inside) {
            slider->dragging = true;
            slider->active_thumb = slider_nearest_thumb(slider, x);
            slider->hover_thumb = slider->active_thumb;
            slider_update_value(event->target_node, slider, slider->active_thumb,
                               x, user_data);
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_RELEASE:
        if (slider->dragging || slider->active_thumb != -1) {
            slider->dragging = false;
            slider->active_thumb = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_DOWN:
        if (inside && slider->active_pointer == -1) {
            slider->active_pointer = event->data.touch.id;
            slider->dragging = true;
            slider->active_thumb = slider_nearest_thumb(slider, x);
            slider->hover_thumb = slider->active_thumb;
            slider_update_value(event->target_node, slider, slider->active_thumb,
                               x, user_data);
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (slider->active_pointer == event->data.touch.id && slider->dragging) {
            slider_update_value(event->target_node, slider, slider->active_thumb,
                               x, user_data);
            return true;
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (slider->active_pointer == event->data.touch.id) {
            slider->active_pointer = -1;
            slider->dragging = false;
            slider->active_thumb = -1;
            slider->hover_thumb = -1;
            changed = true;
        }
        break;
    default:
        break;
    }

    if (changed) {
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
    }
    return changed;
}

bool aroma_slider_setup_events(AromaNode *node,
                                     void (*on_redraw_callback)(void *),
                                     void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, slider_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, slider_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, slider_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, slider_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, slider_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, slider_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, slider_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, slider_event, ud, 80);
    return true;
}

void aroma_slider_on_click(AromaNode *node, int mouse_x, int mouse_y)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    if (!slider_event_inside(slider, mouse_x, mouse_y))
        return;
    slider->dragging = true;
    slider->active_thumb = slider_nearest_thumb(slider, mouse_x);
    slider->hover_thumb = slider->active_thumb;
    slider_update_value(node, slider, slider->active_thumb, mouse_x, NULL);
    aroma_node_invalidate(node);
}

void aroma_slider_on_mouse_move(AromaNode *node, int mouse_x, int mouse_y,
                                bool is_pressed)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    bool inside = slider_event_inside(slider, mouse_x, mouse_y);
    if (slider->dragging || is_pressed) {
        slider_update_value(node, slider, slider->active_thumb, mouse_x, NULL);
        return;
    }
    int hover = inside ? slider_nearest_thumb(slider, mouse_x) : -1;
    if (hover != slider->hover_thumb) {
        slider->hover_thumb = hover;
        aroma_node_invalidate(node);
    }
}

void aroma_slider_on_mouse_release(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    if (slider->dragging || slider->active_thumb != -1) {
        slider->dragging = false;
        slider->active_thumb = -1;
        aroma_node_invalidate(node);
    }
}

void aroma_slider_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaSlider *slider = (AromaSlider *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    float dt = m3_frame_dt(&slider->last_ms);
    bool animating = false;
    int thumb_count = slider->is_range ? 2 : 1;
    for (int thumb = 0; thumb < thumb_count; ++thumb) {
        bool hovered = slider->hover_thumb == thumb ||
                       slider->active_thumb == thumb;
        bool pressed = slider->active_thumb == thumb;
        animating |= m3_approach(&slider->hover_mix[thumb],
                                 hovered ? 1.0f : 0.0f, dt, 22.0f);
        animating |= m3_approach(&slider->press_mix[thumb],
                                 pressed ? 1.0f : 0.0f, dt, 26.0f);
    }
    m3_ticker_set(&slider->ticker, node, animating);

    AromaTheme theme = m3_theme();
    uint32_t active_color = theme.colors.primary;
    uint32_t inactive_color = m3_surface_container(5);
    uint32_t thumb_color = theme.colors.primary;
    int radius = slider_thumb_radius(slider);
    int track_x = slider_track_x(slider);
    int track_w = slider_track_w(slider);
    int cy = slider->rect.y + slider->rect.height / 2;
    int track_h = m3_dp(4);
    if (track_h > slider->rect.height / 3)
        track_h = slider->rect.height / 3;
    if (track_h < m3_dp(2))
        track_h = m3_dp(2);

    if (track_w > 0) {
        gfx->fill_rectangle(window_id, track_x, cy - track_h / 2, track_w,
                            track_h, inactive_color, true, track_h * 0.5f);
        float sx = slider->is_range
                       ? slider_value_to_x(slider, slider->start_value)
                       : (float)track_x;
        float ex = slider_value_to_x(slider, slider->start_value);
        if (ex > sx) {
            gfx->fill_rectangle(window_id, (int)(sx + 0.5f),
                                cy - track_h / 2, (int)(ex - sx + 0.5f),
                                track_h, active_color, true, track_h * 0.5f);
        }

        if (slider->tick_count > 1) {
            uint32_t active_tick = m3_alpha(m3_on_color(active_color), 0.55f);
            uint32_t inactive_tick = m3_outline_variant();
            for (int i = 0; i < slider->tick_count; ++i) {
                float t = (float)i / (float)(slider->tick_count - 1);
                int tx = track_x + (int)(t * (float)track_w + 0.5f);
                bool in_active = ((float)tx >= sx && (float)tx <= ex);
                int d = m3_dp(2);
                gfx->fill_rectangle(window_id, tx - d / 2, cy - d / 2, d, d,
                                    in_active ? active_tick : inactive_tick,
                                    true, d * 0.5f);
            }
        }
    }

    int start_x = (int)(slider_value_to_x(slider, slider->start_value) + 0.5f);
    int end_x = (int)(slider_value_to_x(slider, slider->end_value) + 0.5f);
    for (int thumb = 0; thumb < thumb_count; ++thumb) {
        int tx = thumb == 0 ? start_x : end_x;
        float hover_mix = slider->hover_mix[thumb];
        float press_mix = slider->press_mix[thumb];
        int r = radius + (int)(m3_dp_f(1.0f) * hover_mix +
                               m3_dp_f(1.0f) * press_mix + 0.5f);
        int halo_pad = m3_dp(4) + (int)(m3_dp_f(2.0f) * press_mix + 0.5f);
        if (hover_mix > 0.002f || press_mix > 0.002f) {
            uint32_t halo = m3_alpha(thumb_color,
                                     0.10f * hover_mix + 0.04f * press_mix);
            gfx->fill_rectangle(window_id, tx - r - halo_pad,
                                cy - r - halo_pad,
                                (r + halo_pad) * 2, (r + halo_pad) * 2, halo,
                                true, (float)(r + halo_pad));
        }
        m3_draw_shadow(window_id, tx - r, cy - r, r * 2, r * 2, (float)r,
                       1.5f + press_mix * 1.5f);
        gfx->fill_rectangle(window_id, tx - r, cy - r, r * 2, r * 2,
                            thumb_color, true, (float)r);
    }
}

void aroma_slider_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
