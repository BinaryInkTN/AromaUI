#include "widgets/aroma_progressbar.h"
#include "aroma_m3_common.h"
#include "core/aroma_logger.h"
#include "core/aroma_node.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_style.h"
#include "backends/aroma_abi.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include "aroma_dp.h"
#include <math.h>
#include <string.h>
#ifdef __ANDROID__
#include "aroma_android.h"
#endif

#define AROMA_PROGRESSBAR_MIN_SPAN_DP 12

#ifdef __ANDROID__
static inline int pb_dp(int dp) { return aroma_android_dp_to_px(dp); }
static inline float pb_dp_f(float dp) { return aroma_android_dp_to_px_f(dp); }
#else
static inline int pb_dp(int dp) { return dp; }
static inline float pb_dp_f(float dp) { return dp; }
#endif

typedef struct   AromaProgressBar {
    AromaRect rect;
    AromaProgressType type;
    float progress;
    uint32_t track_color;
    uint32_t indicator_color;
    float corner_radius;
    int fill_width;
    bool use_theme_colors;
    bool circular;
    int thickness;
    AromaM3Ticker ticker;
} AromaProgressBar;

static void progressbar_cleanup(AromaNode *node)
{
    if (node && node->node_widget_ptr)
        m3_ticker_cancel(&((AromaProgressBar *)node->node_widget_ptr)->ticker);
}

static void __progressbar_update_fill(AromaProgressBar* bar)
{
    bar->fill_width = (int)(bar->rect.width * bar->progress);
}

AromaNode* aroma_progressbar_create(AromaNode* parent, int x, int y, int width, int height, AromaProgressType type)
{
    if (!parent || width <= 0 || height <= 0) return NULL;


#ifdef __ANDROID__
x = aroma_android_dp_to_px(x);
y = aroma_android_dp_to_px(y);
width = aroma_android_dp_to_px(width);
height = aroma_android_dp_to_px(height);
#endif

    AromaProgressBar* bar = (AromaProgressBar*)aroma_widget_alloc(sizeof(AromaProgressBar));
    if (!bar) return NULL;

    AromaTheme theme = aroma_theme_get_global();
    bar->rect.x = x;
    bar->rect.y = y;
    bar->rect.width = width;
    bar->rect.height = height;
    bar->type = type;
    bar->progress = 0.0f;
    bar->track_color = aroma_color_blend(theme.colors.surface, theme.colors.border, 0.45f);
    bar->indicator_color = theme.colors.primary;
    bar->corner_radius = (float)bar->rect.height / 2.0f;
    bar->fill_width = 0;
    bar->use_theme_colors = true;

    AromaNode* node = __add_child_node(NODE_TYPE_WIDGET, parent, bar);
    if (!node) {
        aroma_widget_free(bar);
        return NULL;
    }
    node->destroy_cb = progressbar_cleanup;
    aroma_node_set_draw_cb(node, aroma_progressbar_draw);
    aroma_node_set_accessibility_role(node, AROMA_ACCESSIBILITY_ROLE_PROGRESS);
    aroma_node_set_accessibility_state(
        node, AROMA_ACCESSIBILITY_STATE_BUSY,
        type == PROGRESS_TYPE_INDETERMINATE);
    aroma_node_set_accessibility_range(node, 0, 100, 0, 1);

    #ifdef ESP32
    aroma_node_invalidate(node);
    #endif

    return node;
}

AromaNode *aroma_progressbar_create_circular(AromaNode *parent, int x, int y,
                                                int size, int thickness)
{
    if (!parent)
        return NULL;
    AromaProgressBar *bar =
        (AromaProgressBar *)aroma_widget_alloc(sizeof(AromaProgressBar));
    if (!bar)
        return NULL;
    memset(bar, 0, sizeof(*bar));
    int s = size > 0 ? m3_dp(size) : m3_dp(48);
    bar->rect.x = m3_dp(x);
    bar->rect.y = m3_dp(y);
    bar->rect.width = s;
    bar->rect.height = s;
    bar->type = PROGRESS_TYPE_INDETERMINATE;
    bar->circular = true;
    bar->thickness = thickness > 0 ? m3_dp(thickness) : m3_dp(4);
    bar->corner_radius = (float)s * 0.5f;
    bar->use_theme_colors = true;

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, bar);
    if (!node) {
        aroma_widget_free(bar);
        return NULL;
    }
    node->destroy_cb = progressbar_cleanup;
    aroma_node_set_draw_cb(node, aroma_progressbar_draw);
    aroma_node_set_accessibility_role(node, AROMA_ACCESSIBILITY_ROLE_PROGRESS);
    aroma_node_set_accessibility_state(
        node, AROMA_ACCESSIBILITY_STATE_BUSY, true);
    m3_ticker_set(&bar->ticker, node, true);
    aroma_node_invalidate(node);
    return node;
}

void aroma_progressbar_set_progress(AromaNode* progress_node, float progress)
{
    if (!progress_node || !progress_node->node_widget_ptr) return;
    AromaProgressBar* bar = (AromaProgressBar*)progress_node->node_widget_ptr;
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;
    bar->progress = progress;
    bar->type = PROGRESS_TYPE_DETERMINATE;
    aroma_node_set_accessibility_state(
        progress_node, AROMA_ACCESSIBILITY_STATE_BUSY, false);
    aroma_node_set_accessibility_range(progress_node, 0, 100,
                                       progress * 100.0, 1);
    if (bar->circular)
        m3_ticker_set(&bar->ticker, progress_node, false);
    __progressbar_update_fill(bar);
    aroma_node_invalidate_visual(progress_node);
}

