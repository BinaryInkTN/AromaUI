#include "widgets/aroma_bottom_sheet.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "widgets/aroma_container.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_velocity.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define AROMA_BOTTOM_SHEET_ACTION_MAX 3
#define BOTTOM_SHEET_SPRING_OMEGA 26.0f
#define BOTTOM_SHEET_FLING_VELOCITY_DP 125.0f
#define BOTTOM_SHEET_DRAG_SLOP_DP 8.0f
#define BOTTOM_SHEET_MAX_PROGRESS_VELOCITY 18.0f

typedef struct AromaBottomSheetAction {
    char label[64];
    void (*callback)(void *);
    void *user_data;
    float hover_mix;
    float press_mix;
} AromaBottomSheetAction;

typedef enum BottomSheetGestureKind {
    BOTTOM_SHEET_GESTURE_NONE = 0,
    BOTTOM_SHEET_GESTURE_SHEET_PENDING,
    BOTTOM_SHEET_GESTURE_SHEET_DRAG,
    BOTTOM_SHEET_GESTURE_ACTION,
    BOTTOM_SHEET_GESTURE_SCRIM
} BottomSheetGestureKind;

typedef enum BottomSheetGestureSource {
    BOTTOM_SHEET_SOURCE_NONE = 0,
    BOTTOM_SHEET_SOURCE_TOUCH,
    BOTTOM_SHEET_SOURCE_MOUSE
} BottomSheetGestureSource;

typedef struct AromaBottomSheet {
    AromaRect rect;
    int sheet_height;
    AromaBottomSheetVariant variant;
    bool open;
    bool closing;
    bool dismiss_pending;
    float progress;
    float velocity;
    float handle_mix;
    uint64_t last_ms;
    AromaM3Ticker ticker;

    BottomSheetGestureSource gesture_source;
    BottomSheetGestureKind gesture_kind;
    int active_pointer;
    int gesture_action;
    int gesture_start_x;
    int gesture_start_y;
    int drag_start_y;
    float drag_start_progress;
    bool gesture_on_handle;
    bool gesture_moved;
    AromaVelocityTracker vt;

    char title[160];
    char message[512];
    AromaFont *font;
    AromaNode *content;
    AromaBottomSheetAction actions[AROMA_BOTTOM_SHEET_ACTION_MAX];
    int action_count;
    int hovered_action;
    int pressed_action;
    bool draggable;
    bool dismiss_on_scrim;
    void (*on_dismiss)(void *);
    void *dismiss_user_data;
} AromaBottomSheet;

extern void aroma_bottom_sheet_draw(AromaNode *node, size_t window_id);

static void bottom_sheet_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    m3_ticker_cancel(&sheet->ticker);
}

static int bottom_sheet_abs_i(int value)
{
    return value < 0 ? -value : value;
}

static int bottom_sheet_slop_px(void)
{
    int slop = m3_dp(BOTTOM_SHEET_DRAG_SLOP_DP);
    return slop > 0 ? slop : 1;
}

static void bottom_sheet_reset_gesture(AromaBottomSheet *sheet)
{
    if (!sheet)
        return;
    sheet->gesture_source = BOTTOM_SHEET_SOURCE_NONE;
    sheet->gesture_kind = BOTTOM_SHEET_GESTURE_NONE;
    sheet->active_pointer = -1;
    sheet->gesture_action = -1;
    sheet->pressed_action = -1;
    sheet->gesture_on_handle = false;
    sheet->gesture_moved = false;
    aroma_velocity_reset(&sheet->vt);
}

AromaNode *aroma_bottom_sheet_create(AromaNode *parent, int sheet_height,
                                     AromaBottomSheetVariant variant)
{
    if (!parent)
        return NULL;
    AromaBottomSheet *sheet =
        (AromaBottomSheet *)aroma_widget_alloc(sizeof(AromaBottomSheet));
    if (!sheet)
        return NULL;
    memset(sheet, 0, sizeof(*sheet));
    AromaRect bounds;
    m3_overlay_bounds(parent, &bounds);
    sheet->rect = bounds;
    sheet->sheet_height = sheet_height > 0 ? m3_dp(sheet_height) : m3_dp(320);
    if (sheet->sheet_height > sheet->rect.height && sheet->rect.height > 0)
        sheet->sheet_height = sheet->rect.height;
    sheet->variant = variant;
    sheet->active_pointer = -1;
    sheet->gesture_action = -1;
    sheet->hovered_action = -1;
    sheet->pressed_action = -1;
    sheet->draggable = true;
    sheet->dismiss_on_scrim = variant == AROMA_BOTTOM_SHEET_MODAL;
    sheet->last_ms = aroma_time_now_ms();

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, sheet);
    if (!node) {
        aroma_widget_free(sheet);
        return NULL;
    }
    node->destroy_cb = bottom_sheet_cleanup;
    aroma_node_set_draw_cb(node, aroma_bottom_sheet_draw);
    aroma_node_set_z_index(node, 9000);
    aroma_node_set_hidden(node, true);

    sheet->content = aroma_container_create(node, 0, 0, 1, 1);
    if (sheet->content) {
        aroma_container_set_clip_children(sheet->content, true);
        aroma_node_set_hidden(sheet->content, false);
        aroma_layout_note_placed(sheet->content);
    }
    return node;
}

