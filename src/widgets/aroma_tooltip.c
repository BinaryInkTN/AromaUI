#include "widgets/aroma_tooltip.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define AROMA_TOOLTIP_ACTION_MAX 2

typedef struct AromaTooltipAction {
    char label[64];
    void (*callback)(void *);
    void *user_data;
    bool hovered;
    bool pressed;
    float hover_mix;
    float press_mix;
} AromaTooltipAction;

typedef struct AromaTooltip {
    /* The node rect spans the overlay so taps outside the bubble can dismiss
     * it; the visible bubble and its actions live in `box`. */
    AromaRect rect;
    AromaRect box;
    bool has_anchor;
    AromaRect anchor;
    AromaTooltipPlacement placement;
    char title[160];
    char text[512];
    AromaFont *font;
    AromaTooltipAction actions[AROMA_TOOLTIP_ACTION_MAX];
    int action_count;
    int pressed_action;
    int active_pointer;
    bool visible;
    bool closing;
    float progress;
    uint64_t last_ms;
    bool dismiss_on_outside;
    void (*on_dismiss)(void *);
    void *dismiss_user_data;
    AromaM3Ticker ticker;
} AromaTooltip;

static void tooltip_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    m3_ticker_cancel(&tip->ticker);
}

static void tooltip_recompute_rect(AromaTooltip *tip, AromaNode *parent)
{
    if (!tip)
        return;

    AromaRect bounds;
    m3_overlay_bounds(parent, &bounds);
    if (bounds.width > 0 && bounds.height > 0)
        tip->rect = bounds;

    int w = tip->box.width > 0 ? tip->box.width : m3_dp(280);
    int h = m3_dp(24);
    if (tip->title[0])
        h += m3_dp(28);
    if (tip->text[0]) {
        int len = (int)strlen(tip->text);
        int chars_per_line = (w - m3_dp(32)) / m3_dp(7);
        if (chars_per_line < 12)
            chars_per_line = 12;
        int lines = (len + chars_per_line - 1) / chars_per_line;
        if (lines < 1)
            lines = 1;
        if (lines > 5)
            lines = 5;
        h += lines * m3_dp(20) + m3_dp(4);
    }
    if (tip->action_count > 0)
        h += m3_dp(44);
    if (h < m3_dp(48))
        h = m3_dp(48);
    tip->box.width = w;
    tip->box.height = h;

    if (tip->has_anchor) {
        int gap = m3_dp(8);
        int tx = tip->anchor.x;
        int ty = tip->anchor.y;
        switch (tip->placement) {
        case AROMA_TOOLTIP_TOP:
            tx = tip->anchor.x + (tip->anchor.width - w) / 2;
            ty = tip->anchor.y - h - gap;
            break;
        case AROMA_TOOLTIP_BOTTOM:
            tx = tip->anchor.x + (tip->anchor.width - w) / 2;
            ty = tip->anchor.y + tip->anchor.height + gap;
            break;
        case AROMA_TOOLTIP_LEFT:
            tx = tip->anchor.x - w - gap;
            ty = tip->anchor.y + (tip->anchor.height - h) / 2;
            break;
        case AROMA_TOOLTIP_RIGHT:
            tx = tip->anchor.x + tip->anchor.width + gap;
            ty = tip->anchor.y + (tip->anchor.height - h) / 2;
            break;
        }
        int margin = m3_dp(8);
        if (bounds.width > w + margin * 2) {
            if (tx < bounds.x + margin)
                tx = bounds.x + margin;
            if (tx + w > bounds.x + bounds.width - margin)
                tx = bounds.x + bounds.width - margin - w;
        }
        if (bounds.height > h + margin * 2) {
            if (ty < bounds.y + margin)
                ty = bounds.y + margin;
            if (ty + h > bounds.y + bounds.height - margin)
                ty = bounds.y + bounds.height - margin - h;
        }
        tip->box.x = tx;
        tip->box.y = ty;
    }
}

static bool tooltip_hit_test(AromaNode *node, int x, int y, void *user_data)
{
    (void)user_data;
    if (!node || !node->node_widget_ptr)
        return false;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    if (!tip->visible || tip->closing)
        return false;
    if (m3_point_in_rect(x, y, tip->box.x, tip->box.y,
                         tip->box.width, tip->box.height))
        return true;
    return tip->dismiss_on_outside;
}

