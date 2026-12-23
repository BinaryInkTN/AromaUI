#include "widgets/aroma_dropdown.h"
#include "core/aroma_node.h"
#include "core/aroma_logger.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_event.h"
#include "core/aroma_time.h"
#include "core/aroma_timer.h"
#include "core/aroma_style.h"
#include "backends/aroma_abi.h"
#include "backends/platforms/aroma_platform_interface.h"
#include "widgets/aroma_container.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include <stdlib.h>
#include <string.h>
#include "aroma_dp.h"
#ifdef __ANDROID__
#include "aroma_android.h"
#endif

#define AROMA_MAX_DROPDOWN_OVERLAYS 32
#define AROMA_DROPDOWN_CORNER_RADIUS_DP 6
#define AROMA_DROPDOWN_BG_RADIUS_DP 3
#define AROMA_DROPDOWN_TEXT_PADDING_DP 10
#define AROMA_DROPDOWN_BORDER_WIDTH_DP 1
#define AROMA_DROPDOWN_SCROLLBAR_WIDTH_DP 6
#define AROMA_DROPDOWN_THUMB_MIN_HEIGHT_DP 16
#define AROMA_DROPDOWN_SCROLL_RADIUS_DP 3
#define AROMA_DROPDOWN_TOUCH_SLOP_DP 8

#ifdef __ANDROID__
static inline int dropdown_dp(int dp) { return aroma_android_dp_to_px(dp); }
static inline float dropdown_dp_f(float dp) { return aroma_android_dp_to_px_f(dp); }
#else
static inline int dropdown_dp(int dp) { return dp; }
static inline float dropdown_dp_f(float dp) { return dp; }
#endif

static void __dropdown_request_redraw(void* user_data)
{
    if (!user_data) return;
    void (*on_redraw)(void*) = (void (*)(void*))user_data;
    on_redraw(NULL);
}

typedef struct   {
    AromaNode* node;
    size_t window_id;
    int x;
    int y;
    int width;
    int height;
} DropdownOverlayEntry;

static DropdownOverlayEntry g_dropdown_overlays[AROMA_MAX_DROPDOWN_OVERLAYS];
static size_t g_dropdown_overlay_count = 0;

static void __dropdown_register_overlay(AromaNode* node, size_t window_id,
                                        int x, int y, int width, int height) {
    if (!node) return;
    for (size_t i = 0; i < g_dropdown_overlay_count; ++i) {
        if (g_dropdown_overlays[i].node == node) {
            g_dropdown_overlays[i].window_id = window_id;
            g_dropdown_overlays[i].x = x;
            g_dropdown_overlays[i].y = y;
            g_dropdown_overlays[i].width = width;
            g_dropdown_overlays[i].height = height;
            return;
        }
    }
    if (g_dropdown_overlay_count >= AROMA_MAX_DROPDOWN_OVERLAYS) {
        LOG_WARNING("Maximum dropdown overlays reached; additional overlays will be skipped");
        return;
    }
    g_dropdown_overlays[g_dropdown_overlay_count].node = node;
    g_dropdown_overlays[g_dropdown_overlay_count].window_id = window_id;
    g_dropdown_overlays[g_dropdown_overlay_count].x = x;
    g_dropdown_overlays[g_dropdown_overlay_count].y = y;
    g_dropdown_overlays[g_dropdown_overlay_count].width = width;
    g_dropdown_overlays[g_dropdown_overlay_count].height = height;
    g_dropdown_overlay_count++;
}

static void __dropdown_unregister_overlay(AromaNode* node) {
    if (!node) return;
    for (size_t i = 0; i < g_dropdown_overlay_count; ++i) {
        if (g_dropdown_overlays[i].node == node) {
            g_dropdown_overlays[i] = g_dropdown_overlays[g_dropdown_overlay_count - 1];
            g_dropdown_overlay_count--;
            return;
        }

    }
}

static void __dropdown_fling_stop(AromaDropdown *dd);
static void __dropdown_ensure_visible(AromaDropdown* dd, int index);

static void dropdown_update_accessibility(AromaNode *node, AromaDropdown *dd)
{
    aroma_node_set_accessibility_state(
        node, AROMA_ACCESSIBILITY_STATE_EXPANDED, dd->is_expanded);
    if (dd->selected_index >= 0 &&
        dd->selected_index < dd->option_count &&
        dd->options[dd->selected_index])
        aroma_node_set_accessibility_value(
            node, dd->options[dd->selected_index]);
    else
        aroma_node_set_accessibility_value(node, "");
}

static void __dropdown_release_node(AromaNode *node)
{
    if (!node)
        return;
    AromaDropdown *dd = (AromaDropdown *)node->node_widget_ptr;
    if (!dd)
        return;

    __dropdown_unregister_overlay(node);
    __dropdown_fling_stop(dd);
    if (dd->options)
    {
        for (int i = 0; i < dd->option_count; i++)
        {
            if (dd->options[i])
                free(dd->options[i]);
        }
        free(dd->options);
    }
    aroma_widget_free(dd);
    node->node_widget_ptr = NULL;
}