void aroma_bottom_sheet_set_title(AromaNode *node, const char *title)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    snprintf(sheet->title, sizeof(sheet->title), "%s", title ? title : "");
    aroma_node_invalidate(node);
    aroma_ui_request_redraw(NULL);
}

void aroma_bottom_sheet_set_message(AromaNode *node, const char *message)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    snprintf(sheet->message, sizeof(sheet->message), "%s", message ? message : "");
    aroma_node_invalidate(node);
    aroma_ui_request_redraw(NULL);
}

void aroma_bottom_sheet_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaBottomSheet *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

AromaNode *aroma_bottom_sheet_get_content_area(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return NULL;
    return ((AromaBottomSheet *)node->node_widget_ptr)->content;
}

bool aroma_bottom_sheet_add_action(AromaNode *node, const char *label,
                                   void (*callback)(void *), void *user_data)
{
    if (!node || !node->node_widget_ptr || !label || !*label)
        return false;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    if (sheet->action_count >= AROMA_BOTTOM_SHEET_ACTION_MAX)
        return false;
    AromaBottomSheetAction *action = &sheet->actions[sheet->action_count++];
    memset(action, 0, sizeof(*action));
    snprintf(action->label, sizeof(action->label), "%s", label);
    action->callback = callback;
    action->user_data = user_data;
    aroma_node_invalidate(node);
    return true;
}

void aroma_bottom_sheet_set_draggable(AromaNode *node, bool draggable)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    if (sheet->draggable == draggable)
        return;
    sheet->draggable = draggable;
    aroma_node_invalidate(node);
}

void aroma_bottom_sheet_set_dismiss_on_scrim(AromaNode *node, bool dismiss)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaBottomSheet *)node->node_widget_ptr)->dismiss_on_scrim = dismiss;
}

void aroma_bottom_sheet_set_on_dismiss(AromaNode *node,
                                       void (*callback)(void *),
                                       void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    sheet->on_dismiss = callback;
    sheet->dismiss_user_data = user_data;
}

void aroma_bottom_sheet_show(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    AromaRect bounds;
    m3_overlay_bounds(node->parent_node, &bounds);
    sheet->rect = bounds;
    if (sheet->sheet_height > bounds.height && bounds.height > 0)
        sheet->sheet_height = bounds.height;
    bool animated = m3_has_active_window();
    if (aroma_node_is_hidden(node) || !animated)
        sheet->progress = animated ? 0.0f : 1.0f;
    sheet->velocity = 0.0f;
    sheet->open = true;
    sheet->closing = false;
    sheet->dismiss_pending = false;
    bottom_sheet_reset_gesture(sheet);
    sheet->hovered_action = -1;
    sheet->last_ms = aroma_time_now_ms();
    aroma_node_set_hidden(node, false);
    m3_ticker_set(&sheet->ticker, node,
                  animated && sheet->progress < 1.0f);
    aroma_node_invalidate(node);
}

static void bottom_sheet_finalize_close(AromaNode *node,
                                        AromaBottomSheet *sheet)
{
    if (!node || !sheet)
        return;
    sheet->open = false;
    sheet->closing = false;
    sheet->progress = 0.0f;
    sheet->velocity = 0.0f;
    bottom_sheet_reset_gesture(sheet);
    sheet->hovered_action = -1;
    aroma_node_set_hidden(node, true);
    m3_ticker_set(&sheet->ticker, node, false);
    bool notify = sheet->dismiss_pending;
    sheet->dismiss_pending = false;
    if (notify && sheet->on_dismiss) {
        void (*callback)(void *) = sheet->on_dismiss;
        void *user_data = sheet->dismiss_user_data;
        callback(user_data);
    }
}

