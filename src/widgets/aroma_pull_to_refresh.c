#include "widgets/aroma_pull_to_refresh.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "widgets/aroma_container.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <string.h>

typedef struct AromaPullToRefresh {
    AromaRect rect;
    AromaNode *content;
    AromaNode *indicator;
    int threshold_px;
    float pull_px;
    float indicator_y;
    bool pulling;
    bool refreshing;
    int drag_start_y;
    int active_pointer;
    uint64_t last_ms;
    void (*on_refresh)(void *);
    void *user_data;
    AromaM3Ticker ticker;
} AromaPullToRefresh;

extern void aroma_pull_to_refresh_draw(AromaNode *node, size_t window_id);
static void pull_to_refresh_indicator_draw(AromaNode *node, size_t window_id);

static bool pull_to_refresh_indicator_hit_test(AromaNode *node, int x, int y,
                                               void *user_data)
{
    (void)node;
    (void)x;
    (void)y;
    (void)user_data;
    return false;
}

static void pull_to_refresh_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaPullToRefresh *ptr = (AromaPullToRefresh *)node->node_widget_ptr;
    m3_ticker_cancel(&ptr->ticker);
}

AromaNode *aroma_pull_to_refresh_create(AromaNode *parent, int x, int y,
                                        int width, int height)
{
    if (!parent)
        return NULL;
    AromaPullToRefresh *ptr =
        (AromaPullToRefresh *)aroma_widget_alloc(sizeof(AromaPullToRefresh));
    if (!ptr)
        return NULL;
    memset(ptr, 0, sizeof(*ptr));
    ptr->rect.x = m3_dp(x);
    ptr->rect.y = m3_dp(y);
    ptr->rect.width = width > 0 ? m3_dp(width) : m3_dp(360);
    ptr->rect.height = height > 0 ? m3_dp(height) : m3_dp(480);
    ptr->threshold_px = m3_dp(80);
    ptr->active_pointer = -1;
    ptr->last_ms = aroma_time_now_ms();

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, ptr);
    if (!node) {
        aroma_widget_free(ptr);
        return NULL;
    }
    node->destroy_cb = pull_to_refresh_cleanup;
    aroma_node_set_draw_cb(node, aroma_pull_to_refresh_draw);

    ptr->content = aroma_container_create(node, x, y, width > 0 ? width : 360,
                                          height > 0 ? height : 480);
    if (ptr->content) {
        aroma_container_set_rect(ptr->content, ptr->rect.x, ptr->rect.y,
                                 ptr->rect.width, ptr->rect.height);
        aroma_container_set_clip_children(ptr->content, true);
    }
    AromaRect *indicator_rect =
        (AromaRect *)aroma_widget_alloc(sizeof(AromaRect));
    if (indicator_rect) {
        *indicator_rect = ptr->rect;
    }
    ptr->indicator = __add_child_node(NODE_TYPE_WIDGET, node, indicator_rect);
    if (ptr->indicator) {
        aroma_node_set_draw_cb(ptr->indicator, pull_to_refresh_indicator_draw);
        aroma_node_set_hit_test_cb(ptr->indicator,
                                   pull_to_refresh_indicator_hit_test, NULL);
    }
    aroma_node_invalidate(node);
    return node;
}

AromaNode *aroma_pull_to_refresh_get_content_area(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return NULL;
    return ((AromaPullToRefresh *)node->node_widget_ptr)->content;
}

void aroma_pull_to_refresh_set_refreshing(AromaNode *node, bool refreshing)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaPullToRefresh *ptr = (AromaPullToRefresh *)node->node_widget_ptr;
    ptr->refreshing = refreshing;
    if (refreshing) {
        ptr->pull_px = (float)ptr->threshold_px;
        if (ptr->indicator_y < (float)m3_dp(16))
            ptr->indicator_y = (float)m3_dp(16);
    } else {
        ptr->pull_px = 0.0f;
    }
    ptr->last_ms = aroma_time_now_ms();
    m3_ticker_set(&ptr->ticker, node, refreshing || ptr->indicator_y > 0.5f);
    aroma_node_invalidate(node);
}

bool aroma_pull_to_refresh_is_refreshing(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaPullToRefresh *)node->node_widget_ptr)->refreshing;
}

void aroma_pull_to_refresh_set_threshold(AromaNode *node, int threshold_dp)
{
    if (!node || !node->node_widget_ptr || threshold_dp <= 0)
        return;
    ((AromaPullToRefresh *)node->node_widget_ptr)->threshold_px =
        m3_dp(threshold_dp);
}