static bool __dropdown_screen_rect(AromaNode *node, AromaDropdown *dd,
                                   AromaRect *out)
{
    if (!node || !dd || !out)
        return false;

    *out = dd->rect;
    AromaNode *cur = node->parent_node;
    while (cur)
    {
        if (aroma_container_is_scrollable(cur))
        {
            int sx = 0;
            int sy = 0;
            aroma_container_get_effective_scroll(cur, &sx, &sy);
            out->x -= sx;
            out->y -= sy;

            AromaRect *viewport = aroma_node_get_rect(cur);
            if (viewport &&
                (out->x + out->width <= viewport->x ||
                 out->x >= viewport->x + viewport->width ||
                 out->y + out->height <= viewport->y ||
                 out->y >= viewport->y + viewport->height))
                return false;
        }
        cur = cur->parent_node;
    }
    return true;
}

AromaNode* aroma_dropdown_create(AromaNode* parent, int x, int y, int width, int height) {
    if (!parent || width <= 0 || height <= 0) {
        LOG_ERROR("Invalid dropdown parameters");
        return NULL;
    }

#ifdef __ANDROID__
x = aroma_android_dp_to_px(x);
y = aroma_android_dp_to_px(y);
width = aroma_android_dp_to_px(width);
height = aroma_android_dp_to_px(height);
#endif

    AromaDropdown* dd = (AromaDropdown*)aroma_widget_alloc(sizeof(AromaDropdown));
    if (!dd) {
        LOG_ERROR("Failed to allocate dropdown");
        return NULL;
    }

    dd->rect.x = x;
    dd->rect.y = y;
    dd->rect.width = width;
    dd->rect.height = height;

    dd->options = (char**)malloc(sizeof(char*) * AROMA_DROPDOWN_MAX_OPTIONS);
    if (!dd->options) {
        aroma_widget_free(dd);
        return NULL;
    }

    dd->option_count = 0;
    dd->selected_index = -1;
    dd->hover_index = -1;
    dd->is_expanded = false;
    dd->is_hovered = false;
    dd->scroll_offset = 0;
    dd->max_visible_rows = AROMA_DROPDOWN_DEFAULT_MAX_ROWS;
    dd->touch_id = -1;
    dd->touch_start_y = 0;
    dd->touch_last_y = 0;
    dd->touch_accum_dy = 0;
    dd->touch_moved = false;
    dd->last_touch_toggle_ms = 0;
    dd->last_list_touch_ms = 0;
    dd->fling_vel = 0.0f;
    dd->last_move_ms = 0;
    dd->fling_timer = NULL;
    dd->on_selection_changed = NULL;
    dd->user_data = NULL;
    dd->bridge.node = NULL;
    dd->bridge.handler = NULL;
    dd->bridge.user_data = NULL;
    dd->font = NULL;
    AromaTheme theme = aroma_theme_get_global();
    dd->text_color = theme.colors.text_primary;
    dd->list_bg_color = theme.colors.surface;
    dd->hover_bg_color = aroma_color_blend(theme.colors.surface, theme.colors.primary_light, 0.18f);
    dd->selected_bg_color = aroma_color_blend(theme.colors.surface, theme.colors.primary_light, 0.35f);
    dd->border_color = 0x222222;
    dd->use_theme_colors = true;
    dd->corner_radius = dropdown_dp_f((float)AROMA_DROPDOWN_CORNER_RADIUS_DP);

    AromaNode* node = __add_child_node(NODE_TYPE_WIDGET, parent, dd);
    if (!node) {
        free(dd->options);
        aroma_widget_free(dd);
        LOG_ERROR("Failed to create dropdown node");
        return NULL;
    }
    aroma_node_set_draw_cb(node, aroma_dropdown_draw);
    node->destroy_cb = __dropdown_release_node;
    aroma_node_set_accessibility_role(node,
                                      AROMA_ACCESSIBILITY_ROLE_COMBO_BOX);
    dropdown_update_accessibility(node, dd);
    #ifdef ESP32
    aroma_node_invalidate(node);
    #endif
    LOG_INFO("Dropdown created at (%d, %d) size %dx%d", x, y, width, height);
    return node;
}

void aroma_dropdown_add_option(AromaNode* dropdown_node, const char* option) {
    if (!dropdown_node || !option) return;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    if (!dd || dd->option_count >= AROMA_DROPDOWN_MAX_OPTIONS) return;
    dd->options[dd->option_count] = (char*)malloc(AROMA_DROPDOWN_OPTION_MAX);
    if (!dd->options[dd->option_count]) return;
    strncpy(dd->options[dd->option_count], option, AROMA_DROPDOWN_OPTION_MAX - 1);
    dd->options[dd->option_count][AROMA_DROPDOWN_OPTION_MAX - 1] = '\0';
    if (dd->option_count == 0) dd->selected_index = 0;
    dd->option_count++;
    dropdown_update_accessibility(dropdown_node, dd);
}

