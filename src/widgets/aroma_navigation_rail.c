#include "widgets/aroma_navigation_rail.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <string.h>

typedef struct AromaNavigationRail {
    AromaRect rect;
    char labels[AROMA_NAVIGATION_RAIL_MAX][AROMA_M3_LABEL_MAX];
    char icons[AROMA_NAVIGATION_RAIL_MAX][24];
    AromaFont *item_icon_font[AROMA_NAVIGATION_RAIL_MAX];
    int badge_count[AROMA_NAVIGATION_RAIL_MAX];
    bool badge_dot[AROMA_NAVIGATION_RAIL_MAX];
    float hover_mix[AROMA_NAVIGATION_RAIL_MAX];
    float press_mix[AROMA_NAVIGATION_RAIL_MAX];
    float active_mix[AROMA_NAVIGATION_RAIL_MAX];
    float menu_hover_mix;
    float menu_press_mix;
    int count;
    int selected;
    int hovered;
    int pressed;
    int hovered_menu;
    int pressed_menu;
    int active_pointer;
    bool expanded;
    char menu_icon[24];
    AromaFont *menu_font;
    void (*menu_callback)(void *);
    void *menu_user_data;
    AromaFont *font;
    AromaFont *icon_font;
    AromaNavigationSelectCallback on_select;
    void *user_data;
    float indicator_y;
    bool indicator_init;
    uint64_t last_ms;
    AromaM3Ticker ticker;
} AromaNavigationRail;

extern void aroma_navigation_rail_draw(AromaNode *node, size_t window_id);

static void nav_rail_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    m3_ticker_cancel(&rail->ticker);
}

AromaNode *aroma_navigation_rail_create(AromaNode *parent, int x, int y,
                                        int width, int height,
                                        const char *const *labels, int count)
{
    if (!parent || !labels || count <= 0)
        return NULL;
    if (count > AROMA_NAVIGATION_RAIL_MAX)
        count = AROMA_NAVIGATION_RAIL_MAX;

    AromaNavigationRail *rail =
        (AromaNavigationRail *)aroma_widget_alloc(sizeof(AromaNavigationRail));
    if (!rail)
        return NULL;
    memset(rail, 0, sizeof(*rail));
    rail->rect.x = m3_dp(x);
    rail->rect.y = m3_dp(y);
    rail->rect.width = width > 0 ? m3_dp(width) : m3_dp(80);
    rail->rect.height = height > 0 ? m3_dp(height) : m3_dp(640);
    rail->count = count;
    rail->hovered = -1;
    rail->pressed = -1;
    rail->hovered_menu = -1;
    rail->pressed_menu = -1;
    rail->active_pointer = -1;
    rail->active_mix[0] = 1.0f;
    rail->last_ms = aroma_time_now_ms();
    for (int i = 0; i < count; ++i)
        snprintf(rail->labels[i], sizeof(rail->labels[i]), "%s",
                 labels[i] ? labels[i] : "");

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, rail);
    if (!node) {
        aroma_widget_free(rail);
        return NULL;
    }
    node->destroy_cb = nav_rail_cleanup;
    aroma_node_set_draw_cb(node, aroma_navigation_rail_draw);
    aroma_node_invalidate(node);
    return node;
}

void aroma_navigation_rail_set_icon(AromaNode *node, int index,
                                    const char *icon, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    if (index < 0 || index >= rail->count)
        return;
    snprintf(rail->icons[index], sizeof(rail->icons[index]), "%s", icon ? icon : "");
    rail->item_icon_font[index] = icon_font;
    aroma_node_invalidate(node);
}

void aroma_navigation_rail_set_selected(AromaNode *node, int index)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    if (index < 0 || index >= rail->count || rail->selected == index)
        return;
    rail->selected = index;
    rail->last_ms = aroma_time_now_ms();
    m3_ticker_set(&rail->ticker, node, true);
    aroma_node_invalidate(node);
}

int aroma_navigation_rail_get_selected(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return -1;
    return ((AromaNavigationRail *)node->node_widget_ptr)->selected;
}

void aroma_navigation_rail_set_badge(AromaNode *node, int index, int count)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    if (index < 0 || index >= rail->count)
        return;
    rail->badge_count[index] = count;
    rail->badge_dot[index] = count <= 0;
    aroma_node_invalidate(node);
}

void aroma_navigation_rail_set_badge_dot(AromaNode *node, int index, bool dot)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    if (index < 0 || index >= rail->count)
        return;
    rail->badge_dot[index] = dot;
    aroma_node_invalidate(node);
}

void aroma_navigation_rail_set_on_select(AromaNode *node,
                                         AromaNavigationSelectCallback callback,
                                         void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    rail->on_select = callback;
    rail->user_data = user_data;
}

