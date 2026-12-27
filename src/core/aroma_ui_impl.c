#include "aroma_ui.h"
#include "aroma_animation.h"
#include "core/aroma_common.h"
#include "core/aroma_node.h"
#include "core/aroma_event.h"
#include "core/aroma_style.h"
#include "core/aroma_logger.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_drawlist.h"
#include "core/aroma_timer.h"
#include "core/aroma_time.h"
#include "widgets/aroma_window.h"
#include "widgets/aroma_titlebar.h"
#include "widgets/aroma_container.h"
#include "widgets/aroma_3d_viewer.h"
#include "backends/aroma_abi.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include "backends/platforms/aroma_platform_interface.h"
#include "aroma_ubuntu_font.h"
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <inttypes.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#ifdef __ANDROID__
#include <android_native_app_glue.h>

void aroma_android_set_app(struct android_app *state)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->set_android_app)
    {
        platform->set_android_app(state);
    }
}
#endif

#ifdef ESP32
#include <Arduino.h>
#define SLEEP_MS(ms) delay(ms)
#else
#define SLEEP_MS(ms) usleep((ms) * 1000)
#endif

#define INVALID_INDEX -1
#define DEFAULT_WINDOW_WIDTH 800
#define DEFAULT_WINDOW_HEIGHT 600

bool g_frame_cleared = false;
bool g_ui_initialized = false;
struct AromaNode *g_main_window = NULL;
AromaWindowHandle g_windows[AROMA_MAX_WINDOWS] = {0};
int g_window_count = 0;
AromaNode *g_focused_node = NULL;
static bool g_immediate_mode = false;
static bool g_running = true;
static AromaDrawList *g_window_drawlists[AROMA_MAX_WINDOWS] = {0};
static AromaTheme g_default_theme;
static bool g_frame_active = false;
static size_t g_frame_window_id = SIZE_MAX;
static AromaBackCallback g_back_callback = NULL;
static void *g_back_callback_data = NULL;
static AromaWindowCloseCallback g_window_close_callback = NULL;
static void *g_window_close_callback_data = NULL;
static bool g_custom_titlebar_default = true;
static bool g_focus_transition_active = false;
static bool g_focus_transition_pending = false;
static AromaNode *g_pending_focus_node = NULL;

static inline bool node_hidden_including_ancestors(const AromaNode *node);

static void window_update_callback(size_t window_id, void *data);
static void render_dirty_window_internal(size_t window_id, uint32_t clear_color);
static int find_window_index_by_id(size_t window_id);
static void destroy_window_at(int index, bool destroy_native);
static bool node_belongs_to_root(const AromaNode *node, const AromaNode *root);
static void collect_draw_tasks(struct AromaNode *node, AromaDrawTask *tasks,
                               size_t *task_count, size_t max_tasks,
                               const AromaRect *clip);

extern AromaNodeDrawFn aroma_3d_viewer_get_draw_cb(void);
extern void aroma_animation_commit_pending_no_frame(void);

static int draw_task_compare(const void *a, const void *b);

static inline bool is_valid_node_ptr(const AromaNode *node)
{
    if (!node)
        return false;
    if (((uintptr_t)node % _Alignof(AromaNode)) != 0)
        return false;
    return true;
}

/* True when node is root or one of its descendants.  Dirty lists are global,
 * so rendering for an individual window must ignore nodes owned by others. */
static bool node_belongs_to_root(const AromaNode *node, const AromaNode *root)
{
    const AromaNode *current = node;
    int guard = 0;

    if (!is_valid_node_ptr(node) || !is_valid_node_ptr(root))
        return false;

    while (current && guard++ < 4096)
    {
        if (current == root)
            return true;
        if (!is_valid_node_ptr(current->parent_node))
            break;
        current = current->parent_node;
    }
    return false;
}

static void dispatch_node_focus_event(AromaNode *node, AromaEventType type)
{
    if (!node || !aroma_event_get_root())
        return;
    AromaEvent *event = aroma_event_create(type, node->node_id);
    if (!event)
    {
        LOG_WARNING("Failed to create focus event for node %" PRIu64 ".",
                    node->node_id);
        return;
    }
    aroma_event_dispatch(event);
    aroma_event_destroy(event);
}

static void scroll_node_into_view(AromaNode *node, int visible_bottom_limit)
{
    AromaRect *node_bounds = aroma_node_get_rect(node);
    if (!node_bounds || node_bounds->width <= 0 || node_bounds->height <= 0)
        return;

    for (AromaNode *ancestor = node->parent_node; ancestor;
         ancestor = ancestor->parent_node)
    {
        if (!aroma_container_is_scrollable(ancestor))
            continue;
        AromaRect *viewport = aroma_node_get_rect(ancestor);
        if (!viewport || viewport->width <= 0 || viewport->height <= 0)
            continue;

        AromaRect content_bounds = *node_bounds;
        for (AromaNode *inner = node->parent_node;
             inner && inner != ancestor; inner = inner->parent_node)
        {
            if (!aroma_container_is_scrollable(inner))
                continue;
            int inner_x = 0;
            int inner_y = 0;
            aroma_container_get_effective_scroll(inner, &inner_x, &inner_y);
            content_bounds.x -= inner_x;
            content_bounds.y -= inner_y;
        }

        int viewport_top = viewport->y;
        int viewport_bottom = viewport->y + viewport->height;
        if (viewport_top < 0)
            viewport_top = 0;
        if (visible_bottom_limit > 0 && viewport_bottom > visible_bottom_limit)
            viewport_bottom = visible_bottom_limit;
        int viewport_height = viewport_bottom - viewport_top;
        if (viewport_height <= 0)
            continue;

        int scroll_x = 0;
        int scroll_y = 0;
        aroma_container_get_scroll(ancestor, &scroll_x, &scroll_y);
        int visible_left = viewport->x + scroll_x;
        int visible_top = viewport_top + scroll_y;
        if (content_bounds.x < visible_left)
            scroll_x = content_bounds.x - viewport->x;
        else if (content_bounds.x + content_bounds.width >
                 visible_left + viewport->width)
            scroll_x = content_bounds.x + content_bounds.width -
                       viewport->x - viewport->width;
        if (content_bounds.y < visible_top)
            scroll_y = content_bounds.y - viewport_top;
        else if (content_bounds.y + content_bounds.height >
                 visible_top + viewport_height)
            scroll_y = content_bounds.y + content_bounds.height -
                       viewport_bottom;

        aroma_container_set_scroll(ancestor, scroll_x, scroll_y);
    }
}

static void node_content_extent(const AromaNode *node, int *max_right,
                                int *max_bottom)
{
    if (!is_valid_node_ptr(node) || node->is_hidden)
        return;
    AromaRect *rect = node->node_widget_ptr
                          ? (AromaRect *)node->node_widget_ptr
                          : NULL;
    if (rect && rect->width > 0 && rect->height > 0)
    {
        int right = rect->x + rect->width;
        int bottom = rect->y + rect->height;
        if (right > *max_right)
            *max_right = right;
        if (bottom > *max_bottom)
            *max_bottom = bottom;
    }
    for (uint64_t i = 0; i < node->child_count; ++i)
        node_content_extent(node->child_nodes[i], max_right, max_bottom);
}