void aroma_dropdown_set_selected(AromaNode* dropdown_node, int index) {
    if (!dropdown_node || !dropdown_node->node_widget_ptr) return;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    if (!dd) return;
    if (index < 0) index = 0;
    if (index >= dd->option_count) index = dd->option_count - 1;
    if (index < 0) index = -1;
    if (dd->selected_index == index) return;
    dd->selected_index = index;
    dd->scroll_offset = 0;
    __dropdown_ensure_visible(dd, index);
    dropdown_update_accessibility(dropdown_node, dd);
    aroma_node_invalidate(dropdown_node);
}

int aroma_dropdown_get_selected(AromaNode* dropdown_node) {
    if (!dropdown_node || !dropdown_node->node_widget_ptr) return -1;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    return dd ? dd->selected_index : -1;
}

void aroma_dropdown_set_on_change(AromaNode* dropdown_node,
    void (*on_change)(int index, const char* option, void* user_data),
    void* user_data) {
    if (!dropdown_node) return;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    if (dd) {
        dd->on_selection_changed = on_change;
        dd->user_data = user_data;
    }
}


static int __dropdown_visible_rows(AromaDropdown* dd)
{
    if (!dd || dd->option_count <= 0)
        return 0;
    if (dd->max_visible_rows > 0 && dd->option_count > dd->max_visible_rows)
        return dd->max_visible_rows;
    return dd->option_count;
}

static void __dropdown_clamp_scroll(AromaDropdown* dd)
{
    if (!dd)
        return;
    int max_off = dd->option_count - __dropdown_visible_rows(dd);
    if (max_off < 0)
        max_off = 0;
    if (dd->scroll_offset > max_off)
        dd->scroll_offset = max_off;
    if (dd->scroll_offset < 0)
        dd->scroll_offset = 0;
}


static void __dropdown_ensure_visible(AromaDropdown* dd, int index)
{
    if (!dd || index < 0)
        return;
    int visible = __dropdown_visible_rows(dd);
    if (index < dd->scroll_offset)
        dd->scroll_offset = index;
    else if (index >= dd->scroll_offset + visible)
        dd->scroll_offset = index - visible + 1;
    __dropdown_clamp_scroll(dd);
}


static bool __dropdown_scroll_by(AromaDropdown* dd, int rows);

static int __dropdown_list_top(AromaDropdown* dd, int option_height, int visible)
{
    int top = dd->rect.y + dd->rect.height;
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    int win_h = 0, win_w = 0;
    if (platform && platform->get_window_size)
        platform->get_window_size(0, &win_w, &win_h);
    if (win_h > 0 && top + option_height * visible > win_h) {
        int above = dd->rect.y - option_height * visible;
        if (above >= 0)
            return above;
    }
    return top;
}

typedef struct {
    AromaDropdown *dd;
    AromaNode *node;
    float vel;
    AromaTimer *timer;
} DropdownFling;

static void __dropdown_fling_done(DropdownFling *fl)
{
    if (!fl) {
        return;
    }
    if (fl->timer) {
        aroma_timer_cancel(fl->timer);
        fl->timer = NULL;
    }
    if (fl->dd) {
        fl->dd->fling_timer = NULL;
    }
    free(fl);
}

static void __dropdown_fling_tick(void *ud)
{
    DropdownFling *fl = (DropdownFling *)ud;
    if (!fl || !fl->dd || !fl->node || !fl->dd->is_expanded) {
        __dropdown_fling_done(fl);
        return;
    }
    AromaDropdown *dd = fl->dd;
    fl->vel *= 0.94f;
    if (fl->vel > -40.0f && fl->vel < 40.0f) {
        __dropdown_fling_done(fl);
        return;
    }
    int option_height = dd->rect.height > 0 ? dd->rect.height : 1;
    int rows = (int)(fl->vel * 0.016f / (float)option_height);
    if (rows == 0) {
        rows = fl->vel > 0.0f ? 1 : -1;
    }
    if (!__dropdown_scroll_by(dd, -rows)) {
        __dropdown_fling_done(fl);
        return;
    }
    aroma_node_invalidate(fl->node);
}

static void __dropdown_fling_stop(AromaDropdown *dd)
{
    if (dd->fling_timer) {
        aroma_timer_cancel(dd->fling_timer);
        dd->fling_timer = NULL;
    }
}

static bool __dropdown_scroll_by(AromaDropdown* dd, int rows)
{
    if (!dd || rows == 0)
        return false;
    int before = dd->scroll_offset;
    dd->scroll_offset += rows;
    __dropdown_clamp_scroll(dd);
    return dd->scroll_offset != before;
}

void aroma_dropdown_set_max_visible_rows(AromaNode* dropdown_node, int rows) {
    if (!dropdown_node) return;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    if (!dd) return;
    dd->max_visible_rows = rows;
    __dropdown_clamp_scroll(dd);
    aroma_node_invalidate(dropdown_node);
}