static void bottom_sheet_begin_dismiss(AromaNode *node,
                                       AromaBottomSheet *sheet,
                                       bool notify)
{
    if (!node || !sheet)
        return;
    if (aroma_node_is_hidden(node)) {
        bool was_open = sheet->open;
        sheet->open = false;
        sheet->closing = false;
        sheet->progress = 0.0f;
        sheet->velocity = 0.0f;
        sheet->dismiss_pending = false;
        bottom_sheet_reset_gesture(sheet);
        sheet->hovered_action = -1;
        if (notify && was_open && sheet->on_dismiss) {
            void (*callback)(void *) = sheet->on_dismiss;
            void *user_data = sheet->dismiss_user_data;
            callback(user_data);
        }
        return;
    }
    if (!sheet->open && sheet->closing) {
        if (notify)
            sheet->dismiss_pending = true;
        return;
    }
    if (!sheet->open)
        return;
    sheet->open = false;
    sheet->closing = true;
    if (notify)
        sheet->dismiss_pending = true;
    bottom_sheet_reset_gesture(sheet);
    sheet->hovered_action = -1;
    sheet->last_ms = aroma_time_now_ms();
    if (!m3_has_active_window()) {
        bottom_sheet_finalize_close(node, sheet);
        aroma_node_invalidate(node);
        return;
    }
    m3_ticker_set(&sheet->ticker, node, true);
    aroma_node_invalidate(node);
}

void aroma_bottom_sheet_hide(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    bottom_sheet_begin_dismiss(node, sheet, false);
}

bool aroma_bottom_sheet_is_open(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaBottomSheet *)node->node_widget_ptr)->open;
}

static int bottom_sheet_sheet_top(AromaBottomSheet *sheet)
{
    int offset = (int)((1.0f - sheet->progress) * (float)sheet->sheet_height +
                       0.5f);
    return sheet->rect.y + sheet->rect.height - sheet->sheet_height + offset;
}

static bool bottom_sheet_point_in_sheet(AromaBottomSheet *sheet, int x, int y)
{
    int sheet_top = bottom_sheet_sheet_top(sheet);
    int bottom = sheet->rect.y + sheet->rect.height;
    return x >= sheet->rect.x && x <= sheet->rect.x + sheet->rect.width &&
           y >= sheet_top && y <= bottom;
}

static int bottom_sheet_actions_height(AromaBottomSheet *sheet)
{
    return sheet->action_count > 0 ? m3_dp(64) : 0;
}

static int bottom_sheet_text_top(int sheet_top)
{
    return sheet_top + m3_dp(28);
}

static void bottom_sheet_action_rects(AromaBottomSheet *sheet, int sheet_top,
                                      int *out_x, int *out_y, int *out_w,
                                      int *out_h)
{
    int row_h = m3_dp(40);
    int y = sheet_top + sheet->sheet_height - m3_dp(16) - row_h;
    int right = sheet->rect.x + sheet->rect.width - m3_dp(16);
    for (int i = sheet->action_count - 1; i >= 0; --i) {
        float scale = 0.85f;
        float tw = m3_text_width(0, sheet->font, sheet->actions[i].label, scale);
        int w = (int)(tw + 0.5f) + m3_dp(24);
        if (w < m3_dp(64))
            w = m3_dp(64);
        right -= w;
        if (out_x) out_x[i] = right;
        if (out_y) out_y[i] = y;
        if (out_w) out_w[i] = w;
        if (out_h) out_h[i] = row_h;
        right -= m3_dp(4);
    }
}

static int bottom_sheet_action_at(AromaBottomSheet *sheet, int x, int y)
{
    int sheet_top = bottom_sheet_sheet_top(sheet);
    int ax[AROMA_BOTTOM_SHEET_ACTION_MAX];
    int ay[AROMA_BOTTOM_SHEET_ACTION_MAX];
    int aw[AROMA_BOTTOM_SHEET_ACTION_MAX];
    int ah[AROMA_BOTTOM_SHEET_ACTION_MAX];
    bottom_sheet_action_rects(sheet, sheet_top, ax, ay, aw, ah);
    for (int i = 0; i < sheet->action_count; ++i) {
        if (m3_point_in_rect(x, y, ax[i], ay[i], aw[i], ah[i]))
            return i;
    }
    return -1;
}

static bool bottom_sheet_target_handles_scroll(AromaNode *sheet_node,
                                               AromaEvent *event)
{
    if (!sheet_node || !event)
        return false;
    if (event->target_node_id == 0 ||
        event->target_node_id == sheet_node->node_id)
        return false;
    AromaNode *target = __find_node_by_id(sheet_node, event->target_node_id);
    for (AromaNode *cur = target; cur && cur != sheet_node;
         cur = cur->parent_node) {
        if (!aroma_container_is_scrollable(cur))
            continue;
        int content_w = 0, content_h = 0;
        aroma_container_get_content_size(cur, &content_w, &content_h);
        AromaRect *r = aroma_node_get_rect(cur);
        if (!r)
            continue;
        AromaScrollDirection dir = aroma_container_get_scroll_direction(cur);
        bool can_h = (dir & AROMA_SCROLL_HORIZONTAL) && content_w > r->width;
        bool can_v = (dir & AROMA_SCROLL_VERTICAL) && content_h > r->height;
        if (can_h || can_v)
            return true;
    }
    return false;
}

