#ifndef ESP32
#include "aroma_platform_interface.h"
#ifdef AROMA_HAS_VULKAN
#include <vulkan/vulkan.h>
#ifndef GLPS_USE_VULKAN
#define GLPS_USE_VULKAN
#endif
#endif
#include "glps_window_manager.h"
#include <stdbool.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "core/aroma_logger.h"
#include "aroma_abi.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include "core/aroma_event.h"
#include "core/aroma_node.h"
#include "aroma_ui.h"
#ifdef GLPS_USE_X11
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#endif

#define AROMA_GLPS_RESIZE_MARGIN 6
#define AROMA_GLPS_RESIZE_MIN_WIDTH 160
#define AROMA_GLPS_RESIZE_MIN_HEIGHT 96

enum
{
    AROMA_GLPS_RESIZE_LEFT = 1 << 0,
    AROMA_GLPS_RESIZE_RIGHT = 1 << 1,
    AROMA_GLPS_RESIZE_TOP = 1 << 2,
    AROMA_GLPS_RESIZE_BOTTOM = 1 << 3
};

typedef struct
{
    glps_WindowManager *wm;
    size_t primary_window_id;
    bool has_primary_window;
    double last_mouse_x[AROMA_MAX_WINDOWS];
    double last_mouse_y[AROMA_MAX_WINDOWS];
    bool mouse_button_down[AROMA_MAX_WINDOWS];
    uint8_t mouse_button[AROMA_MAX_WINDOWS];
    bool window_undecorated[AROMA_MAX_WINDOWS];
    bool capslock_active;
    bool ctrl_active;
    bool shift_active;
    bool alt_active;
    bool frame_rendered;
    bool glps_initialized;
    void (*frame_update_callback)(size_t window_id, void *data);
    void *frame_update_data;


    bool window_closed;
    bool window_dragging;
    size_t drag_window_id;
    int drag_start_root_x;
    int drag_start_root_y;
    int drag_window_x;
    int drag_window_y;
    bool window_resizing;
    size_t resize_window_id;
    int resize_edges;
    int resize_start_root_x;
    int resize_start_root_y;
    int resize_start_x;
    int resize_start_y;
    int resize_start_width;
    int resize_start_height;
    bool window_maximized;
    bool window_fullscreen;
    int restore_x;
    int restore_y;
    int restore_width;
    int restore_height;
    int cursor_shape[AROMA_MAX_WINDOWS];
    int mapped_cursor[AROMA_MAX_WINDOWS];
#ifdef GLPS_USE_X11
    Cursor x11_cursors[AROMA_CURSOR_COUNT];
#endif
} AromaGLPSContext;

static AromaGLPSContext platform_ctx = (AromaGLPSContext){
    .wm = NULL,
    .primary_window_id = 0,
    .has_primary_window = false,
    .capslock_active = false,
    .ctrl_active = false,
    .shift_active = false,
    .frame_rendered = false,
    .glps_initialized = false,
    .frame_update_callback = NULL,
    .frame_update_data = NULL,
    .window_closed = false,
    .drag_window_id = (size_t)-1,
    .resize_window_id = (size_t)-1};

static void shift_window_input_state(size_t removed_id);
static void glps_set_window_maximized(size_t window_id, bool maximized);
static int glps_window_resize_edges_at(size_t window_id, int x, int y);
static bool glps_begin_window_resize(size_t window_id, int edges);
static void glps_update_window_resize(size_t window_id);
static void glps_end_window_resize(void);
#ifdef GLPS_USE_X11
static void glps_x11_clipboard_pump(void);
static void glps_x11_clipboard_shutdown(void);
#endif

static void glps_window_close_callback(size_t window_id, void *data)
{
    (void)data;

    /* Aroma owns node/layout state for each native window.  Remove only the
     * matching root here; GLPS removes its native window immediately after
     * this callback returns. */
    aroma_ui_handle_native_window_close(window_id);
    shift_window_input_state(window_id);
}

static void glps_activate_window(size_t window_id)
{
    if (platform_ctx.wm &&
        window_id < glps_wm_get_window_count(platform_ctx.wm))
    {
        aroma_ui_activate_window(window_id);
    }
}

static double window_mouse_x(size_t window_id)
{
    return window_id < AROMA_MAX_WINDOWS ? platform_ctx.last_mouse_x[window_id]
                                         : 0.0;
}

static double window_mouse_y(size_t window_id)
{
    return window_id < AROMA_MAX_WINDOWS ? platform_ctx.last_mouse_y[window_id]
                                         : 0.0;
}

static bool window_mouse_down(size_t window_id)
{
    return window_id < AROMA_MAX_WINDOWS &&
           platform_ctx.mouse_button_down[window_id];
}

static int glps_window_resize_edges_at(size_t window_id, int x, int y)
{
    if (window_id >= AROMA_MAX_WINDOWS ||
        !platform_ctx.window_undecorated[window_id] ||
        !platform_ctx.wm)
        return 0;

    int width = 0;
    int height = 0;
    glps_wm_window_get_dimensions(platform_ctx.wm, window_id, &width, &height);
    if (width <= 0 || height <= 0)
        return 0;

    int edges = 0;
    if (x < AROMA_GLPS_RESIZE_MARGIN)
        edges |= AROMA_GLPS_RESIZE_LEFT;
    else if (x >= width - AROMA_GLPS_RESIZE_MARGIN)
        edges |= AROMA_GLPS_RESIZE_RIGHT;
    if (y < AROMA_GLPS_RESIZE_MARGIN)
        edges |= AROMA_GLPS_RESIZE_TOP;
    else if (y >= height - AROMA_GLPS_RESIZE_MARGIN)
        edges |= AROMA_GLPS_RESIZE_BOTTOM;
    return edges;
}

static bool glps_begin_window_resize(size_t window_id, int edges)
{
#ifdef GLPS_USE_X11
    if (window_id >= AROMA_MAX_WINDOWS || !platform_ctx.wm ||
        !platform_ctx.window_undecorated[window_id] ||
        platform_ctx.window_maximized || edges == 0)
        return false;

    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (!display || !native_window)
        return false;

    Window root = 0;
    Window child = 0;
    int root_x = 0;
    int root_y = 0;
    int win_x = 0;
    int win_y = 0;
    unsigned int mask = 0;
    XWindowAttributes attrs;
    if (!XQueryPointer(display, native_window, &root, &child, &root_x,
                       &root_y, &win_x, &win_y, &mask) ||
        !XGetWindowAttributes(display, native_window, &attrs))
        return false;

    platform_ctx.window_resizing = true;
    platform_ctx.resize_window_id = window_id;
    platform_ctx.resize_edges = edges;
    platform_ctx.resize_start_root_x = root_x;
    platform_ctx.resize_start_root_y = root_y;
    platform_ctx.resize_start_x = attrs.x;
    platform_ctx.resize_start_y = attrs.y;
    platform_ctx.resize_start_width = attrs.width;
    platform_ctx.resize_start_height = attrs.height;

    /* Keep motion and release events while the pointer crosses the window
     * edge, so a resize always finishes cleanly. */
    XGrabPointer(display, native_window, True,
                 ButtonReleaseMask | PointerMotionMask, GrabModeAsync,
                 GrabModeAsync, None, None, CurrentTime);
    XFlush(display);
    return true;
#else
    (void)window_id;
    (void)edges;
    return false;
#endif
}