AromaNode *aroma_tooltip_create_ex(AromaNode *parent, int x, int y, int width,
                                     const char *title, const char *text)
{
    if (!parent)
        return NULL;
    AromaTooltip *tip =
        (AromaTooltip *)aroma_widget_alloc(sizeof(AromaTooltip));
    if (!tip)
        return NULL;
    memset(tip, 0, sizeof(*tip));
    tip->box.x = m3_dp(x);
    tip->box.y = m3_dp(y);
    tip->box.width = width > 0 ? m3_dp(width) : m3_dp(280);
    tip->pressed_action = -1;
    tip->active_pointer = -1;
    tip->dismiss_on_outside = true;
    tip->last_ms = aroma_time_now_ms();
    snprintf(tip->title, sizeof(tip->title), "%s", title ? title : "");
    snprintf(tip->text, sizeof(tip->text), "%s", text ? text : "");
    tooltip_recompute_rect(tip, parent);

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, tip);
    if (!node) {
        aroma_widget_free(tip);
        return NULL;
    }
    node->destroy_cb = tooltip_cleanup;
    aroma_node_set_draw_cb(node, aroma_tooltip_draw);
    aroma_node_set_hit_test_cb(node, tooltip_hit_test, NULL);
    aroma_node_set_hidden(node, true);
    return node;
}

void aroma_tooltip_set_title(AromaNode *node, const char *title)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    snprintf(tip->title, sizeof(tip->title), "%s", title ? title : "");
    tooltip_recompute_rect(tip, node->parent_node);
    aroma_node_invalidate(node);
}

void aroma_tooltip_set_text(AromaNode *node, const char *text)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    snprintf(tip->text, sizeof(tip->text), "%s", text ? text : "");
    tooltip_recompute_rect(tip, node->parent_node);
    aroma_node_invalidate(node);
}

void aroma_tooltip_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaTooltip *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_tooltip_set_anchor(AromaNode *node, int x, int y,
                                   int width, int height,
                                   AromaTooltipPlacement placement)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    tip->has_anchor = true;
    tip->anchor.x = m3_dp(x);
    tip->anchor.y = m3_dp(y);
    tip->anchor.width = width > 0 ? m3_dp(width) : 0;
    tip->anchor.height = height > 0 ? m3_dp(height) : 0;
    tip->placement = placement;
    tooltip_recompute_rect(tip, node->parent_node);
    aroma_node_invalidate(node);
}

bool aroma_tooltip_add_action(AromaNode *node, const char *label,
                                   void (*callback)(void *), void *user_data)
{
    if (!node || !node->node_widget_ptr || !label || !*label)
        return false;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    if (tip->action_count >= AROMA_TOOLTIP_ACTION_MAX)
        return false;
    AromaTooltipAction *action = &tip->actions[tip->action_count++];
    memset(action, 0, sizeof(*action));
    snprintf(action->label, sizeof(action->label), "%s", label);
    action->callback = callback;
    action->user_data = user_data;
    tooltip_recompute_rect(tip, node->parent_node);
    aroma_node_invalidate(node);
    return true;
}

void aroma_tooltip_set_dismiss_on_outside(AromaNode *node, bool dismiss)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaTooltip *)node->node_widget_ptr)->dismiss_on_outside = dismiss;
}

void aroma_tooltip_set_on_dismiss(AromaNode *node,
                                       void (*callback)(void *),
                                       void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    tip->on_dismiss = callback;
    tip->dismiss_user_data = user_data;
}

void aroma_tooltip_show_now(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    tooltip_recompute_rect(tip, node->parent_node);
    if (aroma_node_is_hidden(node))
        tip->progress = 0.0f;
    tip->visible = true;
    tip->closing = false;
    tip->last_ms = aroma_time_now_ms();
    aroma_node_set_hidden(node, false);
    m3_ticker_set(&tip->ticker, node, true);
    aroma_node_invalidate(node);
}

static void tooltip_dismiss(AromaNode *node, AromaTooltip *tip,
                                 bool notify)
{
    if (!tip->visible && (aroma_node_is_hidden(node) || tip->closing))
        return;
    if (notify && tip->on_dismiss)
        tip->on_dismiss(tip->dismiss_user_data);
    tip->visible = false;
    if (aroma_node_is_hidden(node))
        return;
    tip->closing = true;
    tip->last_ms = aroma_time_now_ms();
    m3_ticker_set(&tip->ticker, node, true);
    aroma_node_invalidate(node);
}

void aroma_tooltip_hide(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    tooltip_dismiss(node, tip, false);
}

bool aroma_tooltip_is_visible(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaTooltip *)node->node_widget_ptr)->visible;
}

