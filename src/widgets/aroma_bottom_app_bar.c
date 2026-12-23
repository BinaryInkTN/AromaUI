#include "widgets/aroma_bottom_app_bar.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct AromaBottomAppBarAction {
    char icon[24];
    AromaFont *icon_font;
    void (*callback)(void *);
    void *user_data;
    bool hovered;
    bool pressed;
    float hover_mix;
    float press_mix;
} AromaBottomAppBarAction;

typedef struct AromaBottomAppBar {
    AromaRect rect;
    AromaBottomAppBarAction actions[AROMA_BOTTOM_APP_BAR_ACTION_MAX];
    int action_count;
    char fab_icon[24];
    AromaFont *fab_icon_font;
    void (*fab_callback)(void *);
    void *fab_user_data;
    bool fab_visible;
    bool fab_hovered;
    bool fab_pressed;
    float fab_hover_mix;
    float fab_press_mix;
    bool custom_colors;
    uint32_t background;
    uint32_t foreground;
    int active_pointer;
    uint64_t last_ms;
    AromaM3Ticker ticker;
} AromaBottomAppBar;

extern void aroma_bottom_app_bar_draw(AromaNode *node, size_t window_id);

static void bottom_app_bar_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomAppBar *bar = (AromaBottomAppBar *)node->node_widget_ptr;
    m3_ticker_cancel(&bar->ticker);
}

AromaNode *aroma_bottom_app_bar_create(AromaNode *parent, int x, int y,
                                       int width, int height)
{
    if (!parent)
        return NULL;
    AromaBottomAppBar *bar =
        (AromaBottomAppBar *)aroma_widget_alloc(sizeof(AromaBottomAppBar));
    if (!bar)
        return NULL;
    memset(bar, 0, sizeof(*bar));
    bar->rect.x = m3_dp(x);
    bar->rect.y = m3_dp(y);
    bar->rect.width = width > 0 ? m3_dp(width) : m3_dp(360);
    bar->rect.height = height > 0 ? m3_dp(height) : m3_dp(80);
    bar->active_pointer = -1;
    bar->last_ms = aroma_time_now_ms();

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, bar);
    if (!node) {
        aroma_widget_free(bar);
        return NULL;
    }
    node->destroy_cb = bottom_app_bar_cleanup;
    aroma_node_set_draw_cb(node, aroma_bottom_app_bar_draw);
    aroma_node_invalidate(node);
    return node;
}

bool aroma_bottom_app_bar_add_action(AromaNode *node, const char *icon,
                                     AromaFont *icon_font,
                                     void (*callback)(void *),
                                     void *user_data)
{
    if (!node || !node->node_widget_ptr || !icon || !*icon)
        return false;
    AromaBottomAppBar *bar = (AromaBottomAppBar *)node->node_widget_ptr;
    if (bar->action_count >= AROMA_BOTTOM_APP_BAR_ACTION_MAX)
        return false;
    AromaBottomAppBarAction *action = &bar->actions[bar->action_count++];
    memset(action, 0, sizeof(*action));
    snprintf(action->icon, sizeof(action->icon), "%s", icon);
    action->icon_font = icon_font;
    action->callback = callback;
    action->user_data = user_data;
    aroma_node_invalidate(node);
    return true;
}

void aroma_bottom_app_bar_clear_actions(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomAppBar *bar = (AromaBottomAppBar *)node->node_widget_ptr;
    bar->action_count = 0;
    aroma_node_invalidate(node);
}

void aroma_bottom_app_bar_set_fab(AromaNode *node, const char *icon,
                                  AromaFont *icon_font,
                                  void (*callback)(void *),
                                  void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomAppBar *bar = (AromaBottomAppBar *)node->node_widget_ptr;
    snprintf(bar->fab_icon, sizeof(bar->fab_icon), "%s", icon ? icon : "");
    bar->fab_icon_font = icon_font;
    bar->fab_callback = callback;
    bar->fab_user_data = user_data;
    bar->fab_visible = bar->fab_icon[0] != '\0' || callback != NULL;
    aroma_node_invalidate(node);
}

void aroma_bottom_app_bar_set_fab_visible(AromaNode *node, bool visible)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomAppBar *bar = (AromaBottomAppBar *)node->node_widget_ptr;
    bar->fab_visible = visible;
    if (!visible) {
        bar->fab_hovered = false;
        bar->fab_pressed = false;
    }
    aroma_node_invalidate(node);
}

bool aroma_bottom_app_bar_is_fab_visible(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaBottomAppBar *)node->node_widget_ptr)->fab_visible;
}

void aroma_bottom_app_bar_set_colors(AromaNode *node, uint32_t background,
                                     uint32_t foreground)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomAppBar *bar = (AromaBottomAppBar *)node->node_widget_ptr;
    bar->custom_colors = true;
    bar->background = background;
    bar->foreground = foreground;
    aroma_node_invalidate(node);
}

