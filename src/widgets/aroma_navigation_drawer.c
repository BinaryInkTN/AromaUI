#include "widgets/aroma_navigation_drawer.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <string.h>

typedef struct AromaNavigationDrawer {
    AromaRect rect;
    int panel_x;
    int panel_y;
    int panel_w;
    int panel_h;
    AromaNavigationDrawerVariant variant;
    bool open;
    bool closing;
    float progress;
    uint64_t last_ms;
    AromaM3Ticker ticker;

    char labels[AROMA_NAVIGATION_DRAWER_MAX][AROMA_M3_LABEL_MAX];
    char icons[AROMA_NAVIGATION_DRAWER_MAX][24];
    AromaFont *item_icon_font[AROMA_NAVIGATION_DRAWER_MAX];
    float hover_mix[AROMA_NAVIGATION_DRAWER_MAX];
    float press_mix[AROMA_NAVIGATION_DRAWER_MAX];
    float active_mix[AROMA_NAVIGATION_DRAWER_MAX];
    int count;
    int selected;
    int hovered;
    int pressed;
    int active_pointer;

    char title[160];
    char subtitle[160];
    AromaFont *font;
    AromaFont *icon_font;
    AromaNavigationSelectCallback on_select;
    void *select_user_data;
    void (*on_dismiss)(void *);
    void *dismiss_user_data;
} AromaNavigationDrawer;

extern void aroma_navigation_drawer_draw(AromaNode *node, size_t window_id);

static void nav_drawer_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    m3_ticker_cancel(&drawer->ticker);
}

AromaNode *aroma_navigation_drawer_create(AromaNode *parent, int x, int y,
                                          int width, int height,
                                          AromaNavigationDrawerVariant variant,
                                          const char *const *labels, int count)
{
    if (!parent || !labels || count <= 0)
        return NULL;
    if (count > AROMA_NAVIGATION_DRAWER_MAX)
        count = AROMA_NAVIGATION_DRAWER_MAX;

    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)aroma_widget_alloc(sizeof(AromaNavigationDrawer));
    if (!drawer)
        return NULL;
    memset(drawer, 0, sizeof(*drawer));
    drawer->panel_x = m3_dp(x);
    drawer->panel_y = m3_dp(y);
    drawer->panel_w = width > 0 ? m3_dp(width) : m3_dp(360);
    drawer->panel_h = height > 0 ? m3_dp(height) : m3_dp(640);
    drawer->rect.x = drawer->panel_x;
    drawer->rect.y = drawer->panel_y;
    drawer->rect.width = drawer->panel_w;
    drawer->rect.height = drawer->panel_h;
    drawer->variant = variant;
    drawer->open = variant == AROMA_NAVIGATION_DRAWER_STANDARD;
    drawer->progress = drawer->open ? 1.0f : 0.0f;
    drawer->count = count;
    drawer->hovered = -1;
    drawer->pressed = -1;
    drawer->active_pointer = -1;
    drawer->active_mix[0] = 1.0f;
    drawer->last_ms = aroma_time_now_ms();
    for (int i = 0; i < count; ++i)
        snprintf(drawer->labels[i], sizeof(drawer->labels[i]), "%s",
                 labels[i] ? labels[i] : "");

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, drawer);
    if (!node) {
        aroma_widget_free(drawer);
        return NULL;
    }
    node->destroy_cb = nav_drawer_cleanup;
    if (variant == AROMA_NAVIGATION_DRAWER_MODAL)
        aroma_node_set_hidden(node, true);
    aroma_node_set_draw_cb(node, aroma_navigation_drawer_draw);
    aroma_node_invalidate(node);
    return node;
}

void aroma_navigation_drawer_set_header(AromaNode *node, const char *title,
                                        const char *subtitle)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    snprintf(drawer->title, sizeof(drawer->title), "%s", title ? title : "");
    snprintf(drawer->subtitle, sizeof(drawer->subtitle), "%s",
             subtitle ? subtitle : "");
    aroma_node_invalidate(node);
}

void aroma_navigation_drawer_set_icon(AromaNode *node, int index,
                                      const char *icon, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    if (index < 0 || index >= drawer->count)
        return;
    snprintf(drawer->icons[index], sizeof(drawer->icons[index]), "%s",
             icon ? icon : "");
    drawer->item_icon_font[index] = icon_font;
    aroma_node_invalidate(node);
}

