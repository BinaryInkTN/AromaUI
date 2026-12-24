#include "widgets/aroma_search_bar.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define AROMA_SEARCH_BAR_TEXT_MAX 256

typedef struct AromaSearchBar {
    AromaRect rect;
    char text[AROMA_SEARCH_BAR_TEXT_MAX];
    size_t text_length;
    char placeholder[160];
    bool focused;
    bool hovered;
    float hover_mix;
    float focus_mix;
    uint64_t last_ms;
    /* Android dispatches a synthetic MOUSE_CLICK right after TOUCH_DOWN.
     * Suppress the resulting refocus when a trailing action just cleared or
     * dismissed the field. */
    uint64_t suppress_click_until_ms;
    char leading_icon[24];
    char trailing_icon[24];
    AromaFont *leading_font;
    AromaFont *trailing_font;
    AromaFont *font;
    bool (*on_change)(AromaNode *, const char *, void *);
    void *change_user_data;
    bool (*on_submit)(AromaNode *, const char *, void *);
    void *submit_user_data;
    void (*on_trailing_click)(void *);
    void *trailing_user_data;
    AromaM3Ticker ticker;
} AromaSearchBar;

extern void aroma_search_bar_draw(AromaNode *node, size_t window_id);

static void search_bar_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    m3_ticker_cancel(&search->ticker);
    if (search->focused) {
        search->focused = false;
        m3_set_platform_keyboard(false);
    }
    if (g_focused_node == node)
        g_focused_node = NULL;
}

AromaNode *aroma_search_bar_create(AromaNode *parent, int x, int y,
                                   int width, int height,
                                   const char *placeholder)
{
    if (!parent)
        return NULL;
    AromaSearchBar *search =
        (AromaSearchBar *)aroma_widget_alloc(sizeof(AromaSearchBar));
    if (!search)
        return NULL;
    memset(search, 0, sizeof(*search));
    search->rect.x = m3_dp(x);
    search->rect.y = m3_dp(y);
    search->rect.width = width > 0 ? m3_dp(width) : m3_dp(320);
    search->rect.height = height > 0 ? m3_dp(height) : m3_dp(56);
    search->last_ms = aroma_time_now_ms();
    snprintf(search->placeholder, sizeof(search->placeholder), "%s",
             placeholder ? placeholder : "");

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, search);
    if (!node) {
        aroma_widget_free(search);
        return NULL;
    }
    node->destroy_cb = search_bar_cleanup;
    aroma_node_set_draw_cb(node, aroma_search_bar_draw);
    aroma_node_set_accessibility_role(node,
                                      AROMA_ACCESSIBILITY_ROLE_SEARCH_BOX);
    aroma_node_set_accessibility_placeholder(node, search->placeholder);
    aroma_node_invalidate(node);
    return node;
}

void aroma_search_bar_set_text(AromaNode *node, const char *text)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    snprintf(search->text, sizeof(search->text), "%s", text ? text : "");
    search->text_length = strlen(search->text);
    aroma_node_set_accessibility_value(node, search->text);
    aroma_node_invalidate(node);
}

const char *aroma_search_bar_get_text(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return "";
    return ((AromaSearchBar *)node->node_widget_ptr)->text;
}

void aroma_search_bar_set_placeholder(AromaNode *node, const char *placeholder)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    snprintf(search->placeholder, sizeof(search->placeholder), "%s",
             placeholder ? placeholder : "");
    aroma_node_set_accessibility_placeholder(node, search->placeholder);
    aroma_node_invalidate(node);
}