static bool root_window_size(AromaNode *root, int *width, int *height)
{
    if (!root || !width || !height)
        return false;
    *width = 0;
    *height = 0;

    AromaPlatformInterface *platform =
        aroma_backend_abi.get_platform_interface();
    size_t window_id = 0;
    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].is_active && g_windows[i].root_node == root)
        {
            window_id = g_windows[i].window_id;
            if (g_windows[i].window_width > 0 &&
                g_windows[i].window_height > 0)
            {
                *width = g_windows[i].window_width;
                *height = g_windows[i].window_height;
            }
            break;
        }
    }

    if (platform && platform->get_window_size)
    {
        int platform_w = 0;
        int platform_h = 0;
        platform->get_window_size(window_id, &platform_w, &platform_h);
        if (platform_w > 0 && platform_h > 0)
        {
            *width = platform_w;
            *height = platform_h;
            return true;
        }
    }

    AromaRect *root_rect = aroma_node_get_rect(root);
    if (root_rect && root_rect->width > 0 && root_rect->height > 0)
    {
        *width = root_rect->width;
        *height = root_rect->height;
        return true;
    }

    if (*width <= 0 || *height <= 0)
    {
        int max_right = 0;
        int max_bottom = 0;
        for (uint64_t i = 0; i < root->child_count; ++i)
            node_content_extent(root->child_nodes[i], &max_right, &max_bottom);
        if (max_right > 0)
            *width = max_right;
        if (max_bottom > 0)
            *height = max_bottom;
    }

    return *width > 0 && *height > 0;
}

static int platform_keyboard_height_px(int window_height)
{
    AromaPlatformInterface *platform =
        aroma_backend_abi.get_platform_interface();
    if (!platform)
        return 0;

    int height = 0;
    if (platform->android_keyboard_height)
        height = platform->android_keyboard_height();
    if (height <= 0 && window_height > 0 &&
        platform->android_keyboard_visible &&
        platform->android_keyboard_visible())
    {
        /* Older Android projects may not implement kbHeight() yet.  Keep
         * keyboard avoidance functional with a conservative height estimate. */
        height = (window_height * 2) / 5;
    }
    return height > 0 ? height : 0;
}

static void apply_root_keyboard_pan(AromaNode *root, int pan, int width,
                                    int height)
{
    if (!root)
        return;
    if (pan < 0)
        pan = 0;
    int new_offset = -pan;
    if (root->content_offset_y == new_offset)
        return;
    root->content_offset_y = new_offset;
    aroma_node_invalidate(root);
    if (width > 0 && height > 0)
        aroma_node_update_layout(root, 0, 0, width, height);
}

static void update_root_keyboard_avoidance(AromaNode *focused, AromaNode *root)
{
    if (!root)
        return;
    int width = 0;
    int height = 0;
    if (!root_window_size(root, &width, &height))
        return;

    int keyboard_height = platform_keyboard_height_px(height);
    if (keyboard_height >= height)
        keyboard_height = height > 1 ? height - 1 : 0;
    int visible_bottom = height - keyboard_height;

    if (keyboard_height > 0 && focused)
        scroll_node_into_view(focused, visible_bottom);

    int desired_pan = 0;
    AromaRect bounds;
    if (keyboard_height > 0 && focused &&
        aroma_node_get_render_bounds(focused, &bounds))
    {
        int current_pan = root->content_offset_y < 0
                              ? -root->content_offset_y
                              : 0;
        int unpaned_top = bounds.y + current_pan;
        int unpaned_bottom = unpaned_top + bounds.height;
        if (unpaned_bottom > visible_bottom)
            desired_pan = unpaned_bottom - visible_bottom;
        int top_limit = root->content_inset_top > 0
                            ? root->content_inset_top
                            : 0;
        int max_pan = unpaned_top - top_limit;
        if (max_pan < 0)
            max_pan = 0;
        if (desired_pan > max_pan)
            desired_pan = max_pan;
    }
    apply_root_keyboard_pan(root, desired_pan, width, height);
}

static bool window_root_is_registered(const AromaNode *root)
{
    if (!root)
        return false;
    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].is_active && g_windows[i].root_node == root)
            return true;
    }
    return false;
}

static void update_keyboard_avoidance(void)
{
    AromaNode *focused = g_focused_node;
    bool focused_handled = false;

    for (int i = 0; i < g_window_count; ++i)
    {
        if (!g_windows[i].is_active || !g_windows[i].root_node)
            continue;
        AromaNode *root = g_windows[i].root_node;
        if (focused && node_belongs_to_root(focused, root))
        {
            update_root_keyboard_avoidance(focused, root);
            focused_handled = true;
        }
        else if (root->content_offset_y != 0)
        {
            int width = 0;
            int height = 0;
            if (root_window_size(root, &width, &height))
                apply_root_keyboard_pan(root, 0, width, height);
        }
    }

    if (focused && !focused_handled)
    {
        AromaNode *root = aroma_node_get_window(focused);
        if (root && root->node_type == NODE_TYPE_ROOT)
            update_root_keyboard_avoidance(focused, root);
    }
}

void aroma_ui_set_focused_node(AromaNode *node)
{
    if (node &&
        ((node->accessibility_state & AROMA_ACCESSIBILITY_STATE_DISABLED) ||
         node_hidden_including_ancestors(node)))
        return;
    if (g_focus_transition_active)
    {
        g_pending_focus_node = node;
        g_focus_transition_pending = true;
        return;
    }

    g_focus_transition_active = true;
    AromaNode *target = node;
    unsigned int transitions = 0;
    do
    {
        g_focus_transition_pending = false;
        AromaNode *previous = g_focused_node;
        if (target)
            scroll_node_into_view(target, 0);
        if (previous != target)
        {
            AromaNode *previous_root =
                previous ? aroma_node_get_window(previous) : NULL;
            AromaNode *target_root =
                target ? aroma_node_get_window(target) : NULL;
            if (previous_root && previous_root != target_root &&
                previous_root->node_type == NODE_TYPE_ROOT &&
                !window_root_is_registered(previous_root) &&
                previous_root->content_offset_y != 0)
            {
                int width = 0;
                int height = 0;
                if (root_window_size(previous_root, &width, &height))
                    apply_root_keyboard_pan(previous_root, 0, width, height);
            }
            g_focused_node = target;
            if (previous)
            {
                aroma_node_invalidate(previous);
                aroma_node_notify_focus_changed(previous, false);
                dispatch_node_focus_event(previous, EVENT_TYPE_FOCUS_LOST);
            }
            if (target && !g_focus_transition_pending &&
                g_focused_node == target)
            {
                aroma_node_invalidate(target);
                aroma_node_notify_focus_changed(target, true);
                if (!g_focus_transition_pending && g_focused_node == target)
                    dispatch_node_focus_event(target, EVENT_TYPE_FOCUS_GAINED);
            }
        }

        if (!g_focus_transition_pending)
            break;
        target = g_pending_focus_node;
        transitions++;
    } while (transitions < 32);

    if (g_focus_transition_pending)
    {
        LOG_WARNING("Focus callbacks exceeded the transition limit.");
        g_focus_transition_pending = false;
        g_pending_focus_node = NULL;
    }
    g_focus_transition_active = false;
    update_keyboard_avoidance();
}