static void glps_update_window_resize(size_t window_id)
{
#ifdef GLPS_USE_X11
    if (!platform_ctx.window_resizing || !platform_ctx.wm ||
        window_id != platform_ctx.resize_window_id)
        return;

    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (!display || !native_window)
        return;

    Window root = 0;
    Window child = 0;
    int root_x = 0;
    int root_y = 0;
    int win_x = 0;
    int win_y = 0;
    unsigned int mask = 0;
    if (!XQueryPointer(display, native_window, &root, &child, &root_x,
                       &root_y, &win_x, &win_y, &mask))
        return;

    int dx = root_x - platform_ctx.resize_start_root_x;
    int dy = root_y - platform_ctx.resize_start_root_y;
    int nx = platform_ctx.resize_start_x;
    int ny = platform_ctx.resize_start_y;
    int nw = platform_ctx.resize_start_width;
    int nh = platform_ctx.resize_start_height;

    if (platform_ctx.resize_edges & AROMA_GLPS_RESIZE_LEFT)
    {
        nx += dx;
        nw -= dx;
    }
    else if (platform_ctx.resize_edges & AROMA_GLPS_RESIZE_RIGHT)
    {
        nw += dx;
    }
    if (platform_ctx.resize_edges & AROMA_GLPS_RESIZE_TOP)
    {
        ny += dy;
        nh -= dy;
    }
    else if (platform_ctx.resize_edges & AROMA_GLPS_RESIZE_BOTTOM)
    {
        nh += dy;
    }

    if (nw < AROMA_GLPS_RESIZE_MIN_WIDTH)
    {
        if (platform_ctx.resize_edges & AROMA_GLPS_RESIZE_LEFT)
            nx -= AROMA_GLPS_RESIZE_MIN_WIDTH - nw;
        nw = AROMA_GLPS_RESIZE_MIN_WIDTH;
    }
    if (nh < AROMA_GLPS_RESIZE_MIN_HEIGHT)
    {
        if (platform_ctx.resize_edges & AROMA_GLPS_RESIZE_TOP)
            ny -= AROMA_GLPS_RESIZE_MIN_HEIGHT - nh;
        nh = AROMA_GLPS_RESIZE_MIN_HEIGHT;
    }

    XMoveResizeWindow(display, native_window, nx, ny, nw, nh);
    XFlush(display);
#else
    (void)window_id;
#endif
}

static void glps_end_window_resize(void)
{
#ifdef GLPS_USE_X11
    if (platform_ctx.wm)
    {
        Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
        if (display)
        {
            XUngrabPointer(display, CurrentTime);
            XFlush(display);
        }
    }
#endif
    platform_ctx.window_resizing = false;
    platform_ctx.resize_window_id = (size_t)-1;
    platform_ctx.resize_edges = 0;
}

static void shift_window_input_state(size_t removed_id)
{
    if (removed_id >= AROMA_MAX_WINDOWS)
        return;

    if (platform_ctx.window_resizing &&
        platform_ctx.resize_window_id == removed_id)
        glps_end_window_resize();

    for (size_t i = removed_id; i + 1 < AROMA_MAX_WINDOWS; i++)
    {
        platform_ctx.last_mouse_x[i] = platform_ctx.last_mouse_x[i + 1];
        platform_ctx.last_mouse_y[i] = platform_ctx.last_mouse_y[i + 1];
        platform_ctx.mouse_button_down[i] =
            platform_ctx.mouse_button_down[i + 1];
        platform_ctx.window_undecorated[i] =
            platform_ctx.window_undecorated[i + 1];
        platform_ctx.cursor_shape[i] = platform_ctx.cursor_shape[i + 1];
        platform_ctx.mapped_cursor[i] = platform_ctx.mapped_cursor[i + 1];
    }
    platform_ctx.last_mouse_x[AROMA_MAX_WINDOWS - 1] = 0.0;
    platform_ctx.last_mouse_y[AROMA_MAX_WINDOWS - 1] = 0.0;
    platform_ctx.mouse_button_down[AROMA_MAX_WINDOWS - 1] = false;
    platform_ctx.window_undecorated[AROMA_MAX_WINDOWS - 1] = false;
    platform_ctx.cursor_shape[AROMA_MAX_WINDOWS - 1] = -1;
    platform_ctx.mapped_cursor[AROMA_MAX_WINDOWS - 1] = -1;
}

static uint64_t s_mouse_capture_id[AROMA_MAX_WINDOWS];

static bool queue_mouse_event(size_t window_id, AromaEventType type,
                              double mouse_x, double mouse_y, uint8_t button)
{
    AromaNode *root = aroma_ui_window_root_for_id(window_id);
    if (!root)
    {
        root = aroma_event_get_root();
    }
    if (!root)
    {
        return false;
    }

    uint64_t capture_id = 0;
    if (window_id < AROMA_MAX_WINDOWS &&
        (type == EVENT_TYPE_MOUSE_MOVE || type == EVENT_TYPE_MOUSE_RELEASE))
        capture_id = s_mouse_capture_id[window_id];

    AromaEvent *event = NULL;
    uint64_t target_id = 0;
    if (capture_id)
    {
        event = aroma_event_create_mouse(type, capture_id,
                                         (int)mouse_x, (int)mouse_y, button);
        if (event && aroma_node_is_hidden(event->target_node))
        {
            aroma_event_destroy(event);
            event = NULL;
        }
        if (!event && window_id < AROMA_MAX_WINDOWS)
            s_mouse_capture_id[window_id] = 0;
    }

    if (!event)
    {
        AromaNode *target = aroma_event_hit_test(root, (int)mouse_x, (int)mouse_y);
        target_id = target ? target->node_id : root->node_id;
        event = aroma_event_create_mouse(type, target_id,
                                         (int)mouse_x, (int)mouse_y, button);
    }
    if (!event)
    {
        return false;
    }

    /* Keep delivering moves and the release to the node that received the
     * press.  Without this, leaving a widget mid-drag (pull-to-refresh,
     * sliders, scroll containers) hands the gesture to whatever happens to
     * be under the pointer, so the original widget never sees its release. */
    if (window_id < AROMA_MAX_WINDOWS)
    {
        if (type == EVENT_TYPE_MOUSE_CLICK)
            s_mouse_capture_id[window_id] = event->target_node_id;
        else if (type == EVENT_TYPE_MOUSE_RELEASE)
            s_mouse_capture_id[window_id] = 0;
    }

    event->data.mouse.delta_x = (int)(mouse_x - window_mouse_x(window_id));
    event->data.mouse.delta_y = (int)(mouse_y - window_mouse_y(window_id));

    return aroma_event_queue(event);
}

static bool queue_key_event(AromaEventType type, uint32_t key_value, uint16_t modifiers)
{
    AromaNode *root = aroma_event_get_root();
    if (!root)
    {
        return false;
    }

    AromaNode *target = aroma_ui_get_focused_node();
    if (!target)
    {
        target = root;
    }

    AromaEvent *event = aroma_event_create_key(type, target->node_id, key_value, modifiers);
    if (!event)
    {
        return false;
    }

    return aroma_event_queue(event);
}