static bool __dropdown_default_mouse_handler(AromaEvent* event, void* user_data) {
    if (!event || !event->target_node) return false;
    AromaDropdown* dd = (AromaDropdown*)event->target_node->node_widget_ptr;
    if (!dd) return false;

    int adjusted_x = event->data.mouse.x;
    int adjusted_y = event->data.mouse.y;
    AromaNode *cur = event->target_node->parent_node;
    while (cur)
    {
        if (cur->node_type == NODE_TYPE_CONTAINER && aroma_container_is_scrollable(cur))
        {
            int scroll_x = 0, scroll_y = 0;
            aroma_container_get_effective_scroll(cur, &scroll_x, &scroll_y);
            adjusted_x += scroll_x;
            adjusted_y += scroll_y;
        }
        cur = cur->parent_node;
    }


    int option_height = dd->rect.height;
    bool in_main = (adjusted_x >= dd->rect.x && adjusted_x <= dd->rect.x + dd->rect.width &&
                    adjusted_y >= dd->rect.y && adjusted_y <= dd->rect.y + dd->rect.height);
    bool in_list = false;
    int clicked_index = -1;
    if (dd->is_expanded && dd->option_count > 0) {
        int visible = __dropdown_visible_rows(dd);
        int list_top = __dropdown_list_top(dd, option_height, visible);
        int list_bottom = list_top + option_height * visible;
        in_list = (adjusted_x >= dd->rect.x && adjusted_x <= dd->rect.x + dd->rect.width &&
                   adjusted_y >= list_top && adjusted_y <= list_bottom);
        if (in_list) {
            clicked_index = dd->scroll_offset + (adjusted_y - list_top) / option_height;
            if (clicked_index < dd->scroll_offset ||
                clicked_index >= dd->scroll_offset + visible ||
                clicked_index < 0 || clicked_index >= dd->option_count)
                clicked_index = -1;
        }
    }

    if (event->event_type == EVENT_TYPE_MOUSE_MOVE) {
        int previous_hover_index = dd->hover_index;
        if (in_list && clicked_index >= 0) {
            dd->hover_index = clicked_index;
        } else {
            dd->hover_index = -1;
        }
        bool hover = in_main || in_list;
        bool state_changed = (hover != dd->is_hovered) || (previous_hover_index != dd->hover_index);
        if (hover != dd->is_hovered) dd->is_hovered = hover;
        if (state_changed) {
            aroma_node_invalidate(event->target_node);
            if (user_data) __dropdown_request_redraw(user_data);
        }
        return hover;
    }

    if (event->event_type == EVENT_TYPE_MOUSE_SCROLL) {
        if (dd->is_expanded && dd->option_count > __dropdown_visible_rows(dd) &&
            (in_main || in_list)) {

            int dir = (event->data.mouse.scroll_y > 0.0f) ? 1 : -1;
            if (__dropdown_scroll_by(dd, dir)) {
                aroma_node_invalidate(event->target_node);
                if (user_data) __dropdown_request_redraw(user_data);
            }
            return true;
        }
        return false;
    }

    if (event->event_type == EVENT_TYPE_MOUSE_CLICK) {
        bool consumed = false;
        uint64_t now_ms = aroma_time_now_ms();
        if (dd->last_touch_toggle_ms != 0 && now_ms - dd->last_touch_toggle_ms < 400) {
            return true;
        }
        if (in_main) {
            dd->is_expanded = !dd->is_expanded;
            dropdown_update_accessibility(event->target_node, dd);
            if (dd->is_expanded) {
                __dropdown_ensure_visible(dd, dd->selected_index);
            } else {
                dd->hover_index = -1;
                __dropdown_unregister_overlay(event->target_node);
            }
            consumed = true;
        } else if (in_list && clicked_index >= 0) {
            uint64_t lou = aroma_time_now_ms();
            if (dd->touch_id == -1 &&
                (dd->last_list_touch_ms == 0 || lou - dd->last_list_touch_ms >= 600)) {
                dd->selected_index = clicked_index;
                dd->is_expanded = false;
                dd->hover_index = -1;
                dropdown_update_accessibility(event->target_node, dd);
                consumed = true;
                if (dd->on_selection_changed) {
                    dd->on_selection_changed(clicked_index, dd->options[clicked_index], dd->user_data);
                }
                __dropdown_unregister_overlay(event->target_node);
            } else {
                consumed = true;
            }
        }
        if (consumed) {
            aroma_node_invalidate(event->target_node);
            if (user_data) __dropdown_request_redraw(user_data);
        }
        return consumed;
    }

    if (event->event_type == EVENT_TYPE_MOUSE_EXIT) {
        bool changed = dd->is_hovered || dd->hover_index != -1;
        dd->is_hovered = false;
        dd->hover_index = -1;
        if (changed) {
            aroma_node_invalidate(event->target_node);
            if (user_data) __dropdown_request_redraw(user_data);
        }
        return false;
    }

    if (event->event_type == EVENT_TYPE_MOUSE_ENTER) {
        if (!dd->is_hovered) {
            dd->is_hovered = false;
            aroma_node_invalidate(event->target_node);
        }
        __dropdown_request_redraw(user_data);
        return true;
    }

    return false;
}


