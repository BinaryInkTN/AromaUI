#include "widgets/aroma_side_sheet.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "widgets/aroma_container.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define AROMA_SIDE_SHEET_ACTION_MAX 2

typedef struct AromaSideSheetAction {
    char label[64];
    void (*callback)(void *);
    void *user_data;
    bool hovered;
    bool pressed;
    float hover_mix;
    float press_mix;
} AromaSideSheetAction;

typedef struct AromaSideSheet {
    AromaRect rect;
    int sheet_width;
    AromaSideSheetVariant variant;
    bool open;
    bool closing;
    float progress;
    uint64_t last_ms;
    AromaM3Ticker ticker;

    char title[160];
    AromaFont *font;
    AromaFont *icon_font;
    AromaNode *content;
    bool show_back;
    bool show_close;
    bool back_hovered;
    bool back_pressed;
    bool close_hovered;
    bool close_pressed;
    float back_hover_mix;
    float back_press_mix;
    float close_hover_mix;
    float close_press_mix;
    void (*on_back)(void *);
    void *back_user_data;

    AromaSideSheetAction actions[AROMA_SIDE_SHEET_ACTION_MAX];
    int action_count;
    int hovered_action;
    int pressed_action;
    int active_pointer;
    bool dismiss_on_scrim;
    void (*on_dismiss)(void *);
    void *dismiss_user_data;
} AromaSideSheet;

extern void aroma_side_sheet_draw(AromaNode *node, size_t window_id);

static void side_sheet_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    m3_ticker_cancel(&sheet->ticker);
}

AromaNode *aroma_side_sheet_create(AromaNode *parent, int sheet_width,
                                   AromaSideSheetVariant variant)
{
    if (!parent)
        return NULL;
    AromaSideSheet *sheet =
        (AromaSideSheet *)aroma_widget_alloc(sizeof(AromaSideSheet));
    if (!sheet)
        return NULL;
    memset(sheet, 0, sizeof(*sheet));
    AromaRect bounds;
    m3_overlay_bounds(parent, &bounds);
    sheet->rect = bounds;
    sheet->sheet_width = sheet_width > 0 ? m3_dp(sheet_width) : m3_dp(320);
    if (bounds.width > 0 && sheet->sheet_width > bounds.width)
        sheet->sheet_width = bounds.width;
    sheet->variant = variant;
    sheet->open = variant == AROMA_SIDE_SHEET_STANDARD;
    sheet->progress = sheet->open ? 1.0f : 0.0f;
    sheet->show_close = variant == AROMA_SIDE_SHEET_MODAL;
    sheet->dismiss_on_scrim = variant == AROMA_SIDE_SHEET_MODAL;
    sheet->hovered_action = -1;
    sheet->pressed_action = -1;
    sheet->active_pointer = -1;
    sheet->last_ms = aroma_time_now_ms();

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, sheet);
    if (!node) {
        aroma_widget_free(sheet);
        return NULL;
    }
    node->destroy_cb = side_sheet_cleanup;
    aroma_node_set_draw_cb(node, aroma_side_sheet_draw);
    if (variant == AROMA_SIDE_SHEET_MODAL)
        aroma_node_set_hidden(node, true);

    sheet->content = aroma_container_create(node, 0, 0, 1, 1);
    if (sheet->content) {
        aroma_container_set_clip_children(sheet->content, true);
        aroma_node_set_hidden(sheet->content, false);
        aroma_layout_note_placed(sheet->content);
    }
    aroma_node_invalidate(node);
    return node;
}

void aroma_side_sheet_set_title(AromaNode *node, const char *title)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    snprintf(sheet->title, sizeof(sheet->title), "%s", title ? title : "");
    aroma_node_invalidate(node);
}

void aroma_side_sheet_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSideSheet *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_side_sheet_set_icon_font(AromaNode *node, AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSideSheet *)node->node_widget_ptr)->icon_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_side_sheet_set_show_back(AromaNode *node, bool show_back)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSideSheet *)node->node_widget_ptr)->show_back = show_back;
    aroma_node_invalidate(node);
}