void aroma_ui_clear_focused_node(AromaNode *node)
{
    if (g_focused_node == node)
        aroma_ui_set_focused_node(NULL);
}

bool aroma_node_get_render_bounds(const AromaNode *node, AromaRect *bounds)
{
    if (!node || !node->node_widget_ptr || !bounds ||
        node->node_type == NODE_TYPE_ROOT)
        return false;

    *bounds = *(AromaRect *)node->node_widget_ptr;
    unsigned int depth = 0;
    for (AromaNode *ancestor = node->parent_node;
         ancestor && depth++ < 4096; ancestor = ancestor->parent_node)
    {
        if (!aroma_container_is_scrollable(ancestor))
            continue;
        int scroll_x = 0;
        int scroll_y = 0;
        aroma_container_get_effective_scroll(ancestor, &scroll_x, &scroll_y);
        bounds->x -= scroll_x;
        bounds->y -= scroll_y;
    }
    return true;
}


static inline bool node_hidden_including_ancestors(const AromaNode *node)
{
    const AromaNode *cur = node;
    while (cur)
    {
        if (cur->is_hidden)
            return true;
        if (!is_valid_node_ptr(cur->parent_node))
            break;
        cur = cur->parent_node;
    }
    return false;
}

static inline bool node_is_drawable_candidate(const AromaNode *node)
{
    if (!is_valid_node_ptr(node))
        return false;
    if (node_hidden_including_ancestors(node))
        return false;

#ifdef __EMSCRIPTEN__
    if (node->node_id == 0 || node->node_id > 1000000ULL)
        return false;
#endif

    return true;
}

static inline bool append_draw_task(AromaNode *node, AromaDrawTask *tasks,
                                    size_t *task_count, size_t max_tasks)
{
    if (*task_count >= max_tasks)
        return false;

    AromaNodeDrawFn draw_cb = aroma_node_get_draw_cb(node);
    if (!draw_cb)
        return false;

    tasks[(*task_count)++] = (AromaDrawTask){
        .node = node,
        .draw_cb = draw_cb,
        .z_index = node->z_index};
    return true;
}

void aroma_ui_open_url_impl(const char *url)
{
    if (!url)
        return;

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->open_url)
    {
        platform->open_url(url);
    }
    else
    {
        LOG_WARNING("Open URL not supported on this platform");
    }
}

void aroma_ui_android_intent_impl(int action, const char *uri, const char *type,
                                  const AromaIntentExtra *extras, int extra_count)
{
#ifdef __ANDROID__
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->android_send_intent)
    {
        platform->android_send_intent(action, uri, type, (const void *)extras, extra_count);
    }
    else
    {
        LOG_ERROR("Android Intent not supported");
    }
#else
    (void)action;
    (void)uri;
    (void)type;
    (void)extras;
    (void)extra_count;
    LOG_WARNING("Android Intent called on non-Android platform");
#endif
}
 bool aroma_ui_init_impl(void)
 {
     if (g_ui_initialized)
     {
         LOG_WARNING("Aroma UI already initialized");
         return true;
     }

     printf("[INIT] Starting Aroma UI init\n");
     __node_system_init();
     printf("[INIT] Node system initialized\n");
     aroma_event_system_init();
     printf("[INIT] Event system initialized\n");

     srand((unsigned int)time(NULL));

     AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
     printf("[INIT] Platform interface: %p\n", (void*)platform);
     if (platform && platform->initialize && !platform->initialize())
     {
         LOG_CRITICAL("Failed to initialize platform backend");
         return false;
     }
     printf("[INIT] Platform initialized\n");

    if (platform)
    {
        LOG_INFO("Platform backend initialized successfully");
    }

    g_default_theme = aroma_theme_create_default();
    aroma_theme_set_global(&g_default_theme);
    aroma_dirty_list_clear();

    const char *immediate_env = getenv("AROMA_UI_IMMEDIATE");
    g_immediate_mode = (immediate_env && immediate_env[0] == '1');

    for (int i = 0; i < AROMA_MAX_WINDOWS; i++)
    {
        g_window_drawlists[i] = NULL;
    }

    g_running = true;
    g_ui_initialized = true;
    g_frame_active = false;
    aroma_animation_manager_init();
    aroma_animation_set_multithreaded(true);
    LOG_INFO("Aroma UI initialized successfully (mode: %s)",
             g_immediate_mode ? "immediate" : "batched");
    return true;
}

void aroma_ui_set_immediate_mode(bool enabled)
{
    g_immediate_mode = enabled;
}

bool aroma_ui_is_immediate_mode(void)
{
    return g_immediate_mode;
}

void aroma_ui_request_redraw(void *user_data)
{
    (void)user_data;
    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].is_active && g_windows[i].root_node)
            aroma_node_invalidate(g_windows[i].root_node);
    }
}

void aroma_ui_request_frame(void)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->request_window_update)
    {
        for (int i = 0; i < g_window_count; ++i)
        {
            if (g_windows[i].is_active)
                platform->request_window_update(g_windows[i].window_id);
        }
    }
}

bool aroma_ui_consume_redraw(void)
{
    update_keyboard_avoidance();
    aroma_animation_commit_pending_no_frame();
    if (g_immediate_mode)
        return true;
    return aroma_dirty_list_has_entries();
}

void aroma_ui_shutdown_impl(void)
{
    if (!g_ui_initialized)
        return;

    aroma_animation_manager_shutdown();

    /* Release GPU resources while the platform context is still current;
     * some platforms (Android) destroy the EGL context in shutdown(). */
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (gfx && gfx->shutdown)
        gfx->shutdown();

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->shutdown)
    {
        platform->shutdown();
        LOG_INFO("Platform backend shutdown");
    }

    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_window_drawlists[i])
        {
            aroma_drawlist_destroy(g_window_drawlists[i]);
            g_window_drawlists[i] = NULL;
        }
    }

    memset(g_windows, 0, sizeof(g_windows));

    aroma_event_system_shutdown();
    __node_system_destroy();
    aroma_titlebar_shutdown();

    g_focused_node = NULL;
    g_main_window = NULL;
    g_window_count = 0;
    g_running = false;
    g_ui_initialized = false;
    g_frame_active = false;
    g_frame_window_id = SIZE_MAX;
    g_window_close_callback = NULL;
    g_window_close_callback_data = NULL;

    LOG_INFO("Aroma UI shutdown complete");
}

bool aroma_ui_is_running_impl(void)
{
    return g_running;
}

void aroma_ui_request_exit_impl(void)
{
    g_running = false;
}

void aroma_ui_render_impl(struct AromaWindow *window_data)
{
    if (!window_data)
        return;

    aroma_animation_commit_pending_no_frame();
    if (!g_immediate_mode && !aroma_dirty_list_has_entries())
        return;

    /* Prefer the platform's frame scheduler.  GLFW/GLPS/Emscripten invoke
     * the update callback synchronously here; Android posts it to the
     * choreographer so the present lands on vsync.  Drawing directly from
     * the caller's loop on Android bypasses that pacing and makes the
     * frame rate depend on how long the previous draw took. */
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->request_window_update)
    {
        aroma_ui_request_frame();
        return;
    }

    aroma_ui_render_all_windows_impl();
}
void aroma_ui_render_all_windows_impl(void)
{
    update_keyboard_avoidance();
    aroma_animation_commit_pending_no_frame();
    if (!aroma_dirty_list_has_entries() && !g_immediate_mode)
        return;

    bool rendered = false;
    for (size_t i = 0; i < g_window_count; i++)
    {
        if (!g_windows[i].is_active || !g_windows[i].window)
            continue;
        window_update_callback(g_windows[i].window_id, NULL);
        rendered = true;
    }

    /* The dirty list is shared by every window.  Only clear it after all
     * windows have had a chance to consume their nodes. */
    if (rendered)
        aroma_dirty_list_clear();
}

