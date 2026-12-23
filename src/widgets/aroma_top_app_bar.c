#include "widgets/aroma_top_app_bar.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <stdio.h>
#include <string.h>

#define AROMA_TOP_APP_BAR_ACTION_MAX 4

typedef struct AromaTopAppBarAction {
    char icon[24];
    AromaFont *icon_font;
    void (*callback)(void *);
    void *user_data;
    bool hovered;
    bool pressed;
    float hover_mix;
    float press_mix;
} AromaTopAppBarAction;

typedef struct AromaTopAppBar {
    AromaRect rect;
    AromaTopAppBarVariant variant;
    char title[160];
    char subtitle[128];
    char leading_icon[24];
    AromaFont *leading_font;
    AromaFont *font;
    AromaFont *icon_font;
    AromaTopAppBarAction actions[AROMA_TOP_APP_BAR_ACTION_MAX];
    int action_count;
    void (*leading_callback)(void *);
    void *leading_user_data;
    bool leading_hovered;
    bool leading_pressed;
    float leading_hover_mix;
    float leading_press_mix;
    int scroll_offset;
    int scroll_range;
    bool custom_colors;
    uint32_t background;
    uint32_t foreground;
    uint64_t last_ms;
    AromaM3Ticker ticker;
} AromaTopAppBar;

extern void aroma_top_app_bar_draw(AromaNode *node, size_t window_id);

static void top_app_bar_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    m3_ticker_cancel(&bar->ticker);
}

static int app_bar_base_height(AromaTopAppBarVariant variant)
{
    switch (variant) {
    case AROMA_TOP_APP_BAR_MEDIUM: return m3_dp(112);
    case AROMA_TOP_APP_BAR_LARGE: return m3_dp(152);
    default: return m3_dp(64);
    }
}

AromaNode *aroma_top_app_bar_create(AromaNode *parent, int x, int y,
                                    int width, int height,
                                    const char *title,
                                    AromaTopAppBarVariant variant)
{
    if (!parent)
        return NULL;
    AromaTopAppBar *bar = (AromaTopAppBar *)aroma_widget_alloc(sizeof(AromaTopAppBar));
    if (!bar)
        return NULL;
    memset(bar, 0, sizeof(*bar));
    bar->rect.x = m3_dp(x);
    bar->rect.y = m3_dp(y);
    bar->rect.width = width > 0 ? m3_dp(width) : m3_dp(360);
    bar->rect.height = height > 0 ? m3_dp(height) : app_bar_base_height(variant);
    bar->variant = variant;
    bar->last_ms = aroma_time_now_ms();
    snprintf(bar->title, sizeof(bar->title), "%s", title ? title : "");

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, bar);
    if (!node) {
        aroma_widget_free(bar);
        return NULL;
    }
    node->destroy_cb = top_app_bar_cleanup;
    aroma_node_set_draw_cb(node, aroma_top_app_bar_draw);
    aroma_node_invalidate(node);
    return node;
}

void aroma_top_app_bar_set_title(AromaNode *node, const char *title)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    snprintf(bar->title, sizeof(bar->title), "%s", title ? title : "");
    aroma_node_invalidate(node);
}

void aroma_top_app_bar_set_subtitle(AromaNode *node, const char *subtitle)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    snprintf(bar->subtitle, sizeof(bar->subtitle), "%s", subtitle ? subtitle : "");
    aroma_node_invalidate(node);
}

void aroma_top_app_bar_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaTopAppBar *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_top_app_bar_set_leading_icon(AromaNode *node, const char *icon,
                                        AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    snprintf(bar->leading_icon, sizeof(bar->leading_icon), "%s", icon ? icon : "");
    bar->leading_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_top_app_bar_set_on_leading_click(AromaNode *node,
                                            void (*callback)(void *),
                                            void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    bar->leading_callback = callback;
    bar->leading_user_data = user_data;
}

bool aroma_top_app_bar_add_action(AromaNode *node, const char *icon,
                                  AromaFont *icon_font,
                                  void (*callback)(void *), void *user_data)
{
    if (!node || !node->node_widget_ptr || !icon || !*icon)
        return false;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    if (bar->action_count >= AROMA_TOP_APP_BAR_ACTION_MAX)
        return false;
    AromaTopAppBarAction *action = &bar->actions[bar->action_count++];
    memset(action, 0, sizeof(*action));
    snprintf(action->icon, sizeof(action->icon), "%s", icon);
    action->icon_font = icon_font;
    action->callback = callback;
    action->user_data = user_data;
    aroma_node_invalidate(node);
    return true;
}

void aroma_top_app_bar_clear_actions(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    bar->action_count = 0;
    aroma_node_invalidate(node);
}

void aroma_top_app_bar_set_scroll(AromaNode *node, int scroll_offset,
                                  int scroll_range)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    if (scroll_range < 0)
        scroll_range = 0;
    if (scroll_offset < 0)
        scroll_offset = 0;
    if (scroll_range > 0 && scroll_offset > scroll_range)
        scroll_offset = scroll_range;
    bar->scroll_offset = scroll_offset;
    bar->scroll_range = scroll_range;
    aroma_node_invalidate(node);
}