static void glps_mouse_move_callback(size_t window_id, double mouse_x, double mouse_y, void *data)
{
    (void)data;
    glps_activate_window(window_id);
#ifdef GLPS_USE_X11
    if (platform_ctx.window_resizing &&
        window_id == platform_ctx.resize_window_id)
    {
        glps_update_window_resize(window_id);
    }
    else if (platform_ctx.window_dragging &&
             window_id == platform_ctx.drag_window_id)
    {
        Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
        Window native_window = (Window)glps_wm_window_get_native_ptr(
            platform_ctx.wm, window_id);
        Window child;
        int root_x;
        int root_y;
        int win_x;
        int win_y;
        unsigned int mask;
        if (display && native_window &&
            XQueryPointer(display, native_window, &child, &child, &root_x,
                          &root_y, &win_x, &win_y, &mask))
        {
            XMoveWindow(display, native_window,
                        platform_ctx.drag_window_x +
                            root_x - platform_ctx.drag_start_root_x,
                        platform_ctx.drag_window_y +
                            root_y - platform_ctx.drag_start_root_y);
            XFlush(display);
            if (root_y <= 2 && !platform_ctx.window_maximized)
                glps_set_window_maximized(window_id, true);
        }
    }
#else
    (void)mouse_x;
    (void)mouse_y;
#endif
    bool moved = (mouse_x != window_mouse_x(window_id)) ||
                 (mouse_y != window_mouse_y(window_id));
    if (moved)
    {
        queue_mouse_event(window_id, EVENT_TYPE_MOUSE_MOVE, mouse_x, mouse_y, 0);
    }

    aroma_event_handle_pointer_move((int)mouse_x, (int)mouse_y,
                                    window_mouse_down(window_id));

    if (window_id < AROMA_MAX_WINDOWS)
    {
        platform_ctx.last_mouse_x[window_id] = mouse_x;
        platform_ctx.last_mouse_y[window_id] = mouse_y;
    }
}

static uint8_t glps_pointer_button(size_t window_id, bool state)
{
#ifdef GLPS_USE_X11
    if (platform_ctx.wm)
    {
        Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
        Window native_window = (Window)glps_wm_window_get_native_ptr(
            platform_ctx.wm, window_id);
        Window root;
        Window child;
        int root_x;
        int root_y;
        int win_x;
        int win_y;
        unsigned int mask;
        if (display && native_window &&
            XQueryPointer(display, native_window, &root, &child, &root_x,
                          &root_y, &win_x, &win_y, &mask))
        {
            if (state)
            {
                if (mask & Button3Mask)
                    return 3;
                if (mask & Button2Mask)
                    return 2;
                if (mask & Button1Mask)
                    return 1;
            }
            else if (window_id < AROMA_MAX_WINDOWS)
                return platform_ctx.mouse_button[window_id];
        }
    }
#else
    (void)window_id;
    (void)state;
#endif
    return 1;
}

static void glps_mouse_click_callback(size_t window_id, bool state, void *data)
{
    (void)data;
    glps_activate_window(window_id);

    if (window_id < AROMA_MAX_WINDOWS)
    {
        platform_ctx.mouse_button_down[window_id] = state;
        if (state)
            platform_ctx.mouse_button[window_id] =
                glps_pointer_button(window_id, true);
    }

#ifdef GLPS_USE_X11
    if (window_id < AROMA_MAX_WINDOWS)
    {
        if (state && !platform_ctx.window_resizing)
        {
            int edges = glps_window_resize_edges_at(
                window_id, (int)window_mouse_x(window_id),
                (int)window_mouse_y(window_id));
            if (edges && glps_begin_window_resize(window_id, edges))
            {
                platform_ctx.mouse_button_down[window_id] = false;
                return;
            }
        }
        if (platform_ctx.window_resizing &&
            window_id == platform_ctx.resize_window_id)
        {
            if (!state)
            {
                glps_end_window_resize();
                platform_ctx.mouse_button_down[window_id] = false;
            }
            return;
        }
    }
#endif

    AromaEventType type = state ? EVENT_TYPE_MOUSE_CLICK : EVENT_TYPE_MOUSE_RELEASE;
    queue_mouse_event(window_id, type, window_mouse_x(window_id),
                      window_mouse_y(window_id),
                      window_id < AROMA_MAX_WINDOWS
                          ? platform_ctx.mouse_button[window_id]
                          : 1);

    if (!state)
    {
        platform_ctx.window_dragging = false;
        platform_ctx.drag_window_id = (size_t)-1;
        aroma_event_handle_pointer_move((int)window_mouse_x(window_id),
                                        (int)window_mouse_y(window_id), false);
    }
}
static void glps_keyboard_callback(size_t window_id, bool state, const char *value,
                                   unsigned long keycode, void *data)
{
    (void)data;
    glps_activate_window(window_id);

    /* GLPS on Windows reports MapVirtualKey() scan codes rather than X11 /
     * evdev key codes.  Recognize both layouts so Ctrl/Shift/Alt shortcuts
     * and Caps Lock work there too. */
#ifdef _WIN32
    bool key_ctrl = keycode == 29 || keycode == 37 || keycode == 105;
    bool key_shift = keycode == 42 || keycode == 54 ||
                     keycode == 50 || keycode == 62;
    bool key_alt = keycode == 56 || keycode == 60 ||
                   keycode == 64 || keycode == 108;
    bool key_caps = keycode == 58 || keycode == 66 || keycode == 0xFFE5;
#else
    bool key_ctrl = keycode == 37 || keycode == 105;
    bool key_shift = keycode == 50 || keycode == 62;
    bool key_alt = keycode == 64 || keycode == 108;
    bool key_caps = keycode == 0xFFE5 || keycode == 66;
#endif

    if (!state)
    {
        if (key_ctrl)
        {
            platform_ctx.ctrl_active = false;
        }
        if (key_shift)
        {
            platform_ctx.shift_active = false;
        }
        if (key_alt)
        {
            platform_ctx.alt_active = false;
        }
        return;
    }

    if (key_caps)
    {
        platform_ctx.capslock_active = !platform_ctx.capslock_active;

        uint16_t modifiers = 0;
        if (platform_ctx.capslock_active)
            modifiers |= AROMA_KEY_MOD_CAPSLOCK;
        if (platform_ctx.ctrl_active)
            modifiers |= AROMA_KEY_MOD_CTRL;

        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFFE5, modifiers);
        return;
    }

    if (key_ctrl)
    {
        platform_ctx.ctrl_active = true;
        return;
    }

    if (key_shift)
    {
        platform_ctx.shift_active = true;
        return;
    }

    if (key_alt)
    {
        platform_ctx.alt_active = true;
        return;
    }

    uint16_t modifiers = 0;
    if (platform_ctx.capslock_active)
        modifiers |= AROMA_KEY_MOD_CAPSLOCK;
    if (platform_ctx.ctrl_active)
        modifiers |= AROMA_KEY_MOD_CTRL;
    if (platform_ctx.shift_active)
        modifiers |= AROMA_KEY_MOD_SHIFT;
    if (platform_ctx.alt_active)
        modifiers |= AROMA_KEY_MOD_ALT;

    if (value && value[0] != '\0')
    {
        if (strcmp(value, "Escape") == 0)
        {

            if (aroma_ui_handle_back_press())
                return;
            queue_key_event(EVENT_TYPE_KEY_PRESS, 27, modifiers);
            return;
        }
        if (strcmp(value, "Left") == 0 || strcmp(value, "ArrowLeft") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF51, modifiers);
            return;
        }
        if (strcmp(value, "Right") == 0 || strcmp(value, "ArrowRight") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF53, modifiers);
            return;
        }
        if (strcmp(value, "Up") == 0 || strcmp(value, "ArrowUp") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF52, modifiers);
            return;
        }
        if (strcmp(value, "Down") == 0 || strcmp(value, "ArrowDown") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF54, modifiers);
            return;
        }
        if (strcmp(value, "Home") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF50, modifiers);
            return;
        }
        if (strcmp(value, "End") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF57, modifiers);
            return;
        }
        if (strcmp(value, "Delete") == 0 || strcmp(value, "Del") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFFFF, modifiers);
            return;
        }
        if (strcmp(value, "Backspace") == 0)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 8, modifiers);
            return;
        }
        if (strcmp(value, "Return") == 0 || strcmp(value, "Enter") == 0 || keycode == 0xFF0D)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, 10, modifiers);
            return;
        }

        /* Wayland reports non-printable keys by their xkb keysym name (the
         * keycode argument is an evdev scancode, not a keysym), so map the
         * names used by the event API. */
        static const struct
        {
            const char *name;
            uint32_t key;
        } named_keys[] = {
            {"Page_Up", 0xFF55},   {"PageUp", 0xFF55},
            {"Prior", 0xFF55},     {"Page_Down", 0xFF56},
            {"PageDown", 0xFF56},  {"Next", 0xFF56},
            {"F1", 0xFFBE},        {"F2", 0xFFBF},
            {"F3", 0xFFC0},        {"F4", 0xFFC1},
            {"F5", 0xFFC2},        {"F6", 0xFFC3},
            {"F7", 0xFFC4},        {"F8", 0xFFC5},
            {"F9", 0xFFC6},        {"F10", 0xFFC7},
            {"F11", 0xFFC8},       {"F12", 0xFFC9},
            {"Tab", 9},            {"ISO_Left_Tab", 9},
            {"BackSpace", 8},      {"KP_Enter", 10},
            {"Insert", 0xFF63},    {"KP_Insert", 0xFF63},
            {"KP_Delete", 0xFFFF}, {"KP_Home", 0xFF50},
            {"KP_End", 0xFF57},    {"KP_Left", 0xFF51},
            {"KP_Right", 0xFF53},  {"KP_Up", 0xFF52},
            {"KP_Down", 0xFF54},   {"KP_Prior", 0xFF55},
            {"KP_Page_Up", 0xFF55}, {"KP_Next", 0xFF56},
            {"KP_Page_Down", 0xFF56},
        };
        for (size_t i = 0; i < sizeof(named_keys) / sizeof(named_keys[0]); i++)
        {
            if (strcmp(value, named_keys[i].name) == 0)
            {
                queue_key_event(EVENT_TYPE_KEY_PRESS, named_keys[i].key,
                                modifiers);
                return;
            }
        }
    }

    /* X11 hands us a physical KeyCode for non-printable keys.  Wayland uses
     * evdev scancodes, but GLPS offsets them by 8 so these common keycodes
     * match on both backends.  Without this map F5/F7/F11/F12 never reach the
     * event API on X11.
     *
     * Windows uses MapVirtualKey() scan codes, which collide with printable
     * letter/number keys (for example scan code 36 is J, not Enter), so none
     * of these X11/Wayland fallbacks may run there. */