void aroma_navigation_drawer_set_selected(AromaNode *node, int index)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    if (index < 0 || index >= drawer->count)
        return;
    drawer->selected = index;
    aroma_node_invalidate(node);
}

int aroma_navigation_drawer_get_selected(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return -1;
    return ((AromaNavigationDrawer *)node->node_widget_ptr)->selected;
}

void aroma_navigation_drawer_set_on_select(AromaNode *node,
                                           AromaNavigationSelectCallback callback,
                                           void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    drawer->on_select = callback;
    drawer->select_user_data = user_data;
}

void aroma_navigation_drawer_set_on_dismiss(AromaNode *node,
                                            void (*callback)(void *),
                                            void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    drawer->on_dismiss = callback;
    drawer->dismiss_user_data = user_data;
}

void aroma_navigation_drawer_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaNavigationDrawer *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_navigation_drawer_set_icon_font(AromaNode *node,
                                           AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaNavigationDrawer *)node->node_widget_ptr)->icon_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_navigation_drawer_show(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    bool was_hidden = aroma_node_is_hidden(node);
    if (was_hidden)
        drawer->progress = 0.0f;
    drawer->open = true;
    drawer->closing = false;
    drawer->last_ms = aroma_time_now_ms();
    aroma_node_set_hidden(node, false);
    if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL) {
        AromaRect bounds;
        m3_overlay_bounds(node->parent_node, &bounds);
        drawer->rect = bounds;
        m3_ticker_set(&drawer->ticker, node, true);
    }
    aroma_node_invalidate(node);
}

void aroma_navigation_drawer_hide(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    if (!drawer->open && aroma_node_is_hidden(node))
        return;
    drawer->open = false;
    drawer->closing = true;
    drawer->last_ms = aroma_time_now_ms();
    if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL) {
        m3_ticker_set(&drawer->ticker, node, true);
    } else {
        drawer->closing = false;
        drawer->progress = 0.0f;
        aroma_node_set_hidden(node, true);
    }
    aroma_node_invalidate(node);
}

bool aroma_navigation_drawer_is_open(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaNavigationDrawer *)node->node_widget_ptr)->open;
}

bool aroma_navigation_drawer_is_modal(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    return drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL;
}

static void drawer_geometry(AromaNavigationDrawer *drawer, int *px, int *py,
                            int *pw, int *ph)
{
    int x = drawer->rect.x;
    if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL)
        x -= (int)((1.0f - drawer->progress) * (float)drawer->panel_w + 0.5f);
    int h = drawer->panel_h;
    if (h <= 0 || h > drawer->rect.height)
        h = drawer->rect.height;
    if (px) *px = x;
    if (py) *py = drawer->rect.y;
    if (pw) *pw = drawer->panel_w;
    if (ph) *ph = h;
}

static int drawer_header_height(AromaNavigationDrawer *drawer)
{
    return drawer->title[0] || drawer->subtitle[0] ? m3_dp(96) : m3_dp(24);
}

static int drawer_items_top(AromaNavigationDrawer *drawer)
{
    return drawer->rect.y + drawer_header_height(drawer) + m3_dp(8);
}

static int drawer_item_height(void)
{
    return m3_dp(56);
}

static int drawer_index_at(AromaNavigationDrawer *drawer, int x, int y)
{
    int px, py, pw, ph;
    drawer_geometry(drawer, &px, &py, &pw, &ph);
    int item_x = px + m3_dp(12);
    int item_w = pw - m3_dp(24);
    int top = drawer_items_top(drawer);
    int item_h = drawer_item_height();
    if (x < item_x || x > item_x + item_w || y < top)
        return -1;
    int index = (y - top) / item_h;
    if (index < 0 || index >= drawer->count)
        return -1;
    return index;
}

static void drawer_close_for_dismiss(AromaNode *node,
                                     AromaNavigationDrawer *drawer)
{
    if (drawer->variant != AROMA_NAVIGATION_DRAWER_MODAL) {
        if (drawer->on_dismiss)
            drawer->on_dismiss(drawer->dismiss_user_data);
        return;
    }
    if (!drawer->open && aroma_node_is_hidden(node))
        return;
    drawer->open = false;
    drawer->closing = true;
    drawer->last_ms = aroma_time_now_ms();
    m3_ticker_set(&drawer->ticker, node, true);
    if (drawer->on_dismiss)
        drawer->on_dismiss(drawer->dismiss_user_data);
    aroma_node_invalidate(node);
}