void aroma_top_app_bar_set_colors(AromaNode *node, uint32_t background,
                                  uint32_t foreground)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    bar->custom_colors = background != 0;
    bar->background = background;
    bar->foreground = foreground;
    aroma_node_invalidate(node);
}

static bool app_bar_action_rect(AromaTopAppBar *bar, int index, int *x, int *y,
                                int *w, int *h)
{
    if (!bar || index < 0 || index >= bar->action_count)
        return false;
    int size = m3_dp(48);
    int gap = m3_dp(4);
    if (x)
        *x = bar->rect.x + bar->rect.width - m3_dp(12) - size -
              (index + 1) * (size + gap) + gap;
    if (y)
        *y = bar->rect.y + (m3_dp(64) - size) / 2;
    if (w)
        *w = size;
    if (h)
        *h = size;
    return true;
}

static bool app_bar_leading_rect(AromaTopAppBar *bar, int *x, int *y, int *w,
                                 int *h)
{
    if (!bar || !bar->leading_icon[0])
        return false;
    if (x) *x = bar->rect.x + m3_dp(4);
    if (y) *y = bar->rect.y + (m3_dp(64) - m3_dp(48)) / 2;
    if (w) *w = m3_dp(48);
    if (h) *h = m3_dp(48);
    return true;
}

static int app_bar_action_at(AromaTopAppBar *bar, int px, int py)
{
    for (int i = 0; i < bar->action_count; ++i) {
        int x, y, w, h;
        if (app_bar_action_rect(bar, i, &x, &y, &w, &h) &&
            m3_point_in_rect(px, py, x, y, w, h))
            return i;
    }
    return -1;
}