static void tooltip_action_rects(AromaTooltip *tip, int *ax, int *ay,
                                      int *aw, int *ah)
{
    int btn_h = m3_dp(36);
    int y = tip->box.y + tip->box.height - m3_dp(12) - btn_h;
    int x = tip->box.x + m3_dp(12);
    for (int i = 0; i < tip->action_count; ++i) {
        float tw = m3_text_width(0, tip->font, tip->actions[i].label, 0.85f);
        int w = (int)(tw + 0.5f) + m3_dp(20);
        if (w < m3_dp(64))
            w = m3_dp(64);
        if (ax) ax[i] = x;
        if (ay) ay[i] = y;
        if (aw) aw[i] = w;
        if (ah) ah[i] = btn_h;
        x += w + m3_dp(8);
    }
}

static int tooltip_action_at(AromaTooltip *tip, int x, int y)
{
    if (tip->action_count <= 0)
        return -1;
    int ax[AROMA_TOOLTIP_ACTION_MAX];
    int ay[AROMA_TOOLTIP_ACTION_MAX];
    int aw[AROMA_TOOLTIP_ACTION_MAX];
    int ah[AROMA_TOOLTIP_ACTION_MAX];
    tooltip_action_rects(tip, ax, ay, aw, ah);
    for (int i = 0; i < tip->action_count; ++i) {
        if (m3_point_in_rect(x, y, ax[i], ay[i], aw[i], ah[i]))
            return i;
    }
    return -1;
}