#ifndef _WIN32
    static const struct
    {
        unsigned long keycode;
        uint32_t key;
    } physical_keys[] = {
        {67, 0xFFBE}, {68, 0xFFBF}, {69, 0xFFC0}, {70, 0xFFC1},
        {71, 0xFFC2}, {72, 0xFFC3}, {73, 0xFFC4}, {74, 0xFFC5},
        {75, 0xFFC6}, {76, 0xFFC7}, {95, 0xFFC8}, {96, 0xFFC9},
        {86, 0xFFAB}, {82, 0xFFAD}, {90, 0xFFB0},
    };
    for (size_t i = 0; i < sizeof(physical_keys) / sizeof(physical_keys[0]);
         i++)
    {
        if (keycode == physical_keys[i].keycode)
        {
            queue_key_event(EVENT_TYPE_KEY_PRESS, physical_keys[i].key,
                            modifiers);
            return;
        }
    }

    /* Fallback: use X11 keycode (KeySym) when string name is empty,
     * which happens for non-printable keys (arrows, etc.) on X11. */
    if (keycode == 0xFF1B || keycode == 9)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 27, modifiers);
        return;
    }
    if (keycode == 0xFF51 || keycode == 113)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF51, modifiers);
        return;
    }
    if (keycode == 0xFF53 || keycode == 114)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF53, modifiers);
        return;
    }
    if (keycode == 0xFF52 || keycode == 111)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF52, modifiers);
        return;
    }
    if (keycode == 0xFF54 || keycode == 116)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF54, modifiers);
        return;
    }
    if (keycode == 0xFF50 || keycode == 110)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF50, modifiers);
        return;
    }
    if (keycode == 0xFF57 || keycode == 115)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFF57, modifiers);
        return;
    }
    if (keycode == 0xFF08 || keycode == 22 || keycode == 8)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 8, modifiers);
        return;
    }
    if (keycode == 0xFFFF || keycode == 119 || keycode == 127)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 0xFFFF, modifiers);
        return;
    }
    /* Return/Enter: X11 reports either the keysym (0xFF0D) or the raw
     * keycode (typically 36) when the printable string is empty. */
    if (keycode == 0xFF0D || keycode == 36)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, 10, modifiers);
        return;
    }

    /* Function keys arrive as X11 keysyms on platforms where the printable
     * string is empty.  Forward them so application-level shortcuts work. */
    if (keycode >= 0xFFBE && keycode <= 0xFFC9)
    {
        queue_key_event(EVENT_TYPE_KEY_PRESS, (uint32_t)keycode, modifiers);
        return;
    }
#endif

    if (value && value[0] != '\0')
    {
        uint32_t key_value = (unsigned char)value[0];

        if (strlen(value) == 1)
        {
#ifndef _WIN32
            if (platform_ctx.capslock_active)
            {
                if (key_value >= 'a' && key_value <= 'z')
                {
                    key_value = key_value - 'a' + 'A';
                }
            }

            if (platform_ctx.ctrl_active)
            {
                if (key_value >= 'a' && key_value <= 'z')
                {
                    key_value = key_value - 'a' + 1;
                }
                else if (key_value >= 'A' && key_value <= 'Z')
                {
                    key_value = key_value - 'A' + 1;
                }
            }
#else
            /* ToUnicode() already applies Caps Lock, Shift and Ctrl on
             * Windows.  AltGr is reported as Ctrl+Alt; a printable character
             * arriving while Ctrl is physically held is AltGr text, so send
             * it without the synthetic Ctrl/Alt chord. */
            if (key_value >= 32 && platform_ctx.ctrl_active &&
                (GetKeyState(VK_RMENU) & 0x8000) != 0)
            {
                modifiers &= (uint16_t)~(AROMA_KEY_MOD_CTRL |
                                          AROMA_KEY_MOD_ALT);
            }
#endif
            queue_key_event(EVENT_TYPE_KEY_PRESS, key_value, modifiers);
        }
    }
}

static void glps_scroll_callback(size_t window_id, GLPS_SCROLL_AXES axe,
                                 GLPS_SCROLL_SOURCE source, double value,
                                 int discrete, bool is_stopped, void *data)
{
    (void)source;
    (void)discrete;
    (void)is_stopped;
    (void)data;
    glps_activate_window(window_id);

    if (value == 0)
        return;

    float scroll_x = (axe == GLPS_SCROLL_H_AXIS) ? (float)value : 0.0f;
    float scroll_y = (axe == GLPS_SCROLL_V_AXIS) ? (float)value : 0.0f;

    int mx = (int)window_mouse_x(window_id);
    int my = (int)window_mouse_y(window_id);

    AromaNode *root = aroma_ui_window_root_for_id(window_id);
    if (!root)
        root = aroma_event_get_root();
    if (!root)
        return;

    AromaNode *target = aroma_event_hit_test(root, mx, my);
    uint64_t node_id = target ? target->node_id : root->node_id;

    uint16_t modifiers = 0;
    if (platform_ctx.capslock_active)
        modifiers |= AROMA_KEY_MOD_CAPSLOCK;
    if (platform_ctx.ctrl_active)
        modifiers |= AROMA_KEY_MOD_CTRL;
    if (platform_ctx.shift_active)
        modifiers |= AROMA_KEY_MOD_SHIFT;
    if (platform_ctx.alt_active)
        modifiers |= AROMA_KEY_MOD_ALT;

    AromaEvent *ev = aroma_event_create_scroll_ex(node_id, mx, my, scroll_x,
                                                  scroll_y, modifiers);
    if (ev)
        aroma_event_queue(ev);
}