void aroma_ui_process_events_impl(void)
{
    aroma_animation_commit_pending();
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();

    if (platform && platform->run_event_loop)
    {
        if (!platform->run_event_loop())
        {
            g_running = false;
        }
    }

    aroma_event_process_queue();
    aroma_timer_tick(aroma_time_now_ms());
    aroma_animation_commit_pending();
    update_keyboard_avoidance();
}

AromaNode *aroma_ui_window_root_for_id(size_t window_id)
{
    int index = find_window_index_by_id(window_id);
    if (index < 0)
        return NULL;
    return g_windows[index].root_node;
}

void aroma_ui_activate_window(size_t window_id)
{
    AromaNode *root = aroma_ui_window_root_for_id(window_id);
    if (!root)
        return;

    aroma_event_set_root(root);

    /* Keyboard focus is process-global in the current event API.  Drop focus
     * that belongs to another window so keys cannot leak across windows. */
    if (g_focused_node && !node_belongs_to_root(g_focused_node, root))
        aroma_ui_set_focused_node(NULL);
}

void aroma_ui_set_window_close_callback(AromaWindowCloseCallback callback,
                                        void *user_data)
{
    g_window_close_callback = callback;
    g_window_close_callback_data = user_data;
}

static bool platform_supports_custom_titlebar(void)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    return platform && platform->set_window_decorated &&
           platform->begin_window_drag && platform->set_window_minimized &&
           platform->toggle_window_maximized;
}

void aroma_ui_set_custom_titlebar_default(bool enabled)
{
    g_custom_titlebar_default = enabled;
}

bool aroma_ui_get_custom_titlebar_default(void)
{
    return g_custom_titlebar_default;
}

AromaWindow *aroma_ui_create_window_impl(const char *title, int width, int height)
{
    return aroma_ui_create_window_with_titlebar_impl(
        title, width, height, g_custom_titlebar_default);
}

AromaWindow *aroma_ui_create_window_with_titlebar_impl(const char *title,
                                                       int width, int height,
                                                       bool custom_titlebar)
{
    if (g_window_count >= AROMA_MAX_WINDOWS)
    {
        LOG_ERROR("Maximum number of windows (%d) reached", AROMA_MAX_WINDOWS);
        return NULL;
    }

    bool use_custom_titlebar =
        custom_titlebar && platform_supports_custom_titlebar();
    int outer_height =
        height + (use_custom_titlebar ? AROMA_TITLEBAR_HEIGHT : 0);

    struct AromaNode *window =
        aroma_window_create_ex(title, 0, 0, width, outer_height,
                               use_custom_titlebar);
    if (!window)
    {
        LOG_ERROR("Failed to create window");
        return NULL;
    }

    int idx = g_window_count;
    struct AromaWindow *window_data = (struct AromaWindow *)window->node_widget_ptr;

    /* The public AromaWindow handle is the root node; the widget payload is
     * reached through root_node->node_widget_ptr.  Keep that convention so
     * every window-control API continues to match handles. */
    g_windows[idx].window = (AromaWindow *)window;
    g_windows[idx].root_node = window;
    g_windows[idx].window_id = window_data ? window_data->window_id : 0;
    g_windows[idx].is_active = true;
    g_windows[idx].window_x = 0;
    g_windows[idx].window_y = 0;
    g_windows[idx].window_width = width;
    g_windows[idx].window_height = outer_height;

    g_window_drawlists[idx] = aroma_drawlist_create();
    if (!g_window_drawlists[idx])
    {
        LOG_ERROR("Failed to create drawlist for window");
        __destroy_node(window);
        return NULL;
    }

    g_window_count++;

    if (!g_main_window)
    {
        g_main_window = window;
    }

    /* Creating a window means the application has something to run.  This
     * matters when an app replaces its main window: destroying the old one
     * stops the loop, but a newly created window should resume it (for
     * example the IDE switching from its home screen to the workspace). */
    g_running = true;

    aroma_event_set_root(window);

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->set_window_update_callback)
    {
        platform->set_window_update_callback(window_update_callback, NULL);
    }

    if (use_custom_titlebar && window_data)
    {
        window_data->content_inset_top = AROMA_TITLEBAR_HEIGHT;
        window->content_inset_top = AROMA_TITLEBAR_HEIGHT;
        AromaNode *titlebar =
            aroma_titlebar_create(window, window_data, width);
        if (!titlebar)
        {
            LOG_ERROR("Failed to create custom titlebar; using native chrome");
            window_data->custom_titlebar = false;
            window_data->content_inset_top = 0;
            window->content_inset_top = 0;
            if (platform && platform->set_window_decorated)
                platform->set_window_decorated(window_data->window_id, true);
        }
        else
        {
            window_data->custom_titlebar = true;
            window_data->titlebar_node = titlebar;
            /* Correct the titlebar rect to outer y=0 BEFORE the layout pass
             * so AROMA_LAYOUT_NONE does not add content_inset_top to it. */
            aroma_titlebar_update(titlebar, width);
            aroma_node_update_layout(window, 0, 0, width, outer_height);
            /* Re-correct after layout in case layout moved it again. */
            aroma_titlebar_update(titlebar, width);
        }
    }

    LOG_INFO("Window %d created: title='%s', content=%dx%d, outer=%dx%d%s",
             idx, title, width, height, width, outer_height,
             use_custom_titlebar ? " (custom titlebar)" : "");

    aroma_node_invalidate(window);

    return (AromaWindow *)window;
}

