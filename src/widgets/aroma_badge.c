#include "widgets/aroma_badge.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <stdio.h>
#include <string.h>

typedef struct AromaBadge {
    AromaRect rect;
    int count;
    int max_count;
    bool dot;
    AromaFont *font;
    bool custom_colors;
    uint32_t background;
    uint32_t foreground;
    float pop;
    uint64_t last_ms;
    AromaM3Ticker ticker;
} AromaBadge;

static void badge_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBadge *badge = (AromaBadge *)node->node_widget_ptr;
    m3_ticker_cancel(&badge->ticker);
}

AromaNode *aroma_badge_create(AromaNode *parent, int x, int y, int count)
{
    if (!parent)
        return NULL;
    AromaBadge *badge = (AromaBadge *)aroma_widget_alloc(sizeof(AromaBadge));
    if (!badge)
        return NULL;
    memset(badge, 0, sizeof(*badge));
    badge->rect.x = m3_dp(x);
    badge->rect.y = m3_dp(y);
    badge->count = count;
    badge->max_count = 99;
    badge->dot = count <= 0;
    badge->pop = 1.0f;
    badge->last_ms = aroma_time_now_ms();
    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, badge);
    if (!node) {
        aroma_widget_free(badge);
        return NULL;
    }
    extern void aroma_badge_draw(AromaNode *node, size_t window_id);
    node->destroy_cb = badge_cleanup;
    aroma_node_set_draw_cb(node, aroma_badge_draw);
    aroma_node_invalidate(node);
    return node;
}

void aroma_badge_set_count(AromaNode *node, int count)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBadge *badge = (AromaBadge *)node->node_widget_ptr;
    if (badge->count != count && count > 0) {
        badge->pop = 0.0f;
        badge->last_ms = aroma_time_now_ms();
    }
    badge->count = count;
    badge->dot = count <= 0;
    aroma_node_invalidate(node);
}

int aroma_badge_get_count(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return 0;
    return ((AromaBadge *)node->node_widget_ptr)->count;
}

void aroma_badge_set_dot(AromaNode *node, bool dot)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBadge *badge = (AromaBadge *)node->node_widget_ptr;
    if (badge->dot != dot && dot) {
        badge->pop = 0.0f;
        badge->last_ms = aroma_time_now_ms();
    }
    badge->dot = dot;
    aroma_node_invalidate(node);
}

void aroma_badge_set_max(AromaNode *node, int max_count)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBadge *badge = (AromaBadge *)node->node_widget_ptr;
    badge->max_count = max_count;
    aroma_node_invalidate(node);
}

void aroma_badge_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaBadge *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_badge_set_colors(AromaNode *node, uint32_t background,
                            uint32_t foreground)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaBadge *badge = (AromaBadge *)node->node_widget_ptr;
    badge->custom_colors = true;
    badge->background = background;
    badge->foreground = foreground;
    aroma_node_invalidate(node);
}

void aroma_badge_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaBadge *badge = (AromaBadge *)node->node_widget_ptr;
    AromaTheme theme = m3_theme();
    AromaFont *font = badge->font ? badge->font : m3_default_font(node);
    uint32_t bg = badge->custom_colors ? badge->background : theme.colors.error;
    uint32_t fg = badge->custom_colors ? badge->foreground : m3_on_color(bg);

    float dt = m3_frame_dt(&badge->last_ms);
    bool animating = m3_approach(&badge->pop, 1.0f, dt, 16.0f);
    m3_ticker_set(&badge->ticker, node, animating);
    float pop = m3_ease_out_cubic(badge->pop);
    float pop_scale = 0.70f + 0.30f * pop;

    if (badge->dot) {
        int d = m3_dp(6);
        badge->rect.width = d;
        badge->rect.height = d;
        int sd = (int)(d * pop_scale + 0.5f);
        if (sd < m3_dp(3))
            sd = m3_dp(3);
        int sx = badge->rect.x + (d - sd) / 2;
        int sy = badge->rect.y + (d - sd) / 2;
        AromaGraphicsInterface *gfx =
            aroma_backend_abi.get_graphics_interface();
        if (gfx && gfx->fill_rectangle)
            gfx->fill_rectangle(window_id, sx, sy, sd, sd, bg, true,
                                sd * 0.5f);
        return;
    }

    if (badge->count <= 0) {
        badge->rect.width = 0;
        badge->rect.height = 0;
        return;
    }

    char label[32];
    if (badge->max_count > 0 && badge->count > badge->max_count)
        snprintf(label, sizeof(label), "%d+", badge->max_count);
    else
        snprintf(label, sizeof(label), "%d", badge->count);
    float scale = 0.72f;
    float text_w = m3_text_width(window_id, font, label, scale);
    int w = (int)(text_w + 0.5f) + m3_dp(8);
    int h = m3_dp(16);
    if (w < h)
        w = h;
    badge->rect.width = w;
    badge->rect.height = h;

    int sw = (int)(w * pop_scale + 0.5f);
    int sh = (int)(h * pop_scale + 0.5f);
    int sx = badge->rect.x + (w - sw) / 2;
    int sy = badge->rect.y + (h - sh) / 2;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (gfx && gfx->fill_rectangle) {
        gfx->fill_rectangle(window_id, sx, sy, sw, sh, bg, true, sh * 0.5f);
        m3_draw_text_centered(window_id, font, label, sx, sy, sw, sh, fg,
                              scale * pop_scale);
    }
}

void aroma_badge_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}