static bool __dropdown_touch_handler(AromaEvent* event, void* user_data) {
    if (!event || !event->target_node) return false;
    AromaDropdown* dd = (AromaDropdown*)event->target_node->node_widget_ptr;
    if (!dd) return false;


    int tx = event->data.touch.x;
    int ty = event->data.touch.y;
    AromaNode *cur = event->target_node->parent_node;
    while (cur)
    {
        if (cur->node_type == NODE_TYPE_CONTAINER && aroma_container_is_scrollable(cur))
        {
            int scroll_x = 0, scroll_y = 0;
            aroma_container_get_effective_scroll(cur, &scroll_x, &scroll_y);
            tx += scroll_x;
            ty += scroll_y;
        }
        cur = cur->parent_node;
    }
    int option_height = (dd->rect.height > 0) ? dd->rect.height : 1;
    bool in_main = (tx >= dd->rect.x && tx <= dd->rect.x + dd->rect.width &&
                    ty >= dd->rect.y && ty <= dd->rect.y + dd->rect.height);
    int visible = __dropdown_visible_rows(dd);
    int list_top = __dropdown_list_top(dd, option_height, visible);
    int list_bottom = list_top + option_height * visible;
    bool in_list = dd->is_expanded && visible > 0 &&
        (tx >= dd->rect.x && tx <= dd->rect.x + dd->rect.width &&
         ty >= list_top && ty <= list_bottom);

    if (event->event_type == EVENT_TYPE_TOUCH_DOWN) {
        if (in_main) {
            dd->is_expanded = !dd->is_expanded;
            dropdown_update_accessibility(event->target_node, dd);
            if (dd->is_expanded) {
                __dropdown_ensure_visible(dd, dd->selected_index);
            } else {
                dd->hover_index = -1;
                __dropdown_unregister_overlay(event->target_node);
            }
            dd->touch_id = -1;
            dd->last_touch_toggle_ms = aroma_time_now_ms();
            aroma_node_invalidate(event->target_node);
            if (user_data) __dropdown_request_redraw(user_data);
            return true;
        }
        if (in_list) {
            __dropdown_fling_stop(dd);
            dd->touch_id = event->data.touch.id;
            dd->last_list_touch_ms = aroma_time_now_ms();
            dd->touch_start_y = ty;
            dd->touch_last_y = ty;
            dd->touch_accum_dy = 0;
            dd->touch_moved = false;
            dd->fling_vel = 0.0f;
            dd->last_move_ms = aroma_time_now_ms();
            return true;
        }
        return false;
    }

    if (event->event_type == EVENT_TYPE_TOUCH_MOVE) {
        if (!dd->is_expanded || event->data.touch.id != dd->touch_id)
            return false;
        {
            uint64_t now = aroma_time_now_ms();
            uint64_t dt = now - dd->last_move_ms;
            if (dt > 0 && dt < 200) {
                float v = (float)(ty - dd->touch_last_y) * 1000.0f / (float)dt;
                dd->fling_vel = dd->fling_vel * 0.7f + v * 0.3f;
            }
            dd->last_move_ms = now;
        }
        dd->touch_accum_dy += ty - dd->touch_last_y;
        dd->touch_last_y = ty;
        int rows = dd->touch_accum_dy / option_height;
        if (rows != 0) {

            if (__dropdown_scroll_by(dd, -rows)) {
                dd->touch_moved = true;
                aroma_node_invalidate(event->target_node);
                if (user_data) __dropdown_request_redraw(user_data);
            }
            dd->touch_accum_dy -= rows * option_height;
        } else if (dd->touch_accum_dy < -dropdown_dp(AROMA_DROPDOWN_TOUCH_SLOP_DP) || dd->touch_accum_dy > dropdown_dp(AROMA_DROPDOWN_TOUCH_SLOP_DP)) {
            dd->touch_moved = true;
        }
        return true;
    }

    if (event->event_type == EVENT_TYPE_TOUCH_UP) {
        if (event->data.touch.id != dd->touch_id && !in_main && !in_list) {
            if (dd->is_expanded) {
                dd->is_expanded = false;
                dd->hover_index = -1;
                dropdown_update_accessibility(event->target_node, dd);
                dd->touch_id = -1;
                __dropdown_unregister_overlay(event->target_node);
                aroma_node_invalidate(event->target_node);
                if (user_data) __dropdown_request_redraw(user_data);
                return true;
            }
            return false;
        }
        dd->touch_id = -1;
        if (dd->touch_moved && (dd->fling_vel > 400.0f || dd->fling_vel < -400.0f)) {
            DropdownFling *fl = (DropdownFling *)malloc(sizeof(DropdownFling));
            if (fl) {
                fl->dd = dd;
                fl->node = event->target_node;
                fl->vel = dd->fling_vel;
                fl->timer = NULL;
                __dropdown_fling_stop(dd);
                dd->fling_timer = aroma_timer_create(16, true, __dropdown_fling_tick, fl);
                if (!dd->fling_timer) {
                    free(fl);
                } else {
                    fl->timer = (AromaTimer *)dd->fling_timer;
                }
            }
        }
        dd->fling_vel = 0.0f;
        if (!dd->is_expanded || dd->touch_moved)
            return in_main || in_list;
        if (in_list) {
            int index = dd->scroll_offset + (ty - list_top) / option_height;
            if (index >= dd->scroll_offset && index < dd->scroll_offset + visible &&
                index >= 0 && index < dd->option_count) {
                dd->selected_index = index;
                dd->is_expanded = false;
                dd->hover_index = -1;
                dropdown_update_accessibility(event->target_node, dd);
                if (dd->on_selection_changed) {
                    dd->on_selection_changed(index, dd->options[index], dd->user_data);
                }
                __dropdown_unregister_overlay(event->target_node);
                aroma_node_invalidate(event->target_node);
                if (user_data) __dropdown_request_redraw(user_data);
                return true;
            }
        }
        return in_main || in_list;
    }

    return false;
}