static void bottom_sheet_arm_ticker(AromaNode *node, AromaBottomSheet *sheet)
{
    if (node && sheet)
        m3_ticker_set(&sheet->ticker, node, true);
}

static void bottom_sheet_begin_drag(AromaBottomSheet *sheet, int y)
{
    int slop = bottom_sheet_slop_px();
    int start_y = sheet->gesture_start_y;
    int direction = y >= start_y ? 1 : -1;
    sheet->gesture_kind = BOTTOM_SHEET_GESTURE_SHEET_DRAG;
    sheet->pressed_action = -1;
    sheet->hovered_action = -1;
    sheet->drag_start_y = start_y + direction * slop;
    sheet->drag_start_progress = sheet->progress;
    sheet->velocity = 0.0f;
}

static bool bottom_sheet_update_drag(AromaBottomSheet *sheet, int y)
{
    if (!sheet || sheet->sheet_height <= 0)
        return false;
    float next = sheet->drag_start_progress -
                 (float)(y - sheet->drag_start_y) /
                     (float)sheet->sheet_height;
    next = m3_clampf(next, 0.0f, 1.0f);
    if (fabsf(next - sheet->progress) < 0.00001f)
        return false;
    sheet->progress = next;
    return true;
}

static bool bottom_sheet_begin_gesture(AromaNode *node, AromaBottomSheet *sheet,
                                       AromaEvent *event, int x, int y,
                                       BottomSheetGestureSource source,
                                       int touch_id, void *user_data)
{
    if (!sheet->open || sheet->closing)
        return false;
    if (source == BOTTOM_SHEET_SOURCE_TOUCH && touch_id < 0)
        return false;
    if (sheet->gesture_source != BOTTOM_SHEET_SOURCE_NONE) {
        if (source == BOTTOM_SHEET_SOURCE_TOUCH &&
            sheet->gesture_source == BOTTOM_SHEET_SOURCE_TOUCH &&
            sheet->active_pointer >= 0 &&
            sheet->active_pointer != touch_id)
            return true;
        bool stale_pending =
            sheet->gesture_source == source &&
            (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_PENDING ||
             sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SCRIM);
        if (!stale_pending)
            return true;
        bottom_sheet_reset_gesture(sheet);
    }

    int action = bottom_sheet_action_at(sheet, x, y);
    int sheet_top = bottom_sheet_sheet_top(sheet);
    bool in_sheet = bottom_sheet_point_in_sheet(sheet, x, y);
    bool on_handle = in_sheet && y <= sheet_top + m3_dp(32);
    if (sheet->draggable && in_sheet && action < 0 &&
        bottom_sheet_target_handles_scroll(node, event))
        return false;

    int old_hovered = sheet->hovered_action;
    uint64_t now = aroma_time_now_ms();

    sheet->gesture_source = source;
    sheet->active_pointer =
        source == BOTTOM_SHEET_SOURCE_TOUCH ? touch_id : -1;
    sheet->gesture_kind = BOTTOM_SHEET_GESTURE_NONE;
    sheet->gesture_action = -1;
    sheet->gesture_start_x = x;
    sheet->gesture_start_y = y;
    sheet->drag_start_y = y;
    sheet->drag_start_progress = sheet->progress;
    sheet->gesture_on_handle = false;
    sheet->gesture_moved = false;
    aroma_velocity_reset(&sheet->vt);
    aroma_velocity_add(&sheet->vt, x, y, now);

    if (action >= 0) {
        sheet->gesture_kind = BOTTOM_SHEET_GESTURE_ACTION;
        sheet->gesture_action = action;
        sheet->pressed_action = action;
        sheet->hovered_action = action;
        bottom_sheet_arm_ticker(node, sheet);
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
        return true;
    }

    if (sheet->draggable && in_sheet) {
        sheet->gesture_kind = BOTTOM_SHEET_GESTURE_SHEET_PENDING;
        sheet->gesture_on_handle = on_handle;
        sheet->hovered_action = -1;
        bottom_sheet_arm_ticker(node, sheet);
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
        return true;
    }

    if (sheet->variant == AROMA_BOTTOM_SHEET_MODAL && !in_sheet &&
        sheet->dismiss_on_scrim) {
        sheet->gesture_kind = BOTTOM_SHEET_GESTURE_SCRIM;
        sheet->hovered_action = -1;
        if (old_hovered != -1) {
            aroma_node_invalidate(node);
            m3_request_redraw(user_data);
        }
        return true;
    }

    bottom_sheet_reset_gesture(sheet);
    sheet->hovered_action = old_hovered;
    return false;
}