void aroma_side_sheet_set_show_close(AromaNode *node, bool show_close)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSideSheet *)node->node_widget_ptr)->show_close = show_close;
    aroma_node_invalidate(node);
}

void aroma_side_sheet_set_on_back(AromaNode *node, void (*callback)(void *),
                                  void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    sheet->on_back = callback;
    sheet->back_user_data = user_data;
}

AromaNode *aroma_side_sheet_get_content_area(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return NULL;
    return ((AromaSideSheet *)node->node_widget_ptr)->content;
}

bool aroma_side_sheet_add_action(AromaNode *node, const char *label,
                                 void (*callback)(void *), void *user_data)
{
    if (!node || !node->node_widget_ptr || !label || !*label)
        return false;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    if (sheet->action_count >= AROMA_SIDE_SHEET_ACTION_MAX)
        return false;
    AromaSideSheetAction *action = &sheet->actions[sheet->action_count++];
    memset(action, 0, sizeof(*action));
    snprintf(action->label, sizeof(action->label), "%s", label);
    action->callback = callback;
    action->user_data = user_data;
    aroma_node_invalidate(node);
    return true;
}

void aroma_side_sheet_set_dismiss_on_scrim(AromaNode *node, bool dismiss)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaSideSheet *)node->node_widget_ptr)->dismiss_on_scrim = dismiss;
}

void aroma_side_sheet_set_on_dismiss(AromaNode *node,
                                     void (*callback)(void *),
                                     void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    sheet->on_dismiss = callback;
    sheet->dismiss_user_data = user_data;
}

void aroma_side_sheet_show(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    AromaRect bounds;
    m3_overlay_bounds(node->parent_node, &bounds);
    sheet->rect = bounds;
    if (bounds.width > 0 && sheet->sheet_width > bounds.width)
        sheet->sheet_width = bounds.width;
    bool animated = m3_has_active_window();
    if (aroma_node_is_hidden(node) || !animated) {
        sheet->progress = animated ? 0.0f : 1.0f;
    }
    sheet->open = true;
    sheet->closing = false;
    sheet->last_ms = aroma_time_now_ms();
    aroma_node_set_hidden(node, false);
    if (sheet->variant == AROMA_SIDE_SHEET_MODAL) {
        m3_ticker_set(&sheet->ticker, node, sheet->progress < 1.0f);
    } else {
        sheet->progress = 1.0f;
    }
    aroma_node_invalidate(node);
}

static void side_sheet_dismiss(AromaNode *node, AromaSideSheet *sheet,
                               bool notify)
{
    if (!sheet->open && (aroma_node_is_hidden(node) || sheet->closing))
        return;
    if (notify && sheet->on_dismiss)
        sheet->on_dismiss(sheet->dismiss_user_data);
    sheet->open = false;
    if (sheet->variant == AROMA_SIDE_SHEET_MODAL) {
        if (aroma_node_is_hidden(node))
            return;
        sheet->closing = true;
        sheet->last_ms = aroma_time_now_ms();
        m3_ticker_set(&sheet->ticker, node, true);
    } else {
        sheet->closing = false;
        sheet->progress = 0.0f;
        aroma_node_set_hidden(node, true);
    }
    aroma_node_invalidate(node);
}

void aroma_side_sheet_hide(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    side_sheet_dismiss(node, sheet, false);
}

bool aroma_side_sheet_is_open(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaSideSheet *)node->node_widget_ptr)->open;
}

bool aroma_side_sheet_is_modal(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaSideSheet *)node->node_widget_ptr)->variant ==
           AROMA_SIDE_SHEET_MODAL;
}

static int side_sheet_panel_left(AromaSideSheet *sheet)
{
    float p = sheet->variant == AROMA_SIDE_SHEET_MODAL
                  ? m3_ease_out_cubic(sheet->progress)
                  : 1.0f;
    int offset = (int)((1.0f - p) * (float)sheet->sheet_width + 0.5f);
    return sheet->rect.x + sheet->rect.width - sheet->sheet_width + offset;
}

static void side_sheet_back_rect(AromaSideSheet *sheet, int panel_left,
                                 int *rx, int *ry, int *rw, int *rh)
{
    int btn = m3_dp(48);
    if (rx) *rx = panel_left + m3_dp(8);
    if (ry) *ry = sheet->rect.y + m3_dp(8);
    if (rw) *rw = btn;
    if (rh) *rh = btn;
}

