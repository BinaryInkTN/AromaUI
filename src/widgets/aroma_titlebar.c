#include "widgets/aroma_titlebar.h"

#include "aroma_ui.h"
#include "aroma_dp.h"
#include "aroma_time.h"
#include "aroma_ubuntu_font.h"
#include "core/aroma_event.h"
#include "core/aroma_logger.h"
#include "core/aroma_slab_alloc.h"
#include "backends/aroma_abi.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include "aroma_node.h"

#include <stdio.h>
#include <string.h>

#define TITLEBAR_CONTROL_WIDTH 36
#define TITLEBAR_TEXT_INSET 12
#define TITLEBAR_Z_INDEX 100000

typedef struct AromaTitleBar
{
    AromaRect rect;
    AromaFont *font;
    AromaNode *window_root; /* public window handle used by window controls */
    AromaWindow *window_data; /* widget payload holding the title */
    AromaNode *node;
    uint64_t last_click_ms;
    int hover_control; /* -1 none, 0 minimize, 1 maximize, 2 close */
} AromaTitleBar;

static AromaFont *s_titlebar_fallback_font = NULL;
static AromaFont *s_titlebar_font_override = NULL;

static void aroma_titlebar_draw(AromaNode *node, size_t window_id);

static AromaFont *titlebar_font(void)
{
    if (s_titlebar_font_override)
        return s_titlebar_font_override;
    if (!s_titlebar_fallback_font)
    {
        s_titlebar_fallback_font = aroma_font_create_from_memory(
            aroma_ubuntu_ttf, aroma_ubuntu_ttf_len, AROMA_DP_I(13));
    }
    return s_titlebar_fallback_font;
}

static int titlebar_control_at(const AromaTitleBar *bar, int x)
{
    if (!bar || bar->rect.width <= 0)
        return -1;

    int local_x = x - bar->rect.x;
    int right = bar->rect.width;
    if (local_x >= right - TITLEBAR_CONTROL_WIDTH)
        return 2;
    if (local_x >= right - TITLEBAR_CONTROL_WIDTH * 2)
        return 1;
    if (local_x >= right - TITLEBAR_CONTROL_WIDTH * 3)
        return 0;
    return -1;
}

static void titlebar_line(AromaGraphicsInterface *gfx, size_t window_id,
                          int x0, int y0, int x1, int y1, uint32_t color)
{
    if (!gfx)
        return;
    if (gfx->draw_line)
    {
        gfx->draw_line(window_id, x0, y0, x1, y1, color, 1.5f, true);
        return;
    }
    if (!gfx->fill_rectangle)
        return;

    /* Backends without line drawing still get a recognisable control. */
    int thickness = 2;
    if (y0 == y1)
    {
        gfx->fill_rectangle(window_id, x0, y0 - thickness / 2,
                            x1 - x0 + 1, thickness, color, false, 0.0f);
    }
    else if (x0 == x1)
    {
        gfx->fill_rectangle(window_id, x0 - thickness / 2, y0,
                            thickness, y1 - y0 + 1, color, false, 0.0f);
    }
    else
    {
        int steps = (x1 > x0 ? x1 - x0 : x0 - x1);
        if (steps < 1)
            steps = 1;
        for (int i = 0; i <= steps; i++)
        {
            int px = x0 + (x1 - x0) * i / steps;
            int py = y0 + (y1 - y0) * i / steps;
            gfx->fill_rectangle(window_id, px, py, thickness, thickness,
                                color, false, 0.0f);
        }
    }
}

static void titlebar_fit_text(AromaFont *font, const char *text, int max_width,
                              char *out, size_t out_size)
{
    if (!out || out_size == 0)
        return;
    out[0] = '\0';
    if (!text || !text[0])
        return;

    snprintf(out, out_size, "%s", text);
    if (!font || max_width <= 0)
        return;
    if (aroma_font_get_line_width(font, out) <= max_width)
        return;

    const char *ellipsis = "...";
    int ellipsis_width = aroma_font_get_line_width(font, ellipsis);
    size_t len = strlen(out);
    while (len > 0)
    {
        out[len] = '\0';
        if (aroma_font_get_line_width(font, out) + ellipsis_width <= max_width)
            break;
        len--;
    }
    if (len == 0)
    {
        out[0] = '\0';
        return;
    }
    strncat(out, ellipsis, out_size - strlen(out) - 1);
}

