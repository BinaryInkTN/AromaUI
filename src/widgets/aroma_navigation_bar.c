#include "widgets/aroma_navigation_bar.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <string.h>

typedef struct AromaNavigationBar {
    AromaRect rect;
    char labels[AROMA_NAVIGATION_BAR_MAX][AROMA_M3_LABEL_MAX];
    char icons[AROMA_NAVIGATION_BAR_MAX][24];
    AromaFont *item_icon_font[AROMA_NAVIGATION_BAR_MAX];
    int badge_count[AROMA_NAVIGATION_BAR_MAX];
    bool badge_dot[AROMA_NAVIGATION_BAR_MAX];
    float hover_mix[AROMA_NAVIGATION_BAR_MAX];
    float press_mix[AROMA_NAVIGATION_BAR_MAX];
    float active_mix[AROMA_NAVIGATION_BAR_MAX];
    int count;
    int selected;
    int hovered;
    int pressed;
    int active_pointer;
    AromaFont *font;
    AromaFont *icon_font;
    AromaNavigationSelectCallback on_select;
    void *user_data;
    float indicator_x;
    bool indicator_init;
    uint64_t last_ms;
    AromaM3Ticker ticker;
} AromaNavigationBar;

extern void aroma_navigation_bar_draw(AromaNode *node, size_t window_id);

static void nav_bar_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationBar *bar = (AromaNavigationBar *)node->node_widget_ptr;
    m3_ticker_cancel(&bar->ticker);
}

AromaNode *aroma_navigation_bar_create(AromaNode *parent, int x, int y,
                                       int width, int height,
                                       const char *const *labels, int count)
{
    if (!parent || !labels || count <= 0)
        return NULL;
    if (count > AROMA_NAVIGATION_BAR_MAX)
        count = AROMA_NAVIGATION_BAR_MAX;

    AromaNavigationBar *bar =
        (AromaNavigationBar *)aroma_widget_alloc(sizeof(AromaNavigationBar));
    if (!bar)
        return NULL;
    memset(bar, 0, sizeof(*bar));
    bar->rect.x = m3_dp(x);
    bar->rect.y = m3_dp(y);
    bar->rect.width = width > 0 ? m3_dp(width) : m3_dp(360);
    bar->rect.height = height > 0 ? m3_dp(height) : m3_dp(80);
    bar->count = count;
    bar->hovered = -1;
    bar->pressed = -1;
    bar->active_pointer = -1;
    bar->last_ms = aroma_time_now_ms();
    for (int i = 0; i < count; ++i)
        snprintf(bar->labels[i], sizeof(bar->labels[i]), "%s",
                 labels[i] ? labels[i] : "");

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, bar);
    if (!node) {
        aroma_widget_free(bar);
        return NULL;
    }
    node->destroy_cb = nav_bar_cleanup;
    aroma_node_set_draw_cb(node, aroma_navigation_bar_draw);
    aroma_node_invalidate(node);
    return node;
}

void aroma_navigation_bar_set_icon(AromaNode *node, int index,
                                   const char *icon, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationBar *bar = (AromaNavigationBar *)node->node_widget_ptr;
    if (index < 0 || index >= bar->count)
        return;
    snprintf(bar->icons[index], sizeof(bar->icons[index]), "%s", icon ? icon : "");
    bar->item_icon_font[index] = icon_font;
    aroma_node_invalidate(node);
}

void aroma_navigation_bar_set_selected(AromaNode *node, int index)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationBar *bar = (AromaNavigationBar *)node->node_widget_ptr;
    if (index < 0 || index >= bar->count || bar->selected == index)
        return;
    bar->selected = index;
    bar->last_ms = aroma_time_now_ms();
    m3_ticker_set(&bar->ticker, node, true);
    aroma_node_invalidate(node);
}

int aroma_navigation_bar_get_selected(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return -1;
    return ((AromaNavigationBar *)node->node_widget_ptr)->selected;
}

void aroma_navigation_bar_set_badge(AromaNode *node, int index, int count)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationBar *bar = (AromaNavigationBar *)node->node_widget_ptr;
    if (index < 0 || index >= bar->count)
        return;
    bar->badge_count[index] = count;
    bar->badge_dot[index] = count <= 0;
    aroma_node_invalidate(node);
}