static void side_sheet_close_rect(AromaSideSheet *sheet, int panel_left,
                                  int *rx, int *ry, int *rw, int *rh)
{
    int btn = m3_dp(48);
    if (rx) *rx = panel_left + sheet->sheet_width - m3_dp(8) - btn;
    if (ry) *ry = sheet->rect.y + m3_dp(8);
    if (rw) *rw = btn;
    if (rh) *rh = btn;
}

static void side_sheet_action_rects(AromaSideSheet *sheet, int panel_left,
                                    int *ax, int *ay, int *aw, int *ah)
{
    int btn_h = m3_dp(40);
    int y = sheet->rect.y + sheet->rect.height - m3_dp(16) - btn_h;
    int x = panel_left + m3_dp(24);
    AromaFont *font = sheet->font;
    for (int i = 0; i < sheet->action_count; ++i) {
        float tw = m3_text_width(0, font, sheet->actions[i].label, 0.85f);
        int w = (int)(tw + 0.5f) + m3_dp(32);
        if (w < m3_dp(72))
            w = m3_dp(72);
        if (ax) ax[i] = x;
        if (ay) ay[i] = y;
        if (aw) aw[i] = w;
        if (ah) ah[i] = btn_h;
        x += w + m3_dp(8);
    }
}

static int side_sheet_action_at(AromaSideSheet *sheet, int panel_left, int x, int y)
{
    if (sheet->action_count <= 0)
        return -1;
    int ax[AROMA_SIDE_SHEET_ACTION_MAX];
    int ay[AROMA_SIDE_SHEET_ACTION_MAX];
    int aw[AROMA_SIDE_SHEET_ACTION_MAX];
    int ah[AROMA_SIDE_SHEET_ACTION_MAX];
    side_sheet_action_rects(sheet, panel_left, ax, ay, aw, ah);
    for (int i = 0; i < sheet->action_count; ++i) {
        if (m3_point_in_rect(x, y, ax[i], ay[i], aw[i], ah[i]))
            return i;
    }
    return -1;
}

