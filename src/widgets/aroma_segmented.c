#include "widgets/aroma_segmented.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <stdio.h>
#include <string.h>

typedef struct AromaSegmented {
    AromaRect rect;
    char labels[AROMA_SEGMENTED_MAX][AROMA_M3_LABEL_MAX];
    char icons[AROMA_SEGMENTED_MAX][24];
    AromaFont *item_icon_font[AROMA_SEGMENTED_MAX];
    bool selected[AROMA_SEGMENTED_MAX];
    float hover_mix[AROMA_SEGMENTED_MAX];
    float press_mix[AROMA_SEGMENTED_MAX];
    float select_mix[AROMA_SEGMENTED_MAX];
    int count;
    bool multi_select;
    int hovered;
    int pressed;
    int active_pointer;
    AromaFont *font;
    AromaFont *icon_font;
    AromaNavigationSelectCallback on_change;
    void *user_data;
    uint64_t last_ms;
    AromaM3Ticker ticker;
} AromaSegmented;

static void segmented_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSegmented *button =
        (AromaSegmented *)node->node_widget_ptr;
    m3_ticker_cancel(&button->ticker);
}

static void segment_fill(AromaGraphicsInterface *gfx, size_t window_id, int x,
                         int y, int w, int h, uint32_t color, bool left_round,
                         bool right_round)
{
    if (w <= 0 || h <= 0)
        return;
    float radius = h * 0.5f;
    if (left_round && right_round) {
        gfx->fill_rectangle(window_id, x, y, w, h, color, true, radius);
    } else if (left_round) {
        int cap = h;
        if (cap > w)
            cap = w;
        gfx->fill_rectangle(window_id, x, y, cap, h, color, true, radius);
        if (w > cap)
            gfx->fill_rectangle(window_id, x + cap / 2, y, w - cap / 2, h,
                                color, false, 0.0f);
    } else if (right_round) {
        int cap = h;
        if (cap > w)
            cap = w;
        gfx->fill_rectangle(window_id, x + w - cap, y, cap, h, color, true,
                            radius);
        if (w > cap)
            gfx->fill_rectangle(window_id, x, y, w - cap / 2, h, color, false,
                                0.0f);
    } else {
        gfx->fill_rectangle(window_id, x, y, w, h, color, false, 0.0f);
    }
}

AromaNode *aroma_segmented_create_ex(AromaNode *parent, int x, int y,
                                         int width, int height,
                                         const char *const *labels, int count,
                                         bool multi_select)
{
    if (!parent || !labels || count <= 0)
        return NULL;
    if (count > AROMA_SEGMENTED_MAX)
        count = AROMA_SEGMENTED_MAX;

    AromaSegmented *button =
        (AromaSegmented *)aroma_widget_alloc(sizeof(AromaSegmented));
    if (!button)
        return NULL;
    memset(button, 0, sizeof(*button));
    button->rect.x = m3_dp(x);
    button->rect.y = m3_dp(y);
    button->rect.width = width > 0 ? m3_dp(width) : m3_dp(360);
    button->rect.height = height > 0 ? m3_dp(height) : m3_dp(40);
    button->count = count;
    button->multi_select = multi_select;
    button->hovered = -1;
    button->pressed = -1;
    button->active_pointer = -1;
    button->last_ms = aroma_time_now_ms();
    for (int i = 0; i < count; ++i)
        snprintf(button->labels[i], sizeof(button->labels[i]), "%s",
                 labels[i] ? labels[i] : "");
    if (!multi_select) {
        button->selected[0] = true;
        button->select_mix[0] = 1.0f;
    }

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, button);
    if (!node) {
        aroma_widget_free(button);
        return NULL;
    }
    node->destroy_cb = segmented_cleanup;
    aroma_node_set_draw_cb(node, aroma_segmented_draw);
    aroma_node_invalidate(node);
    return node;
}

void aroma_segmented_set_icon(AromaNode *node, int index,
                                     const char *icon, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSegmented *button = (AromaSegmented *)node->node_widget_ptr;
    if (index < 0 || index >= button->count)
        return;
    snprintf(button->icons[index], sizeof(button->icons[index]), "%s",
             icon ? icon : "");
    button->item_icon_font[index] = icon_font;
    aroma_node_invalidate(node);
}

