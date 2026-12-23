#include "widgets/aroma_search_view.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AROMA_SEARCH_VIEW_QUERY_MAX 256

typedef struct AromaSearchViewItem {
    char text[128];
    char subtitle[128];
    char icon[24];
    AromaFont *icon_font;
} AromaSearchViewItem;

typedef struct AromaSearchView {
    AromaRect rect;
    char query[AROMA_SEARCH_VIEW_QUERY_MAX];
    size_t query_len;
    char placeholder[160];
    AromaSearchViewItem items[AROMA_SEARCH_VIEW_MAX_ITEMS];
    int item_count;
    int hovered_item;
    int pressed_item;
    int highlighted_item;
    bool back_hovered;
    bool back_pressed;
    bool clear_hovered;
    bool clear_pressed;
    float back_hover_mix;
    float back_press_mix;
    float clear_hover_mix;
    float clear_press_mix;
    float item_mix[AROMA_SEARCH_VIEW_MAX_ITEMS];
    float item_press_mix[AROMA_SEARCH_VIEW_MAX_ITEMS];
    int active_pointer;
    int scroll_y;
    int maximum_scroll;
    bool dragging;
    int drag_start_y;
    int drag_start_scroll;
    bool open;
    bool closing;
    bool focused;
    float progress;
    uint64_t last_ms;
    AromaFont *font;
    AromaFont *icon_font;
    bool (*on_change)(AromaNode *, const char *, void *);
    void *change_user_data;
    bool (*on_submit)(AromaNode *, const char *, void *);
    void *submit_user_data;
    AromaSearchSelectCallback on_select;
    void *select_user_data;
    void (*on_dismiss)(void *);
    void *dismiss_user_data;
    AromaM3Ticker ticker;
} AromaSearchView;

extern void aroma_search_view_draw(AromaNode *node, size_t window_id);

static void search_view_clamp_scroll(AromaSearchView *view);

static void search_view_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    m3_ticker_cancel(&view->ticker);
    if (g_focused_node == node)
        g_focused_node = NULL;
}

AromaNode *aroma_search_view_create(AromaNode *parent, const char *placeholder)
{
    if (!parent)
        return NULL;
    AromaSearchView *view =
        (AromaSearchView *)aroma_widget_alloc(sizeof(AromaSearchView));
    if (!view)
        return NULL;
    memset(view, 0, sizeof(*view));
    AromaRect bounds;
    m3_overlay_bounds(parent, &bounds);
    view->rect = bounds;
    view->hovered_item = -1;
    view->pressed_item = -1;
    view->highlighted_item = -1;
    view->active_pointer = -1;
    view->last_ms = aroma_time_now_ms();
    snprintf(view->placeholder, sizeof(view->placeholder), "%s",
             placeholder ? placeholder : "Search");

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, view);
    if (!node) {
        aroma_widget_free(view);
        return NULL;
    }
    node->destroy_cb = search_view_cleanup;
    aroma_node_set_draw_cb(node, aroma_search_view_draw);
    aroma_node_set_hidden(node, true);
    return node;
}

void aroma_search_view_set_query(AromaNode *node, const char *query)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    snprintf(view->query, sizeof(view->query), "%s", query ? query : "");
    view->query_len = strlen(view->query);
    aroma_node_invalidate(node);
}

const char *aroma_search_view_get_query(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return "";
    return ((AromaSearchView *)node->node_widget_ptr)->query;
}

void aroma_search_view_set_placeholder(AromaNode *node, const char *placeholder)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    snprintf(view->placeholder, sizeof(view->placeholder), "%s",
             placeholder ? placeholder : "");
    aroma_node_invalidate(node);
}