static void bottom_app_bar_action_rect(AromaBottomAppBar *bar, int index,
                                       int *rx, int *ry, int *rw, int *rh)
{
    int btn = m3_dp(48);
    int x = bar->rect.x + m3_dp(8) + index * btn;
    int y = bar->rect.y + (bar->rect.height - btn) / 2;
    if (rx) *rx = x;
    if (ry) *ry = y;
    if (rw) *rw = btn;
    if (rh) *rh = btn;
}

static void bottom_app_bar_fab_rect(AromaBottomAppBar *bar, int *fx, int *fy,
                                    int *fw, int *fh)
{
    int size = m3_dp(56);
    if (size > bar->rect.height - m3_dp(8))
        size = bar->rect.height - m3_dp(8);
    if (size < m3_dp(36))
        size = m3_dp(36);
    int x = bar->rect.x + bar->rect.width - m3_dp(16) - size;
    int y = bar->rect.y + (bar->rect.height - size) / 2;
    if (fx) *fx = x;
    if (fy) *fy = y;
    if (fw) *fw = size;
    if (fh) *fh = size;
}

static int bottom_app_bar_hit_action(AromaBottomAppBar *bar, int x, int y)
{
    for (int i = 0; i < bar->action_count; ++i) {
        int rx, ry, rw, rh;
        bottom_app_bar_action_rect(bar, i, &rx, &ry, &rw, &rh);
        if (m3_point_in_rect(x, y, rx, ry, rw, rh))
            return i;
    }
    return -1;
}

static bool bottom_app_bar_hit_fab(AromaBottomAppBar *bar, int x, int y)
{
    if (!bar->fab_visible)
        return false;
    int fx, fy, fw, fh;
    bottom_app_bar_fab_rect(bar, &fx, &fy, &fw, &fh);
    return m3_point_in_rect(x, y, fx, fy, fw, fh);
}