static bool bottom_sheet_pointer_move(AromaNode *node, AromaBottomSheet *sheet,
                                      int x, int y, bool is_mouse,
                                      void *user_data)
{
    uint64_t now = aroma_time_now_ms();
    bool matching =
        (is_mouse && sheet->gesture_source == BOTTOM_SHEET_SOURCE_MOUSE) ||
        (!is_mouse && sheet->gesture_source == BOTTOM_SHEET_SOURCE_TOUCH);
    if (matching) {
        if (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_PENDING) {
            aroma_velocity_add(&sheet->vt, x, y, now);
            int dx = x - sheet->gesture_start_x;
            int dy = y - sheet->gesture_start_y;
            int slop = bottom_sheet_slop_px();
            if (bottom_sheet_abs_i(dy) >= slop &&
                bottom_sheet_abs_i(dy) >= bottom_sheet_abs_i(dx)) {
                bottom_sheet_begin_drag(sheet, y);
                bottom_sheet_update_drag(sheet, y);
                bottom_sheet_arm_ticker(node, sheet);
                aroma_node_invalidate(node);
                m3_request_redraw(user_data);
            }
            return true;
        }
        if (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_DRAG) {
            aroma_velocity_add(&sheet->vt, x, y, now);
            if (bottom_sheet_update_drag(sheet, y)) {
                aroma_node_invalidate(node);
                m3_request_redraw(user_data);
            }
            return true;
        }
        if (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SCRIM) {
            int dx = x - sheet->gesture_start_x;
            int dy = y - sheet->gesture_start_y;
            int slop = bottom_sheet_slop_px();
            if (!sheet->gesture_moved &&
                (bottom_sheet_abs_i(dx) > slop ||
                 bottom_sheet_abs_i(dy) > slop))
                sheet->gesture_moved = true;
            return true;
        }
    }

    if (!is_mouse &&
        sheet->gesture_kind != BOTTOM_SHEET_GESTURE_ACTION)
        return false;

    int action = bottom_sheet_action_at(sheet, x, y);
    if (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_PENDING ||
        sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_DRAG)
        action = -1;
    bool changed = false;
    if (sheet->hovered_action != action) {
        sheet->hovered_action = action;
        changed = true;
    }
    if (changed) {
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
    }
    return changed;
}

static bool bottom_sheet_finish_action(AromaNode *node, AromaBottomSheet *sheet,
                                       int release_action, void *user_data)
{
    int idx = sheet->gesture_action;
    BottomSheetGestureSource source = sheet->gesture_source;
    bool activate = idx >= 0 && idx < sheet->action_count &&
                    sheet->pressed_action == idx &&
                    release_action == idx;
    bottom_sheet_reset_gesture(sheet);
    sheet->hovered_action =
        source == BOTTOM_SHEET_SOURCE_MOUSE ? release_action : -1;
    if (activate) {
        AromaBottomSheetAction *action = &sheet->actions[idx];
        if (action->callback)
            action->callback(action->user_data);
        bottom_sheet_begin_dismiss(node, sheet, false);
    }
    aroma_node_invalidate(node);
    m3_request_redraw(user_data);
    return true;
}