static void drawer_select(AromaNode *node, AromaNavigationDrawer *drawer,
                          int index, void *user_data)
{
    if (index < 0 || index >= drawer->count)
        return;
    drawer->selected = index;
    if (drawer->on_select)
        drawer->on_select(node, index, drawer->select_user_data);
    if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL) {
        drawer->open = false;
        drawer->closing = true;
        drawer->last_ms = aroma_time_now_ms();
        m3_ticker_set(&drawer->ticker, node, true);
    }
    aroma_node_invalidate(node);
    m3_request_redraw(user_data);
}

static bool drawer_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)event->target_node->node_widget_ptr;
    if (event->event_type == EVENT_TYPE_BACK_PRESS)
    {
        if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL && drawer->open)
        {
            drawer_close_for_dismiss(event->target_node, drawer);
            m3_request_redraw(user_data);
            return true;
        }
        return false;
    }
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    int px, py, pw, ph;
    drawer_geometry(drawer, &px, &py, &pw, &ph);
    bool in_panel = m3_point_in_rect(x, y, px, py, pw, ph);
    int index = drawer_index_at(drawer, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (drawer->hovered != index) { drawer->hovered = index; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (drawer->hovered != -1 || drawer->pressed != -1) {
            drawer->hovered = -1;
            drawer->pressed = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (index >= 0 && drawer->pressed != index) {
            drawer->pressed = index;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_RELEASE: {
        int pressed = drawer->pressed;
        if (drawer->pressed != -1) {
            drawer->pressed = -1;
            changed = true;
        }
        if (index >= 0 && pressed == index) {
            drawer_select(event->target_node, drawer, index, user_data);
            return true;
        }
        if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL && !in_panel) {
            drawer_close_for_dismiss(event->target_node, drawer);
            m3_request_redraw(user_data);
            return true;
        }
        break;
    }
    case EVENT_TYPE_TOUCH_DOWN:
        if (drawer->active_pointer == -1 &&
            (index >= 0 || (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL && !in_panel))) {
            drawer->active_pointer = event->data.touch.id;
            drawer->pressed = index;
            drawer->hovered = index;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (drawer->active_pointer == event->data.touch.id &&
            drawer->hovered != index) {
            drawer->hovered = index;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (drawer->active_pointer == event->data.touch.id) {
            drawer->active_pointer = -1;
            drawer->pressed = -1;
            drawer->hovered = -1;
            changed = true;
            if (index >= 0) {
                drawer_select(event->target_node, drawer, index, user_data);
                return true;
            }
            if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL && !in_panel) {
                drawer_close_for_dismiss(event->target_node, drawer);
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

bool aroma_navigation_drawer_setup_events(AromaNode *node,
                                          void (*on_redraw_callback)(void *),
                                          void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, drawer_event, ud, 85);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_BACK_PRESS, drawer_event, ud, 95);
    return true;
}

void aroma_navigation_drawer_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaNavigationDrawer *drawer =
        (AromaNavigationDrawer *)node->node_widget_ptr;
    if (drawer->count <= 0)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL) {
        AromaRect bounds;
        m3_overlay_bounds(node->parent_node, &bounds);
        drawer->rect = bounds;
    }

    float dt = m3_frame_dt(&drawer->last_ms);
    bool state_animating = false;
    for (int i = 0; i < drawer->count; ++i) {
        state_animating |= m3_approach(&drawer->hover_mix[i],
                                       drawer->hovered == i ? 1.0f : 0.0f,
                                       dt, 22.0f);
        state_animating |= m3_approach(&drawer->press_mix[i],
                                       drawer->pressed == i ? 1.0f : 0.0f,
                                       dt, 26.0f);
        state_animating |= m3_approach(&drawer->active_mix[i],
                                       drawer->selected == i ? 1.0f : 0.0f,
                                       dt, 18.0f);
    }
    float target = drawer->open && !drawer->closing ? 1.0f : 0.0f;
    float factor = 1.0f - expf(-15.0f * dt);
    if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL) {
        drawer->progress += (target - drawer->progress) * factor;
        if (fabsf(target - drawer->progress) < 0.004f)
            drawer->progress = target;
        bool animating = fabsf(target - drawer->progress) > 0.004f ||
                         state_animating;
        m3_ticker_set(&drawer->ticker, node, animating);
        if (target == 0.0f && drawer->progress <= 0.001f && drawer->closing) {
            aroma_node_set_hidden(node, true);
            drawer->closing = false;
            drawer->open = false;
            m3_ticker_set(&drawer->ticker, node, false);
            return;
        }
    } else {
        drawer->progress = 1.0f;
        m3_ticker_set(&drawer->ticker, node, state_animating);
    }

    AromaTheme theme = m3_theme();
    uint32_t panel_bg = m3_surface_container(1);
    uint32_t active_container = m3_secondary_container();
    uint32_t active_fg = m3_on_secondary_container();
    uint32_t inactive = theme.colors.text_secondary;
    AromaFont *font = drawer->font ? drawer->font : m3_default_font(node);
    AromaFont *icon_font = drawer->icon_font ? drawer->icon_font : font;

    if (drawer->variant == AROMA_NAVIGATION_DRAWER_MODAL) {
        uint32_t scrim = m3_alpha(0x000000, 0.32f * drawer->progress);
        gfx->fill_rectangle(window_id, drawer->rect.x, drawer->rect.y,
                            drawer->rect.width, drawer->rect.height, scrim,
                            false, 0.0f);
    }

    int px, py, pw, ph;
    drawer_geometry(drawer, &px, &py, &pw, &ph);
    m3_draw_shadow(window_id, px, py, pw, ph, m3_dp_f(16), 1.5f);
    gfx->fill_rectangle(window_id, px, py, pw, ph, panel_bg, true,
                        m3_dp_f(16));
    if (drawer->variant == AROMA_NAVIGATION_DRAWER_STANDARD) {
        gfx->fill_rectangle(window_id, px, py, m3_dp(16), ph, panel_bg, false,
                            0.0f);
    } else {
        gfx->fill_rectangle(window_id, px, py, m3_dp(16), ph, panel_bg, false,
                            0.0f);
    }

    if (drawer->title[0]) {
        float title_scale = 1.45f;
        m3_draw_text(window_id, font, drawer->title, px + m3_dp(16),
                     py + m3_dp(20), pw - m3_dp(32), theme.colors.text_primary,
                     title_scale);
        if (drawer->subtitle[0]) {
            m3_draw_text(window_id, font, drawer->subtitle, px + m3_dp(16),
                         py + m3_dp(54), pw - m3_dp(32),
                         theme.colors.text_secondary, 0.85f);
        }
    }

    int item_x = px + m3_dp(12);
    int item_w = pw - m3_dp(24);
    int item_h = drawer_item_height();
    int top = drawer_items_top(drawer);
    float label_scale = 1.0f;
    if (font) {
        int fpx = aroma_font_get_px_size(font);
        if (fpx > 0)
            label_scale = (float)m3_dp(14) / (float)fpx;
        if (label_scale > 1.0f)
            label_scale = 1.0f;
        if (label_scale < 0.55f)
            label_scale = 0.55f;
    }

    for (int i = 0; i < drawer->count; ++i) {
        int iy = top + i * item_h;
        if (iy + item_h > py + ph)
            break;
        float active_mix = drawer->active_mix[i];
        float item_state = 0.08f * drawer->hover_mix[i] +
                           0.12f * drawer->press_mix[i];
        uint32_t item_bg = aroma_color_blend(panel_bg, active_container,
                                             active_mix);
        if (active_mix > 0.002f || item_state > 0.002f) {
            uint32_t fg_state = aroma_color_blend(
                theme.colors.text_primary, active_fg, active_mix);
            uint32_t container = m3_state_color(item_bg, fg_state, item_state);
            gfx->fill_rectangle(window_id, item_x, iy, item_w, item_h, container,
                                true, item_h * 0.5f);
        }
        AromaFont *ifont = drawer->item_icon_font[i] ? drawer->item_icon_font[i]
                                                     : icon_font;
        int icon_cx = item_x + m3_dp(28);
        int icon_cy = iy + item_h / 2;
        uint32_t content_color = aroma_color_blend(inactive, active_fg,
                                                   active_mix);
        m3_draw_icon(window_id, ifont, drawer->icons[i], icon_cx, icon_cy,
                     m3_dp(24), content_color);
        uint32_t label_color = aroma_color_blend(
            theme.colors.text_secondary, theme.colors.text_primary, active_mix);
        m3_draw_text(window_id, font, drawer->labels[i], item_x + m3_dp(56),
                     icon_cy - (int)(aroma_font_get_line_height(font) *
                                     label_scale * 0.5f + 0.5f),
                     item_w - m3_dp(64), label_color, label_scale);
    }
}

void aroma_navigation_drawer_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