static bool tooltip_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaTooltip *tip =
        (AromaTooltip *)event->target_node->node_widget_ptr;
    if (!tip->visible)
        return false;
    if (event->event_type == EVENT_TYPE_BACK_PRESS)
    {
        tooltip_dismiss(event->target_node, tip, true);
        m3_request_redraw(user_data);
        return true;
    }

    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    bool inside = m3_point_in_rect(x, y, tip->box.x, tip->box.y,
                                   tip->box.width, tip->box.height);
    int action = tooltip_action_at(tip, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        for (int i = 0; i < tip->action_count; ++i) {
            bool h = (i == action);
            if (tip->actions[i].hovered != h) {
                tip->actions[i].hovered = h;
                changed = true;
            }
        }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        for (int i = 0; i < tip->action_count; ++i) {
            if (tip->actions[i].hovered || tip->actions[i].pressed) {
                tip->actions[i].hovered = false;
                tip->actions[i].pressed = false;
                changed = true;
            }
        }
        tip->pressed_action = -1;
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (action >= 0) {
            tip->pressed_action = action;
            tip->actions[action].pressed = true;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_RELEASE: {
        bool acted = false;
        if (tip->pressed_action >= 0) {
            int idx = tip->pressed_action;
            tip->pressed_action = -1;
            if (idx < tip->action_count)
                tip->actions[idx].pressed = false;
            changed = true;
            if (idx == action && idx < tip->action_count) {
                if (tip->actions[idx].callback)
                    tip->actions[idx].callback(tip->actions[idx].user_data);
                tooltip_dismiss(event->target_node, tip, false);
                acted = true;
            }
        }
        if (!acted && !inside && tip->dismiss_on_outside) {
            tooltip_dismiss(event->target_node, tip, true);
            acted = true;
        }
        if (acted) {
            aroma_node_invalidate(event->target_node);
            m3_request_redraw(user_data);
            return true;
        }
        break;
    }
    case EVENT_TYPE_TOUCH_DOWN:
        if (tip->active_pointer == -1) {
            tip->active_pointer = event->data.touch.id;
            if (action >= 0) {
                tip->pressed_action = action;
                tip->actions[action].pressed = true;
                tip->actions[action].hovered = true;
                changed = true;
            }
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (tip->active_pointer == event->data.touch.id) {
            tip->active_pointer = -1;
            bool acted = false;
            if (tip->pressed_action >= 0) {
                int idx = tip->pressed_action;
                tip->pressed_action = -1;
                if (idx < tip->action_count) {
                    tip->actions[idx].pressed = false;
                    tip->actions[idx].hovered = false;
                }
                changed = true;
                if (idx == action && idx < tip->action_count) {
                    if (tip->actions[idx].callback)
                        tip->actions[idx].callback(tip->actions[idx].user_data);
                    tooltip_dismiss(event->target_node, tip, false);
                    acted = true;
                }
            }
            if (!acted && !inside && tip->dismiss_on_outside) {
                tooltip_dismiss(event->target_node, tip, true);
                acted = true;
            }
            if (acted) {
                aroma_node_invalidate(event->target_node);
                m3_request_redraw(user_data);
                return true;
            }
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

bool aroma_tooltip_setup_events(AromaNode *node,
                                     void (*on_redraw_callback)(void *),
                                     void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, tooltip_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, tooltip_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, tooltip_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, tooltip_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, tooltip_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, tooltip_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, tooltip_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_BACK_PRESS, tooltip_event, ud, 95);
    return true;
}

void aroma_tooltip_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaTooltip *tip = (AromaTooltip *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    tooltip_recompute_rect(tip, node->parent_node);

    float dt = m3_frame_dt(&tip->last_ms);
    bool state_animating = false;
    for (int i = 0; i < tip->action_count; ++i) {
        AromaTooltipAction *a = &tip->actions[i];
        state_animating |= m3_approach(&a->hover_mix,
                                       a->hovered ? 1.0f : 0.0f, dt, 22.0f);
        state_animating |= m3_approach(&a->press_mix,
                                       a->pressed ? 1.0f : 0.0f, dt, 26.0f);
    }
    float target = tip->visible && !tip->closing ? 1.0f : 0.0f;
    float factor = 1.0f - expf(-18.0f * dt);
    tip->progress += (target - tip->progress) * factor;
    if (fabsf(target - tip->progress) < 0.004f)
        tip->progress = target;
    bool animating = fabsf(target - tip->progress) > 0.004f ||
                     state_animating;
    m3_ticker_set(&tip->ticker, node, animating);
    if (target == 0.0f && tip->progress <= 0.001f && tip->closing) {
        aroma_node_set_hidden(node, true);
        tip->closing = false;
        tip->visible = false;
        m3_ticker_set(&tip->ticker, node, false);
        return;
    }

    AromaTheme theme = m3_theme();
    AromaFont *font = tip->font ? tip->font : m3_default_font(node);
    float alpha = m3_clampf(tip->progress, 0.0f, 1.0f);
    uint32_t bg = m3_alpha(m3_surface_container(2), alpha);
    float radius = m3_dp_f(12);

    m3_draw_shadow(window_id, tip->box.x, tip->box.y, tip->box.width,
                   tip->box.height, radius, 2.5f * alpha);
    gfx->fill_rectangle(window_id, tip->box.x, tip->box.y, tip->box.width,
                        tip->box.height, bg, true, radius);

    int cur_y = tip->box.y + m3_dp(12);
    int pad_x = m3_dp(16);
    int content_w = tip->box.width - pad_x * 2;
    if (tip->title[0] && font) {
        m3_draw_text(window_id, font, tip->title, tip->box.x + pad_x, cur_y,
                     content_w, m3_alpha(theme.colors.text_primary, alpha),
                     0.95f);
        cur_y += m3_dp(26);
    }
    if (tip->text[0] && font) {
        m3_draw_text_wrapped(window_id, font, tip->text, tip->box.x + pad_x,
                             cur_y, content_w, m3_dp(20), 5,
                             m3_alpha(theme.colors.text_secondary, alpha),
                             0.85f);
    }
    if (tip->action_count > 0) {
        int ax[AROMA_TOOLTIP_ACTION_MAX];
        int ay[AROMA_TOOLTIP_ACTION_MAX];
        int aw[AROMA_TOOLTIP_ACTION_MAX];
        int ah[AROMA_TOOLTIP_ACTION_MAX];
        tooltip_action_rects(tip, ax, ay, aw, ah);
        for (int i = 0; i < tip->action_count; ++i) {
            AromaTooltipAction *a = &tip->actions[i];
            float state_opacity = 0.08f * a->hover_mix +
                                  0.12f * a->press_mix;
            if (state_opacity > 0.002f) {
                uint32_t st = m3_state_color(m3_surface_container(2),
                                             theme.colors.primary,
                                             state_opacity);
                gfx->fill_rectangle(window_id, ax[i], ay[i], aw[i], ah[i],
                                    m3_alpha(st, alpha), true, ah[i] * 0.5f);
            }
            m3_draw_text_centered(window_id, font, a->label, ax[i], ay[i],
                                  aw[i], ah[i],
                                  m3_alpha(theme.colors.primary, alpha), 0.85f);
        }
    }
}

void aroma_tooltip_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}


/* Legacy tooltip creation: single-line text anchored by the caller. */
AromaNode *aroma_tooltip_create(AromaNode *parent, const char *text, int x, int y,
                                AromaTooltipPosition position)
{
    if (!parent || !text)
        return NULL;
    AromaNode *node = aroma_tooltip_create_ex(parent, x, y, 140, NULL, text);
    if (node && node->node_widget_ptr)
        ((AromaTooltip *)node->node_widget_ptr)->placement = position;
    return node;
}

void aroma_tooltip_show(AromaNode *node, int delay_ms)
{
    (void)delay_ms;
    aroma_tooltip_show_now(node);
}