static bool bottom_sheet_finish_gesture_release(AromaNode *node,
                                                AromaBottomSheet *sheet,
                                                int x, int y, bool cancelled,
                                                void *user_data)
{
    BottomSheetGestureKind kind = sheet->gesture_kind;
    BottomSheetGestureSource source = sheet->gesture_source;
    if (kind == BOTTOM_SHEET_GESTURE_NONE)
        return false;
    if (kind == BOTTOM_SHEET_GESTURE_ACTION) {
        int release_action =
            cancelled ? -1 : bottom_sheet_action_at(sheet, x, y);
        return bottom_sheet_finish_action(node, sheet, release_action,
                                          user_data);
    }
    if (kind == BOTTOM_SHEET_GESTURE_SHEET_PENDING) {
        bottom_sheet_reset_gesture(sheet);
        sheet->hovered_action =
            source == BOTTOM_SHEET_SOURCE_MOUSE && !cancelled
                ? bottom_sheet_action_at(sheet, x, y)
                : -1;
        bottom_sheet_arm_ticker(node, sheet);
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
        return true;
    }
    if (kind == BOTTOM_SHEET_GESTURE_SCRIM) {
        int slop = bottom_sheet_slop_px();
        int dx = x - sheet->gesture_start_x;
        int dy = y - sheet->gesture_start_y;
        bool moved = sheet->gesture_moved;
        bool clean = !cancelled && !moved &&
                     bottom_sheet_abs_i(dx) <= slop &&
                     bottom_sheet_abs_i(dy) <= slop;
        bool outside =
            !cancelled && !bottom_sheet_point_in_sheet(sheet, x, y);
        bool dismiss = clean && outside &&
                       sheet->variant == AROMA_BOTTOM_SHEET_MODAL &&
                       sheet->dismiss_on_scrim;
        bottom_sheet_reset_gesture(sheet);
        sheet->hovered_action = -1;
        if (dismiss)
            bottom_sheet_begin_dismiss(node, sheet, true);
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
        return true;
    }

    uint64_t now = aroma_time_now_ms();
    float vx = 0.0f, vy = 0.0f;
    bool has_velocity =
        !cancelled && aroma_velocity_get(&sheet->vt, now, &vx, &vy);
    float progress_velocity = 0.0f;
    if (has_velocity && sheet->sheet_height > 0) {
        progress_velocity = -(vy / (float)sheet->sheet_height);
        progress_velocity =
            m3_clampf(progress_velocity,
                      -BOTTOM_SHEET_MAX_PROGRESS_VELOCITY,
                      BOTTOM_SHEET_MAX_PROGRESS_VELOCITY);
    }
    bool fling = has_velocity &&
                 fabsf(vy) >= m3_dp_f(BOTTOM_SHEET_FLING_VELOCITY_DP);
    bool close_sheet;
    if (cancelled)
        close_sheet = false;
    else if (fling)
        close_sheet = vy > 0.0f;
    else
        close_sheet = sheet->progress < 0.5f;
    sheet->velocity = cancelled ? 0.0f : progress_velocity;
    bottom_sheet_reset_gesture(sheet);
    sheet->hovered_action =
        source == BOTTOM_SHEET_SOURCE_MOUSE && !cancelled
            ? bottom_sheet_action_at(sheet, x, y)
            : -1;
    sheet->last_ms = now;
    if (close_sheet) {
        bottom_sheet_begin_dismiss(node, sheet, true);
    } else {
        sheet->open = true;
        sheet->closing = false;
        bottom_sheet_arm_ticker(node, sheet);
        aroma_node_invalidate(node);
    }
    m3_request_redraw(user_data);
    return true;
}

static bool bottom_sheet_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaNode *node = event->target_node;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    if (event->event_type == EVENT_TYPE_BACK_PRESS ||
        event->event_type == EVENT_TYPE_KEY_PRESS) {
        if (sheet->variant != AROMA_BOTTOM_SHEET_MODAL ||
            !sheet->open || sheet->closing)
            return false;
        if (event->event_type == EVENT_TYPE_KEY_PRESS) {
            uint32_t key = event->data.key.key_code;
            if (key != 27u && key != 0xFF1Bu)
                return false;
        }
        bottom_sheet_begin_dismiss(node, sheet, true);
        m3_request_redraw(user_data);
        return true;
    }
    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(node, &x, &y);
    if (!sheet->open || sheet->closing)
        return false;

    bool changed = false;
    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        return bottom_sheet_pointer_move(node, sheet, x, y, true, user_data);
    case EVENT_TYPE_MOUSE_EXIT:
        if (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_ACTION)
            sheet->pressed_action = -1;
        if (sheet->hovered_action != -1) {
            sheet->hovered_action = -1;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
        return bottom_sheet_begin_gesture(node, sheet, event, x, y,
                                          BOTTOM_SHEET_SOURCE_MOUSE, -1,
                                          user_data);
    case EVENT_TYPE_MOUSE_RELEASE:
        if (sheet->gesture_source != BOTTOM_SHEET_SOURCE_MOUSE)
            return false;
        return bottom_sheet_finish_gesture_release(node, sheet, x, y, false,
                                                   user_data);
    case EVENT_TYPE_TOUCH_DOWN:
        return bottom_sheet_begin_gesture(node, sheet, event, x, y,
                                          BOTTOM_SHEET_SOURCE_TOUCH,
                                          event->data.touch.id, user_data);
    case EVENT_TYPE_TOUCH_MOVE:
        if (sheet->gesture_source != BOTTOM_SHEET_SOURCE_TOUCH ||
            sheet->active_pointer != event->data.touch.id)
            return false;
        return bottom_sheet_pointer_move(node, sheet, x, y, false, user_data);
    case EVENT_TYPE_TOUCH_UP: {
        if (sheet->gesture_source != BOTTOM_SHEET_SOURCE_TOUCH ||
            sheet->active_pointer != event->data.touch.id)
            return false;
        bool cancelled = x < 0 || y < 0;
        return bottom_sheet_finish_gesture_release(node, sheet, x, y,
                                                   cancelled, user_data);
    }
    default:
        break;
    }
    if (changed) {
        aroma_node_invalidate(node);
        m3_request_redraw(user_data);
    }
    return changed;
}