void aroma_dropdown_setup_events(AromaNode* dropdown_node, void (*on_redraw_callback)(void*), void* user_data) {
    if (!dropdown_node) return;
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_MOUSE_MOVE, __dropdown_default_mouse_handler, (void*)on_redraw_callback, 50);
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_MOUSE_CLICK, __dropdown_default_mouse_handler, (void*)on_redraw_callback, 50);
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_MOUSE_SCROLL, __dropdown_default_mouse_handler, (void*)on_redraw_callback, 50);
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_MOUSE_EXIT, __dropdown_default_mouse_handler, (void*)on_redraw_callback, 50);
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_MOUSE_ENTER, __dropdown_default_mouse_handler, (void*)on_redraw_callback, 50);
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_TOUCH_DOWN, __dropdown_touch_handler, (void*)on_redraw_callback, 50);
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_TOUCH_MOVE, __dropdown_touch_handler, (void*)on_redraw_callback, 50);
    aroma_event_subscribe(dropdown_node->node_id, EVENT_TYPE_TOUCH_UP, __dropdown_touch_handler, (void*)on_redraw_callback, 50);
}

void aroma_dropdown_draw(AromaNode* dropdown_node, size_t window_id) {
    if (!dropdown_node || !dropdown_node->node_widget_ptr) return;
    if (aroma_node_is_hidden(dropdown_node)) return;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    AromaGraphicsInterface* gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx) return;

    if (dd->use_theme_colors) {
        AromaTheme theme = aroma_theme_get_global();
        dd->text_color = theme.colors.text_primary;
        dd->list_bg_color = theme.colors.surface;
        dd->hover_bg_color = aroma_color_blend(theme.colors.surface, theme.colors.primary_light, 0.18f);
        dd->selected_bg_color = aroma_color_blend(theme.colors.surface, theme.colors.primary_light, 0.35f);
    }

    uint32_t base_bg_color = dd->is_hovered ? dd->hover_bg_color : dd->list_bg_color;
    gfx->fill_rectangle(window_id, dd->rect.x, dd->rect.y, dd->rect.width, dd->rect.height, base_bg_color, true, dropdown_dp_f((float)AROMA_DROPDOWN_BG_RADIUS_DP));
    int dd_hair = dropdown_dp(AROMA_DROPDOWN_BORDER_WIDTH_DP);
    if (dd_hair < 1) dd_hair = 1;
    gfx->draw_hollow_rectangle(window_id, dd->rect.x, dd->rect.y, dd->rect.width, dd->rect.height, dd->border_color, dd_hair, true, dd->corner_radius);

    if (dd->font && dd->selected_index >= 0 && dd->selected_index < dd->option_count && dd->options[dd->selected_index]) {
        int text_x = dd->rect.x + dropdown_dp(AROMA_DROPDOWN_TEXT_PADDING_DP);
        int line_height = aroma_font_get_line_height(dd->font);
        int baseline = dd->rect.y + (dd->rect.height - line_height) / 2;
        gfx->render_text(window_id, dd->font, dd->options[dd->selected_index], text_x, baseline, dd->text_color, 1.0f);
    }

    if (dd->is_expanded && dd->option_count > 0) {
        int option_height = dd->rect.height;
        AromaRect screen_rect;
        if (!__dropdown_screen_rect(dropdown_node, dd, &screen_rect))
        {
            __dropdown_unregister_overlay(dropdown_node);
            return;
        }
        int list_x = screen_rect.x;
        int list_y = screen_rect.y + screen_rect.height;
        int visible_rows = __dropdown_visible_rows(dd);
        AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
        int win_h = 0;
        int win_w = 0;
        if (platform && platform->get_window_size)
            platform->get_window_size(window_id, &win_w, &win_h);
        if (win_h > 0 && list_y + option_height * visible_rows > win_h)
        {
            int above = screen_rect.y - option_height * visible_rows;
            if (above >= 0)
                list_y = above;
        }
        int list_height = option_height * visible_rows;
        __dropdown_register_overlay(dropdown_node, window_id, list_x, list_y, dd->rect.width, list_height);
    } else {
        __dropdown_unregister_overlay(dropdown_node);
    }
}