void aroma_pull_to_refresh_set_on_refresh(AromaNode *node,
                                          void (*callback)(void *),
                                          void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaPullToRefresh *ptr = (AromaPullToRefresh *)node->node_widget_ptr;
    ptr->on_refresh = callback;
    ptr->user_data = user_data;
}

static float ptr_apply_drag(AromaPullToRefresh *ptr, int dy)
{
    if (dy <= 0)
        return 0.0f;
    float t = (float)ptr->threshold_px;
    if (t < 1.0f)
        t = 1.0f;
    float d = (float)dy;
    if (d <= t)
        return d;
    float extra = d - t;
    return t + extra / (1.0f + extra / (t * 0.8f));
}

static void ptr_begin_drag(AromaPullToRefresh *ptr, int y)
{
    ptr->pulling = true;
    ptr->drag_start_y = y;
}

static bool ptr_move_drag(AromaNode *node, AromaPullToRefresh *ptr, int y)
{
    int dy = y - ptr->drag_start_y;
    if (dy < m3_dp(8) && ptr->pull_px <= 0.0f)
        return false;
    ptr->pull_px = ptr_apply_drag(ptr, dy);
    ptr->indicator_y = ptr->pull_px * 0.65f;
    aroma_node_invalidate(node);
    return true;
}

static void ptr_end_drag(AromaNode *node, AromaPullToRefresh *ptr)
{
    if (!ptr->pulling)
        return;
    ptr->pulling = false;
    if (ptr->pull_px >= (float)ptr->threshold_px) {
        ptr->refreshing = true;
        m3_ticker_set(&ptr->ticker, node, true);
        if (ptr->on_refresh)
            ptr->on_refresh(ptr->user_data);
    } else {
        ptr->pull_px = 0.0f;
        m3_ticker_set(&ptr->ticker, node, true);
    }
    aroma_node_invalidate(node);
}

static bool ptr_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaPullToRefresh *ptr =
        (AromaPullToRefresh *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    if (event->event_type == EVENT_TYPE_TOUCH_UP &&
        event->data.touch.x == -1 && event->data.touch.y == -1) {
        if (ptr->active_pointer == event->data.touch.id) {
            ptr->active_pointer = -1;
            ptr->pulling = false;
            ptr->pull_px = 0.0f;
            ptr->indicator_y = 0.0f;
            aroma_node_invalidate(event->target_node);
            m3_request_redraw(user_data);
        }
        return false;
    }
    m3_adjust_for_scroll(event->target_node, &x, &y);

    bool inside = m3_point_in_rect(x, y, ptr->rect.x, ptr->rect.y,
                                   ptr->rect.width, ptr->rect.height);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_CLICK:
        if (inside && !ptr->refreshing) {
            ptr_begin_drag(ptr, y);
        }
        break;
    case EVENT_TYPE_MOUSE_MOVE:
        if (ptr->pulling && !ptr->refreshing) {
            changed = ptr_move_drag(event->target_node, ptr, y);
        }
        break;
    case EVENT_TYPE_MOUSE_RELEASE:
        if (ptr->pulling) {
            ptr_end_drag(event->target_node, ptr);
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_DOWN:
        if (inside && ptr->active_pointer == -1 && !ptr->refreshing) {
            ptr->active_pointer = event->data.touch.id;
            ptr_begin_drag(ptr, y);
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (ptr->active_pointer == event->data.touch.id && ptr->pulling &&
            !ptr->refreshing) {
            changed = ptr_move_drag(event->target_node, ptr, y);
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (ptr->active_pointer == event->data.touch.id) {
            ptr->active_pointer = -1;
            if (ptr->pulling) {
                ptr_end_drag(event->target_node, ptr);
                changed = true;
            }
        }
        break;
    default:
        break;
    }

    if (changed)
        m3_request_redraw(user_data);
    return changed;
}

bool aroma_pull_to_refresh_setup_events(AromaNode *node,
                                        void (*on_redraw_callback)(void *),
                                        void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, ptr_event, ud, 75);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, ptr_event, ud, 75);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, ptr_event, ud, 75);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, ptr_event, ud, 75);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, ptr_event, ud, 75);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, ptr_event, ud, 75);
    return true;
}