bool aroma_bottom_sheet_setup_events(AromaNode *node,
                                     void (*on_redraw_callback)(void *),
                                     void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_RELEASE, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_UP, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_MOVE, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_BACK_PRESS, bottom_sheet_event, ud, 95);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_KEY_PRESS, bottom_sheet_event, ud, 95);
    return true;
}

static void bottom_sheet_step_spring(AromaBottomSheet *sheet, float dt)
{
    float target = (sheet->open && !sheet->closing) ? 1.0f : 0.0f;
    if (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_DRAG) {
        sheet->progress = m3_clampf(sheet->progress, 0.0f, 1.0f);
        sheet->velocity = 0.0f;
        return;
    }
    if (dt <= 0.0f) {
        sheet->progress = m3_clampf(sheet->progress, 0.0f, 1.0f);
        return;
    }
    const float omega = BOTTOM_SHEET_SPRING_OMEGA;
    float e0 = sheet->progress - target;
    float v0 = sheet->velocity;
    float b = v0 + omega * e0;
    float decay = expf(-omega * dt);
    float e = (e0 + b * dt) * decay;
    float v = (v0 - omega * b * dt) * decay;
    float p = target + e;
    if (p <= 0.0f) {
        p = 0.0f;
        if (v < 0.0f)
            v = 0.0f;
    } else if (p >= 1.0f) {
        p = 1.0f;
        if (v > 0.0f)
            v = 0.0f;
    }
    sheet->progress = p;
    sheet->velocity = v;
}