void aroma_navigation_bar_set_badge_dot(AromaNode *node, int index, bool dot)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationBar *bar = (AromaNavigationBar *)node->node_widget_ptr;
    if (index < 0 || index >= bar->count)
        return;
    bar->badge_dot[index] = dot;
    aroma_node_invalidate(node);
}

void aroma_navigation_bar_set_on_select(AromaNode *node,
                                        AromaNavigationSelectCallback callback,
                                        void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationBar *bar = (AromaNavigationBar *)node->node_widget_ptr;
    bar->on_select = callback;
    bar->user_data = user_data;
}

void aroma_navigation_bar_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaNavigationBar *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_navigation_bar_set_icon_font(AromaNode *node, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaNavigationBar *)node->node_widget_ptr)->icon_font = icon_font;
    aroma_node_invalidate(node);
}

static int nav_bar_index_at(AromaNavigationBar *bar, int x, int y)
{
    if (!bar || y < bar->rect.y || y > bar->rect.y + bar->rect.height ||
        x < bar->rect.x || x >= bar->rect.x + bar->rect.width)
        return -1;
    int index = (x - bar->rect.x) * bar->count / bar->rect.width;
    if (index < 0)
        index = 0;
    if (index >= bar->count)
        index = bar->count - 1;
    return index;
}

static float nav_bar_item_center(AromaNavigationBar *bar, int index)
{
    float item_w = (float)bar->rect.width / (float)bar->count;
    return (float)bar->rect.x + item_w * ((float)index + 0.5f);
}

static void nav_bar_activate(AromaNode *node, AromaNavigationBar *bar, int index,
                             void *user_data)
{
    if (!bar || index < 0 || index >= bar->count)
        return;
    bool changed = bar->selected != index;
    bar->selected = index;
    bar->last_ms = aroma_time_now_ms();
    m3_ticker_set(&bar->ticker, node, true);
    if (bar->on_select)
        bar->on_select(node, index, bar->user_data);
    aroma_node_invalidate(node);
    m3_request_redraw(user_data);
    (void)changed;
}