void aroma_search_bar_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSearchBar *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_search_bar_set_leading_icon(AromaNode *node, const char *icon,
                                       AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    snprintf(search->leading_icon, sizeof(search->leading_icon), "%s",
             icon ? icon : "");
    search->leading_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_search_bar_set_trailing_icon(AromaNode *node, const char *icon,
                                        AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    snprintf(search->trailing_icon, sizeof(search->trailing_icon), "%s",
             icon ? icon : "");
    search->trailing_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_search_bar_set_on_change(AromaNode *node,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    search->on_change = callback;
    search->change_user_data = user_data;
}

void aroma_search_bar_set_on_submit(AromaNode *node,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    search->on_submit = callback;
    search->submit_user_data = user_data;
}

void aroma_search_bar_set_on_trailing_click(AromaNode *node,
                                            void (*callback)(void *),
                                            void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    search->on_trailing_click = callback;
    search->trailing_user_data = user_data;
}

void aroma_search_bar_set_focused(AromaNode *node, bool focused)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    if (search->focused == focused)
        return;
    search->focused = focused;
    if (focused) {
        aroma_ui_set_focused_node(node);
        m3_ticker_set_period(&search->ticker, node, true, 530u);
        m3_set_platform_keyboard(true);
    } else {
        aroma_ui_clear_focused_node(node);
        if (!aroma_ui_get_focused_node())
            m3_set_platform_keyboard(false);
        m3_ticker_set_period(&search->ticker, node, false, 530u);
    }
    aroma_node_invalidate(node);
}

bool aroma_search_bar_is_focused(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaSearchBar *)node->node_widget_ptr)->focused;
}

static void search_notify_change(AromaNode *node, AromaSearchBar *search,
                                 void *user_data)
{
    (void)user_data;
    aroma_node_set_accessibility_value(node, search->text);
    if (search->on_change)
        search->on_change(node, search->text, search->change_user_data);
    aroma_node_invalidate(node);
}

static size_t search_utf8_prev(const char *text, size_t length)
{
    if (!text || length == 0)
        return 0;
    size_t pos = length - 1;
    while (pos > 0 &&
           (((unsigned char)text[pos] & 0xC0u) == 0x80u))
        --pos;
    return pos;
}

static void search_insert_char(AromaNode *node, AromaSearchBar *search, char ch,
                               void *user_data)
{
    if (search->text_length + 1 >= sizeof(search->text))
        return;
    search->text[search->text_length++] = ch;
    search->text[search->text_length] = '\0';
    search_notify_change(node, search, user_data);
}

static void search_insert_text(AromaNode *node, AromaSearchBar *search,
                               const char *text, void *user_data)
{
    if (!text || !text[0])
        return;
    size_t add = strlen(text);
    size_t room = sizeof(search->text) - search->text_length - 1;
    if (add > room) {
        add = room;
        /* Never truncate a UTF-8 sequence in the middle. */
        while (add > 0 &&
               (((unsigned char)text[add] & 0xC0u) == 0x80u))
            --add;
    }
    if (add == 0)
        return;
    memcpy(search->text + search->text_length, text, add);
    search->text_length += add;
    search->text[search->text_length] = '\0';
    search_notify_change(node, search, user_data);
}

static void search_backspace(AromaNode *node, AromaSearchBar *search,
                             void *user_data)
{
    if (search->text_length == 0)
        return;
    search->text_length = search_utf8_prev(search->text, search->text_length);
    search->text[search->text_length] = '\0';
    search_notify_change(node, search, user_data);
}

static bool search_inside(AromaSearchBar *search, int x, int y)
{
    return m3_point_in_rect(x, y, search->rect.x, search->rect.y,
                            search->rect.width, search->rect.height);
}

static bool search_trailing_inside(AromaSearchBar *search, int x, int y)
{
    if (!search->text[0] && !search->trailing_icon[0])
        return false;
    int area = m3_dp(48);
    return m3_point_in_rect(x, y, search->rect.x + search->rect.width - area,
                            search->rect.y, area, search->rect.height);
}

static void search_clear(AromaNode *node, AromaSearchBar *search, void *user_data)
{
    if (!search->text[0])
        return;
    search->text[0] = '\0';
    search->text_length = 0;
    search_notify_change(node, search, user_data);
}

static void suppress_search_refocus(AromaSearchBar *search, uint64_t now)
{
    search->suppress_click_until_ms = now + 80u;
}

static bool search_text_input_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    if (event->event_type != EVENT_TYPE_CUSTOM ||
        event->data.custom.custom_type != AROMA_TEXT_INPUT_EVENT ||
        !event->data.custom.data)
        return false;
    AromaSearchBar *search =
        (AromaSearchBar *)event->target_node->node_widget_ptr;
    if (!search->focused)
        return false;
    search_insert_text(event->target_node, search,
                       (const char *)event->data.custom.data, user_data);
    aroma_event_consume(event);
    m3_request_redraw(user_data);
    return true;
}