void aroma_bottom_sheet_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaBottomSheet *sheet = (AromaBottomSheet *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    AromaRect bounds;
    m3_overlay_bounds(node->parent_node, &bounds);
    sheet->rect = bounds;
    if (sheet->sheet_height > bounds.height && bounds.height > 0)
        sheet->sheet_height = bounds.height;

    float dt = m3_frame_dt(&sheet->last_ms);
    bottom_sheet_step_spring(sheet, dt);
    float target = (sheet->open && !sheet->closing) ? 1.0f : 0.0f;
    bool is_dragging =
        sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_DRAG;
    bool spring_active = false;
    if (!is_dragging) {
        if (fabsf(sheet->progress - target) <= 0.0025f &&
            fabsf(sheet->velocity) <= 0.05f) {
            sheet->progress = target;
            sheet->velocity = 0.0f;
        } else {
            spring_active = true;
        }
    }

    if (!sheet->open && sheet->closing && sheet->progress <= 0.0005f &&
        !is_dragging) {
        bottom_sheet_finalize_close(node, sheet);
        return;
    }

    bool state_animating = false;
    bool handle_active =
        sheet->draggable &&
        (is_dragging ||
         (sheet->gesture_kind == BOTTOM_SHEET_GESTURE_SHEET_PENDING &&
          sheet->gesture_on_handle));
    state_animating |= m3_approach(&sheet->handle_mix,
                                   handle_active ? 1.0f : 0.0f, dt, 18.0f);
    for (int i = 0; i < sheet->action_count; ++i) {
        AromaBottomSheetAction *a = &sheet->actions[i];
        state_animating |=
            m3_approach(&a->hover_mix,
                        sheet->hovered_action == i ? 1.0f : 0.0f, dt, 22.0f);
        state_animating |=
            m3_approach(&a->press_mix,
                        sheet->pressed_action == i ? 1.0f : 0.0f, dt, 26.0f);
    }
    m3_ticker_set(&sheet->ticker, node, spring_active || state_animating);

    AromaTheme theme = m3_theme();
    uint32_t panel_bg = m3_alpha(m3_surface_container_low(), 0.86f);
    AromaFont *font = sheet->font ? sheet->font : m3_default_font(node);

    if (sheet->variant == AROMA_BOTTOM_SHEET_MODAL &&
        sheet->progress > 0.0005f) {
        uint32_t scrim = m3_alpha(0x000000, 0.32f * sheet->progress);
        gfx->fill_rectangle(window_id, sheet->rect.x, sheet->rect.y,
                            sheet->rect.width, sheet->rect.height, scrim,
                            false, 0.0f);
    }

    int sheet_top = bottom_sheet_sheet_top(sheet);
    int radius_px = m3_dp(28);
    float radius = (float)radius_px;
    m3_draw_shadow(window_id, sheet->rect.x, sheet_top, sheet->rect.width,
                   sheet->sheet_height + radius_px, radius, 2.0f);
    gfx->fill_rectangle(window_id, sheet->rect.x, sheet_top, sheet->rect.width,
                        sheet->sheet_height, panel_bg, true, radius);
    if (radius_px > 0) {
        /* The sheet is anchored to the bottom edge, so only its top corners
         * are rounded.  Cover the lower rounded corners with a square strip. */
        int cover_top = sheet_top + sheet->sheet_height - radius_px;
        if (cover_top < sheet_top)
            cover_top = sheet_top;
        int cover_h = sheet_top + sheet->sheet_height - cover_top;
        if (cover_h > 0)
            gfx->fill_rectangle(window_id, sheet->rect.x, cover_top,
                                sheet->rect.width, cover_h, panel_bg, false,
                                0.0f);
    }

    if (sheet->draggable) {
        int handle_w = m3_dp(32) +
                       (int)(m3_dp_f(8.0f) * sheet->handle_mix + 0.5f);
        int handle_h = m3_dp(4);
        uint32_t handle_color =
            m3_state_color(m3_outline_variant(), m3_outline(),
                           0.75f * sheet->handle_mix);
        gfx->fill_rectangle(window_id,
                            sheet->rect.x + (sheet->rect.width - handle_w) / 2,
                            sheet_top + m3_dp(10), handle_w, handle_h,
                            handle_color, true, handle_h * 0.5f);
    }

    int text_top = bottom_sheet_text_top(sheet_top);
    int content_top = text_top;
    int content_bottom = sheet_top + sheet->sheet_height - m3_dp(16) -
                         bottom_sheet_actions_height(sheet);
    if (sheet->title[0]) {
        m3_draw_text(window_id, font, sheet->title, sheet->rect.x + m3_dp(24),
                     text_top, sheet->rect.width - m3_dp(48),
                     theme.colors.text_primary, 1.3f);
        content_top += m3_dp(32);
    }
    if (sheet->message[0]) {
        int message_h = m3_dp(56);
        m3_draw_text_wrapped(window_id, font, sheet->message,
                             sheet->rect.x + m3_dp(24), content_top,
                             sheet->rect.width - m3_dp(48), m3_dp(22), 3,
                             theme.colors.text_secondary, 0.9f);
        content_top += message_h;
    }
    if (content_top < text_top + m3_dp(16))
        content_top = text_top + m3_dp(16);

    if (sheet->content) {
        int cy = content_top;
        int ch = content_bottom - cy;
        if (ch < 0)
            ch = 0;
        aroma_container_set_rect(sheet->content, sheet->rect.x + m3_dp(24),
                                 cy, sheet->rect.width - m3_dp(48), ch);
        aroma_node_set_hidden(sheet->content, false);
    }

    if (sheet->action_count > 0) {
        int ax[AROMA_BOTTOM_SHEET_ACTION_MAX];
        int ay[AROMA_BOTTOM_SHEET_ACTION_MAX];
        int aw[AROMA_BOTTOM_SHEET_ACTION_MAX];
        int ah[AROMA_BOTTOM_SHEET_ACTION_MAX];
        bottom_sheet_action_rects(sheet, sheet_top, ax, ay, aw, ah);
        for (int i = 0; i < sheet->action_count; ++i) {
            AromaBottomSheetAction *a = &sheet->actions[i];
            float state_opacity = 0.08f * a->hover_mix +
                                  0.12f * a->press_mix;
            bool primary_action = i == sheet->action_count - 1;
            uint32_t action_bg = primary_action ? theme.colors.primary
                                                : panel_bg;
            uint32_t action_fg = primary_action
                                     ? m3_on_color(action_bg)
                                     : theme.colors.primary;
            if (primary_action || state_opacity > 0.002f) {
                uint32_t state = primary_action
                                     ? m3_state_color(action_bg, action_fg,
                                                      state_opacity)
                                     : m3_state_color(action_bg,
                                                      theme.colors.primary,
                                                      state_opacity);
                gfx->fill_rectangle(window_id, ax[i], ay[i], aw[i], ah[i], state,
                                    true, ah[i] * 0.5f);
            }
            m3_draw_text_centered(window_id, font, a->label, ax[i], ay[i],
                                  aw[i], ah[i], action_fg, 0.85f);
        }
    }
}

void aroma_bottom_sheet_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