static bool side_sheet_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaSideSheet *sheet = (AromaSideSheet *)event->target_node->node_widget_ptr;
    if (sheet->variant == AROMA_SIDE_SHEET_MODAL &&
        (!sheet->open || sheet->closing))
        return false;

    if (event->event_type == EVENT_TYPE_BACK_PRESS ||
        (event->event_type == EVENT_TYPE_KEY_PRESS &&
         (event->data.key.key_code == 27 || event->data.key.key_code == 0xFF1B))) {
        if (sheet->variant == AROMA_SIDE_SHEET_MODAL && sheet->open) {
            side_sheet_dismiss(event->target_node, sheet, true);
            m3_request_redraw(user_data);
            return true;
        }
        return false;
    }

    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    int panel_left = side_sheet_panel_left(sheet);
    bool in_panel = m3_point_in_rect(x, y, panel_left, sheet->rect.y,
                                     sheet->sheet_width, sheet->rect.height);

    int bx, by, bw, bh;
    side_sheet_back_rect(sheet, panel_left, &bx, &by, &bw, &bh);
    bool hit_back = sheet->show_back && m3_point_in_rect(x, y, bx, by, bw, bh);

    int cx, cy, cw, ch;
    side_sheet_close_rect(sheet, panel_left, &cx, &cy, &cw, &ch);
    bool hit_close = sheet->show_close && m3_point_in_rect(x, y, cx, cy, cw, ch);

    int action = side_sheet_action_at(sheet, panel_left, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (sheet->back_hovered != hit_back) { sheet->back_hovered = hit_back; changed = true; }
        if (sheet->close_hovered != hit_close) { sheet->close_hovered = hit_close; changed = true; }
        if (sheet->hovered_action != action) { sheet->hovered_action = action; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (sheet->back_hovered || sheet->back_pressed ||
            sheet->close_hovered || sheet->close_pressed ||
            sheet->hovered_action != -1 || sheet->pressed_action != -1) {
            sheet->back_hovered = false;
            sheet->back_pressed = false;
            sheet->close_hovered = false;
            sheet->close_pressed = false;
            sheet->hovered_action = -1;
            sheet->pressed_action = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        if (hit_back) { sheet->back_pressed = true; changed = true; }
        else if (hit_close) { sheet->close_pressed = true; changed = true; }
        else if (action >= 0) { sheet->pressed_action = action; changed = true; }
        break;
    case EVENT_TYPE_MOUSE_RELEASE: {
        bool acted = false;
        if (sheet->back_pressed) {
            sheet->back_pressed = false;
            changed = true;
            if (hit_back) {
                if (sheet->on_back)
                    sheet->on_back(sheet->back_user_data);
                acted = true;
            }
        }
        if (sheet->close_pressed) {
            sheet->close_pressed = false;
            changed = true;
            if (hit_close) {
                side_sheet_dismiss(event->target_node, sheet, true);
                acted = true;
            }
        }
        if (sheet->pressed_action >= 0) {
            int idx = sheet->pressed_action;
            sheet->pressed_action = -1;
            changed = true;
            if (idx == action && idx < sheet->action_count) {
                AromaSideSheetAction *a = &sheet->actions[idx];
                if (a->callback)
                    a->callback(a->user_data);
                acted = true;
            }
        }
        if (!acted && sheet->variant == AROMA_SIDE_SHEET_MODAL &&
            !in_panel && sheet->dismiss_on_scrim) {
            side_sheet_dismiss(event->target_node, sheet, true);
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
        if (sheet->active_pointer == -1) {
            sheet->active_pointer = event->data.touch.id;
            if (hit_back) { sheet->back_pressed = true; sheet->back_hovered = true; changed = true; }
            else if (hit_close) { sheet->close_pressed = true; sheet->close_hovered = true; changed = true; }
            else if (action >= 0) { sheet->pressed_action = action; sheet->hovered_action = action; changed = true; }
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (sheet->active_pointer == event->data.touch.id) {
            sheet->active_pointer = -1;
            bool acted = false;
            if (sheet->back_pressed) {
                sheet->back_pressed = false;
                sheet->back_hovered = false;
                changed = true;
                if (hit_back) {
                    if (sheet->on_back)
                        sheet->on_back(sheet->back_user_data);
                    acted = true;
                }
            }
            if (sheet->close_pressed) {
                sheet->close_pressed = false;
                sheet->close_hovered = false;
                changed = true;
                if (hit_close) {
                    side_sheet_dismiss(event->target_node, sheet, true);
                    acted = true;
                }
            }
            if (sheet->pressed_action >= 0) {
                int idx = sheet->pressed_action;
                sheet->pressed_action = -1;
                sheet->hovered_action = -1;
                changed = true;
                if (idx == action && idx < sheet->action_count) {
                    AromaSideSheetAction *a = &sheet->actions[idx];
                    if (a->callback)
                        a->callback(a->user_data);
                    acted = true;
                }
            }
            if (!acted && sheet->variant == AROMA_SIDE_SHEET_MODAL &&
                !in_panel && sheet->dismiss_on_scrim) {
                side_sheet_dismiss(event->target_node, sheet, true);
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
    return changed || (sheet->variant == AROMA_SIDE_SHEET_MODAL && sheet->open);
}

bool aroma_side_sheet_setup_events(AromaNode *node,
                                   void (*on_redraw_callback)(void *),
                                   void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_BACK_PRESS, side_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_KEY_PRESS, side_sheet_event, ud, 95);
    return true;
}

void aroma_side_sheet_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaSideSheet *sheet = (AromaSideSheet *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    AromaRect bounds;
    m3_overlay_bounds(node->parent_node, &bounds);
    sheet->rect = bounds;
    if (bounds.width > 0 && sheet->sheet_width > bounds.width)
        sheet->sheet_width = bounds.width;

    float dt = m3_frame_dt(&sheet->last_ms);
    bool state_animating = false;
    state_animating |= m3_approach(&sheet->back_hover_mix,
                                   sheet->back_hovered ? 1.0f : 0.0f,
                                   dt, 22.0f);
    state_animating |= m3_approach(&sheet->back_press_mix,
                                   sheet->back_pressed ? 1.0f : 0.0f,
                                   dt, 26.0f);
    state_animating |= m3_approach(&sheet->close_hover_mix,
                                   sheet->close_hovered ? 1.0f : 0.0f,
                                   dt, 22.0f);
    state_animating |= m3_approach(&sheet->close_press_mix,
                                   sheet->close_pressed ? 1.0f : 0.0f,
                                   dt, 26.0f);
    for (int i = 0; i < sheet->action_count; ++i) {
        AromaSideSheetAction *a = &sheet->actions[i];
        state_animating |= m3_approach(&a->hover_mix,
                                       a->hovered ? 1.0f : 0.0f, dt, 22.0f);
        state_animating |= m3_approach(&a->press_mix,
                                       a->pressed ? 1.0f : 0.0f, dt, 26.0f);
    }
    if (sheet->variant == AROMA_SIDE_SHEET_MODAL) {
        float target = sheet->open && !sheet->closing ? 1.0f : 0.0f;
        float factor = 1.0f - expf(-16.0f * dt);
        sheet->progress += (target - sheet->progress) * factor;
        if (fabsf(target - sheet->progress) < 0.004f)
            sheet->progress = target;
        bool animating = fabsf(target - sheet->progress) > 0.004f ||
                         state_animating;
        m3_ticker_set(&sheet->ticker, node, animating);
        if (target == 0.0f && sheet->progress <= 0.001f && sheet->closing) {
            aroma_node_set_hidden(node, true);
            sheet->closing = false;
            sheet->open = false;
            m3_ticker_set(&sheet->ticker, node, false);
            return;
        }
    } else {
        sheet->progress = 1.0f;
        m3_ticker_set(&sheet->ticker, node, state_animating);
    }

    AromaTheme theme = m3_theme();
    uint32_t bg = sheet->variant == AROMA_SIDE_SHEET_MODAL
                      ? m3_surface_container_low()
                      : theme.colors.surface;
    AromaFont *font = sheet->font ? sheet->font : m3_default_font(node);
    AromaFont *icon_font = sheet->icon_font ? sheet->icon_font : font;

    if (sheet->variant == AROMA_SIDE_SHEET_MODAL) {
        uint32_t scrim = m3_alpha(0x000000, 0.32f * sheet->progress);
        gfx->fill_rectangle(window_id, sheet->rect.x, sheet->rect.y,
                            sheet->rect.width, sheet->rect.height, scrim,
                            false, 0.0f);
    }

    int panel_left = side_sheet_panel_left(sheet);
    float radius = sheet->variant == AROMA_SIDE_SHEET_MODAL ? m3_dp_f(16) : 0.0f;
    if (sheet->variant == AROMA_SIDE_SHEET_MODAL) {
        m3_draw_shadow(window_id, panel_left, sheet->rect.y, sheet->sheet_width,
                       sheet->rect.height, radius, 2.0f);
    }
    gfx->fill_rectangle(window_id, panel_left, sheet->rect.y, sheet->sheet_width,
                        sheet->rect.height, bg, radius > 0.0f, radius);
    if (sheet->variant == AROMA_SIDE_SHEET_STANDARD) {
        gfx->fill_rectangle(window_id, panel_left, sheet->rect.y, m3_dp(1),
                            sheet->rect.height, m3_outline_variant(), false,
                            0.0f);
    }

    int header_h = m3_dp(64);
    int title_left = panel_left + (sheet->show_back ? m3_dp(56) : m3_dp(24));
    int title_right = panel_left + sheet->sheet_width -
                      (sheet->show_close ? m3_dp(56) : m3_dp(24));
    if (sheet->show_back) {
        int bx, by, bw, bh;
        side_sheet_back_rect(sheet, panel_left, &bx, &by, &bw, &bh);
        float back_state = 0.08f * sheet->back_hover_mix +
                           0.12f * sheet->back_press_mix;
        if (back_state > 0.002f) {
            uint32_t st = m3_state_color(bg, theme.colors.text_primary,
                                         back_state);
            gfx->fill_rectangle(window_id, bx, by, bw, bh, st, true, bw * 0.5f);
        }
        m3_draw_back_glyph(window_id, bx + bw / 2, by + bh / 2,
                           theme.colors.text_secondary);
    }
    if (sheet->title[0] && font) {
        int line_h = aroma_font_get_line_height(font);
        int draw_h = (int)(line_h * 1.15f + 0.5f);
        m3_draw_text(window_id, font, sheet->title, title_left,
                     sheet->rect.y + (header_h - draw_h) / 2,
                     title_right - title_left, theme.colors.text_primary, 1.15f);
    }
    if (sheet->show_close) {
        int cx, cy, cw, ch;
        side_sheet_close_rect(sheet, panel_left, &cx, &cy, &cw, &ch);
        float close_state = 0.08f * sheet->close_hover_mix +
                            0.12f * sheet->close_press_mix;
        if (close_state > 0.002f) {
            uint32_t st = m3_state_color(bg, theme.colors.text_primary,
                                         close_state);
            gfx->fill_rectangle(window_id, cx, cy, cw, ch, st, true, cw * 0.5f);
        }
        m3_draw_close_glyph(window_id, cx + cw / 2, cy + ch / 2,
                            theme.colors.text_secondary);
    }
    gfx->fill_rectangle(window_id, panel_left, sheet->rect.y + header_h,
                        sheet->sheet_width, m3_dp(1), m3_outline_variant(),
                        false, 0.0f);

    int footer_h = sheet->action_count > 0 ? m3_dp(72) : 0;
    if (sheet->content) {
        int content_y = sheet->rect.y + header_h + m3_dp(8);
        int content_h = sheet->rect.height - header_h - footer_h - m3_dp(16);
        if (content_h < 0)
            content_h = 0;
        aroma_container_set_rect(sheet->content, panel_left + m3_dp(24),
                                 content_y, sheet->sheet_width - m3_dp(48),
                                 content_h);
        aroma_node_set_hidden(sheet->content, false);
    }

    if (sheet->action_count > 0) {
        int footer_top = sheet->rect.y + sheet->rect.height - footer_h;
        gfx->fill_rectangle(window_id, panel_left, footer_top,
                            sheet->sheet_width, m3_dp(1), m3_outline_variant(),
                            false, 0.0f);
        int ax[AROMA_SIDE_SHEET_ACTION_MAX];
        int ay[AROMA_SIDE_SHEET_ACTION_MAX];
        int aw[AROMA_SIDE_SHEET_ACTION_MAX];
        int ah[AROMA_SIDE_SHEET_ACTION_MAX];
        side_sheet_action_rects(sheet, panel_left, ax, ay, aw, ah);
        for (int i = 0; i < sheet->action_count; ++i) {
            AromaSideSheetAction *a = &sheet->actions[i];
            bool primary = (i == 0);
            uint32_t btn_bg = primary ? theme.colors.primary : bg;
            uint32_t btn_fg = primary ? m3_on_color(theme.colors.primary)
                                      : theme.colors.primary;
            float state_opacity = 0.08f * a->hover_mix +
                                  0.12f * a->press_mix;
            if (state_opacity > 0.002f) {
                btn_bg = m3_state_color(btn_bg, btn_fg, state_opacity);
            }
            if (primary) {
                gfx->fill_rectangle(window_id, ax[i], ay[i], aw[i], ah[i],
                                    btn_bg, true, ah[i] * 0.5f);
            } else {
                if (state_opacity > 0.002f) {
                    gfx->fill_rectangle(window_id, ax[i], ay[i], aw[i], ah[i],
                                        btn_bg, true, ah[i] * 0.5f);
                }
                if (gfx->draw_hollow_rectangle) {
                    gfx->draw_hollow_rectangle(window_id, ax[i], ay[i], aw[i],
                                               ah[i], m3_outline(), m3_dp(1),
                                               true, ah[i] * 0.5f);
                }
            }
            m3_draw_text_centered(window_id, font, a->label, ax[i], ay[i],
                                  aw[i], ah[i], btn_fg, 0.85f);
        }
    }
    (void)icon_font;
}

void aroma_side_sheet_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