static void destroy_window_at(int index, bool destroy_native)
{
    if (index < 0 || index >= g_window_count)
        return;

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    size_t window_id = g_windows[index].window_id;
    AromaNode *root = g_windows[index].root_node;
    AromaWindow *window = g_windows[index].window;
    bool was_main = (root == g_main_window);
    bool focused_in_window =
        g_focused_node && root && node_belongs_to_root(g_focused_node, root);

    if (g_frame_active && g_frame_window_id == window_id)
    {
        AromaDrawList *list = g_window_drawlists[index];
        if (list)
        {
            aroma_drawlist_end();
            aroma_drawlist_reset(list);
        }
        g_frame_active = false;
        g_frame_window_id = SIZE_MAX;
    }

    /* Destroy the native window first when the application initiated the
     * close.  Native close notifications use destroy_native=false because the
     * platform is already tearing the window down. */
    if (destroy_native && platform && platform->destroy_window)
        platform->destroy_window(window_id);

    if (root)
        __destroy_node(root);

    if (g_window_drawlists[index])
    {
        aroma_drawlist_destroy(g_window_drawlists[index]);
        g_window_drawlists[index] = NULL;
    }

    int remaining = g_window_count - index - 1;
    if (remaining > 0)
    {
        memmove(&g_windows[index], &g_windows[index + 1],
                remaining * sizeof(AromaWindowHandle));
        memmove(&g_window_drawlists[index], &g_window_drawlists[index + 1],
                remaining * sizeof(AromaDrawList *));
    }
    else
    {
        g_windows[index].window = NULL;
        g_windows[index].root_node = NULL;
        g_windows[index].window_id = 0;
        g_windows[index].is_active = false;
    }

    g_window_count--;
    g_windows[g_window_count] = (AromaWindowHandle){0};
    g_window_drawlists[g_window_count] = NULL;

    /* GLPS uses array indexes as window ids and shifts the array after a
     * native destroy.  Mirror that renumbering in the Aroma handle table. */
    if (platform && platform->window_ids_shift_on_destroy)
    {
        for (int i = index; i < g_window_count; ++i)
        {
            if (g_windows[i].window_id > 0)
                g_windows[i].window_id--;
            AromaNode *remaining_root = g_windows[i].root_node;
            AromaWindow *remaining_window =
                remaining_root && remaining_root->node_widget_ptr
                    ? (AromaWindow *)remaining_root->node_widget_ptr
                    : NULL;
            if (remaining_window && remaining_window->window_id > 0)
                remaining_window->window_id--;
        }
    }

    if (was_main)
    {
        g_main_window = (g_window_count > 0) ? g_windows[0].root_node : NULL;
        /* Only halt the event loop when the last window is gone.  When the
         * main window is swapped out (a new window was created before this
         * one was destroyed), there are still active windows and the loop
         * must keep running with the new main window. */
        if (g_window_count == 0)
            g_running = false;
    }

    if (focused_in_window)
        g_focused_node = NULL;

    AromaNode *event_root = aroma_event_get_root();
    if (!event_root || event_root == root)
        aroma_event_set_root(g_main_window);

    if (g_window_count == 0)
    {
        g_running = false;
        g_main_window = NULL;
        aroma_event_set_root(NULL);
    }

    LOG_INFO("Window %zu destroyed (%d remaining)", window_id, g_window_count);
    (void)window;
}

void aroma_ui_destroy_window_impl(AromaWindow *window)
{
    if (!window)
        return;

    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].window == window)
        {
            destroy_window_at(i, true);
            return;
        }
    }
}

void aroma_ui_handle_native_window_close(size_t window_id)
{
    int index = find_window_index_by_id(window_id);
    if (index < 0)
        return;

    AromaWindow *window = g_windows[index].window;
    bool was_main = (g_windows[index].root_node == g_main_window);

    if (g_window_close_callback)
        g_window_close_callback(window, g_window_close_callback_data);

    destroy_window_at(index, false);

    /* Closing the primary window ends the application.  Auxiliary windows
     * (previews, inspectors, ...) only remove themselves. */
    if (was_main)
        g_running = false;
}

void aroma_ui_close_window_impl(AromaWindow *window)
{
    if (!window)
        return;

    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].window != window)
            continue;

        if (g_window_close_callback)
            g_window_close_callback(window, g_window_close_callback_data);

        destroy_window_at(i, true);
        return;
    }
}

AromaDrawList *aroma_ui_begin_frame(size_t window_id)
{
    if (g_frame_active)
    {
        LOG_ERROR("aroma_ui_begin_frame: frame already active");
        return NULL;
    }

    g_frame_cleared = false;

    if (g_window_count == 0)
    {
        LOG_ERROR("aroma_ui_begin_frame: no windows created");
        return NULL;
    }

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->make_context_current)
    {
        platform->make_context_current(window_id);
    }

    /* Find drawlist slot for this window_id */
    size_t draw_idx = (size_t)-1;
    for (size_t i = 0; i < g_window_count; i++)
    {
        if (g_windows[i].window_id == window_id)
        {
            draw_idx = i;
            break;
        }
    }
    if (draw_idx == (size_t)-1)
    {
        LOG_ERROR("aroma_ui_begin_frame: no drawlist slot for window_id %zu",
                  window_id);
        return NULL;
    }

    if (!g_window_drawlists[draw_idx])
    {
        g_window_drawlists[draw_idx] = aroma_drawlist_create();
        if (!g_window_drawlists[draw_idx])
        {
            LOG_ERROR("Failed to create draw list for window_id %zu", window_id);
            return NULL;
        }
    }

    AromaDrawList *list = g_window_drawlists[draw_idx];
    aroma_drawlist_reset(list);
    aroma_drawlist_begin(list);

    g_frame_active = true;
    g_frame_window_id = window_id;

    return list;
}

void aroma_ui_end_frame(size_t window_id)
{
    if (!g_frame_active)
    {
        LOG_ERROR("aroma_ui_end_frame: no active frame");
        return;
    }

    if (g_window_count == 0)
    {
        LOG_ERROR("aroma_ui_end_frame: no windows created");
        g_frame_active = false;
        g_frame_window_id = SIZE_MAX;
        return;
    }

    /* Find drawlist slot for this window_id */
    size_t draw_idx = (size_t)-1;
    for (size_t i = 0; i < g_window_count; i++)
    {
        if (g_windows[i].window_id == window_id)
        {
            draw_idx = i;
            break;
        }
    }
    if (draw_idx == (size_t)-1)
    {
        LOG_ERROR("aroma_ui_end_frame: no drawlist slot for window_id %zu",
                  window_id);
        g_frame_active = false;
        g_frame_window_id = SIZE_MAX;
        return;
    }

    AromaDrawList *list = g_window_drawlists[draw_idx];
    if (!list)
    {
        g_frame_active = false;
        g_frame_window_id = SIZE_MAX;
        return;
    }

    AromaNode *focused = aroma_ui_get_focused_node();
    AromaNode *root = g_windows[draw_idx].root_node;
    if (focused && node_belongs_to_root(focused, root) &&
        aroma_node_is_accessibility_focusable(focused) &&
        focused->accessibility_role != AROMA_ACCESSIBILITY_ROLE_NONE &&
        !(focused->accessibility_state & AROMA_ACCESSIBILITY_STATE_DISABLED))
    {
        bool visible = true;
        for (AromaNode *ancestor = focused; ancestor;
             ancestor = ancestor->parent_node)
        {
            if (ancestor->is_hidden)
            {
                visible = false;
                break;
            }
        }

        AromaRect rect;
        if (visible && aroma_node_get_render_bounds(focused, &rect) &&
            rect.width > 0 && rect.height > 0)
        {
            //const AromaTheme *override =
              //  aroma_node_get_theme_override(focused);
          //  AromaTheme theme = override ? *override : aroma_theme_get_global();
           // aroma_drawlist_cmd_hollow_rect(
                //list, rect.x - 2, rect.y - 2, rect.width + 4,
                //rect.height + 4, theme.colors.primary, 2, false, 0.0f);
        }
    }

    aroma_drawlist_end();

#ifdef ESP32
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->call_flush_function_ptr)
    {
        platform->call_flush_function_ptr(aroma_drawlist_smart_flush, list);
        aroma_drawlist_reset(list);
    }
#else
    aroma_drawlist_flush(list, window_id);

    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (gfx && gfx->graphics_flush)
    {
        gfx->graphics_flush();
    }

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->swap_buffers)
    {
        platform->swap_buffers(window_id);
    }