static bool search_keyboard_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSearchBar *search =
        (AromaSearchBar *)event->target_node->node_widget_ptr;
    if (!search->focused)
        return false;
    if (event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;

    uint32_t key = event->data.key.key_code;
    if (key == 8 || key == 0xFF08 || key == 0x0008) {
        search_backspace(event->target_node, search, user_data);
        return true;
    }
    if (key == 0xFFFF || key == 0xFF9F || key == 0x007F || key == 127) {
        search_clear(event->target_node, search, user_data);
        return true;
    }
    if (key == 27 || key == 0xFF1B) {
        aroma_search_bar_set_focused(event->target_node, false);
        return true;
    }
    if (key == 13 || key == 10 || key == 0xFF0D) {
        if (search->on_submit)
            search->on_submit(event->target_node, search->text,
                              search->submit_user_data);
        aroma_search_bar_set_focused(event->target_node, false);
        m3_request_redraw(user_data);
        return true;
    }
    if (key >= 32 && key <= 126) {
        search_insert_char(event->target_node, search, (char)key, user_data);
        return true;
    }
    return false;
}

static bool search_focus_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSearchBar *search =
        (AromaSearchBar *)event->target_node->node_widget_ptr;
    if (event->event_type == EVENT_TYPE_FOCUS_GAINED) {
        if (!search->focused)
            aroma_search_bar_set_focused(event->target_node, true);
        return true;
    }
    if (event->event_type == EVENT_TYPE_FOCUS_LOST) {
        if (search->focused)
            aroma_search_bar_set_focused(event->target_node, false);
        return true;
    }
    return false;
}

static bool search_pointer_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSearchBar *search =
        (AromaSearchBar *)event->target_node->node_widget_ptr;
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);
    bool inside = search_inside(search, x, y);
    bool trailing = search_trailing_inside(search, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (search->hovered != inside) {
            search->hovered = inside;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (search->hovered) {
            search->hovered = false;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (inside) {
            uint64_t now = aroma_time_now_ms();
            if (trailing) {
                suppress_search_refocus(search, now);
                if (search->on_trailing_click)
                    search->on_trailing_click(search->trailing_user_data);
                else
                    search_clear(event->target_node, search, user_data);
                return true;
            }
            if (!search->focused && now <= search->suppress_click_until_ms)
                return true;
            aroma_search_bar_set_focused(event->target_node, true);
            return true;
        }
        break;
    case EVENT_TYPE_TOUCH_DOWN:
        if (inside) {
            if (trailing) {
                suppress_search_refocus(search, aroma_time_now_ms());
                if (search->on_trailing_click)
                    search->on_trailing_click(search->trailing_user_data);
                else
                    search_clear(event->target_node, search, user_data);
                return true;
            }
            aroma_search_bar_set_focused(event->target_node, true);
            return true;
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

bool aroma_search_bar_setup_events(AromaNode *node,
                                   void (*on_redraw_callback)(void *),
                                   void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, search_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, search_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, search_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, search_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, search_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_KEY_PRESS, search_keyboard_event, ud, 20);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_CUSTOM, search_text_input_event, ud, 20);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_FOCUS_GAINED, search_focus_event, ud, 20);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_FOCUS_LOST, search_focus_event, ud, 20);
    return true;
}

static void search_draw_search_glyph(AromaGraphicsInterface *gfx,
                                     size_t window_id, int cx, int cy,
                                     uint32_t color)
{
    int radius = m3_dp(7);
    int thickness = m3_dp(2);
    gfx->draw_arc(window_id, cx - m3_dp(2), cy - m3_dp(2), radius, 0.0f,
                  AROMA_M3_TAU - 0.001f, color, thickness);
    gfx->draw_line(window_id, cx + m3_dp(3), cy + m3_dp(3),
                   cx + m3_dp(8), cy + m3_dp(8), color,
                   m3_dp_f(2), true);
}