void aroma_dropdown_render_overlays(size_t window_id) {
    if (g_dropdown_overlay_count == 0) return;
    AromaGraphicsInterface* gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx) return;
    for (size_t i = 0; i < g_dropdown_overlay_count;) {
        DropdownOverlayEntry entry = g_dropdown_overlays[i];
        AromaNode* node = entry.node;
        if (!node) {
            g_dropdown_overlays[i] = g_dropdown_overlays[g_dropdown_overlay_count - 1];
            g_dropdown_overlay_count--;
            continue;
        }
        if (entry.window_id != window_id) {
            ++i;
            continue;
        }
        AromaDropdown* dd = (AromaDropdown*)node->node_widget_ptr;
        bool hidden = false;
        AromaNode *anc = node;
        int depth = 0;
        while (anc && depth < 64) {
            if (anc->is_hidden) {
                hidden = true;
                break;
            }
            anc = anc->parent_node;
            depth++;
        }
        if (hidden) {
            ++i;
            continue;
        }
        if (!dd || !dd->is_expanded || dd->option_count <= 0) {
            g_dropdown_overlays[i] = g_dropdown_overlays[g_dropdown_overlay_count - 1];
            g_dropdown_overlay_count--;
            continue;
        }
        AromaRect screen_rect;
        if (!__dropdown_screen_rect(node, dd, &screen_rect))
        {
            dd->is_expanded = false;
            dropdown_update_accessibility(node, dd);
            __dropdown_unregister_overlay(node);
            aroma_node_invalidate(node);
            continue;
        }
        int option_height = dd->rect.height;
        int visible = __dropdown_visible_rows(dd);
        int list_x = screen_rect.x;
        int list_y = screen_rect.y + screen_rect.height;
        int win_w = 0;
        int win_h = 0;
        AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
        if (platform && platform->get_window_size)
            platform->get_window_size(window_id, &win_w, &win_h);
        if (win_h > 0 && list_y + option_height * visible > win_h)
        {
            int above = screen_rect.y - option_height * visible;
            if (above >= 0)
                list_y = above;
        }
        int list_width = entry.width;
        int list_height = entry.height;
        __dropdown_register_overlay(node, window_id, list_x, list_y,
                                    list_width, list_height);
        int first = dd->scroll_offset;
        if (first < 0) first = 0;
        if (first + visible > dd->option_count)
            first = dd->option_count - visible;
        if (first < 0) first = 0;
        gfx->fill_rectangle(window_id, list_x, list_y, list_width, list_height, dd->list_bg_color, true, 0.0f);
        int dd_list_hair = dropdown_dp(AROMA_DROPDOWN_BORDER_WIDTH_DP);
        if (dd_list_hair < 1) dd_list_hair = 1;
        gfx->draw_hollow_rectangle(window_id, list_x, list_y, list_width, list_height, 0x222222, (float)dd_list_hair, true, 0.0f);
        for (int row = 0; row < visible; ++row) {
            int opt = first + row;
            if (opt < 0 || opt >= dd->option_count) continue;
            int y = list_y + row * option_height;
            uint32_t row_color = dd->list_bg_color;
            if (opt == dd->selected_index) row_color = dd->selected_bg_color;
            else if (opt == dd->hover_index) row_color = dd->hover_bg_color;
            if (row_color != dd->list_bg_color) {
                gfx->fill_rectangle(window_id, list_x, y, list_width, option_height, row_color, true, 0.0f);
            }
            gfx->draw_hollow_rectangle(window_id, list_x, y, list_width, option_height, 0xDDDDDD, (float)dd_list_hair, true, 0.0f);
            if (dd->font && dd->options[opt]) {
                int text_x = list_x + dropdown_dp(AROMA_DROPDOWN_TEXT_PADDING_DP);
                int line_height = aroma_font_get_line_height(dd->font);
                int baseline = y + (option_height - line_height) / 2;
                gfx->render_text(window_id, dd->font, dd->options[opt], text_x, baseline, dd->text_color, 1.0f);
            }
        }
        if (dd->option_count > visible && visible > 0) {
            int sb_w = dropdown_dp(AROMA_DROPDOWN_SCROLLBAR_WIDTH_DP);
            if (sb_w < 1) sb_w = 1;
            int track_x = list_x + list_width - sb_w;
            gfx->fill_rectangle(window_id, track_x, list_y, sb_w, list_height, 0xEEEEEE, true, dropdown_dp_f((float)AROMA_DROPDOWN_SCROLL_RADIUS_DP));
            int thumb_h = (list_height * visible) / dd->option_count;
            int thumb_min = dropdown_dp(AROMA_DROPDOWN_THUMB_MIN_HEIGHT_DP);
            if (thumb_h < thumb_min) thumb_h = thumb_min;
            if (thumb_h > list_height) thumb_h = list_height;
            int range = dd->option_count - visible;
            int thumb_y = list_y;
            if (range > 0)
                thumb_y += ((list_height - thumb_h) * first) / range;
            gfx->fill_rectangle(window_id, track_x, thumb_y, sb_w, thumb_h, 0xBBBBBB, true, dropdown_dp_f((float)AROMA_DROPDOWN_SCROLL_RADIUS_DP));
        }
        ++i;
    }
}