bool aroma_search_view_add_suggestion(AromaNode *node, const char *text,
                                      const char *subtitle, const char *icon,
                                      AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr || !text || !*text)
        return false;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    if (view->item_count >= AROMA_SEARCH_VIEW_MAX_ITEMS)
        return false;
    AromaSearchViewItem *item = &view->items[view->item_count++];
    memset(item, 0, sizeof(*item));
    snprintf(item->text, sizeof(item->text), "%s", text);
    snprintf(item->subtitle, sizeof(item->subtitle), "%s",
             subtitle ? subtitle : "");
    snprintf(item->icon, sizeof(item->icon), "%s", icon ? icon : "");
    item->icon_font = icon_font;
    aroma_node_invalidate(node);
    return true;
}

void aroma_search_view_clear_suggestions(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    view->item_count = 0;
    view->hovered_item = -1;
    view->pressed_item = -1;
    view->highlighted_item = -1;
    view->scroll_y = 0;
    view->maximum_scroll = 0;
    aroma_node_invalidate(node);
}

void aroma_search_view_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSearchView *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_search_view_set_icon_font(AromaNode *node, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSearchView *)node->node_widget_ptr)->icon_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_search_view_set_on_change(AromaNode *node,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    view->on_change = callback;
    view->change_user_data = user_data;
}

void aroma_search_view_set_on_submit(AromaNode *node,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    view->on_submit = callback;
    view->submit_user_data = user_data;
}

void aroma_search_view_set_on_select(AromaNode *node,
                                    AromaSearchSelectCallback callback,
                                    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    view->on_select = callback;
    view->select_user_data = user_data;
}

void aroma_search_view_set_on_dismiss(AromaNode *node,
                                     void (*callback)(void *),
                                     void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    view->on_dismiss = callback;
    view->dismiss_user_data = user_data;
}

void aroma_search_view_show(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    AromaRect bounds;
    m3_overlay_bounds(node->parent_node, &bounds);
    view->rect = bounds;
    if (aroma_node_is_hidden(node))
        view->progress = 0.0f;
    view->open = true;
    view->closing = false;
    view->focused = true;
    view->scroll_y = 0;
    view->dragging = false;
    view->active_pointer = -1;
    search_view_clamp_scroll(view);
    view->last_ms = aroma_time_now_ms();
    aroma_node_set_hidden(node, false);
    aroma_ui_set_focused_node(node);
    m3_set_platform_keyboard(true);
    m3_ticker_set(&view->ticker, node, true);
    aroma_node_invalidate(node);
}

static void search_view_dismiss(AromaNode *node, AromaSearchView *view,
                                bool notify)
{
    if (!view->open && (aroma_node_is_hidden(node) || view->closing))
        return;
    if (notify && view->on_dismiss)
        view->on_dismiss(view->dismiss_user_data);
    view->open = false;
    view->focused = false;
    aroma_ui_clear_focused_node(node);
    if (!aroma_ui_get_focused_node())
        m3_set_platform_keyboard(false);
    if (aroma_node_is_hidden(node))
        return;
    view->closing = true;
    view->last_ms = aroma_time_now_ms();
    m3_ticker_set(&view->ticker, node, true);
    aroma_node_invalidate(node);
}

void aroma_search_view_hide(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    search_view_dismiss(node, view, false);
}

bool aroma_search_view_is_open(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaSearchView *)node->node_widget_ptr)->open;
}

static int search_view_header_h(void)
{
    return m3_dp(64);
}

static int search_view_row_h(const AromaSearchViewItem *item)
{
    return item->subtitle[0] ? m3_dp(68) : m3_dp(56);
}

static int search_view_list_top(const AromaSearchView *view)
{
    return view->rect.y + search_view_header_h() + m3_dp(1);
}

static int search_view_list_height(const AromaSearchView *view)
{
    int height = view->rect.height - search_view_header_h() - m3_dp(1);
    return height > 0 ? height : 0;
}

static int search_view_content_height(const AromaSearchView *view)
{
    int height = 0;
    for (int i = 0; i < view->item_count; ++i)
        height += search_view_row_h(&view->items[i]);
    return height;
}