void aroma_pull_to_refresh_draw(AromaNode *node, size_t window_id)
{
    (void)window_id;
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaPullToRefresh *ptr = (AromaPullToRefresh *)node->node_widget_ptr;

    if (ptr->indicator && ptr->indicator->node_widget_ptr)
        *(AromaRect *)ptr->indicator->node_widget_ptr = ptr->rect;

    uint64_t now = aroma_time_now_ms();
    float dt = ptr->last_ms ? (float)(now - ptr->last_ms) / 1000.0f : 0.016f;
    ptr->last_ms = now;
    if (dt > 0.05f)
        dt = 0.05f;

    if (!ptr->pulling) {
        float target_y = ptr->refreshing ? (float)m3_dp(52) : 0.0f;
        float factor = 1.0f - expf(-16.0f * dt);
        ptr->indicator_y += (target_y - ptr->indicator_y) * factor;
        if (fabsf(target_y - ptr->indicator_y) < 0.5f)
            ptr->indicator_y = target_y;
    }

    bool animating = ptr->refreshing ||
                     (!ptr->pulling && ptr->indicator_y > 0.5f);
    m3_ticker_set(&ptr->ticker, node, animating);

    if (ptr->content) {
        aroma_container_set_rect(ptr->content, ptr->rect.x, ptr->rect.y,
                                 ptr->rect.width, ptr->rect.height);
    }
}

static void pull_to_refresh_indicator_draw(AromaNode *ind, size_t window_id)
{
    if (!ind || !ind->parent_node || !ind->parent_node->node_widget_ptr)
        return;
    AromaNode *node = ind->parent_node;
    if (aroma_node_is_hidden(node))
        return;
    AromaPullToRefresh *ptr = (AromaPullToRefresh *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    bool active = ptr->refreshing || ptr->pulling || ptr->indicator_y > 0.5f;
    if (!active)
        return;

    AromaTheme theme = m3_theme();
    int pill = m3_dp(40);
    int cx = ptr->rect.x + ptr->rect.width / 2;
    int cy = ptr->rect.y - pill / 2 + (int)(ptr->indicator_y + 0.5f);
    int px = cx - pill / 2;
    int py = cy - pill / 2;
    float frac = ptr->threshold_px > 0
                     ? m3_clampf(ptr->pull_px / (float)ptr->threshold_px, 0.0f, 1.0f)
                     : 1.0f;
    float alpha = ptr->refreshing ? 1.0f : m3_clampf(frac * 1.6f, 0.0f, 1.0f);

    AromaM3ClipState clip;
    m3_push_clip(node, ptr->rect.x, ptr->rect.y, ptr->rect.width,
                 ptr->rect.height, &clip);

    m3_draw_shadow(window_id, px, py, pill, pill, pill * 0.5f, 2.0f * alpha);
    gfx->fill_rectangle(window_id, px, py, pill, pill,
                        m3_alpha(m3_surface_container_high(), alpha),
                        true, pill * 0.5f);

    if (gfx->draw_arc) {
        uint64_t now = aroma_time_now_ms();
        int arc_r = m3_dp(10);
        int thick = m3_dp(3);
        uint32_t color = m3_alpha(theme.colors.primary, alpha);
        if (ptr->refreshing) {
            float t = (float)(now % 1000000u) / 1000.0f;
            float rot = fmodf(t * 2.1f, AROMA_M3_TAU);
            float sweep = (0.42f + 0.28f * (0.5f + 0.5f * sinf(t * 2.8f))) *
                          AROMA_M3_TAU;
            gfx->draw_arc(window_id, cx, cy, arc_r, rot, rot + sweep, color,
                          thick);
        } else if (frac > 0.05f) {
            float start = -AROMA_M3_PI * 0.5f + frac * AROMA_M3_PI * 0.8f;
            float end = start + frac * AROMA_M3_TAU * 0.78f;
            gfx->draw_arc(window_id, cx, cy, arc_r, start, end, color, thick);
            if (gfx->draw_line) {
                float tip_x = (float)cx + cosf(end) * (float)arc_r;
                float tip_y = (float)cy + sinf(end) * (float)arc_r;
                float back = (float)m3_dp(4);
                gfx->draw_line(window_id, (int)tip_x, (int)tip_y,
                               (int)(tip_x - cosf(end - 0.7f) * back),
                               (int)(tip_y - sinf(end - 0.7f) * back),
                               color, m3_dp_f(2), true);
            }
        }
    }

    m3_pop_clip(&clip);
}

void aroma_pull_to_refresh_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