static void glps_touch_callback(size_t window_id, int id, double touch_x,
                                double touch_y, bool state, double major,
                                double minor, double orientation, void *data)
{
    (void)id;
    (void)major;
    (void)minor;
    (void)orientation;
    (void)data;
    glps_activate_window(window_id);

    bool moved = (touch_x != window_mouse_x(window_id)) ||
                 (touch_y != window_mouse_y(window_id));
    bool down = window_mouse_down(window_id);

    if (window_id < AROMA_MAX_WINDOWS)
    {
        platform_ctx.last_mouse_x[window_id] = touch_x;
        platform_ctx.last_mouse_y[window_id] = touch_y;
    }

    if (state)
    {
        if (!down)
        {
            if (window_id < AROMA_MAX_WINDOWS)
                platform_ctx.mouse_button_down[window_id] = true;
            queue_mouse_event(window_id, EVENT_TYPE_MOUSE_CLICK, touch_x, touch_y, 0);
            aroma_event_handle_pointer_move((int)touch_x, (int)touch_y, true);
        }
        else if (moved)
        {
            aroma_event_handle_touch(id, (int)touch_x, (int)touch_y, 1);
            queue_mouse_event(window_id, EVENT_TYPE_MOUSE_MOVE, touch_x, touch_y, 0);
            aroma_event_handle_pointer_move((int)touch_x, (int)touch_y, true);
        }
        else
        {
            aroma_event_handle_touch(id, (int)touch_x, (int)touch_y, 1);
        }
    }
    else
    {
        if (window_id < AROMA_MAX_WINDOWS)
            platform_ctx.mouse_button_down[window_id] = false;
        queue_mouse_event(window_id, EVENT_TYPE_MOUSE_RELEASE, touch_x, touch_y, 0);
        aroma_event_handle_pointer_move((int)touch_x, (int)touch_y, false);
    }
}

static bool ensure_glps_initialized(void)
{
    if (platform_ctx.glps_initialized)
        return true;

#ifdef GLPS_USE_X11
    /* Mesa can infer Wayland from the desktop session even though GLPS uses X11. */
    if (setenv("EGL_PLATFORM", "x11", 1) != 0)
    {
        LOG_CRITICAL("Failed to select the X11 EGL platform");
        return false;
    }
#endif

    platform_ctx.wm = glps_wm_init();
    if (!platform_ctx.wm)
    {
        LOG_CRITICAL("Failed to initialize GLPS' window manager");
        return false;
    }

    glps_wm_set_mouse_move_callback(platform_ctx.wm, glps_mouse_move_callback, NULL);
    glps_wm_set_mouse_click_callback(platform_ctx.wm, glps_mouse_click_callback, NULL);
    glps_wm_set_scroll_callback(platform_ctx.wm, glps_scroll_callback, NULL);
    glps_wm_set_keyboard_callback(platform_ctx.wm, glps_keyboard_callback, NULL);
    glps_wm_set_touch_callback(platform_ctx.wm, glps_touch_callback, NULL);
    glps_wm_window_set_close_callback(platform_ctx.wm, glps_window_close_callback, NULL);

    if (platform_ctx.frame_update_callback)
    {
        glps_wm_window_set_frame_update_callback(platform_ctx.wm,
            platform_ctx.frame_update_callback,
            platform_ctx.frame_update_data);
    }

    platform_ctx.glps_initialized = true;
    platform_ctx.frame_rendered = false;

    return true;
}

int initialize()
{
    platform_ctx.frame_rendered = false;
    for (int i = 0; i < AROMA_MAX_WINDOWS; ++i)
    {
        platform_ctx.cursor_shape[i] = -1;
        platform_ctx.mapped_cursor[i] = -1;
    }
    return 1;
}

size_t create_window(const char *title, int x, int y, int width, int height)
{
    if (!ensure_glps_initialized())
        return 0;

    platform_ctx.window_closed = false;
    size_t window_id = glps_wm_window_create(platform_ctx.wm, title, x, y, width, height);
    if (window_id < AROMA_MAX_WINDOWS)
        platform_ctx.window_undecorated[window_id] = false;

    if (!platform_ctx.has_primary_window)
    {
        aroma_backend_abi.get_graphics_interface()->setup_shared_window_resources();
    }

    aroma_backend_abi.get_graphics_interface()->setup_separate_window_resources(window_id);

    if (!platform_ctx.has_primary_window)
    {
        platform_ctx.primary_window_id = window_id;
        platform_ctx.has_primary_window = true;
    }

    return window_id;
}

void make_context_current(size_t window_id)
{
    if (!ensure_glps_initialized())
        return;
    if (platform_ctx.window_closed)
        return;
    if (window_id >= glps_wm_get_window_count(platform_ctx.wm))
    {
        LOG_ERROR("make_context_current: window %zu no longer exists", window_id);
        return;
    }
    glps_wm_set_window_ctx_curr(platform_ctx.wm, window_id);
}

static void destroy_window(size_t window_id)
{
    if (!ensure_glps_initialized())
        return;

    if (window_id >= glps_wm_get_window_count(platform_ctx.wm))
        return;

    glps_wm_window_destroy(platform_ctx.wm, window_id);
    shift_window_input_state(window_id);

    /* GLPS renumbers remaining windows after destruction. */
    platform_ctx.primary_window_id = 0;
    platform_ctx.has_primary_window =
        glps_wm_get_window_count(platform_ctx.wm) > 0;
}

void get_window_size(size_t window_id, int *window_width, int *window_height)
{
    if (!ensure_glps_initialized())
        return;
    glps_wm_window_get_dimensions(platform_ctx.wm, window_id, window_width, window_height);
}

void set_window_update_callback(void (*callback)(size_t window_id, void *data), void *data)
{
    platform_ctx.frame_update_callback = callback;
    platform_ctx.frame_update_data = data;

    if (platform_ctx.glps_initialized && platform_ctx.wm)
    {
        glps_wm_window_set_frame_update_callback(platform_ctx.wm, callback, data);
    }
}

void request_window_update(size_t window_id)
{
    if (platform_ctx.window_closed)
        return;
    if (platform_ctx.frame_update_callback)
    {
        platform_ctx.frame_update_callback(window_id, platform_ctx.frame_update_data);
    }
}

bool run_event_loop()
{
    if (!platform_ctx.wm)
    {
        LOG_ERROR("Window manager not initialized. Cannot run event loop.");
        return false;
    }
    if (platform_ctx.window_closed)
        return false;

    size_t win_count = glps_wm_get_window_count(platform_ctx.wm);
    if (win_count == 0)
        return false;

    /* Serve clipboard selection requests on our own X11 connection. */
#ifdef GLPS_USE_X11
    glps_x11_clipboard_pump();
#endif

    /* glps_wm_should_close() calls wl_display_dispatch internally and can
     * return true transiently while a window swap is in progress (the old
     * window was just destroyed but a new one already exists in GLPS).
     * Only honour it when no windows are actually alive any more. */
#ifdef GLPS_USE_WIN32
    if (glps_wm_should_close(platform_ctx.wm))
        return false;
#else
    if (glps_wm_should_close(platform_ctx.wm) && win_count == 0)
        return false;
#endif

    return true;
}