#endif

    g_frame_active = false;
    g_frame_window_id = SIZE_MAX;
}

static void render_dirty_window_internal(size_t window_id, uint32_t clear_color)
{
    AromaNode *dirty_nodes[AROMA_MAX_DIRTY_NODES];
    size_t dirty_count = aroma_dirty_list_copy(dirty_nodes, AROMA_MAX_DIRTY_NODES);

    if (dirty_count == 0 && !g_immediate_mode)
        return;

    if (clear_color != AROMA_CLEAR_NONE && !g_frame_cleared)
    {
        aroma_graphics_clear(window_id, clear_color);
        g_frame_cleared = true;
    }

    AromaDrawTask tasks[AROMA_MAX_DIRTY_NODES];
    size_t task_count = 0;

    int backend_type = aroma_backend_abi.get_graphics_backend_type
                           ? aroma_backend_abi.get_graphics_backend_type()
                           : -1;

    bool use_scene_traversal = false;
#ifdef __EMSCRIPTEN__
    use_scene_traversal = (backend_type == GRAPHICS_BACKEND_GLES3);
#else
    use_scene_traversal = (backend_type == GRAPHICS_BACKEND_GLES3 ||
                           backend_type == GRAPHICS_BACKEND_VULKAN);
#endif

    AromaNode *target_root = NULL;
    for (size_t wi = 0; wi < g_window_count; wi++)
    {
        if (g_windows[wi].window_id == window_id)
        {
            target_root = g_windows[wi].root_node;
            break;
        }
    }

    if (use_scene_traversal)
    {
        const AromaRect *clip = NULL;
        AromaRect dirty_clip = {0};

        if (backend_type == GRAPHICS_BACKEND_VULKAN)
        {
            AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
            int dx, dy, dw, dh;
            if (gfx && gfx->get_pending_dirty_rect &&
                gfx->get_pending_dirty_rect(&dx, &dy, &dw, &dh))
            {
                int screen_w = 0, screen_h = 0;
                AromaPlatformInterface *plat = aroma_backend_abi.get_platform_interface();
                if (plat && plat->get_window_size)
                    plat->get_window_size(window_id, &screen_w, &screen_h);

                if (screen_w > 0 && screen_h > 0 &&
                    (dw * dh) < (screen_w * screen_h) / 2)
                {
                    const int margin = 4;
                    dirty_clip = (AromaRect){
                        .x = dx - margin,
                        .y = dy - margin,
                        .width = dw + margin * 2,
                        .height = dh + margin * 2,
                    };
                    clip = &dirty_clip;
                }
            }
        }

        if (target_root)
        {
            collect_draw_tasks(target_root, tasks, &task_count,
                               AROMA_MAX_DIRTY_NODES, clip);
        }
    }
    else
    {
        for (size_t i = 0; i < dirty_count && task_count < AROMA_MAX_DIRTY_NODES; ++i)
        {
            struct AromaNode *node = dirty_nodes[i];

            if (!node_is_drawable_candidate(node))
                continue;

            if (target_root && !node_belongs_to_root(node, target_root))
                continue;

            append_draw_task(node, tasks, &task_count, AROMA_MAX_DIRTY_NODES);
        }
    }

    if (task_count > 1)
    {
        qsort(tasks, task_count, sizeof(AromaDrawTask), draw_task_compare);
    }

    AromaTheme theme = aroma_theme_get_global();
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();

    AromaNodeDrawFn immediate_draw_cb = aroma_3d_viewer_get_draw_cb();
    /* Find drawlist for this window_id */
    size_t draw_idx = (size_t)-1;
    for (size_t wi = 0; wi < g_window_count; wi++)
    {
        if (g_windows[wi].window_id == window_id)
        {
            draw_idx = wi;
            break;
        }
    }
    AromaDrawList *frame_list = (draw_idx != (size_t)-1) ? g_window_drawlists[draw_idx] : NULL;

    for (size_t i = 0; i < task_count; ++i)
    {
        AromaNode *n = tasks[i].node;

        if (!is_valid_node_ptr(n))
            continue;

#ifdef __EMSCRIPTEN__
        if (n->node_id == 0 || n->node_id > 1000000ULL)
            continue;
#endif

        if (n->child_count > AROMA_MAX_CHILD_NODES)
        {
            LOG_ERROR("render_dirty: node %llu has excessive child_count=%llu, capping",
                      (unsigned long long)n->node_id,
                      (unsigned long long)n->child_count);
            n->child_count = AROMA_MAX_CHILD_NODES;
        }
        if (n->node_type < 0 || n->node_type > NODE_TYPE_WIDGET)
        {
            LOG_ERROR("render_dirty: node %llu has invalid node_type=%d, skipping",
                      (unsigned long long)n->node_id, (int)n->node_type);
            continue;
        }

        const AromaTheme *theme_override = NULL;
        for (AromaNode *ancestor = n; ancestor; ancestor = ancestor->parent_node)
        {
            if (ancestor->theme_override)
            {
                theme_override = ancestor->theme_override;
                break;
            }
        }
        const AromaTheme *active_theme = theme_override ? theme_override : &theme;
        if (theme_override)
            aroma_theme_set_global(theme_override);

        bool is_immediate_draw = frame_list && (tasks[i].draw_cb == immediate_draw_cb);

        if (is_immediate_draw)
        {

            aroma_drawlist_end();
            aroma_drawlist_flush(frame_list, window_id);
            if (gfx && gfx->graphics_flush)
                gfx->graphics_flush();
            aroma_drawlist_begin(frame_list);
        }

        tasks[i].draw_cb(n, window_id);

#ifndef __EMSCRIPTEN__
        if (gfx && gfx->fill_rectangle && n->node_widget_ptr)
        {
            float effective_opacity = 1.0f;
            AromaNode *curr = n;
            while (curr)
            {
                effective_opacity *= curr->opacity;
                curr = curr->parent_node;
            }

            if (effective_opacity < 0.99f)
            {
                AromaRect *rect = aroma_node_get_rect(n);
                if (rect)
                {
                    uint8_t r, g, b;
                    aroma_color_extract_rgb(active_theme->colors.background, &r, &g, &b);
                    float alpha_f = 1.0f - effective_opacity;
                    if (alpha_f < 0.0f)
                        alpha_f = 0.0f;
                    if (alpha_f > 1.0f)
                        alpha_f = 1.0f;
                    uint8_t a = (uint8_t)(alpha_f * 255.0f);

                    uint32_t overlay_color = aroma_color_rgba(r, g, b, a);
                    gfx->fill_rectangle(window_id,
                                        rect->x, rect->y, rect->width, rect->height,
                                        overlay_color, false, 0.0f);
                }
            }
        }
#endif

        if (theme_override)
            aroma_theme_set_global(&theme);
    }
}

static int draw_task_compare(const void *a, const void *b)
{
    const AromaDrawTask *ta = (const AromaDrawTask *)a;
    const AromaDrawTask *tb = (const AromaDrawTask *)b;

    if (ta->z_index != tb->z_index)
        return (ta->z_index > tb->z_index) - (ta->z_index < tb->z_index);

    if (ta->node && tb->node)
        return (ta->node->node_id > tb->node->node_id) - (ta->node->node_id < tb->node->node_id);

    return 0;
}