void aroma_navigation_rail_set_menu_icon(AromaNode *node, const char *icon,
                                         AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    snprintf(rail->menu_icon, sizeof(rail->menu_icon), "%s", icon ? icon : "");
    rail->menu_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_navigation_rail_set_on_menu_click(AromaNode *node,
                                             void (*callback)(void *),
                                             void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    rail->menu_callback = callback;
    rail->menu_user_data = user_data;
}

void aroma_navigation_rail_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaNavigationRail *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_navigation_rail_set_icon_font(AromaNode *node, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaNavigationRail *)node->node_widget_ptr)->icon_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_navigation_rail_set_expanded(AromaNode *node, bool expanded)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    if (rail->expanded == expanded)
        return;
    rail->expanded = expanded;
    if (expanded && rail->rect.width < m3_dp(160))
        rail->rect.width = m3_dp(256);
    else if (!expanded && rail->rect.width > m3_dp(200))
        rail->rect.width = m3_dp(80);
    rail->indicator_init = false;
    rail->last_ms = aroma_time_now_ms();
    m3_ticker_set(&rail->ticker, node, true);
    aroma_node_invalidate(node);
}

bool aroma_navigation_rail_is_expanded(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaNavigationRail *)node->node_widget_ptr)->expanded;
}

static bool rail_menu_rect(AromaNavigationRail *rail, int *x, int *y, int *w,
                           int *h)
{
    if (x) *x = rail->rect.x + (rail->expanded ? m3_dp(8) : (rail->rect.width - m3_dp(48)) / 2);
    if (y) *y = rail->rect.y + m3_dp(8);
    if (w) *w = m3_dp(48);
    if (h) *h = m3_dp(48);
    return true;
}

static int rail_item_height(AromaNavigationRail *rail)
{
    return rail->expanded ? m3_dp(56) : m3_dp(64);
}

static int rail_items_top(AromaNavigationRail *rail)
{
    return rail->rect.y + m3_dp(64);
}

static int rail_index_at(AromaNavigationRail *rail, int x, int y)
{
    if (!rail || x < rail->rect.x || x >= rail->rect.x + rail->rect.width)
        return -1;
    int top = rail_items_top(rail);
    int item_h = rail_item_height(rail);
    if (y < top)
        return -1;
    int index = (y - top) / item_h;
    if (index < 0 || index >= rail->count)
        return -1;
    int item_y = top + index * item_h;
    bool in_item = rail->expanded
                       ? m3_point_in_rect(x, y, rail->rect.x + m3_dp(12), item_y,
                                          rail->rect.width - m3_dp(24), item_h)
                       : true;
    return in_item ? index : -1;
}

static float rail_item_center(AromaNavigationRail *rail, int index)
{
    int item_h = rail_item_height(rail);
    int y = rail_items_top(rail) + index * item_h;
    return (float)y + (float)item_h * 0.5f;
}

static void rail_activate(AromaNode *node, AromaNavigationRail *rail, int index,
                          void *user_data)
{
    if (!rail || index < 0 || index >= rail->count)
        return;
    rail->selected = index;
    rail->last_ms = aroma_time_now_ms();
    m3_ticker_set(&rail->ticker, node, true);
    if (rail->on_select)
        rail->on_select(node, index, rail->user_data);
    aroma_node_invalidate(node);
    m3_request_redraw(user_data);
}