void aroma_search_bar_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaSearchBar *search = (AromaSearchBar *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    float dt = m3_frame_dt(&search->last_ms);
    bool animating = false;
    animating |= m3_approach(&search->hover_mix,
                             search->hovered ? 1.0f : 0.0f, dt, 20.0f);
    animating |= m3_approach(&search->focus_mix,
                             search->focused ? 1.0f : 0.0f, dt, 18.0f);
    m3_ticker_set_period(&search->ticker, node,
                         animating || search->focused,
                         animating ? 8u : 530u);

    AromaTheme theme = m3_theme();
    uint32_t bg = m3_surface_container(3);
    bg = m3_state_color(bg, theme.colors.text_primary,
                        0.04f * search->hover_mix);
    uint32_t fg = theme.colors.text_primary;
    uint32_t muted = theme.colors.text_secondary;
    AromaFont *font = search->font ? search->font : m3_default_font(node);
    int h = search->rect.height;
    float radius = h * 0.5f;

    m3_draw_shadow(window_id, search->rect.x, search->rect.y,
                   search->rect.width, search->rect.height, radius,
                   1.0f + 2.0f * search->focus_mix);
    gfx->fill_rectangle(window_id, search->rect.x, search->rect.y,
                        search->rect.width, search->rect.height, bg, true,
                        radius);

    int cy = search->rect.y + h / 2;
    int leading_cx = search->rect.x + m3_dp(28);
    if (search->leading_icon[0] && search->leading_font) {
        m3_draw_icon(window_id, search->leading_font, search->leading_icon,
                     leading_cx, cy, m3_dp(24), fg);
    } else if (gfx->draw_arc && gfx->draw_line) {
        search_draw_search_glyph(gfx, window_id, leading_cx, cy, fg);
    }

    int text_x = search->rect.x + m3_dp(52);
    int trailing_area = (search->text[0] || search->trailing_icon[0])
                            ? m3_dp(48)
                            : m3_dp(16);
    int text_w = search->rect.width - m3_dp(52) - trailing_area;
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
    int text_y = cy - draw_h / 2;

    if (search->text[0]) {
        float full_w = m3_text_width(window_id, font, search->text, scale);
        const char *display = search->text;
        char tail[AROMA_SEARCH_BAR_TEXT_MAX];
        if (full_w > (float)text_w && text_w > 0) {
            size_t len = strlen(search->text);
            while (len > 0) {
                len--;
                while (len > 0 &&
                       ((unsigned char)search->text[len] & 0xC0) == 0x80)
                    len--;
                snprintf(tail, sizeof(tail), "%s", search->text + len);
                if (m3_text_width(window_id, font, tail, scale) <= (float)text_w)
                    break;
            }
            display = tail;
        }
        m3_draw_text(window_id, font, display, text_x, text_y, text_w, fg, scale);
    } else if (search->placeholder[0]) {
        m3_draw_text(window_id, font, search->placeholder, text_x, text_y, text_w,
                     muted, scale);
    }

    if (search->focused && font) {
        uint64_t now = aroma_time_now_ms();
        if (((now / 530u) & 1u) == 0u) {
            float shown_w = m3_text_width(window_id, font, search->text, scale);
            if (shown_w > (float)text_w)
                shown_w = (float)text_w;
            int cursor_x = text_x + (int)(shown_w + 0.5f) + 1;
            gfx->fill_rectangle(window_id, cursor_x, text_y, m3_dp(2),
                                draw_h, theme.colors.primary, false, 0.0f);
        }
    }

    if (search->text[0] || search->trailing_icon[0]) {
        int trailing_cx = search->rect.x + search->rect.width - m3_dp(24);
        if (search->trailing_icon[0] && search->trailing_font) {
            m3_draw_icon(window_id, search->trailing_font,
                         search->trailing_icon, trailing_cx, cy, m3_dp(24),
                         muted);
        } else if (gfx->draw_line) {
            int arm = m3_dp(7);
            gfx->draw_line(window_id, trailing_cx - arm, cy - arm,
                           trailing_cx + arm, cy + arm, muted,
                           m3_dp_f(2), true);
            gfx->draw_line(window_id, trailing_cx + arm, cy - arm,
                           trailing_cx - arm, cy + arm, muted,
                           m3_dp_f(2), true);
        }
    }
}

void aroma_search_bar_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