static int find_window_index_by_id(size_t window_id)
{
    if (g_window_count > AROMA_MAX_WINDOWS)
    {
        LOG_ERROR("find_window_index_by_id: invalid g_window_count=%d", g_window_count);
        return INVALID_INDEX;
    }

    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].window_id == window_id)
            return i;
    }

    LOG_WARNING("find_window_index_by_id: window_id=%zu not found", window_id);
    return INVALID_INDEX;
}

int find_window_index_at_point(int x, int y)
{
    for (int i = 0; i < g_window_count; ++i)
    {
        if (!g_windows[i].is_active || !g_windows[i].root_node)
            continue;
        if (x >= g_windows[i].window_x && x < g_windows[i].window_x + g_windows[i].window_width &&
            y >= g_windows[i].window_y && y < g_windows[i].window_y + g_windows[i].window_height)
        {
            return i;
        }
    }

    /* Fall back to main window if no window contains the point */
    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].root_node == g_main_window)
            return i;
    }

    return (g_window_count > 0) ? 0 : -1;
}

static void collect_draw_tasks(struct AromaNode *node, AromaDrawTask *tasks,
                               size_t *task_count, size_t max_tasks,
                               const AromaRect *clip)
{
    if (!node_is_drawable_candidate(node))
        return;
    if (*task_count >= max_tasks)
        return;

    if (node->child_count > AROMA_MAX_CHILD_NODES)
    {
        LOG_ERROR("collect_draw_tasks: node %llu corrupt child_count %llu",
                  (unsigned long long)node->node_id,
                  (unsigned long long)node->child_count);
        return;
    }

    if (clip)
    {
        const AromaRect *r = aroma_node_get_rect(node);
        if (r && r->width > 0 && r->height > 0)
        {
            bool outside = (r->x >= clip->x + clip->width) ||
                           (r->y >= clip->y + clip->height) ||
                           (r->x + r->width <= clip->x) ||
                           (r->y + r->height <= clip->y);
            if (outside)
                return;
        }
    }

    append_draw_task(node, tasks, task_count, max_tasks);


    if (aroma_container_is_scrollable(node) ||
        aroma_container_clips_children(node))
    {
        return;
    }

    for (uint64_t i = 0; i < node->child_count; ++i)
    {
        if (node->child_nodes[i])
        {
            collect_draw_tasks(node->child_nodes[i], tasks, task_count, max_tasks, clip);
        }
    }
}

static bool node_or_ancestor_hidden(const AromaNode *node)
{
    const AromaNode *current = node;
    unsigned int guard = 0;
    while (current && guard++ < 4096)
    {
        if (current->is_hidden)
            return true;
        current = current->parent_node;
    }
    return false;
}

static void window_update_callback(size_t window_id, void *data)
{
    (void)data;

    static bool s_in_update = false;
    if (s_in_update)
    {
        LOG_WARNING("window_update_callback: recursive call prevented");
        return;
    }
    s_in_update = true;

    aroma_frame_advance();

    /* Find the window entry matching window_id */
    size_t win_idx = (size_t)-1;
    for (size_t i = 0; i < g_window_count; i++)
    {
        if (g_windows[i].window_id == window_id)
        {
            win_idx = i;
            break;
        }
    }
    if (win_idx == (size_t)-1)
    {
        LOG_ERROR("window_update_callback: no window found for id %zu", window_id);
        s_in_update = false;
        return;
    }

    int width = 0, height = 0;
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->get_window_size)
    {
        platform->get_window_size(window_id, &width, &height);
    }
    int prev_width = g_windows[win_idx].window_width;
    int prev_height = g_windows[win_idx].window_height;
    g_windows[win_idx].window_width = width;
    g_windows[win_idx].window_height = height;
    update_keyboard_avoidance();
    bool size_changed =
        prev_width != width || prev_height != height || prev_width <= 0;
    AromaNode *root = g_windows[win_idx].root_node;

    if (root)
    {
        /* Layout is only required when geometry inputs can have changed.
         * A frame dirtied solely by scroll containers (wheel, fling,
         * scrollbar fade) keeps every rect exactly where it was, so skip
         * the full-tree layout pass.  Any other dirty node may have
         * changed a size, font, child list or layout property, so let the
         * regular layout pass run as before. */
        bool needs_layout = size_changed;
        if (!needs_layout)
        {
            AromaNode *layout_dirty[AROMA_MAX_DIRTY_NODES];
            size_t layout_dirty_count =
                aroma_dirty_list_copy(layout_dirty, AROMA_MAX_DIRTY_NODES);
            for (size_t i = 0; i < layout_dirty_count; i++)
            {
                if (layout_dirty[i] && layout_dirty[i]->layout_dirty &&
                    !node_or_ancestor_hidden(layout_dirty[i]) &&
                    !aroma_container_is_scrollable(layout_dirty[i]))
                {
                    needs_layout = true;
                    break;
                }
            }
        }
        if (needs_layout)
        {
            aroma_node_update_layout(root, 0, 0, width, height);
        }

        /* A resize can leave every node's rect unchanged while still
         * exposing or destroying surface area, so force one full scene
         * pass instead of swapping a cleared buffer. */
        if (size_changed)
            aroma_node_invalidate(root);

        AromaWindow *window_data =
            root->node_widget_ptr
                ? (AromaWindow *)root->node_widget_ptr
                : NULL;
        if (window_data && window_data->custom_titlebar &&
            window_data->titlebar_node)
        {
            aroma_titlebar_update(window_data->titlebar_node, width);
        }
    }
    else
    {
        LOG_ERROR("window_update_callback: no root node for window id %zu",
                  window_id);
        s_in_update = false;
        return;
    }

    AromaTheme theme = aroma_theme_get_global();

    bool has_own_dirty = false;
    {
        AromaNode *dirty_nodes[AROMA_MAX_DIRTY_NODES];
        size_t dirty_count = aroma_dirty_list_copy(dirty_nodes, AROMA_MAX_DIRTY_NODES);
        if (dirty_count > 0)
        {
            int min_x = INT32_MAX, min_y = INT32_MAX;
            int max_x = INT32_MIN, max_y = INT32_MIN;
            for (size_t i = 0; i < dirty_count; i++)
            {
                AromaNode *node = dirty_nodes[i];
                if (!is_valid_node_ptr(node))
                    continue;
                if (!node_belongs_to_root(node, root))
                    continue;
                if (node_or_ancestor_hidden(node))
                    continue;
                has_own_dirty = true;
                AromaRect *r = aroma_node_get_rect(node);
                if (!r || r->width <= 0 || r->height <= 0)
                    continue;
                if (r->x < min_x)
                    min_x = r->x;
                if (r->y < min_y)
                    min_y = r->y;
                if (r->x + r->width > max_x)
                    max_x = r->x + r->width;
                if (r->y + r->height > max_y)
                    max_y = r->y + r->height;
            }
            if (max_x > min_x && max_y > min_y)
            {
                AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
                if (gfx && gfx->notify_dirty_region)
                {
                    gfx->notify_dirty_region(min_x, min_y,
                                             max_x - min_x, max_y - min_y);
                }
            }
        }
    }

    /* The platform may invoke this callback after the main loop has
     * already consumed the dirty nodes (Android's choreographer is
     * asynchronous).  Beginning a frame in that state would clear and
     * swap an empty buffer, which is visible as flicker.  Leave the last
     * presented frame untouched when there is nothing for this window. */
    if (!has_own_dirty && !g_immediate_mode)
    {
        s_in_update = false;
        return;
    }

    AromaDrawList *drawlist = aroma_ui_begin_frame(window_id);
    if (!drawlist)
    {
        LOG_ERROR("window_update_callback: Failed to begin frame");
        s_in_update = false;
        return;
    }

    aroma_graphics_clear(window_id, theme.colors.background);
    g_frame_cleared = true;

    render_dirty_window_internal(window_id, AROMA_CLEAR_NONE);
    aroma_dropdown_render_overlays(window_id);
    aroma_calendar_render_overlays(window_id);
    aroma_datepicker_render_overlays(window_id);
    aroma_timepicker_render_overlays(window_id);

    aroma_ui_end_frame(window_id);

    /* Consume this window's dirty nodes here.  The same callback is used
     * by platform frame schedulers and by the main render loop; without
     * clearing here the second caller redraws an identical frame. */
    aroma_dirty_list_clear_for_root(root);

    s_in_update = false;
}