void swap_buffers(size_t window_id)
{

    if (platform_ctx.window_closed)
        return;
#ifdef AROMA_HAS_VULKAN

    AromaGraphicsBackendType type = aroma_backend_abi.get_graphics_backend_type
                                        ? aroma_backend_abi.get_graphics_backend_type()
                                        : GRAPHICS_BACKEND_GLES3;
    if (type == GRAPHICS_BACKEND_VULKAN)
    {
        AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
        if (gfx && gfx->graphics_flush)
            gfx->graphics_flush();
        return;
    }
#endif
    glps_wm_swap_buffers(platform_ctx.wm, window_id);
}

static void aroma_glps_shutdown(void)
{
#ifdef GLPS_USE_X11
    glps_x11_clipboard_shutdown();
#endif
    if (!platform_ctx.wm)
    {
        LOG_ERROR("Window manager not initialized. Cannot shutdown.");
        return;
    }

#ifndef GLPS_USE_WIN32
    size_t window_count = glps_wm_get_window_count(platform_ctx.wm);
    if (window_count == 0)
    {
        LOG_WARNING("TODO: Window manager has no active windows; skipping GLPS destroy to avoid shutdown crash.");
        platform_ctx.wm = NULL;
        platform_ctx.primary_window_id = 0;
        platform_ctx.has_primary_window = false;
        platform_ctx.glps_initialized = false;
        platform_ctx.window_closed = false;
        return;
    }
#endif

#ifdef GLPS_USE_X11
    if (platform_ctx.wm)
    {
        Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
        if (display)
        {
            for (int i = 0; i < AROMA_CURSOR_COUNT; ++i)
            {
                if (platform_ctx.x11_cursors[i])
                {
                    XFreeCursor(display, platform_ctx.x11_cursors[i]);
                    platform_ctx.x11_cursors[i] = 0;
                }
            }
        }
    }
#endif

    glps_wm_destroy(platform_ctx.wm);
    platform_ctx.wm = NULL;
    platform_ctx.primary_window_id = 0;
    platform_ctx.has_primary_window = false;
    platform_ctx.glps_initialized = false;
    platform_ctx.window_closed = false;
}

#ifdef AROMA_HAS_VULKAN
static bool glps_create_vulkan_surface(size_t window_id, void *vk_instance, void **vk_surface_out)
{
    if (!platform_ctx.wm || !vk_instance || !vk_surface_out)
        return false;
}

static const char *glps_vulkan_extensions[] = {
    "VK_KHR_surface",
#if defined(GLPS_USE_WAYLAND)
    "VK_KHR_wayland_surface",
#elif defined(GLPS_USE_X11)
    "VK_KHR_xlib_surface",
#endif
};

static const char **glps_get_vulkan_instance_extensions(uint32_t *count_out)
{
    *count_out = sizeof(glps_vulkan_extensions) / sizeof(glps_vulkan_extensions[0]);
    return glps_vulkan_extensions;
}
#endif

static void *glps_get_native_window_ptr(size_t window_id)
{
    if (!ensure_glps_initialized())
        return NULL;
    return glps_wm_window_get_native_ptr(platform_ctx.wm, window_id);
}

static void *glps_get_display()
{
    if (!ensure_glps_initialized())
        return NULL;
    return glps_wm_get_display(platform_ctx.wm);
}

#ifdef GLPS_USE_X11
/* GLPS's X11 clipboard only uses CUT_BUFFER0, which modern toolkits do not
 * read or write.  Keep a tiny private X11 connection for the CLIPBOARD
 * selection so copy/paste works with browsers, editors, and terminals too. */
static Display *g_clip_display = NULL;
static Window g_clip_window = None;
static Atom g_clip_clipboard = None;
static Atom g_clip_utf8 = None;
static Atom g_clip_targets = None;
static Atom g_clip_text_plain = None;
static char *g_clip_text = NULL;
static size_t g_clip_text_len = 0;

static void glps_x11_clipboard_clear_text(void)
{
    free(g_clip_text);
    g_clip_text = NULL;
    g_clip_text_len = 0;
}

static bool glps_x11_clipboard_init(void)
{
    if (g_clip_display)
        return true;
    Display *display = XOpenDisplay(NULL);
    if (!display)
        return false;
    g_clip_clipboard = XInternAtom(display, "CLIPBOARD", False);
    g_clip_utf8 = XInternAtom(display, "UTF8_STRING", False);
    g_clip_targets = XInternAtom(display, "TARGETS", False);
    g_clip_text_plain =
        XInternAtom(display, "text/plain;charset=utf-8", False);
    g_clip_window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0,
                                        0, 1, 1, 0, 0, 0);
    if (g_clip_window == None) {
        XCloseDisplay(display);
        return false;
    }
    g_clip_display = display;
    return true;
}

static void glps_x11_clipboard_handle_request(
    const XSelectionRequestEvent *request)
{
    if (!g_clip_display || !request || request->requestor == None)
        return;
    Display *display = g_clip_display;
    XSelectionEvent reply;
    memset(&reply, 0, sizeof(reply));
    reply.type = SelectionNotify;
    reply.display = request->display;
    reply.requestor = request->requestor;
    reply.selection = request->selection;
    reply.target = request->target;
    reply.time = request->time;
    reply.property = None;

    Atom property =
        request->property != None ? request->property : request->target;
    if (request->selection == g_clip_clipboard && request->target != None) {
        if (request->target == g_clip_targets) {
            Atom supported[4] = {g_clip_targets, g_clip_utf8, XA_STRING,
                                 g_clip_text_plain};
            XChangeProperty(display, request->requestor, property, XA_ATOM, 32,
                            PropModeReplace, (unsigned char *)supported, 4);
            reply.property = property;
        } else if (g_clip_text &&
                   (request->target == g_clip_utf8 ||
                    request->target == g_clip_text_plain ||
                    request->target == XA_STRING)) {
            Atom type = request->target == XA_STRING ? XA_STRING : g_clip_utf8;
            XChangeProperty(display, request->requestor, property, type, 8,
                            PropModeReplace, (unsigned char *)g_clip_text,
                            (int)g_clip_text_len);
            reply.property = property;
        }
    }
    XSendEvent(display, request->requestor, False, NoEventMask,
               (XEvent *)&reply);
    XFlush(display);
}

static void glps_x11_clipboard_pump(void)
{
    if (!g_clip_display)
        return;
    while (XPending(g_clip_display) > 0) {
        XEvent event;
        XNextEvent(g_clip_display, &event);
        if (event.type == SelectionRequest) {
            glps_x11_clipboard_handle_request(&event.xselectionrequest);
        } else if (event.type == SelectionClear &&
                   event.xselectionclear.window == g_clip_window &&
                   event.xselectionclear.selection == g_clip_clipboard) {
            glps_x11_clipboard_clear_text();
        }
    }
}

static bool glps_x11_clipboard_get_cut_buffer(char *buffer,
                                              size_t buffer_size)
{
    Display *display = g_clip_display;
    Atom cut_buffer = XInternAtom(display, "CUT_BUFFER0", False);
    if (cut_buffer == None)
        return false;
    Atom type = None;
    int format = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *prop = NULL;
    if (XGetWindowProperty(display, DefaultRootWindow(display), cut_buffer, 0,
                           (long)((buffer_size + 3) / 4), False,
                           AnyPropertyType, &type, &format, &nitems,
                           &bytes_after, &prop) != Success ||
        !prop)
        return false;
    bool ok = false;
    if (format == 8 && nitems > 0) {
        size_t copy = (size_t)nitems < buffer_size - 1 ? (size_t)nitems
                                                       : buffer_size - 1;
        memcpy(buffer, prop, copy);
        buffer[copy] = '\0';
        ok = copy > 0;
    }
    XFree(prop);
    return ok;
}