static void search_view_clamp_scroll(AromaSearchView *view)
{
    int list_height = search_view_list_height(view);
    int content_height = search_view_content_height(view);
    view->maximum_scroll = content_height > list_height
                               ? content_height - list_height
                               : 0;
    if (view->scroll_y < 0)
        view->scroll_y = 0;
    if (view->scroll_y > view->maximum_scroll)
        view->scroll_y = view->maximum_scroll;
}

static void search_view_ensure_visible(AromaSearchView *view, int index)
{
    if (index < 0 || index >= view->item_count)
        return;
    int top = 0;
    for (int i = 0; i < index; ++i)
        top += search_view_row_h(&view->items[i]);
    int bottom = top + search_view_row_h(&view->items[index]);
    int list_height = search_view_list_height(view);
    if (top < view->scroll_y)
        view->scroll_y = top;
    else if (bottom > view->scroll_y + list_height)
        view->scroll_y = bottom - list_height;
    search_view_clamp_scroll(view);
}

static void search_view_back_rect(AromaSearchView *view, int *rx, int *ry,
                                  int *rw, int *rh)
{
    int btn = m3_dp(48);
    if (rx) *rx = view->rect.x + m3_dp(8);
    if (ry) *ry = view->rect.y + (search_view_header_h() - btn) / 2;
    if (rw) *rw = btn;
    if (rh) *rh = btn;
}

static void search_view_clear_rect(AromaSearchView *view, int *rx, int *ry,
                                   int *rw, int *rh)
{
    int btn = m3_dp(48);
    if (rx) *rx = view->rect.x + view->rect.width - m3_dp(8) - btn;
    if (ry) *ry = view->rect.y + (search_view_header_h() - btn) / 2;
    if (rw) *rw = btn;
    if (rh) *rh = btn;
}

static int search_view_item_at(AromaSearchView *view, int x, int y)
{
    if (x < view->rect.x || x > view->rect.x + view->rect.width)
        return -1;
    int list_top = search_view_list_top(view);
    int list_bottom = list_top + search_view_list_height(view);
    if (y < list_top || y >= list_bottom)
        return -1;
    int cur_y = list_top - view->scroll_y;
    for (int i = 0; i < view->item_count; ++i) {
        int rh = search_view_row_h(&view->items[i]);
        if (y >= cur_y && y < cur_y + rh)
            return i;
        cur_y += rh;
    }
    return -1;
}

static void search_view_notify_change(AromaNode *node, AromaSearchView *view)
{
    if (view->on_change)
        view->on_change(node, view->query, view->change_user_data);
    aroma_node_invalidate(node);
}

static size_t search_utf8_prev(const char *text, size_t pos)
{
    if (!text || pos == 0)
        return 0;
    pos--;
    while (pos > 0 && ((unsigned char)text[pos] & 0xC0u) == 0x80u)
        pos--;
    return pos;
}

static void search_view_insert_text(AromaNode *node, AromaSearchView *view,
                                    const char *text)
{
    if (!text || !*text)
        return;
    size_t add = strlen(text);
    size_t room = sizeof(view->query) - view->query_len - 1;
    if (add > room)
        add = room;
    if (add == 0)
        return;
    memcpy(view->query + view->query_len, text, add);
    view->query_len += add;
    view->query[view->query_len] = '\0';
    search_view_notify_change(node, view);
}

static bool search_view_text_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    if (event->event_type != EVENT_TYPE_CUSTOM ||
        event->data.custom.custom_type != AROMA_TEXT_INPUT_EVENT ||
        !event->data.custom.data)
        return false;
    AromaSearchView *view =
        (AromaSearchView *)event->target_node->node_widget_ptr;
    if (!view->open || !view->focused)
        return false;
    search_view_insert_text(event->target_node, view,
                            (const char *)event->data.custom.data);
    aroma_event_consume(event);
    m3_request_redraw(user_data);
    return true;
}