void aroma_ui_set_offscreen_mode(bool offscreen)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->set_offscreen_mode)
    {
        platform->set_offscreen_mode(offscreen);
    }
}

void aroma_ui_set_use_surfaceless(bool use_surfaceless)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->set_use_surfaceless)
    {
        platform->set_use_surfaceless(use_surfaceless);
    }
}

/* Frameless embeds: clear the framebuffer to alpha 0 so the host page shows
 * through wherever the app draws nothing. Off by default, so normal apps keep
 * an opaque window background. */
void aroma_ui_set_transparent_background(bool transparent)
{
    aroma_graphics_set_transparent_background(transparent);
}

/* Whole-window opacity, implemented by compositing platforms (GLPS/X11). */
void aroma_ui_set_window_opacity_impl(AromaWindow *window, float opacity)
{
    if (!window)
        return;

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (!platform || !platform->set_window_opacity)
        return;

    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].window == window)
        {
            platform->set_window_opacity(g_windows[i].window_id, opacity);
            return;
        }
    }
}

static void window_chrome_call(AromaWindow *window,
                               void (*callback)(size_t, bool),
                               bool value)
{
    if (!window || !callback)
        return;
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (!platform)
        return;
    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].window == window)
        {
            callback(g_windows[i].window_id, value);
            return;
        }
    }
}

void aroma_ui_set_window_decorated_impl(AromaWindow *window, bool decorated)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform)
        window_chrome_call(window, platform->set_window_decorated, decorated);
}

void aroma_ui_begin_window_drag_impl(AromaWindow *window)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (!window || !platform || !platform->begin_window_drag)
        return;
    for (int i = 0; i < g_window_count; ++i)
        if (g_windows[i].window == window)
            platform->begin_window_drag(g_windows[i].window_id);
}

void aroma_ui_set_window_minimized_impl(AromaWindow *window, bool minimized)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform)
        window_chrome_call(window, platform->set_window_minimized, minimized);
}

void aroma_ui_set_window_maximized_impl(AromaWindow *window, bool maximized)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform)
        window_chrome_call(window, platform->set_window_maximized, maximized);
}

void aroma_ui_toggle_window_maximized_impl(AromaWindow *window)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (!window || !platform || !platform->toggle_window_maximized)
        return;
    for (int i = 0; i < g_window_count; ++i)
        if (g_windows[i].window == window)
            platform->toggle_window_maximized(g_windows[i].window_id);
}

void aroma_ui_set_window_fullscreen_impl(AromaWindow *window, bool fullscreen)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform)
        window_chrome_call(window, platform->set_fullscreen, fullscreen);
}

void aroma_ui_set_cursor_impl(AromaCursorShape shape)
{
    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (!platform || !platform->set_cursor || g_window_count <= 0)
        return;
    if (shape < 0 || shape >= AROMA_CURSOR_COUNT)
        shape = AROMA_CURSOR_ARROW;

    int index = 0;
    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].is_active)
        {
            index = i;
            break;
        }
    }
    platform->set_cursor(g_windows[index].window_id, (int)shape);
}

void aroma_ui_read_pixels(AromaWindow *window, void *buffer, int width, int height)
{
    if (!window || !buffer || width <= 0 || height <= 0)
        return;

    AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
    if (platform && platform->read_pixels)
    {
        size_t win_id = 0;
        for (int i = 0; i < g_window_count; ++i)
        {
            if (g_windows[i].window == window)
            {
                win_id = g_windows[i].window_id;
                break;
            }
        }
        platform->read_pixels(win_id, buffer, width, height);
    }
}

void aroma_ui_set_back_callback(AromaBackCallback callback, void *user_data)
{
    g_back_callback = callback;
    g_back_callback_data = user_data;
}

void aroma_ui_clear_back_callback(void)
{
    g_back_callback = NULL;
    g_back_callback_data = NULL;
}

bool aroma_ui_has_back_callback(void)
{
    return g_back_callback != NULL;
}

extern bool aroma_event_node_has_listener(uint64_t node_id, AromaEventType type);

static void find_back_press_target(AromaNode *node, AromaNode **best,
                                   int32_t *best_z)
{
    if (!node || node->is_hidden)
        return;
    if (node->node_id &&
        aroma_event_node_has_listener(node->node_id, EVENT_TYPE_BACK_PRESS))
    {
        if (!*best || node->z_index > *best_z ||
            (node->z_index == *best_z && node->node_id > (*best)->node_id))
        {
            *best = node;
            *best_z = node->z_index;
        }
    }
    if (node->child_count > AROMA_MAX_CHILD_NODES)
        return;
    for (uint64_t i = 0; i < node->child_count; ++i)
        find_back_press_target(node->child_nodes[i], best, best_z);
}

bool aroma_ui_handle_back_press(void)
{
    bool consumed = false;

    /* The soft keyboard is the topmost layer; Android's back should hide it
     * before closing overlays or navigating away. */
    AromaPlatformInterface *platform =
        aroma_backend_abi.get_platform_interface();
    if (platform && platform->android_keyboard_visible &&
        platform->android_keyboard_visible())
    {
        aroma_ui_set_focused_node(NULL);
        if (platform->hide_keyboard)
            platform->hide_keyboard();
        aroma_ui_request_redraw(NULL);
        return true;
    }

    AromaNode *root = aroma_event_get_root();
    if (root)
    {
        /* Modal overlays subscribe to BACK_PRESS on their own nodes.  Route
         * Android's back gesture to the topmost visible listener so an open
         * drawer/sheet/search view/tooltip closes before the activity exits. */
        AromaNode *target = NULL;
        int32_t target_z = INT32_MIN;
        find_back_press_target(root, &target, &target_z);
        if (!target)
            target = root;

        AromaEvent *ev = aroma_event_create_back(target->node_id);
        if (ev)
        {
            consumed = aroma_event_dispatch(ev);
            aroma_event_destroy(ev);
        }
    }

    if (!consumed && g_back_callback)
    {
        bool cb_consumed = g_back_callback(g_back_callback_data);
        if (cb_consumed)
            consumed = true;
    }

    return consumed;
}