float aroma_progressbar_get_progress(AromaNode* progress_node)
{
    if (!progress_node || !progress_node->node_widget_ptr) return 0.0f;
    AromaProgressBar* bar = (AromaProgressBar*)progress_node->node_widget_ptr;
    return bar->progress;
}

void aroma_progressbar_set_colors(AromaNode* progress_node, uint32_t track_color, uint32_t indicator_color)
{
    if (!progress_node || !progress_node->node_widget_ptr) return;
    AromaProgressBar* bar = (AromaProgressBar*)progress_node->node_widget_ptr;
    bar->track_color = track_color;
    bar->use_theme_colors = false;
    bar->indicator_color = indicator_color;
    aroma_node_invalidate(progress_node);
}

void aroma_progressbar_set_indeterminate(AromaNode *progress_node,
                                         bool indeterminate)
{
    if (!progress_node || !progress_node->node_widget_ptr)
        return;
    AromaProgressBar *bar = (AromaProgressBar *)progress_node->node_widget_ptr;
    bar->type = indeterminate ? PROGRESS_TYPE_INDETERMINATE
                              : PROGRESS_TYPE_DETERMINATE;
    aroma_node_set_accessibility_state(
        progress_node, AROMA_ACCESSIBILITY_STATE_BUSY, indeterminate);
    if (!indeterminate)
        aroma_node_set_accessibility_range(progress_node, 0, 100,
                                           bar->progress * 100.0, 1);
    if (bar->circular)
        m3_ticker_set(&bar->ticker, progress_node, indeterminate);
    aroma_node_invalidate(progress_node);
}

bool aroma_progressbar_is_indeterminate(AromaNode *progress_node)
{
    if (!progress_node || !progress_node->node_widget_ptr)
        return false;
    return ((AromaProgressBar *)progress_node->node_widget_ptr)->type ==
           PROGRESS_TYPE_INDETERMINATE;
}

void aroma_progressbar_draw(AromaNode* progress_node, size_t window_id)
{
    if (!progress_node || !progress_node->node_widget_ptr) return;
    if (aroma_node_is_hidden(progress_node)) return;
    AromaProgressBar* bar = (AromaProgressBar*)progress_node->node_widget_ptr;
    AromaGraphicsInterface* gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx) return;
    if (bar->circular) {
        if (!gfx->draw_arc)
            return;
        AromaTheme ctheme = m3_theme();
        uint32_t track = bar->use_theme_colors
                             ? m3_state_color(m3_surface_container(3),
                                              ctheme.colors.primary, 0.16f)
                             : bar->track_color;
        uint32_t indicator = bar->use_theme_colors ? ctheme.colors.primary
                                                    : bar->indicator_color;
        int cx = bar->rect.x + bar->rect.width / 2;
        int cy = bar->rect.y + bar->rect.height / 2;
        int radius = bar->rect.width / 2 - bar->thickness / 2;
        if (radius < 1)
            radius = 1;
        gfx->draw_arc(window_id, cx, cy, radius, 0.0f, AROMA_M3_TAU - 0.001f,
                      track, bar->thickness);
        if (bar->type == PROGRESS_TYPE_INDETERMINATE) {
            uint64_t now = aroma_time_now_ms();
            float t = (float)(now % 1000000u) / 1000.0f;
            float rotation = fmodf(t * 1.35f, AROMA_M3_TAU);
            float sweep = (0.42f + 0.28f * (0.5f + 0.5f * sinf(t * 2.6f))) *
                          AROMA_M3_TAU;
            gfx->draw_arc(window_id, cx, cy, radius, rotation,
                          rotation + sweep, indicator, bar->thickness);
            m3_ticker_set(&bar->ticker, progress_node, true);
        } else if (bar->progress > 0.0f) {
            float start = -AROMA_M3_PI * 0.5f;
            float end = start + (AROMA_M3_TAU - 0.001f) * bar->progress;
            gfx->draw_arc(window_id, cx, cy, radius, start, end, indicator,
                          bar->thickness);
            m3_ticker_set(&bar->ticker, progress_node, false);
        } else {
            m3_ticker_set(&bar->ticker, progress_node, false);
        }
        return;
    }
if (bar->use_theme_colors) {
        AromaTheme theme = aroma_theme_get_global();
        bar->track_color = aroma_color_blend(theme.colors.surface, theme.colors.border, 0.45f);
        bar->indicator_color = theme.colors.primary;
    }


    gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y, bar->rect.width, bar->rect.height,
                        bar->track_color, true, bar->corner_radius);

    if (bar->type == PROGRESS_TYPE_DETERMINATE) {
        if (bar->fill_width > 0) {
            gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y, bar->fill_width, bar->rect.height,
                                bar->indicator_color, true, bar->corner_radius);
        }
    } else {
        int span = bar->rect.width / 3;
        int min_span = pb_dp(AROMA_PROGRESSBAR_MIN_SPAN_DP);
        if (span < min_span) span = min_span;
        gfx->fill_rectangle(window_id, bar->rect.x, bar->rect.y, span, bar->rect.height,
                            bar->indicator_color, true, bar->corner_radius);
    }
}

void aroma_progressbar_destroy(AromaNode* progress_node)
{
    if (progress_node)
        __destroy_node(progress_node);
}