static bool app_bar_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaTopAppBar *bar = (AromaTopAppBar *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    int leading_x, leading_y, leading_w, leading_h;
    bool has_leading = app_bar_leading_rect(bar, &leading_x, &leading_y,
                                            &leading_w, &leading_h);
    bool in_leading = has_leading && m3_point_in_rect(x, y, leading_x,
                                                      leading_y, leading_w,
                                                      leading_h);
    int action = app_bar_action_at(bar, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE: {
        for (int i = 0; i < bar->action_count; ++i) {
            bool h = i == action;
            if (bar->actions[i].hovered != h) {
                bar->actions[i].hovered = h;
                changed = true;
            }
        }
        if (bar->leading_hovered != in_leading) {
            bar->leading_hovered = in_leading;
            changed = true;
        }
        break;
    }
    case EVENT_TYPE_MOUSE_EXIT:
        for (int i = 0; i < bar->action_count; ++i) {
            if (bar->actions[i].hovered || bar->actions[i].pressed) {
                bar->actions[i].hovered = false;
                bar->actions[i].pressed = false;
                changed = true;
            }
        }
        if (bar->leading_hovered || bar->leading_pressed) {
            bar->leading_hovered = false;
            bar->leading_pressed = false;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (action >= 0 && !bar->actions[action].pressed) {
            bar->actions[action].pressed = true;
            changed = true;
        }
        if (in_leading && !bar->leading_pressed) {
            bar->leading_pressed = true;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_RELEASE: {
        bool activated = false;
        for (int i = 0; i < bar->action_count; ++i) {
            if (!bar->actions[i].pressed)
                continue;
            bar->actions[i].pressed = false;
            changed = true;
            if (i == action) {
                activated = true;
                if (bar->actions[i].callback)
                    bar->actions[i].callback(bar->actions[i].user_data);
            }
        }
        if (bar->leading_pressed) {
            bar->leading_pressed = false;
            changed = true;
            if (in_leading) {
                activated = true;
                if (bar->leading_callback)
                    bar->leading_callback(bar->leading_user_data);
            }
        }
        if (activated) {
            m3_request_redraw(user_data);
            return true;
        }
        break;
    }
    case EVENT_TYPE_TOUCH_DOWN:
        if (action >= 0) {
            bar->actions[action].pressed = true;
            bar->actions[action].hovered = true;
            changed = true;
        }
        if (in_leading) {
            bar->leading_pressed = true;
            bar->leading_hovered = true;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_UP: {
        bool activated = false;
        for (int i = 0; i < bar->action_count; ++i) {
            if (!bar->actions[i].pressed && !bar->actions[i].hovered)
                continue;
            bool was_pressed = bar->actions[i].pressed;
            bar->actions[i].pressed = false;
            bar->actions[i].hovered = false;
            changed = true;
            if (was_pressed && i == action) {
                activated = true;
                if (bar->actions[i].callback)
                    bar->actions[i].callback(bar->actions[i].user_data);
            }
        }
        if (bar->leading_pressed || bar->leading_hovered) {
            bool was_pressed = bar->leading_pressed;
            bar->leading_pressed = false;
            bar->leading_hovered = false;
            changed = true;
            if (was_pressed && in_leading) {
                activated = true;
                if (bar->leading_callback)
                    bar->leading_callback(bar->leading_user_data);
            }
        }
        if (activated) {
            aroma_node_invalidate(event->target_node);
            m3_request_redraw(user_data);
            return true;
        }
        break;
    }
    default:
        break;
    }

    if (changed) {
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
    }
    return changed;
}

bool aroma_top_app_bar_setup_events(AromaNode *node,
                                    void (*on_redraw_callback)(void *),
                                    void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, app_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, app_bar_event, ud, 80);
    return true;
}

static float app_bar_title_scale(AromaTopAppBar *bar, float collapse)
{
    float big;
    switch (bar->variant) {
    case AROMA_TOP_APP_BAR_LARGE: big = 1.75f; break;
    case AROMA_TOP_APP_BAR_MEDIUM: big = 1.5f; break;
    default: big = 1.375f; break;
    }
    float small = 1.375f;
    return m3_lerp(big, small, collapse);
}

void aroma_top_app_bar_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaTopAppBar *bar = (AromaTopAppBar *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    float dt = m3_frame_dt(&bar->last_ms);
    bool animating = false;
    animating |= m3_approach(&bar->leading_hover_mix,
                             bar->leading_hovered ? 1.0f : 0.0f, dt, 20.0f);
    animating |= m3_approach(&bar->leading_press_mix,
                             bar->leading_pressed ? 1.0f : 0.0f, dt, 24.0f);
    for (int i = 0; i < bar->action_count; ++i) {
        AromaTopAppBarAction *a = &bar->actions[i];
        animating |= m3_approach(&a->hover_mix, a->hovered ? 1.0f : 0.0f,
                                 dt, 20.0f);
        animating |= m3_approach(&a->press_mix, a->pressed ? 1.0f : 0.0f,
                                 dt, 24.0f);
    }
    m3_ticker_set(&bar->ticker, node, animating);

    AromaTheme theme = m3_theme();
    uint32_t bg = bar->custom_colors ? bar->background : theme.colors.surface;
    uint32_t fg = bar->custom_colors ? (bar->foreground ? bar->foreground : m3_on_color(bg))
                                     : theme.colors.text_primary;
    uint32_t muted = bar->custom_colors ? aroma_color_blend(fg, bg, 0.34f)
                                        : theme.colors.text_secondary;

    int base_h = bar->rect.height;
    bool collapsing = (bar->variant == AROMA_TOP_APP_BAR_MEDIUM ||
                       bar->variant == AROMA_TOP_APP_BAR_LARGE);
    int range = bar->scroll_range;
    if (collapsing && range <= 0)
        range = base_h - m3_dp(64);
    if (range < 0)
        range = 0;
    float collapse = (collapsing && range > 0)
                         ? m3_clampf((float)bar->scroll_offset / (float)range, 0.0f, 1.0f)
                         : 0.0f;
    int effective_h = base_h - (int)((base_h - m3_dp(64)) * collapse);
    if (effective_h < m3_dp(64))
        effective_h = m3_dp(64);

    gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y, bar->rect.width,
                        effective_h, bg, false, 0.0f);

    AromaFont *font = bar->font ? bar->font : m3_default_font(node);
    int line_h = font ? aroma_font_get_line_height(font) : m3_dp(16);
    float scale = app_bar_title_scale(bar, collapse);
    int title_line_h = (int)(line_h * scale + 0.5f);

    int leading_w = bar->leading_icon[0] ? m3_dp(64) : m3_dp(16);
    int actions_w = bar->action_count * (m3_dp(48) + m3_dp(4)) + m3_dp(12);
    int title_x = bar->rect.x + leading_w;
    int title_w = bar->rect.width - leading_w - actions_w;
    if (title_w < m3_dp(24))
        title_w = m3_dp(24);

    int title_y;
    int subtitle_y = 0;
    bool show_subtitle = bar->subtitle[0] && collapse < 0.5f &&
                         (bar->variant == AROMA_TOP_APP_BAR_MEDIUM ||
                          bar->variant == AROMA_TOP_APP_BAR_LARGE);
    if (bar->variant == AROMA_TOP_APP_BAR_SMALL ||
        bar->variant == AROMA_TOP_APP_BAR_CENTER) {
        title_y = bar->rect.y + (m3_dp(64) - title_line_h) / 2;
    } else {
        int bottom = bar->rect.y + effective_h - m3_dp(12);
        int collapsed_y = bar->rect.y + (m3_dp(64) - title_line_h) / 2;
        int expanded_y = bottom - title_line_h;
        if (show_subtitle) {
            float small_scale = 0.82f;
            int sub_h = (int)(line_h * small_scale + 0.5f);
            subtitle_y = bottom - sub_h;
            expanded_y = subtitle_y - title_line_h - m3_dp(2);
        }
        title_y = (int)m3_lerp((float)expanded_y, (float)collapsed_y,
                               m3_ease_out_cubic(collapse));
    }

    if (bar->variant == AROMA_TOP_APP_BAR_CENTER && font) {
        float measured = m3_text_width(window_id, font, bar->title, scale);
        int cx = bar->rect.x + bar->rect.width / 2;
        int draw_x = cx - (int)(measured * 0.5f + 0.5f);
        int min_x = bar->rect.x + leading_w;
        int max_x = bar->rect.x + bar->rect.width - actions_w;
        if (draw_x < min_x)
            draw_x = min_x;
        if (draw_x + measured > max_x)
            draw_x = max_x - (int)measured;
        m3_draw_text(window_id, font, bar->title, draw_x, title_y,
                     max_x - draw_x, fg, scale);
    } else {
        m3_draw_text(window_id, font, bar->title, title_x, title_y, title_w, fg,
                     scale);
    }

    if (show_subtitle && font) {
        int sub_w = bar->rect.width - leading_w - actions_w;
        m3_draw_text(window_id, font, bar->subtitle, title_x, subtitle_y, sub_w,
                     muted, 0.82f);
    }

    AromaFont *icon_font = bar->icon_font ? bar->icon_font : m3_default_font(node);
    if (bar->leading_icon[0]) {
        int x, y, w, h;
        app_bar_leading_rect(bar, &x, &y, &w, &h);
        float state_opacity = 0.08f * bar->leading_hover_mix +
                              0.10f * bar->leading_press_mix;
        if (state_opacity > 0.002f) {
            uint32_t state = m3_state_color(bg, fg, state_opacity);
            gfx->fill_rectangle(window_id, x, y, w, h, state, true,
                                (float)w * 0.5f);
        }
        AromaFont *lf = bar->leading_font ? bar->leading_font : icon_font;
        if (!lf && font)
            lf = font;
        m3_draw_icon(window_id, lf, bar->leading_icon, x + w / 2, y + h / 2,
                     m3_dp(24), fg);
    }

    for (int i = 0; i < bar->action_count; ++i) {
        int x, y, w, h;
        app_bar_action_rect(bar, i, &x, &y, &w, &h);
        AromaTopAppBarAction *a = &bar->actions[i];
        float state_opacity = 0.08f * a->hover_mix + 0.10f * a->press_mix;
        if (state_opacity > 0.002f) {
            uint32_t state = m3_state_color(bg, fg, state_opacity);
            gfx->fill_rectangle(window_id, x, y, w, h, state, true,
                                (float)w * 0.5f);
        }
        AromaFont *af = a->icon_font ? a->icon_font : icon_font;
        if (!af && font)
            af = font;
        m3_draw_icon(window_id, af, a->icon, x + w / 2, y + h / 2,
                     m3_dp(24), fg);
    }
}

void aroma_top_app_bar_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