/* Returns true when the owner answered (even with empty text). */
static bool glps_x11_clipboard_request(Atom target, char *buffer,
                                       size_t buffer_size)
{
    Display *display = g_clip_display;
    Atom property = g_clip_clipboard;
    XDeleteProperty(display, g_clip_window, property);
    XConvertSelection(display, g_clip_clipboard, target, property,
                      g_clip_window, CurrentTime);
    XFlush(display);
    for (int attempt = 0; attempt < 300; ++attempt) {
        while (XPending(display) > 0) {
            XEvent event;
            XNextEvent(display, &event);
            if (event.type == SelectionRequest) {
                glps_x11_clipboard_handle_request(&event.xselectionrequest);
            } else if (event.type == SelectionNotify &&
                       event.xselection.requestor == g_clip_window &&
                       event.xselection.selection == g_clip_clipboard &&
                       event.xselection.target == target) {
                if (event.xselection.property == None)
                    return false;
                Atom type = None;
                int format = 0;
                unsigned long nitems = 0, bytes_after = 0;
                unsigned char *prop = NULL;
                if (XGetWindowProperty(
                        display, g_clip_window, event.xselection.property, 0,
                        (long)((buffer_size + 3) / 4), False, AnyPropertyType,
                        &type, &format, &nitems, &bytes_after,
                        &prop) == Success &&
                    prop) {
                    if (format == 8 && nitems > 0) {
                        size_t copy =
                            (size_t)nitems < buffer_size - 1
                                ? (size_t)nitems
                                : buffer_size - 1;
                        memcpy(buffer, prop, copy);
                        buffer[copy] = '\0';
                    }
                    XFree(prop);
                }
                XDeleteProperty(display, g_clip_window,
                                event.xselection.property);
                return true;
            }
        }
        struct timespec pause = {0, 1000000}; /* 1 ms */
        nanosleep(&pause, NULL);
    }
    return false;
}

static void glps_x11_clipboard_shutdown(void)
{
    if (g_clip_display) {
        if (g_clip_window != None) {
            if (XGetSelectionOwner(g_clip_display, g_clip_clipboard) ==
                g_clip_window)
                XSetSelectionOwner(g_clip_display, g_clip_clipboard, None,
                                   CurrentTime);
            XDestroyWindow(g_clip_display, g_clip_window);
            XSync(g_clip_display, False);
        }
        XCloseDisplay(g_clip_display);
    }
    g_clip_display = NULL;
    g_clip_window = None;
    g_clip_clipboard = None;
    g_clip_utf8 = None;
    g_clip_targets = None;
    g_clip_text_plain = None;
    glps_x11_clipboard_clear_text();
}
#endif

static void glps_set_clipboard_text(const char *text)
{
    if (!platform_ctx.wm || !text)
        return;
#ifdef GLPS_USE_X11
    if (glps_x11_clipboard_init()) {
        glps_x11_clipboard_pump();
        size_t len = strlen(text);
        char *copy = (char *)malloc(len + 1);
        if (!copy)
            return;
        memcpy(copy, text, len + 1);
        glps_x11_clipboard_clear_text();
        g_clip_text = copy;
        g_clip_text_len = len;
        XSetSelectionOwner(g_clip_display, g_clip_clipboard, g_clip_window,
                           CurrentTime);
        XStoreBytes(g_clip_display, text, (int)len);
        XSync(g_clip_display, False);
        return;
    }
#endif
    glps_wm_attach_to_clipboard(platform_ctx.wm, "text/plain", (char *)text);
}

static bool glps_get_clipboard_text(char *buffer, size_t buffer_size)
{
    if (!platform_ctx.wm || !buffer || buffer_size == 0)
        return false;
    buffer[0] = '\0';
#ifdef GLPS_USE_X11
    if (glps_x11_clipboard_init()) {
        Display *display = g_clip_display;
        glps_x11_clipboard_pump();
        Atom owner = XGetSelectionOwner(display, g_clip_clipboard);
        if (owner == None)
            return glps_x11_clipboard_get_cut_buffer(buffer, buffer_size);
        if (owner == g_clip_window && g_clip_text) {
            size_t copy = g_clip_text_len < buffer_size - 1
                              ? g_clip_text_len
                              : buffer_size - 1;
            memcpy(buffer, g_clip_text, copy);
            buffer[copy] = '\0';
            return buffer[0] != '\0';
        }
        if (!glps_x11_clipboard_request(g_clip_utf8, buffer, buffer_size))
            glps_x11_clipboard_request(XA_STRING, buffer, buffer_size);
        return buffer[0] != '\0';
    }
#endif
    glps_wm_get_from_clipboard(platform_ctx.wm, buffer, buffer_size);
    return buffer[0] != '\0';
}

static void glps_set_window_opacity(size_t window_id, float opacity)
{
    if (!platform_ctx.wm)
        return;
    glps_wm_set_window_opacity(platform_ctx.wm, window_id, opacity);
}

static void glps_set_window_decorated(size_t window_id, bool decorated)
{
    if (!platform_ctx.wm)
        return;
    if (window_id < AROMA_MAX_WINDOWS)
    {
        platform_ctx.window_undecorated[window_id] = !decorated;
        if (decorated && platform_ctx.window_resizing &&
            platform_ctx.resize_window_id == window_id)
            glps_end_window_resize();
    }
#ifdef GLPS_USE_X11
    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (display && native_window)
    {
        Atom hints_atom = XInternAtom(display, "_MOTIF_WM_HINTS", False);
        struct
        {
            unsigned long flags;
            unsigned long functions;
            unsigned long decorations;
            long input_mode;
            unsigned long status;
        } hints = {2, 0, decorated ? 1UL : 0UL, 0, 0};
        XChangeProperty(display, native_window, hints_atom, hints_atom, 32,
                        PropModeReplace, (unsigned char *)&hints, 5);
        XFlush(display);
        return;
    }
#endif
    glps_wm_toggle_window_decorations(platform_ctx.wm, decorated, window_id);
}

static void glps_begin_window_drag(size_t window_id)
{
    if (!platform_ctx.wm)
        return;
    platform_ctx.window_dragging = true;
    platform_ctx.drag_window_id = window_id;
#ifdef GLPS_USE_X11
    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (display && native_window)
    {
        Window child;
        int root_x;
        int root_y;
        int win_x;
        int win_y;
        unsigned int mask;
        XWindowAttributes attributes;
        if (XGetWindowAttributes(display, native_window, &attributes) &&
            XQueryPointer(display, native_window, &child, &child, &root_x,
                          &root_y, &win_x, &win_y, &mask))
        {
            (void)attributes;
            Window root = DefaultRootWindow(display);
            XTranslateCoordinates(display, native_window, root, 0, 0, &win_x,
                                  &win_y, &child);
            platform_ctx.drag_start_root_x = root_x;
            platform_ctx.drag_start_root_y = root_y;
            platform_ctx.drag_window_x = win_x;
            platform_ctx.drag_window_y = win_y;
        }
    }
#endif
}

static void glps_set_window_maximized(size_t window_id, bool maximized)
{
#ifdef GLPS_USE_X11
    if (!platform_ctx.wm)
        return;
    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (!display || !native_window)
        return;

    Atom wm_state = XInternAtom(display, "_NET_WM_STATE", False);
    Atom maximized_h = XInternAtom(display, "_NET_WM_STATE_MAXIMIZED_HORZ",
                                   False);
    Atom maximized_v = XInternAtom(display, "_NET_WM_STATE_MAXIMIZED_VERT",
                                   False);
    Window root = DefaultRootWindow(display);
    XEvent event;
    memset(&event, 0, sizeof(event));
    event.xclient.type = ClientMessage;
    event.xclient.message_type = wm_state;
    event.xclient.display = display;
    event.xclient.window = native_window;
    event.xclient.format = 32;
    event.xclient.data.l[0] = maximized ? 1 : 0;
    event.xclient.data.l[1] = (long)maximized_h;
    event.xclient.data.l[2] = (long)maximized_v;
    event.xclient.data.l[3] = 1;
    XSendEvent(display, root, False,
                SubstructureRedirectMask | SubstructureNotifyMask, &event);
    platform_ctx.window_maximized = maximized;
    XFlush(display);
#else
    (void)window_id;
    (void)maximized;
#endif
}