bool aroma_dropdown_overlay_hit_test(int x, int y, AromaNode** out_node) {
    for (size_t i = 0; i < g_dropdown_overlay_count; ++i) {
        DropdownOverlayEntry* entry = &g_dropdown_overlays[i];
        AromaDropdown *dd = entry->node
                                ? (AromaDropdown *)entry->node->node_widget_ptr
                                : NULL;
        AromaRect screen_rect;
        if (!dd || !dd->is_expanded ||
            !__dropdown_screen_rect(entry->node, dd, &screen_rect))
            continue;
        int rows = __dropdown_visible_rows(dd);
        int list_y = screen_rect.y + screen_rect.height;
        AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
        int win_w = 0;
        int win_h = 0;
        if (platform && platform->get_window_size)
            platform->get_window_size(entry->window_id, &win_w, &win_h);
        if (win_h > 0 && list_y + dd->rect.height * rows > win_h)
        {
            int above = screen_rect.y - dd->rect.height * rows;
            if (above >= 0)
                list_y = above;
        }
        entry->x = screen_rect.x;
        entry->y = list_y;
        entry->width = dd->rect.width;
        entry->height = dd->rect.height * rows;
        if (x >= entry->x && x < entry->x + entry->width &&
            y >= entry->y && y < entry->y + entry->height) {
            if (out_node)
                *out_node = entry->node;
            return true;
        }

    }
    return false;
}

void aroma_dropdown_handle_outside_touch(int x, int y)
{
    for (size_t i = 0; i < g_dropdown_overlay_count;)
    {
        AromaNode *node = g_dropdown_overlays[i].node;
        AromaDropdown *dd = node ? (AromaDropdown *)node->node_widget_ptr : NULL;
        AromaRect screen_rect;
        bool in_main = node && dd && dd->is_expanded &&
                       __dropdown_screen_rect(node, dd, &screen_rect) &&
                       x >= screen_rect.x && x < screen_rect.x + screen_rect.width &&
                       y >= screen_rect.y && y < screen_rect.y + screen_rect.height;
        bool inside = in_main;
        if (node && dd && dd->is_expanded && !in_main &&
            __dropdown_screen_rect(node, dd, &screen_rect))
        {
            int rows = __dropdown_visible_rows(dd);
            int list_y = screen_rect.y + screen_rect.height;
            AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
            int win_w = 0;
            int win_h = 0;
            if (platform && platform->get_window_size)
                platform->get_window_size(g_dropdown_overlays[i].window_id,
                                          &win_w, &win_h);
            if (win_h > 0 && list_y + dd->rect.height * rows > win_h)
            {
                int above = screen_rect.y - dd->rect.height * rows;
                if (above >= 0)
                    list_y = above;
            }
            inside = x >= screen_rect.x && x < screen_rect.x + screen_rect.width &&
                     y >= list_y && y < list_y + dd->rect.height * rows;
        }
        if (!inside)
        {
            if (dd)
            {
                dd->is_expanded = false;
                dd->hover_index = -1;
                dd->touch_id = -1;
                __dropdown_fling_stop(dd);
                dropdown_update_accessibility(node, dd);
                aroma_node_invalidate(node);
            }
            __dropdown_unregister_overlay(node);
            continue;
        }
        ++i;
    }
}

void aroma_dropdown_set_font(AromaNode* dropdown_node, AromaFont* font) {
    if (!dropdown_node) return;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    if (!dd) return;
    dd->font = font;
    aroma_node_invalidate(dropdown_node);
}

void aroma_dropdown_set_text_color(AromaNode* dropdown_node, uint32_t text_color) {
    if (!dropdown_node) return;
    AromaDropdown* dd = (AromaDropdown*)dropdown_node->node_widget_ptr;
    if (!dd) return;
    dd->text_color = text_color;
    aroma_node_invalidate(dropdown_node);
}

void aroma_dropdown_destroy(AromaNode* dropdown_node) {
    if (!dropdown_node) return;
    __dropdown_release_node(dropdown_node);
    __destroy_node(dropdown_node);
}