static void search_view_select_item(AromaNode *node, AromaSearchView *view,
                                    int index)
{
    if (index < 0 || index >= view->item_count)
        return;
    snprintf(view->query, sizeof(view->query), "%s", view->items[index].text);
    view->query_len = strlen(view->query);
    if (view->on_select)
        view->on_select(node, index, view->items[index].text,
                        view->select_user_data);
    aroma_node_invalidate(node);
}

static bool search_view_key_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSearchView *view =
        (AromaSearchView *)event->target_node->node_widget_ptr;
    if (!view->open)
        return false;
    if (event->event_type == EVENT_TYPE_BACK_PRESS) {
        search_view_dismiss(event->target_node, view, true);
        m3_request_redraw(user_data);
        return true;
    }
    if (event->event_type != EVENT_TYPE_KEY_PRESS || !view->focused)
        return false;

    uint32_t key = event->data.key.key_code;
    if (key == 27 || key == 0xFF1B) {
        search_view_dismiss(event->target_node, view, true);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 8 || key == 0xFF08 || key == 0x0008) {
        if (view->query_len > 0) {
            view->query_len = search_utf8_prev(view->query, view->query_len);
            view->query[view->query_len] = '\0';
            search_view_notify_change(event->target_node, view);
            m3_request_redraw(user_data);
        }
        return true;
    }
    if (key == 0xFF52 && view->item_count > 0) {
        if (view->highlighted_item <= 0)
            view->highlighted_item = view->item_count - 1;
        else
            view->highlighted_item--;
        search_view_ensure_visible(view, view->highlighted_item);
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 0xFF54 && view->item_count > 0) {
        view->highlighted_item = (view->highlighted_item + 1) % view->item_count;
        search_view_ensure_visible(view, view->highlighted_item);
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 13 || key == 10 || key == 0xFF0D) {
        if (view->highlighted_item >= 0 &&
            view->highlighted_item < view->item_count) {
            search_view_select_item(event->target_node, view,
                                    view->highlighted_item);
        } else if (view->on_submit) {
            view->on_submit(event->target_node, view->query,
                            view->submit_user_data);
        }
        m3_request_redraw(user_data);
        return true;
    }
    if (key >= 32 && key <= 126) {
        if (view->query_len + 1 < sizeof(view->query)) {
            view->query[view->query_len++] = (char)key;
            view->query[view->query_len] = '\0';
            search_view_notify_change(event->target_node, view);
            m3_request_redraw(user_data);
        }
        return true;
    }
    return false;
}