void aroma_segmented_set_item_selected(AromaNode *node, int index,
                                         bool selected)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSegmented *button = (AromaSegmented *)node->node_widget_ptr;
    if (index < 0 || index >= button->count)
        return;
    if (!button->multi_select) {
        if (selected) {
            for (int i = 0; i < button->count; ++i)
                button->selected[i] = i == index;
        } else {
            button->selected[index] = false;
        }
    } else {
        button->selected[index] = selected;
    }
    button->last_ms = aroma_time_now_ms();
    aroma_node_invalidate(node);
}

bool aroma_segmented_is_item_selected(AromaNode *node, int index)
{
    if (!node || !node->node_widget_ptr)
        return false;
    AromaSegmented *button = (AromaSegmented *)node->node_widget_ptr;
    if (index < 0 || index >= button->count)
        return false;
    return button->selected[index];
}

int aroma_segmented_get_selected(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return -1;
    AromaSegmented *button = (AromaSegmented *)node->node_widget_ptr;
    for (int i = 0; i < button->count; ++i) {
        if (button->selected[i])
            return i;
    }
    return -1;
}

void aroma_segmented_set_on_change(AromaNode *node,
                                          AromaNavigationSelectCallback callback,
                                          void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSegmented *button = (AromaSegmented *)node->node_widget_ptr;
    button->on_change = callback;
    button->user_data = user_data;
}

void aroma_segmented_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSegmented *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

static int segment_index_at(AromaSegmented *button, int x, int y)
{
    if (!button || y < button->rect.y || y > button->rect.y + button->rect.height ||
        x < button->rect.x || x >= button->rect.x + button->rect.width)
        return -1;
    int index = (x - button->rect.x) * button->count / button->rect.width;
    if (index < 0)
        index = 0;
    if (index >= button->count)
        index = button->count - 1;
    return index;
}

static void segment_toggle(AromaNode *node, AromaSegmented *button,
                           int index, void *user_data)
{
    if (index < 0 || index >= button->count)
        return;
    bool changed = false;
    if (button->multi_select) {
        button->selected[index] = !button->selected[index];
        changed = true;
    } else {
        if (!button->selected[index]) {
            for (int i = 0; i < button->count; ++i)
                button->selected[i] = i == index;
            changed = true;
        }
    }
    if (changed) {
        button->last_ms = aroma_time_now_ms();
        if (button->on_change)
            button->on_change(node, index, button->user_data);
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
    }
}