static bool nav_bar_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaNavigationBar *bar =
        (AromaNavigationBar *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);
    int index = nav_bar_index_at(bar, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (bar->hovered != index) { bar->hovered = index; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (bar->hovered != -1 || bar->pressed != -1) {
            bar->hovered = -1;
            bar->pressed = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (index >= 0 && bar->pressed != index) { bar->pressed = index; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_RELEASE:
        if (bar->pressed != -1) {
            int pressed = bar->pressed;
            bar->pressed = -1;
            changed = true;
            if (index >= 0 && pressed == index) {
                nav_bar_activate(event->target_node, bar, index, user_data);
                return true;
            }
        }
        break;
    case EVENT_TYPE_TOUCH_DOWN:
        if (index >= 0 && bar->active_pointer == -1) {
            bar->active_pointer = event->data.touch.id;
            bar->pressed = index;
            bar->hovered = index;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (bar->active_pointer == event->data.touch.id && bar->hovered != index) {
            bar->hovered = index;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (bar->active_pointer == event->data.touch.id) {
            bar->active_pointer = -1;
            bar->pressed = -1;
            bar->hovered = -1;
            changed = true;
            if (index >= 0) {
                nav_bar_activate(event->target_node, bar, index, user_data);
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

bool aroma_navigation_bar_setup_events(AromaNode *node,
                                       void (*on_redraw_callback)(void *),
                                       void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, nav_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, nav_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, nav_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, nav_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, nav_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, nav_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, nav_bar_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, nav_bar_event, ud, 80);
    return true;
}

void aroma_navigation_bar_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaNavigationBar *bar = (AromaNavigationBar *)node->node_widget_ptr;
    if (bar->count <= 0)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    AromaTheme theme = m3_theme();
    uint32_t bg = m3_surface_container(2);
    uint32_t divider = m3_outline_variant();
    uint32_t active_container = m3_secondary_container();
    uint32_t active_icon = m3_on_secondary_container();
    uint32_t inactive_icon = theme.colors.text_secondary;
    AromaFont *font = bar->font ? bar->font : m3_default_font(node);
    AromaFont *icon_font = bar->icon_font ? bar->icon_font : font;

    gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y, bar->rect.width,
                        bar->rect.height, bg, false, 0.0f);
    gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y, bar->rect.width,
                        m3_dp(1), divider, false, 0.0f);

    float target_x = nav_bar_item_center(bar, bar->selected);
    float dt = m3_frame_dt(&bar->last_ms);
    if (!bar->indicator_init) {
        bar->indicator_x = target_x;
        bar->indicator_init = true;
    } else {
        float factor = 1.0f - expf(-18.0f * dt);
        bar->indicator_x += (target_x - bar->indicator_x) * factor;
    }
    bool settling = fabsf(target_x - bar->indicator_x) > 0.4f;
    bool animating = settling;
    for (int i = 0; i < bar->count; ++i) {
        animating |= m3_approach(&bar->hover_mix[i],
                                 bar->hovered == i ? 1.0f : 0.0f, dt, 22.0f);
        animating |= m3_approach(&bar->press_mix[i],
                                 bar->pressed == i ? 1.0f : 0.0f, dt, 26.0f);
        animating |= m3_approach(&bar->active_mix[i],
                                 bar->selected == i ? 1.0f : 0.0f, dt, 18.0f);
    }
    m3_ticker_set(&bar->ticker, node, animating);

    int indicator_w = m3_dp(64);
    int indicator_h = m3_dp(32);
    int indicator_y = bar->rect.y + m3_dp(12);
    int indicator_x = (int)(bar->indicator_x - indicator_w * 0.5f + 0.5f);
    gfx->fill_rectangle(window_id, indicator_x, indicator_y, indicator_w,
                        indicator_h, active_container, true,
                        indicator_h * 0.5f);

    if (bar->hovered >= 0 && bar->hovered < bar->count) {
        int hovered = bar->hovered;
        float hover_state = 0.08f * bar->hover_mix[hovered] +
                            0.12f * bar->press_mix[hovered];
        if (hover_state > 0.002f) {
            float cx = nav_bar_item_center(bar, hovered);
            uint32_t base = aroma_color_blend(bg, active_container,
                                              bar->active_mix[hovered]);
            uint32_t fg_state = aroma_color_blend(
                theme.colors.text_primary, active_icon,
                bar->active_mix[hovered]);
            uint32_t state = m3_state_color(base, fg_state, hover_state);
            gfx->fill_rectangle(window_id,
                                (int)(cx - indicator_w * 0.5f + 0.5f),
                                indicator_y, indicator_w, indicator_h, state,
                                true, indicator_h * 0.5f);
        }
    }

    float label_scale = 1.0f;
    if (font) {
        int px = aroma_font_get_px_size(font);
        if (px > 0)
            label_scale = (float)m3_dp(12) / (float)px;
        if (label_scale > 1.0f)
            label_scale = 1.0f;
        if (label_scale < 0.55f)
            label_scale = 0.55f;
    }

    for (int i = 0; i < bar->count; ++i) {
        float cx = nav_bar_item_center(bar, i);
        int icon_y = indicator_y + indicator_h / 2;
        AromaFont *left_font = bar->item_icon_font[i] ? bar->item_icon_font[i]
                                                       : icon_font;
        uint32_t icon_color = aroma_color_blend(inactive_icon, active_icon,
                                                bar->active_mix[i]);
        m3_draw_icon(window_id, left_font, bar->icons[i], (int)cx, icon_y,
                     m3_dp(24), icon_color);

        if (bar->badge_count[i] > 0 || bar->badge_dot[i]) {
            m3_draw_badge(window_id, (int)cx + m3_dp(14), icon_y - m3_dp(16),
                          bar->badge_count[i], bar->badge_dot[i], 99, font,
                          theme.colors.error, m3_on_color(theme.colors.error));
        }

        int label_y = bar->rect.y + m3_dp(50);
        int item_left = (int)(cx - (float)bar->rect.width / (float)bar->count * 0.5f);
        int item_w = bar->rect.width / bar->count;
        uint32_t label_color = aroma_color_blend(
            theme.colors.text_secondary, theme.colors.text_primary,
            bar->active_mix[i]);
        m3_draw_text_centered(window_id, font, bar->labels[i], item_left,
                              label_y, item_w, m3_dp(20), label_color,
                              label_scale);
    }
}

void aroma_navigation_bar_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