static void titlebar_draw_controls(AromaTitleBar *bar, size_t window_id,
                                   AromaGraphicsInterface *gfx,
                                   const AromaTheme *theme)
{
    int x = bar->rect.x;
    int y = bar->rect.y;
    int h = bar->rect.height;
    int w = bar->rect.width;
    int cy = y + h / 2;

    int close_x = x + w - TITLEBAR_CONTROL_WIDTH;
    int max_x = close_x - TITLEBAR_CONTROL_WIDTH;
    int min_x = max_x - TITLEBAR_CONTROL_WIDTH;

    uint32_t hover_fill = aroma_color_blend(theme->colors.surface,
                                            theme->colors.primary, 0.12f);
    uint32_t close_hover_fill = aroma_color_blend(theme->colors.surface,
                                                  theme->colors.error, 0.18f);

    if (gfx->fill_rectangle)
    {
        if (bar->hover_control == 0)
            gfx->fill_rectangle(window_id, min_x, y, TITLEBAR_CONTROL_WIDTH, h,
                                hover_fill, false, 0.0f);
        else if (bar->hover_control == 1)
            gfx->fill_rectangle(window_id, max_x, y, TITLEBAR_CONTROL_WIDTH, h,
                                hover_fill, false, 0.0f);
        else if (bar->hover_control == 2)
            gfx->fill_rectangle(window_id, close_x, y,
                                TITLEBAR_CONTROL_WIDTH, h, close_hover_fill,
                                false, 0.0f);
    }

    uint32_t normal = theme->colors.text_secondary;
    uint32_t active = theme->colors.text_primary;
    uint32_t close_color =
        bar->hover_control == 2 ? theme->colors.error : normal;

    /* Minimize */
    int cx = min_x + TITLEBAR_CONTROL_WIDTH / 2;
    titlebar_line(gfx, window_id, cx - 5, cy, cx + 5, cy,
                  bar->hover_control == 0 ? active : normal);

    /* Maximize */
    cx = max_x + TITLEBAR_CONTROL_WIDTH / 2;
    if (gfx->draw_hollow_rectangle)
    {
        gfx->draw_hollow_rectangle(window_id, cx - 5, cy - 5, 10, 10,
                                   bar->hover_control == 1 ? active : normal,
                                   1, false, 0.0f);
    }
    else
    {
        titlebar_line(gfx, window_id, cx - 5, cy - 5, cx + 5, cy - 5,
                      bar->hover_control == 1 ? active : normal);
        titlebar_line(gfx, window_id, cx - 5, cy + 5, cx + 5, cy + 5,
                      bar->hover_control == 1 ? active : normal);
        titlebar_line(gfx, window_id, cx - 5, cy - 5, cx - 5, cy + 5,
                      bar->hover_control == 1 ? active : normal);
        titlebar_line(gfx, window_id, cx + 5, cy - 5, cx + 5, cy + 5,
                      bar->hover_control == 1 ? active : normal);
    }

    /* Close */
    cx = close_x + TITLEBAR_CONTROL_WIDTH / 2;
    titlebar_line(gfx, window_id, cx - 4, cy - 4, cx + 4, cy + 4,
                  close_color);
    titlebar_line(gfx, window_id, cx - 4, cy + 4, cx + 4, cy - 4,
                  close_color);
}

static void aroma_titlebar_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTitleBar *bar = (AromaTitleBar *)node->node_widget_ptr;
    if (!bar || !bar->window_data)
        return;
    if (aroma_node_is_hidden(node))
        return;

    AromaRect *rect = aroma_node_get_rect(node);
    if (!rect || rect->width <= 0 || rect->height <= 0)
        return;
    bar->rect = *rect;

    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    AromaTheme theme = aroma_theme_get_global();
    gfx->fill_rectangle(window_id, rect->x, rect->y, rect->width,
                        rect->height, theme.colors.surface, false, 0.0f);
    gfx->fill_rectangle(window_id, rect->x,
                        rect->y + rect->height - 1, rect->width, 1,
                        theme.colors.border, false, 0.0f);

    titlebar_draw_controls(bar, window_id, gfx, &theme);

    AromaFont *font = bar->font ? bar->font : titlebar_font();
    if (font && gfx->render_text && bar->window_data->title[0])
    {
        int text_right = rect->x + rect->width -
                         TITLEBAR_CONTROL_WIDTH * 3 - 8;
        int max_width = text_right - (rect->x + TITLEBAR_TEXT_INSET);
        char text[AROMA_WINDOW_TITLE_MAX_LENGTH];
        titlebar_fit_text(font, bar->window_data->title, max_width, text,
                          sizeof(text));
        if (text[0])
        {
            int line_h = aroma_font_get_line_height(font);
            int text_y = rect->y + (rect->height - line_h) / 2;
            gfx->render_text(window_id, font, text,
                             rect->x + TITLEBAR_TEXT_INSET, text_y,
                             theme.colors.text_primary, 1.0f);
        }
    }
}