static bool segmented_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSegmented *button =
        (AromaSegmented *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);
    int index = segment_index_at(button, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (button->hovered != index) { button->hovered = index; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (button->hovered != -1 || button->pressed != -1) {
            button->hovered = -1;
            button->pressed = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (index >= 0) { button->pressed = index; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_RELEASE:
        if (button->pressed != -1) {
            int pressed = button->pressed;
            button->pressed = -1;
            changed = true;
            if (index >= 0 && pressed == index) {
                segment_toggle(event->target_node, button, index, user_data);
                return true;
            }
        }
        break;
    case EVENT_TYPE_TOUCH_DOWN:
        if (button->active_pointer == -1 && index >= 0) {
            button->active_pointer = event->data.touch.id;
            button->pressed = index;
            button->hovered = index;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (button->active_pointer == event->data.touch.id &&
            button->hovered != index) {
            button->hovered = index;
            changed = true;
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (button->active_pointer == event->data.touch.id) {
            button->active_pointer = -1;
            button->pressed = -1;
            button->hovered = -1;
            changed = true;
            if (index >= 0) {
                segment_toggle(event->target_node, button, index, user_data);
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

bool aroma_segmented_setup_events(AromaNode *node,
                                         void (*on_redraw_callback)(void *),
                                         void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, segmented_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, segmented_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, segmented_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, segmented_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, segmented_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, segmented_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, segmented_event, ud, 80);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, segmented_event, ud, 80);
    return true;
}

void aroma_segmented_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaSegmented *button =
        (AromaSegmented *)node->node_widget_ptr;
    if (button->count <= 0)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    float dt = m3_frame_dt(&button->last_ms);
    bool animating = false;
    for (int i = 0; i < button->count; ++i) {
        animating |= m3_approach(&button->hover_mix[i],
                                 button->hovered == i ? 1.0f : 0.0f,
                                 dt, 20.0f);
        animating |= m3_approach(&button->press_mix[i],
                                 button->pressed == i ? 1.0f : 0.0f,
                                 dt, 24.0f);
        animating |= m3_approach(&button->select_mix[i],
                                 button->selected[i] ? 1.0f : 0.0f,
                                 dt, 18.0f);
    }
    m3_ticker_set(&button->ticker, node, animating);

    AromaTheme theme = m3_theme();
    uint32_t surface = theme.colors.surface;
    uint32_t selected_bg = m3_secondary_container();
    uint32_t outline = theme.colors.border;
    uint32_t text = theme.colors.text_primary;
    uint32_t text_selected = m3_on_secondary_container();
    AromaFont *font = button->font ? button->font : m3_default_font(node);
    AromaFont *icon_font = button->icon_font ? button->icon_font : font;

    segment_fill(gfx, window_id, button->rect.x, button->rect.y,
                 button->rect.width, button->rect.height, surface, true, true);

    int left = button->rect.x;
    int h = button->rect.height;
    for (int i = 0; i < button->count; ++i) {
        int right = button->rect.x + button->rect.width * (i + 1) / button->count;
        int w = right - left;
        bool selected = button->selected[i];
        float selected_mix = button->select_mix[i];
        float hover_mix = button->hover_mix[i];
        float press_mix = button->press_mix[i];
        uint32_t fill = aroma_color_blend(surface, selected_bg, selected_mix);
        fill = m3_state_color(fill, selected ? text_selected : text,
                              0.08f * hover_mix + 0.12f * press_mix);
        if (selected_mix > 0.002f || hover_mix > 0.002f || press_mix > 0.002f)
            segment_fill(gfx, window_id, left, button->rect.y, w, h, fill,
                         i == 0, i == button->count - 1);
        if (i > 0)
            gfx->fill_rectangle(window_id, left, button->rect.y,
                                m3_dp(1), button->rect.height,
                                m3_outline_variant(), false, 0.0f);

        float scale = 1.0f;
        if (font) {
            int fpx = aroma_font_get_px_size(font);
            if (fpx > 0)
                scale = (float)m3_dp(14) / (float)fpx;
            if (scale > 1.0f)
                scale = 1.0f;
            if (scale < 0.55f)
                scale = 0.55f;
        }

        int content_x = left;
        int content_w = w;
        bool have_leading = button->icons[i][0] != '\0';
        uint32_t content_color = aroma_color_blend(
            text, text_selected, selected_mix);
        if (have_leading) {
            AromaFont *ifont = button->item_icon_font[i] ? button->item_icon_font[i]
                                                         : icon_font;
            int icon_cx = content_x + m3_dp(20);
            m3_draw_icon(window_id, ifont, button->icons[i], icon_cx,
                         button->rect.y + h / 2, m3_dp(18), content_color);
            content_x += m3_dp(32);
            content_w -= m3_dp(32);
        }
        m3_draw_text_centered(window_id, font, button->labels[i], content_x,
                              button->rect.y, content_w, h, content_color,
                              scale);
        left = right;
    }

    gfx->draw_hollow_rectangle(window_id, button->rect.x, button->rect.y,
                               button->rect.width, button->rect.height, outline,
                               m3_dp(1), true, h * 0.5f);
}

void aroma_segmented_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}

/* Original single-select entry point. */
AromaNode *aroma_segmented_create(AromaNode *parent, int x, int y, int width,
                                  int height, const char **labels, int count)
{
    return aroma_segmented_create_ex(parent, x, y, width, height,
                                     (const char *const *)labels, count, false);
}

/* Old API selected by index.  Force exactly one segment for compatibility. */
void aroma_segmented_set_selected(AromaNode *node, int index)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSegmented *button = (AromaSegmented *)node->node_widget_ptr;
    if (index < 0 || index >= button->count)
        return;
    for (int i = 0; i < button->count; ++i)
        aroma_segmented_set_item_selected(node, i, i == index);
    aroma_segmented_set_item_selected(node, index, true);
}