static bool search_view_pointer_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSearchView *view =
        (AromaSearchView *)event->target_node->node_widget_ptr;
    if (!view->open)
        return false;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    int bx, by, bw, bh;
    search_view_back_rect(view, &bx, &by, &bw, &bh);
    bool hit_back = m3_point_in_rect(x, y, bx, by, bw, bh);

    int cx, cy, cw, ch;
    search_view_clear_rect(view, &cx, &cy, &cw, &ch);
    bool hit_clear =
        view->query[0] != '\0' && m3_point_in_rect(x, y, cx, cy, cw, ch);

    int item = search_view_item_at(view, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_SCROLL: {
        float sy = event->data.mouse.scroll_y;
        if (sy == 0.0f)
            break;
        int old_scroll = view->scroll_y;
        view->scroll_y -= (int)(sy * (float)m3_dp(50));
        search_view_clamp_scroll(view);
        if (old_scroll != view->scroll_y) {
            view->hovered_item = -1;
            changed = true;
        }
        break;
    }
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (view->back_hovered != hit_back) { view->back_hovered = hit_back; changed = true; }
        if (view->clear_hovered != hit_clear) { view->clear_hovered = hit_clear; changed = true; }
        if (view->hovered_item != item) { view->hovered_item = item; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (view->back_hovered || view->back_pressed ||
            view->clear_hovered || view->clear_pressed ||
            view->hovered_item != -1 || view->pressed_item != -1) {
            view->back_hovered = false;
            view->back_pressed = false;
            view->clear_hovered = false;
            view->clear_pressed = false;
            view->hovered_item = -1;
            view->pressed_item = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        view->focused = true;
        aroma_ui_set_focused_node(event->target_node);
        if (hit_back) { view->back_pressed = true; changed = true; }
        else if (hit_clear) { view->clear_pressed = true; changed = true; }
        else if (item >= 0) { view->pressed_item = item; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_RELEASE: {
        bool acted = false;
        if (view->back_pressed) {
            view->back_pressed = false;
            changed = true;
            if (hit_back) {
                search_view_dismiss(event->target_node, view, true);
                acted = true;
            }
        }
        if (view->clear_pressed) {
            view->clear_pressed = false;
            changed = true;
            if (hit_clear) {
                view->query[0] = '\0';
                view->query_len = 0;
                search_view_notify_change(event->target_node, view);
                acted = true;
            }
        }
        if (view->pressed_item >= 0) {
            int idx = view->pressed_item;
            view->pressed_item = -1;
            changed = true;
            if (idx == item) {
                search_view_select_item(event->target_node, view, idx);
                acted = true;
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
        if (view->active_pointer == -1) {
            view->active_pointer = event->data.touch.id;
            view->drag_start_y = y;
            view->drag_start_scroll = view->scroll_y;
            view->dragging = false;
            view->focused = true;
            aroma_ui_set_focused_node(event->target_node);
            if (hit_back) { view->back_pressed = true; view->back_hovered = true; changed = true; }
            else if (hit_clear) { view->clear_pressed = true; view->clear_hovered = true; changed = true; }
            else if (item >= 0) { view->pressed_item = item; view->hovered_item = item; changed = true; }
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (view->active_pointer == event->data.touch.id) {
            if (!view->dragging && view->pressed_item >= 0 &&
                abs(y - view->drag_start_y) > m3_dp(6)) {
                view->dragging = true;
                view->pressed_item = -1;
                view->hovered_item = -1;
                changed = true;
            }
            if (view->dragging) {
                int old_scroll = view->scroll_y;
                view->scroll_y = view->drag_start_scroll +
                                 (view->drag_start_y - y);
                search_view_clamp_scroll(view);
                if (old_scroll != view->scroll_y)
                    changed = true;
            }
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (view->active_pointer == event->data.touch.id) {
            view->active_pointer = -1;
            if (view->dragging) {
                view->dragging = false;
                view->pressed_item = -1;
                view->hovered_item = -1;
                changed = true;
                break;
            }
            bool acted = false;
            if (view->back_pressed) {
                view->back_pressed = false;
                view->back_hovered = false;
                changed = true;
                if (hit_back) {
                    search_view_dismiss(event->target_node, view, true);
                    acted = true;
                }
            }
            if (view->clear_pressed) {
                view->clear_pressed = false;
                view->clear_hovered = false;
                changed = true;
                if (hit_clear) {
                    view->query[0] = '\0';
                    view->query_len = 0;
                    search_view_notify_change(event->target_node, view);
                    acted = true;
                }
            }
            if (view->pressed_item >= 0) {
                int idx = view->pressed_item;
                view->pressed_item = -1;
                view->hovered_item = -1;
                changed = true;
                if (idx == item) {
                    search_view_select_item(event->target_node, view, idx);
                    acted = true;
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
    return true;
}

bool aroma_search_view_setup_events(AromaNode *node,
                                    void (*on_redraw_callback)(void *),
                                    void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_SCROLL, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, search_view_pointer_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_KEY_PRESS, search_view_key_event, ud, 25);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_CUSTOM, search_view_text_event, ud, 25);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_BACK_PRESS, search_view_key_event, ud, 95);
    return true;
}

void aroma_search_view_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaSearchView *view = (AromaSearchView *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    AromaRect bounds;
    m3_overlay_bounds(node->parent_node, &bounds);
    view->rect = bounds;

    uint64_t now = aroma_time_now_ms();
    float dt = m3_frame_dt(&view->last_ms);
    float target = view->open && !view->closing ? 1.0f : 0.0f;
    bool reveal_animating = m3_approach(&view->progress, target, dt, 18.0f);
    bool state_animating = false;
    state_animating |= m3_approach(&view->back_hover_mix,
                                   view->back_hovered ? 1.0f : 0.0f,
                                   dt, 22.0f);
    state_animating |= m3_approach(&view->back_press_mix,
                                   view->back_pressed ? 1.0f : 0.0f,
                                   dt, 26.0f);
    state_animating |= m3_approach(&view->clear_hover_mix,
                                   view->clear_hovered ? 1.0f : 0.0f,
                                   dt, 22.0f);
    state_animating |= m3_approach(&view->clear_press_mix,
                                   view->clear_pressed ? 1.0f : 0.0f,
                                   dt, 26.0f);
    for (int i = 0; i < view->item_count; ++i) {
        bool active = i == view->hovered_item ||
                      i == view->highlighted_item;
        state_animating |= m3_approach(&view->item_mix[i],
                                       active ? 1.0f : 0.0f, dt, 22.0f);
        state_animating |= m3_approach(&view->item_press_mix[i],
                                       i == view->pressed_item ? 1.0f : 0.0f,
                                       dt, 26.0f);
    }
    bool animating = reveal_animating || state_animating;
    m3_ticker_set_period(&view->ticker, node,
                         animating || view->focused,
                         animating ? 8u : 530u);
    if (target == 0.0f && view->progress <= 0.001f && view->closing) {
        aroma_node_set_hidden(node, true);
        view->closing = false;
        view->open = false;
        m3_ticker_set(&view->ticker, node, false);
        return;
    }

    AromaTheme theme = m3_theme();
    AromaFont *font = view->font ? view->font : m3_default_font(node);
    AromaFont *icon_font = view->icon_font ? view->icon_font : font;
    float alpha = m3_clampf(view->progress, 0.0f, 1.0f);
    uint32_t bg = m3_alpha(m3_surface_container_high(), alpha);
    uint32_t fg = m3_alpha(theme.colors.text_primary, alpha);
    uint32_t muted = m3_alpha(theme.colors.text_secondary, alpha);

    gfx->fill_rectangle(window_id, view->rect.x, view->rect.y,
                        view->rect.width, view->rect.height, bg, false, 0.0f);

    int header_h = search_view_header_h();
    int bx, by, bw, bh;
    search_view_back_rect(view, &bx, &by, &bw, &bh);
    float back_state = 0.08f * view->back_hover_mix +
                       0.12f * view->back_press_mix;
    if (back_state > 0.002f) {
        uint32_t st = m3_state_color(m3_surface_container_high(),
                                     theme.colors.text_primary, back_state);
        gfx->fill_rectangle(window_id, bx, by, bw, bh, m3_alpha(st, alpha),
                            true, bw * 0.5f);
    }
    m3_draw_back_glyph(window_id, bx + bw / 2, by + bh / 2, fg);

    int text_x = view->rect.x + m3_dp(64);
    int trailing_pad = view->query[0] ? m3_dp(56) : m3_dp(16);
    int text_w = view->rect.width - m3_dp(64) - trailing_pad;
    if (text_w < 0)
        text_w = 0;

    float scale = 1.0f;
    int line_h = font ? aroma_font_get_line_height(font) : m3_dp(16);
    if (font) {
        int px = aroma_font_get_px_size(font);
        if (px > 0)
            scale = (float)m3_dp(16) / (float)px;
        if (scale > 1.15f)
            scale = 1.15f;
        if (scale < 0.55f)
            scale = 0.55f;
    }
    int draw_h = (int)(line_h * scale + 0.5f);
    int text_y = view->rect.y + (header_h - draw_h) / 2;

    if (view->query[0] && font) {
        m3_draw_text(window_id, font, view->query, text_x, text_y, text_w, fg,
                     scale);
    } else if (view->placeholder[0] && font) {
        m3_draw_text(window_id, font, view->placeholder, text_x, text_y,
                     text_w, muted, scale);
    }
    if (view->focused && font && ((now / 530u) & 1u) == 0u) {
        float w = m3_text_width(window_id, font, view->query, scale);
        if (w > (float)text_w)
            w = (float)text_w;
        gfx->fill_rectangle(window_id, text_x + (int)(w + 0.5f) + 1, text_y,
                            m3_dp(2), draw_h,
                            m3_alpha(theme.colors.primary, alpha), false, 0.0f);
    }

    if (view->query[0]) {
        int cx, cy, cw, ch;
        search_view_clear_rect(view, &cx, &cy, &cw, &ch);
        float clear_state = 0.08f * view->clear_hover_mix +
                            0.12f * view->clear_press_mix;
        if (clear_state > 0.002f) {
            uint32_t st = m3_state_color(m3_surface_container_high(),
                                         theme.colors.text_primary,
                                         clear_state);
            gfx->fill_rectangle(window_id, cx, cy, cw, ch,
                                m3_alpha(st, alpha), true, cw * 0.5f);
        }
        m3_draw_close_glyph(window_id, cx + cw / 2, cy + ch / 2, muted);
    }

    gfx->fill_rectangle(window_id, view->rect.x, view->rect.y + header_h,
                        view->rect.width, m3_dp(1),
                        m3_alpha(m3_outline_variant(), alpha), false, 0.0f);

    search_view_clamp_scroll(view);
    int list_top = search_view_list_top(view);
    int list_height = search_view_list_height(view);
    int list_bottom = list_top + list_height;
    AromaM3ClipState clip_state;
    m3_push_clip(node, view->rect.x, list_top, view->rect.width, list_height,
                 &clip_state);

    int cur_y = list_top - view->scroll_y;
    for (int i = 0; i < view->item_count; ++i) {
        AromaSearchViewItem *item = &view->items[i];
        int rh = search_view_row_h(item);
        if (cur_y + rh <= list_top || cur_y >= list_bottom) {
            cur_y += rh;
            continue;
        }
        float item_state = 0.08f * view->item_mix[i] +
                           0.12f * view->item_press_mix[i];
        if (item_state > 0.002f) {
            uint32_t st = m3_state_color(m3_surface_container_high(),
                                         theme.colors.text_primary,
                                         item_state);
            gfx->fill_rectangle(window_id, view->rect.x, cur_y,
                                view->rect.width, rh, m3_alpha(st, alpha),
                                false, 0.0f);
        }

        int icon_cx = view->rect.x + m3_dp(32);
        int icon_cy = cur_y + rh / 2;
        AromaFont *ifont = item->icon_font ? item->icon_font : icon_font;
        if (item->icon[0] && ifont) {
            m3_draw_icon(window_id, ifont, item->icon, icon_cx, icon_cy,
                         m3_dp(22), muted);
        } else {
            m3_draw_search_glyph(window_id, icon_cx, icon_cy, muted);
        }

        int label_x = view->rect.x + m3_dp(64);
        int label_w = view->rect.width - m3_dp(80);
        if (item->subtitle[0]) {
            m3_draw_text(window_id, font, item->text, label_x,
                         cur_y + m3_dp(14), label_w, fg, scale);
            m3_draw_text(window_id, font, item->subtitle, label_x,
                         cur_y + m3_dp(38), label_w, muted, scale * 0.85f);
        } else {
            m3_draw_text(window_id, font, item->text, label_x,
                         cur_y + (rh - draw_h) / 2, label_w, fg, scale);
        }
        cur_y += rh;
    }
    m3_pop_clip(&clip_state);
}

void aroma_search_view_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