static void glps_toggle_window_maximized(size_t window_id)
{
    glps_set_window_maximized(window_id, !platform_ctx.window_maximized);
}

static void glps_set_window_minimized(size_t window_id, bool minimized)
{
#ifdef GLPS_USE_X11
    if (!platform_ctx.wm)
        return;
    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (!display || !native_window)
        return;
    if (minimized)
        XIconifyWindow(display, native_window, DefaultScreen(display));
    else
        XMapRaised(display, native_window);
    XFlush(display);
#else
    (void)window_id;
    (void)minimized;
#endif
}

static void glps_set_window_fullscreen(size_t window_id, bool fullscreen)
{
#ifdef GLPS_USE_X11
    if (!platform_ctx.wm)
        return;
    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (!display || !native_window)
        return;

    Atom wm_state = XInternAtom(display, "_NET_WM_STATE", False);
    Atom fullscreen_atom =
        XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False);
    Window root = DefaultRootWindow(display);
    XEvent event;
    memset(&event, 0, sizeof(event));
    event.xclient.type = ClientMessage;
    event.xclient.message_type = wm_state;
    event.xclient.display = display;
    event.xclient.window = native_window;
    event.xclient.format = 32;
    event.xclient.data.l[0] = fullscreen ? 1 : 0;
    event.xclient.data.l[1] = (long)fullscreen_atom;
    event.xclient.data.l[2] = 0;
    event.xclient.data.l[3] = 1;
    XSendEvent(display, root, False,
               SubstructureRedirectMask | SubstructureNotifyMask, &event);
    platform_ctx.window_fullscreen = fullscreen;
    XFlush(display);
#else
    (void)window_id;
    (void)fullscreen;
#endif
}

static int glps_cursor_mapped_shape(int shape)
{
    switch (shape)
    {
    case AROMA_CURSOR_IBEAM:
        return GLPS_CURSOR_IBEAM;
    case AROMA_CURSOR_HAND:
        return GLPS_CURSOR_HAND;
    case AROMA_CURSOR_CROSSHAIR:
        return GLPS_CURSOR_CROSSHAIR;
    case AROMA_CURSOR_MOVE:
        return GLPS_CURSOR_HAND;
    case AROMA_CURSOR_RESIZE_HORIZONTAL:
        return GLPS_CURSOR_HRESIZE;
    case AROMA_CURSOR_RESIZE_VERTICAL:
        return GLPS_CURSOR_VRESIZE;
    case AROMA_CURSOR_RESIZE_DIAGONAL_NWSE:
    case AROMA_CURSOR_RESIZE_DIAGONAL_NESW:
        return GLPS_CURSOR_HRESIZE;
    case AROMA_CURSOR_NOT_ALLOWED:
        return GLPS_CURSOR_NOT_ALLOWED;
    default:
        return GLPS_CURSOR_ARROW;
    }
}

static void glps_set_cursor(size_t window_id, int shape)
{
    if (!platform_ctx.wm)
        return;
    if (shape < 0 || shape >= AROMA_CURSOR_COUNT)
        shape = AROMA_CURSOR_ARROW;

    int mapped = glps_cursor_mapped_shape(shape);
    if (window_id < AROMA_MAX_WINDOWS &&
        platform_ctx.mapped_cursor[window_id] != mapped)
    {
        platform_ctx.mapped_cursor[window_id] = mapped;
        glps_wm_cursor_change(platform_ctx.wm, (GLPS_CURSOR_TYPE)mapped);
    }
    if (window_id < AROMA_MAX_WINDOWS)
        platform_ctx.cursor_shape[window_id] = shape;

#ifdef GLPS_USE_X11
    Display *display = (Display *)glps_wm_get_display(platform_ctx.wm);
    Window native_window = (Window)glps_wm_window_get_native_ptr(
        platform_ctx.wm, window_id);
    if (!display || !native_window)
        return;

    if (!platform_ctx.x11_cursors[shape])
    {
        unsigned int glyph;
        switch (shape)
        {
        case AROMA_CURSOR_IBEAM:
            glyph = XC_xterm;
            break;
        case AROMA_CURSOR_HAND:
            glyph = XC_hand2;
            break;
        case AROMA_CURSOR_CROSSHAIR:
            glyph = XC_crosshair;
            break;
        case AROMA_CURSOR_MOVE:
            glyph = XC_fleur;
            break;
        case AROMA_CURSOR_RESIZE_HORIZONTAL:
            glyph = XC_sb_h_double_arrow;
            break;
        case AROMA_CURSOR_RESIZE_VERTICAL:
            glyph = XC_sb_v_double_arrow;
            break;
        case AROMA_CURSOR_RESIZE_DIAGONAL_NWSE:
            glyph = XC_top_left_corner;
            break;
        case AROMA_CURSOR_RESIZE_DIAGONAL_NESW:
            glyph = XC_top_right_corner;
            break;
        case AROMA_CURSOR_NOT_ALLOWED:
            glyph = XC_pirate;
            break;
        default:
            glyph = XC_left_ptr;
            break;
        }
        platform_ctx.x11_cursors[shape] = XCreateFontCursor(display, glyph);
    }
    if (platform_ctx.x11_cursors[shape])
        XDefineCursor(display, native_window, platform_ctx.x11_cursors[shape]);
    else
        XUndefineCursor(display, native_window);
    XFlush(display);
#endif
}

AromaPlatformInterface aroma_platform_glps = {
    .initialize = initialize,
    .create_window = create_window,
    .destroy_window = destroy_window,
    .window_ids_shift_on_destroy = true,
    .make_context_current = make_context_current,
    .get_window_size = get_window_size,
    .set_window_update_callback = set_window_update_callback,
    .request_window_update = request_window_update,
    .run_event_loop = run_event_loop,
    .swap_buffers = swap_buffers,
    .shutdown = aroma_glps_shutdown,
    .set_android_app = NULL,
#ifdef AROMA_HAS_VULKAN
    .create_vulkan_surface = glps_create_vulkan_surface,
    .get_vulkan_instance_extensions = glps_get_vulkan_instance_extensions,
#else
    .create_vulkan_surface = NULL,
    .get_vulkan_instance_extensions = NULL,
#endif

    .get_native_window_ptr = glps_get_native_window_ptr,
    .get_native_display_ptr = glps_get_display,
    .set_clipboard_text = glps_set_clipboard_text,
    .get_clipboard_text = glps_get_clipboard_text,
    .set_window_opacity = glps_set_window_opacity,
#ifdef GLPS_USE_WIN32
    /* Windows uses the native title bar: custom chrome would duplicate it,
     * and GLPS' Win32 backend relies on native drag/resize/maximize. */
    .set_window_decorated = NULL,
#else
    .set_window_decorated = glps_set_window_decorated,
#endif
    .begin_window_drag = glps_begin_window_drag,
    .set_window_minimized = glps_set_window_minimized,
    .set_window_maximized = glps_set_window_maximized,
    .toggle_window_maximized = glps_toggle_window_maximized,
    .set_fullscreen = glps_set_window_fullscreen,
    .set_cursor = glps_set_cursor,
};

#endif