static bool bottom_app_bar_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaBottomAppBar *bar =
        (AromaBottomAppBar *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    int hit_action = bottom_app_bar_hit_action(bar, x, y);
    bool hit_fab = bottom_app_bar_hit_fab(bar, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (bar->fab_hovered != hit_fab) {
            bar->fab_hovered = hit_fab;
            changed = true;
        }
        for (int i = 0; i < bar->action_count; ++i) {
            bool h = (i == hit_action);
            if (bar->actions[i].hovered != h) {
                bar->actions[i].hovered = h;
                changed = true;
            }
        }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (bar->fab_hovered || bar->fab_pressed) {
            bar->fab_hovered = false;
            bar->fab_pressed = false;
            changed = true;
        }
        for (int i = 0; i < bar->action_count; ++i) {
            if (bar->actions[i].hovered || bar->actions[i].pressed) {
                bar->actions[i].hovered = false;
                bar->actions[i].pressed = false;
                changed = true;
            }
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (hit_fab) {
            bar->fab_pressed = true;
            changed = true;
        } else if (hit_action >= 0) {
            bar->actions[hit_action].pressed = true;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_RELEASE: {
        bool acted = false;
        if (bar->fab_pressed) {
            bar->fab_pressed = false;
            changed = true;
            if (hit_fab) {
                if (bar->fab_callback)
                    bar->fab_callback(bar->fab_user_data);
                acted = true;
            }
        }
        for (int i = 0; i < bar->action_count; ++i) {
            if (bar->actions[i].pressed) {
                bar->actions[i].pressed = false;
                changed = true;
                if (i == hit_action) {
                    if (bar->actions[i].callback)
                        bar->actions[i].callback(bar->actions[i].user_data);
                    acted = true;
                }
            }
        }
        if (acted) {
            aroma_node_invalidate(event->target_node);
            m3_request_redraw(user_data);
            return true;
        }
        break;
    }
    case EVENT_TYPE_TOUCH_DOWN:
        if (bar->active_pointer == -1 && (hit_fab || hit_action >= 0)) {
            bar->active_pointer = event->data.touch.id;
            if (hit_fab) {
                bar->fab_pressed = true;
                bar->fab_hovered = true;
            } else {
                bar->actions[hit_action].pressed = true;
                bar->actions[hit_action].hovered = true;
            }
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (bar->active_pointer == event->data.touch.id) {
            if (bar->fab_hovered != hit_fab) {
                bar->fab_hovered = hit_fab;
                changed = true;
            }
            for (int i = 0; i < bar->action_count; ++i) {
                bool h = (i == hit_action);
                if (bar->actions[i].hovered != h) {
                    bar->actions[i].hovered = h;
                    changed = true;
                }
            }
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (bar->active_pointer == event->data.touch.id) {
            bar->active_pointer = -1;
            bool acted = false;
            if (bar->fab_pressed) {
                bar->fab_pressed = false;
                bar->fab_hovered = false;
                changed = true;
                if (hit_fab) {
                    if (bar->fab_callback)
                        bar->fab_callback(bar->fab_user_data);
                    acted = true;
                }
            }
            for (int i = 0; i < bar->action_count; ++i) {
                if (bar->actions[i].pressed) {
                    bar->actions[i].pressed = false;
                    bar->actions[i].hovered = false;
                    changed = true;
                    if (i == hit_action) {
                        if (bar->actions[i].callback)
                            bar->actions[i].callback(bar->actions[i].user_data);
                        acted = true;
                    }
                }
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

bool aroma_bottom_app_bar_setup_events(AromaNode *node,
                                       void (*on_redraw_callback)(void *),
                                       void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, bottom_app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, bottom_app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, bottom_app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, bottom_app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, bottom_app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, bottom_app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, bottom_app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, bottom_app_bar_event, ud, 80);
    return true;
}

void aroma_bottom_app_bar_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaBottomAppBar *bar = (AromaBottomAppBar *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    float dt = m3_frame_dt(&bar->last_ms);
    float hover_target = (bar->fab_visible && bar->fab_hovered) ? 1.0f : 0.0f;
    float press_target = (bar->fab_visible && bar->fab_pressed) ? 1.0f : 0.0f;
    bool animating = false;
    animating |= m3_approach(&bar->fab_hover_mix, hover_target, dt, 16.0f);
    animating |= m3_approach(&bar->fab_press_mix, press_target, dt, 20.0f);
    for (int i = 0; i < bar->action_count; ++i) {
        AromaBottomAppBarAction *a = &bar->actions[i];
        animating |= m3_approach(&a->hover_mix, a->hovered ? 1.0f : 0.0f,
                                 dt, 20.0f);
        animating |= m3_approach(&a->press_mix, a->pressed ? 1.0f : 0.0f,
                                 dt, 24.0f);
    }
    m3_ticker_set(&bar->ticker, node, animating);

    AromaTheme theme = m3_theme();
    uint32_t bg = bar->custom_colors ? bar->background : m3_surface_container(2);
    uint32_t fg = bar->custom_colors ? bar->foreground : theme.colors.text_secondary;
    AromaFont *def_font = m3_default_font(node);

    gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y,
                        bar->rect.width, bar->rect.height, bg, false, 0.0f);
    gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y,
                        bar->rect.width, m3_dp(1), m3_outline_variant(),
                        false, 0.0f);

    for (int i = 0; i < bar->action_count; ++i) {
        AromaBottomAppBarAction *a = &bar->actions[i];
        int rx, ry, rw, rh;
        bottom_app_bar_action_rect(bar, i, &rx, &ry, &rw, &rh);
        float state_opacity = 0.08f * a->hover_mix + 0.12f * a->press_mix;
        if (state_opacity > 0.002f) {
            uint32_t state = m3_state_color(bg, fg, state_opacity);
            gfx->fill_rectangle(window_id, rx, ry, rw, rh, state, true,
                                rw * 0.5f);
        }
        AromaFont *icon_font = a->icon_font ? a->icon_font : def_font;
        if (a->icon[0] && icon_font) {
            m3_draw_icon(window_id, icon_font, a->icon,
                         rx + rw / 2, ry + rh / 2, m3_dp(24), fg);
        } else {
            int r = m3_dp(4);
            gfx->fill_rectangle(window_id, rx + rw / 2 - r, ry + rh / 2 - r,
                                r * 2, r * 2, fg, true, (float)r);
        }
    }

    if (bar->fab_visible) {
        int fx, fy, fw, fh;
        bottom_app_bar_fab_rect(bar, &fx, &fy, &fw, &fh);
        uint32_t fab_bg = m3_secondary_container();
        uint32_t fab_fg = m3_on_secondary_container();
        fab_bg = m3_state_color(fab_bg, fab_fg,
                                0.08f * bar->fab_hover_mix +
                                0.12f * bar->fab_press_mix);
        float radius = m3_dp_f(16);
        float elevation = 1.5f + bar->fab_hover_mix * 1.2f - bar->fab_press_mix * 0.5f;
        m3_draw_shadow(window_id, fx, fy, fw, fh, radius, elevation);
        gfx->fill_rectangle(window_id, fx, fy, fw, fh, fab_bg, true, radius);
        AromaFont *fab_font = bar->fab_icon_font ? bar->fab_icon_font : def_font;
        if (bar->fab_icon[0] && fab_font) {
            m3_draw_icon(window_id, fab_font, bar->fab_icon,
                         fx + fw / 2, fy + fh / 2, m3_dp(24), fab_fg);
        } else {
            m3_draw_plus_glyph(window_id, fx + fw / 2, fy + fh / 2, fab_fg);
        }
    }
}

void aroma_bottom_app_bar_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