static bool rail_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaNavigationRail *rail =
        (AromaNavigationRail *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    int mx, my, mw, mh;
    rail_menu_rect(rail, &mx, &my, &mw, &mh);
    bool in_menu = m3_point_in_rect(x, y, mx, my, mw, mh);
    int index = rail_index_at(rail, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (rail->hovered != index) { rail->hovered = index; changed = true; }
        if (rail->hovered_menu != in_menu) { rail->hovered_menu = in_menu; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (rail->hovered != -1 || rail->pressed != -1 ||
            rail->hovered_menu != -1 || rail->pressed_menu != -1) {
            rail->hovered = -1;
            rail->pressed = -1;
            rail->hovered_menu = -1;
            rail->pressed_menu = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (index >= 0) { rail->pressed = index; changed = true; }
        if (in_menu) { rail->pressed_menu = true; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_RELEASE: {
        int pressed = rail->pressed;
        bool pressed_menu = rail->pressed_menu;
        if (rail->pressed != -1) { rail->pressed = -1; changed = true; }
        if (rail->pressed_menu) { rail->pressed_menu = false; changed = true; }
        if (in_menu && pressed_menu) {
            if (rail->menu_callback)
                rail->menu_callback(rail->menu_user_data);
            m3_request_redraw(user_data);
            return true;
        }
        if (index >= 0 && pressed == index) {
            rail_activate(event->target_node, rail, index, user_data);
            return true;
        }
        break;
    }
    case EVENT_TYPE_TOUCH_DOWN:
        if (rail->active_pointer == -1 && (index >= 0 || in_menu)) {
            rail->active_pointer = event->data.touch.id;
            rail->pressed = index;
            rail->pressed_menu = in_menu;
            rail->hovered = index;
            rail->hovered_menu = in_menu;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (rail->active_pointer == event->data.touch.id) {
            if (rail->hovered != index) { rail->hovered = index; changed = true; }
            if (rail->hovered_menu != in_menu) { rail->hovered_menu = in_menu; changed = true; }
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (rail->active_pointer == event->data.touch.id) {
            rail->active_pointer = -1;
            rail->pressed = -1;
            rail->pressed_menu = false;
            rail->hovered = -1;
            rail->hovered_menu = -1;
            changed = true;
            if (in_menu) {
                if (rail->menu_callback)
                    rail->menu_callback(rail->menu_user_data);
                m3_request_redraw(user_data);
                return true;
            }
            if (index >= 0) {
                rail_activate(event->target_node, rail, index, user_data);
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

bool aroma_navigation_rail_setup_events(AromaNode *node,
                                        void (*on_redraw_callback)(void *),
                                        void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, rail_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, rail_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, rail_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, rail_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, rail_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, rail_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, rail_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, rail_event, ud, 80);
    return true;
}

void aroma_navigation_rail_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaNavigationRail *rail = (AromaNavigationRail *)node->node_widget_ptr;
    if (rail->count <= 0)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    AromaTheme theme = m3_theme();
    uint32_t bg = m3_surface_container(1);
    uint32_t active_container = m3_secondary_container();
    uint32_t active_fg = m3_on_secondary_container();
    uint32_t inactive = theme.colors.text_secondary;
    AromaFont *font = rail->font ? rail->font : m3_default_font(node);
    AromaFont *icon_font = rail->icon_font ? rail->icon_font : font;
    float dt = m3_frame_dt(&rail->last_ms);
    bool animating = false;
    animating |= m3_approach(&rail->menu_hover_mix,
                             rail->hovered_menu == 1 ? 1.0f : 0.0f, dt, 22.0f);
    animating |= m3_approach(&rail->menu_press_mix,
                             rail->pressed_menu ? 1.0f : 0.0f, dt, 26.0f);
    for (int i = 0; i < rail->count; ++i) {
        animating |= m3_approach(&rail->hover_mix[i],
                                 rail->hovered == i ? 1.0f : 0.0f, dt, 22.0f);
        animating |= m3_approach(&rail->press_mix[i],
                                 rail->pressed == i ? 1.0f : 0.0f, dt, 26.0f);
        animating |= m3_approach(&rail->active_mix[i],
                                 rail->selected == i ? 1.0f : 0.0f, dt, 18.0f);
    }

    gfx->fill_rectangle(window_id, rail->rect.x, rail->rect.y, rail->rect.width,
                        rail->rect.height, bg, false, 0.0f);
    gfx->fill_rectangle(window_id, rail->rect.x + rail->rect.width - m3_dp(1),
                        rail->rect.y, m3_dp(1), rail->rect.height,
                        m3_outline_variant(), false, 0.0f);

    int mx, my, mw, mh;
    rail_menu_rect(rail, &mx, &my, &mw, &mh);
    float menu_state = 0.08f * rail->menu_hover_mix +
                       0.12f * rail->menu_press_mix;
    if (menu_state > 0.002f) {
        uint32_t state = m3_state_color(bg, theme.colors.text_primary,
                                        menu_state);
        gfx->fill_rectangle(window_id, mx, my, mw, mh, state, true,
                            (float)mw * 0.5f);
    }
    if (rail->menu_icon[0]) {
        AromaFont *mf = rail->menu_font ? rail->menu_font : icon_font;
        m3_draw_icon(window_id, mf, rail->menu_icon, mx + mw / 2, my + mh / 2,
                     m3_dp(24), theme.colors.text_primary);
    } else {
        int cx = mx + mw / 2;
        int cy = my + mh / 2;
        int thickness = m3_dp(2);
        for (int i = -1; i <= 1; ++i) {
            gfx->draw_line(window_id, cx - m3_dp(9), cy + i * m3_dp(6),
                           cx + m3_dp(9), cy + i * m3_dp(6),
                           theme.colors.text_primary, (float)thickness, true);
        }
    }

    float target_y = rail_item_center(rail, rail->selected);
    if (!rail->indicator_init) {
        rail->indicator_y = target_y;
        rail->indicator_init = true;
    } else {
        float factor = 1.0f - expf(-18.0f * dt);
        rail->indicator_y += (target_y - rail->indicator_y) * factor;
    }
    bool settling = fabsf(target_y - rail->indicator_y) > 0.4f;
    animating |= settling;
    m3_ticker_set(&rail->ticker, node, animating);

    int item_h = rail_item_height(rail);
    int top = rail_items_top(rail);
    int indicator_h = rail->expanded ? m3_dp(56) : m3_dp(32);
    int indicator_w = rail->expanded ? rail->rect.width - m3_dp(24) : m3_dp(56);

    float label_scale = 1.0f;
    if (font) {
        int px = aroma_font_get_px_size(font);
        if (px > 0)
            label_scale = (float)m3_dp(rail->expanded ? 14 : 12) / (float)px;
        if (label_scale > 1.0f)
            label_scale = 1.0f;
        if (label_scale < 0.55f)
            label_scale = 0.55f;
    }

    for (int i = 0; i < rail->count; ++i) {
        int item_y = top + i * item_h;
        bool active = i == rail->selected;
        int ind_x = rail->expanded ? rail->rect.x + m3_dp(12)
                                   : rail->rect.x + (rail->rect.width - indicator_w) / 2;
        int ind_y = rail->expanded
                        ? item_y
                        : item_y + (item_h - indicator_h) / 2;
        if (active && !rail->expanded)
            ind_y = (int)(rail->indicator_y - indicator_h * 0.5f + 0.5f);
        float active_mix = rail->active_mix[i];
        float item_state = 0.08f * rail->hover_mix[i] +
                           0.12f * rail->press_mix[i];
        uint32_t item_bg = aroma_color_blend(bg, active_container, active_mix);
        if (active_mix > 0.002f || item_state > 0.002f) {
            uint32_t fg_state = aroma_color_blend(
                theme.colors.text_primary, active_fg, active_mix);
            uint32_t container = m3_state_color(item_bg, fg_state, item_state);
            gfx->fill_rectangle(window_id, ind_x, ind_y, indicator_w, indicator_h,
                                container, true, indicator_h * 0.5f);
        }

        uint32_t content_color = aroma_color_blend(inactive, active_fg,
                                                   active_mix);
        if (rail->expanded) {
            int icon_cx = ind_x + m3_dp(28);
            int icon_cy = item_y + item_h / 2;
            AromaFont *ifont = rail->item_icon_font[i] ? rail->item_icon_font[i]
                                                       : icon_font;
            m3_draw_icon(window_id, ifont, rail->icons[i], icon_cx, icon_cy,
                         m3_dp(24), content_color);
            if (rail->badge_count[i] > 0 || rail->badge_dot[i]) {
                m3_draw_badge(window_id, icon_cx + m3_dp(14), icon_cy - m3_dp(16),
                              rail->badge_count[i], rail->badge_dot[i], 99, font,
                              theme.colors.error, m3_on_color(theme.colors.error));
            }
            uint32_t label_color = aroma_color_blend(
                theme.colors.text_secondary, theme.colors.text_primary,
                active_mix);
            m3_draw_text(window_id, font, rail->labels[i], ind_x + m3_dp(56),
                         icon_cy - (int)(aroma_font_get_line_height(font) *
                                         label_scale * 0.5f + 0.5f),
                         indicator_w - m3_dp(64), label_color, label_scale);
        } else {
            int icon_cx = ind_x + indicator_w / 2;
            int slot_ind_y = item_y + (item_h - indicator_h) / 2;
            int icon_cy = slot_ind_y + indicator_h / 2;
            AromaFont *ifont = rail->item_icon_font[i] ? rail->item_icon_font[i]
                                                       : icon_font;
            m3_draw_icon(window_id, ifont, rail->icons[i], icon_cx, icon_cy,
                         m3_dp(24), content_color);
            if (rail->badge_count[i] > 0 || rail->badge_dot[i]) {
                m3_draw_badge(window_id, icon_cx + m3_dp(14), icon_cy - m3_dp(16),
                              rail->badge_count[i], rail->badge_dot[i], 99, font,
                              theme.colors.error, m3_on_color(theme.colors.error));
            }
            uint32_t label_color = aroma_color_blend(
                theme.colors.text_secondary, theme.colors.text_primary,
                active_mix);
            m3_draw_text_centered(window_id, font, rail->labels[i],
                                  rail->rect.x + m3_dp(4), item_y + m3_dp(40),
                                  rail->rect.width - m3_dp(8), m3_dp(18),
                                  label_color, label_scale);
        }
    }
}

void aroma_navigation_rail_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