static bool titlebar_on_click(AromaEvent *event, void *user_data)
{
    AromaTitleBar *bar = (AromaTitleBar *)user_data;
    if (!event || !bar || !bar->window_root)
        return false;

    if (event->data.mouse.button != 1)
        return true;

    int control = titlebar_control_at(bar, event->data.mouse.x);
    if (control == 2)
    {
        aroma_ui_close_window((AromaWindow *)bar->window_root);
        return true;
    }
    if (control == 1)
    {
        aroma_ui_toggle_window_maximized((AromaWindow *)bar->window_root);
        return true;
    }
    if (control == 0)
    {
        aroma_ui_set_window_minimized((AromaWindow *)bar->window_root, true);
        return true;
    }

    uint64_t now = aroma_time_now_ms();
    if (bar->last_click_ms && now - bar->last_click_ms < 350)
    {
        bar->last_click_ms = 0;
        aroma_ui_toggle_window_maximized((AromaWindow *)bar->window_root);
    }
    else
    {
        bar->last_click_ms = now;
        aroma_ui_begin_window_drag((AromaWindow *)bar->window_root);
    }
    return true;
}

static bool titlebar_on_move(AromaEvent *event, void *user_data)
{
    AromaTitleBar *bar = (AromaTitleBar *)user_data;
    if (!event || !bar || !bar->node)
        return false;

    int control = titlebar_control_at(bar, event->data.mouse.x);
    if (control != bar->hover_control)
    {
        bar->hover_control = control;
        aroma_node_invalidate(bar->node);
    }
    return true;
}

static bool titlebar_on_exit(AromaEvent *event, void *user_data)
{
    (void)event;
    AromaTitleBar *bar = (AromaTitleBar *)user_data;
    if (bar && bar->node && bar->hover_control != -1)
    {
        bar->hover_control = -1;
        aroma_node_invalidate(bar->node);
    }
    return false;
}

AromaNode *aroma_titlebar_create(AromaNode *window_root, AromaWindow *window,
                                 int width)
{
    if (!window_root || !window || width <= 0)
        return NULL;

    AromaTitleBar *bar = (AromaTitleBar *)aroma_widget_alloc(sizeof(*bar));
    if (!bar)
        return NULL;

    /* Initialise the rect at its final position (outer y=0) so that the
     * hit-test and draw pass work correctly on the very first frame before
     * the resize callback has a chance to call aroma_titlebar_update(). */
    bar->rect = (AromaRect){0, 0, width, AROMA_TITLEBAR_HEIGHT};
    bar->font = NULL;
    bar->window_root = window_root;
    bar->window_data = window;
    bar->node = NULL;
    bar->last_click_ms = 0;
    bar->hover_control = -1;

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, window_root, bar);
    if (!node)
    {
        aroma_widget_free(bar);
        return NULL;
    }

    bar->node = node;
    window->titlebar_node = node;

    /* Prevent the layout pass from adding content_inset_top to the titlebar.
     * The bar lives in outer-window coordinates (y=0..AROMA_TITLEBAR_HEIGHT),
     * above the content area, so it must never be shifted down by layout. */
    aroma_layout_note_placed(node);

    aroma_node_set_draw_cb(node, aroma_titlebar_draw);
    aroma_node_set_z_index(node, TITLEBAR_Z_INDEX);

    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK,
                          titlebar_on_click, bar, 0);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE,
                          titlebar_on_move, bar, 0);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT,
                          titlebar_on_exit, bar, 0);

    aroma_node_invalidate(node);
    return node;
}

void aroma_titlebar_update(AromaNode *node, int width)
{
    if (!node || !node->node_widget_ptr || width <= 0)
        return;

    AromaRect *rect = aroma_node_get_rect(node);
    if (!rect)
        return;

    if (rect->x != 0 || rect->y != 0 || rect->width != width ||
        rect->height != AROMA_TITLEBAR_HEIGHT)
    {
        rect->x = 0;
        rect->y = 0;
        rect->width = width;
        rect->height = AROMA_TITLEBAR_HEIGHT;
        aroma_node_invalidate(node);
    }
}

void aroma_titlebar_set_font(AromaFont *font)
{
    s_titlebar_font_override = font;
    for (int i = 0; i < g_window_count; i++)
    {
        AromaNode *root = g_windows[i].root_node;
        if (!root || !root->node_widget_ptr)
            continue;
        AromaWindow *window = (AromaWindow *)root->node_widget_ptr;
        if (window->titlebar_node)
            aroma_node_invalidate(window->titlebar_node);
    }
}

void aroma_titlebar_shutdown(void)
{
    if (s_titlebar_fallback_font)
    {
        aroma_font_destroy(s_titlebar_fallback_font);
        s_titlebar_fallback_font = NULL;
    }
    s_titlebar_font_override = NULL;
}
