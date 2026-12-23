#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "aroma_dp.h"
#include "widgets/aroma_container.h"
#include "widgets/aroma_window.h"
#include "backends/platforms/aroma_platform_interface.h"
#include "backends/aroma_abi.h"
#include "core/aroma_logger.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

AromaTheme m3_theme(void)
{
    return aroma_theme_get_global();
}

bool m3_is_dark(void)
{
    const AromaTheme theme = m3_theme();
    float r = ((theme.colors.surface >> 16) & 0xFF) / 255.0f;
    float g = ((theme.colors.surface >> 8) & 0xFF) / 255.0f;
    float b = (theme.colors.surface & 0xFF) / 255.0f;
    return (0.2126f * r + 0.7152f * g + 0.0722f * b) < 0.45f;
}

uint32_t m3_on_color(uint32_t background)
{
    float r = ((background >> 16) & 0xFF) / 255.0f;
    float g = ((background >> 8) & 0xFF) / 255.0f;
    float b = (background & 0xFF) / 255.0f;
    float luminance = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    return luminance > 0.56f ? 0x1C1B1F : 0xFFFFFF;
}

uint32_t m3_primary_container(void)
{
    AromaTheme theme = m3_theme();
    return theme.colors.primary_light;
}

uint32_t m3_on_primary_container(void)
{
    return m3_on_color(m3_primary_container());
}

uint32_t m3_secondary_container(void)
{
    AromaTheme theme = m3_theme();
    return aroma_color_blend(theme.colors.surface, theme.colors.secondary,
                             m3_is_dark() ? 0.28f : 0.18f);
}

uint32_t m3_on_secondary_container(void)
{
    AromaTheme theme = m3_theme();
    return aroma_color_blend(theme.colors.text_primary, theme.colors.secondary,
                             0.42f);
}

uint32_t m3_surface_container(int level)
{
    AromaTheme theme = m3_theme();
    float mix = 0.0f;
    switch (level) {
    case 0: mix = 0.00f; break;
    case 1: mix = 0.03f; break;
    case 2: mix = 0.05f; break;
    case 3: mix = 0.08f; break;
    case 4: mix = 0.11f; break;
    default: mix = 0.14f; break;
    }
    if (m3_is_dark())
        mix *= 1.6f;
    return aroma_color_blend(theme.colors.surface, theme.colors.primary, mix);
}

uint32_t m3_surface_container_low(void)
{
    return m3_surface_container(1);
}

uint32_t m3_surface_container_high(void)
{
    return m3_surface_container(3);
}

uint32_t m3_surface_container_highest(void)
{
    return m3_surface_container(5);
}

uint32_t m3_outline_variant(void)
{
    AromaTheme theme = m3_theme();
    return aroma_color_blend(theme.colors.surface, theme.colors.border,
                             m3_is_dark() ? 0.65f : 0.45f);
}

uint32_t m3_outline(void)
{
    AromaTheme theme = m3_theme();
    return aroma_color_blend(theme.colors.text_secondary, theme.colors.border,
                             0.45f);
}

uint32_t m3_state_color(uint32_t base, uint32_t content, float opacity)
{
    if (opacity <= 0.0f)
        return base;
    return aroma_color_blend(base, content, m3_clampf(opacity, 0.0f, 1.0f));
}

void m3_draw_back_glyph(size_t window_id, int cx, int cy, uint32_t color)
{
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->draw_line)
        return;
    float stroke = m3_dp_f(2);
    int arm = m3_dp(6);
    int left = cx - m3_dp(7);
    int right = cx + m3_dp(7);
    gfx->draw_line(window_id, left, cy, right, cy, color, stroke, true);
    gfx->draw_line(window_id, left, cy, left + arm, cy - arm, color, stroke, true);
    gfx->draw_line(window_id, left, cy, left + arm, cy + arm, color, stroke, true);
}

void m3_draw_close_glyph(size_t window_id, int cx, int cy, uint32_t color)
{
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->draw_line)
        return;
    float stroke = m3_dp_f(2);
    int arm = m3_dp(6);
    gfx->draw_line(window_id, cx - arm, cy - arm, cx + arm, cy + arm, color,
                   stroke, true);
    gfx->draw_line(window_id, cx + arm, cy - arm, cx - arm, cy + arm, color,
                   stroke, true);
}

void m3_draw_plus_glyph(size_t window_id, int cx, int cy, uint32_t color)
{
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->draw_line)
        return;
    float stroke = m3_dp_f(2);
    int arm = m3_dp(7);
    gfx->draw_line(window_id, cx - arm, cy, cx + arm, cy, color, stroke, true);
    gfx->draw_line(window_id, cx, cy - arm, cx, cy + arm, color, stroke, true);
}

void m3_draw_search_glyph(size_t window_id, int cx, int cy, uint32_t color)
{
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->draw_arc || !gfx->draw_line)
        return;
    int radius = m3_dp(7);
    int thickness = m3_dp(2);
    gfx->draw_arc(window_id, cx - m3_dp(2), cy - m3_dp(2), radius, 0.0f,
                  AROMA_M3_TAU - 0.001f, color, thickness);
    gfx->draw_line(window_id, cx + m3_dp(3), cy + m3_dp(3),
                   cx + m3_dp(8), cy + m3_dp(8), color, m3_dp_f(2), true);
}

AromaFont *m3_default_font(AromaNode *node)
{
    if (!node)
        return NULL;

    AromaNode *root = node;
    while (root && root->parent_node)
        root = root->parent_node;

    if (root && root->node_widget_ptr) {
        AromaWindow *win = (AromaWindow *)root->node_widget_ptr;
        for (int i = 0; i < g_window_count; ++i) {
            if (g_windows[i].is_active && g_windows[i].window_id == win->window_id &&
                g_windows[i].default_font)
                return g_windows[i].default_font;
        }
    }

    for (int i = 0; i < g_window_count; ++i) {
        if (g_windows[i].is_active && g_windows[i].default_font)
            return g_windows[i].default_font;
    }
    return NULL;
}

float m3_text_width(size_t window_id, AromaFont *font, const char *text,
                    float scale)
{
    if (!font || !text || !*text)
        return 0.0f;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->measure_text)
        return 0.0f;
    return gfx->measure_text(window_id, font, text, scale);
}

static void m3_ellipsize(const char *text, AromaFont *font, int window_id,
                         int max_width, float scale, char *out, size_t out_size)
{
    if (!text || !out || out_size == 0)
        return;

    if (max_width <= 0) {
        out[0] = '\0';
        return;
    }

    out[0] = '\0';
    size_t text_len = strlen(text);
    size_t cap = out_size > 4 ? out_size - 4 : 0;
    if (cap == 0)
        return;

    /* Keep only whole UTF-8 code points inside the output buffer. */
    size_t len = text_len < cap ? text_len : cap;
    while (len > 0 && ((unsigned char)text[len] & 0xC0) == 0x80)
        --len;

    if (text_len <= cap &&
        m3_text_width((size_t)window_id, font, text, scale) <= (float)max_width) {
        snprintf(out, out_size, "%s", text);
        return;
    }

    const char *suffix = "...";
    float suffix_width = m3_text_width((size_t)window_id, font, suffix, scale);
    if (suffix_width > (float)max_width)
        return;

    /* Binary search codepoint boundaries rather than raw byte offsets.  Apart
     * from keeping UTF-8 sequences intact, this avoids measuring a prefix for
     * every byte of long card copy while scrolling. */
    size_t boundaries[512];
    size_t boundary_count = 1;
    boundaries[0] = 0;
    for (size_t i = 0; i < len; ) {
        ++i;
        while (i < len && ((unsigned char)text[i] & 0xC0) == 0x80)
            ++i;
        boundaries[boundary_count++] = i;
    }

    size_t best = 0;
    size_t lo = 1;
    size_t hi = boundary_count - 1;
    while (lo <= hi) {
        size_t mid = lo + (hi - lo) / 2;
        size_t prefix_len = boundaries[mid];
        char prefix[512];
        memcpy(prefix, text, prefix_len);
        prefix[prefix_len] = '\0';
        if (m3_text_width((size_t)window_id, font, prefix, scale) +
                suffix_width <=
            (float)max_width) {
            best = prefix_len;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }

    if (best > 0) {
        snprintf(out, out_size, "%.*s%s", (int)best, text, suffix);
        return;
    }
    snprintf(out, out_size, "%s", suffix);
}

void m3_draw_text(size_t window_id, AromaFont *font, const char *text,
                  int x, int y, int max_width, uint32_t color, float scale)
{
    if (!font || !text || !*text)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->render_text)
        return;

    char clipped[512];
    if (max_width > 0) {
        m3_ellipsize(text, font, (int)window_id, max_width, scale, clipped,
                     sizeof(clipped));
    } else {
        snprintf(clipped, sizeof(clipped), "%s", text);
    }
    if (!clipped[0])
        return;
    gfx->render_text(window_id, font, clipped, x, y, color, scale);
}

void m3_draw_text_centered(size_t window_id, AromaFont *font, const char *text,
                           int x, int y, int width, int height,
                           uint32_t color, float scale)
{
    if (!font || !text || !*text)
        return;
    float measured = m3_text_width(window_id, font, text, scale);
    int line_height = aroma_font_get_line_height(font);
    int draw_x = x + (width - (int)(measured + 0.5f)) / 2;
    int draw_y = y + (height - (int)(line_height * scale + 0.5f)) / 2;
    m3_draw_text(window_id, font, text, draw_x, draw_y, width, color, scale);
}

void m3_draw_text_wrapped(size_t window_id, AromaFont *font, const char *text,
                          int x, int y, int width, int line_height,
                          int max_lines, uint32_t color, float scale)
{
    if (!font || !text || !*text || max_lines <= 0)
        return;

    char line[512];
    size_t line_len = 0;
    int line_no = 0;
    int draw_y = y;
    const char *p = text;

    while (*p && line_no < max_lines) {
        while (*p == ' ')
            p++;
        const char *word = p;
        while (*p && *p != ' ' && *p != '\n')
            p++;
        size_t word_len = (size_t)(p - word);

        char candidate[512];
        size_t candidate_len = 0;
        if (line_len > 0) {
            memcpy(candidate, line, line_len);
            candidate_len = line_len;
            candidate[candidate_len++] = ' ';
        }
        size_t available = sizeof(candidate) - 1 - candidate_len;
        if (word_len > available)
            word_len = available;
        memcpy(candidate + candidate_len, word, word_len);
        candidate_len += word_len;
        candidate[candidate_len] = '\0';

        if (line_len > 0 &&
            m3_text_width(window_id, font, candidate, scale) > (float)width) {
            m3_draw_text(window_id, font, line, x, draw_y, width, color, scale);
            line_no++;
            draw_y += line_height;
            line[0] = '\0';
            line_len = 0;
            if (line_no >= max_lines)
                break;
            /* The current word did not fit after the previous line.  Rewind
             * so it is measured and emitted at the start of the next one. */
            p = word;
            continue;
        }
        size_t copy_len = strlen(candidate);
        if (copy_len >= sizeof(line))
            copy_len = sizeof(line) - 1;
        memcpy(line, candidate, copy_len);
        line[copy_len] = '\0';
        line_len = copy_len;

        if (*p == '\n') {
            m3_draw_text(window_id, font, line, x, draw_y, width, color, scale);
            line_no++;
            draw_y += line_height;
            line[0] = '\0';
            line_len = 0;
            p++;
        }
    }

    if (line_len > 0 && line_no < max_lines) {
        m3_draw_text(window_id, font, line, x, draw_y, width, color, scale);
    }
}

void m3_draw_icon(size_t window_id, AromaFont *font, const char *glyph,
                  int center_x, int center_y, int size, uint32_t color)
{
    if (!font || !glyph || !*glyph || size <= 0)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->render_text)
        return;

    int line_height = aroma_font_get_line_height(font);
    if (line_height <= 0)
        line_height = size;
    float scale = (float)size / (float)line_height;
    float width = m3_text_width(window_id, font, glyph, scale);
    int draw_x = center_x - (int)(width * 0.5f + 0.5f);
    int draw_y = center_y - (int)(line_height * scale * 0.5f + 0.5f);
    gfx->render_text(window_id, font, glyph, draw_x, draw_y, color, scale);
}

void m3_draw_shadow(size_t window_id, int x, int y, int width, int height,
                    float corner_radius, float elevation)
{
    if (elevation <= 0.0f || width <= 0 || height <= 0)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    bool dark = m3_is_dark();
    float amount = dark ? 0.34f : 0.16f;
    int spread = (int)(elevation * (dark ? 0.55f : 0.8f) + 0.5f);
    int drop = (int)(elevation * (dark ? 0.9f : 1.2f) + 0.5f);
    if (spread < 1)
        spread = 1;
    if (drop < 1)
        drop = 1;

    uint32_t c1 = m3_alpha(0x000000, amount * 0.55f);
    uint32_t c2 = m3_alpha(0x000000, amount * 0.30f);
    gfx->fill_rectangle(window_id, x + 1, y + drop, width, height,
                        c1, true, corner_radius);
    gfx->fill_rectangle(window_id, x - spread / 2, y + drop / 2,
                        width + spread, height, c2, true, corner_radius + spread / 2);
}

void m3_draw_badge(size_t window_id, int right, int top, int count, bool dot,
                   int max_count, AromaFont *font, uint32_t background,
                   uint32_t foreground)
{
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    if (dot) {
        int d = m3_dp(6);
        gfx->fill_rectangle(window_id, right - d, top, d, d, background, true,
                            d * 0.5f);
        return;
    }

    if (count <= 0)
        return;

    char label[32];
    if (max_count > 0 && count > max_count)
        snprintf(label, sizeof(label), "%d+", max_count);
    else
        snprintf(label, sizeof(label), "%d", count);

    float scale = 0.72f;
    float text_w = m3_text_width(window_id, font, label, scale);
    int height = m3_dp(16);
    int width = (int)(text_w + 0.5f) + m3_dp(8);
    if (width < height)
        width = height;
    int x = right - width;
    gfx->fill_rectangle(window_id, x, top, width, height, background, true,
                        height * 0.5f);
    m3_draw_text_centered(window_id, font, label, x, top, width, height,
                          foreground, scale);
}

void m3_request_redraw(void *user_data)
{
    if (!user_data)
        return;
    void (*on_redraw)(void *) = (void (*)(void *))user_data;
    on_redraw(NULL);
}

void m3_set_platform_keyboard(bool show)
{
    AromaPlatformInterface *platform =
        aroma_backend_abi.get_platform_interface();
    if (!platform)
        return;
    if (show) {
        if (platform->show_keyboard)
            platform->show_keyboard();
    } else if (platform->hide_keyboard) {
        platform->hide_keyboard();
    }
}

bool m3_event_point(AromaEvent *event, int *x, int *y)
{
    if (!event || !x || !y)
        return false;
    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_MOVE:
    case EVENT_TYPE_MOUSE_CLICK:
    case EVENT_TYPE_MOUSE_RELEASE:
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_EXIT:
    case EVENT_TYPE_MOUSE_SCROLL:
        *x = event->data.mouse.x;
        *y = event->data.mouse.y;
        return true;
    case EVENT_TYPE_TOUCH_DOWN:
    case EVENT_TYPE_TOUCH_UP:
    case EVENT_TYPE_TOUCH_MOVE:
        *x = event->data.touch.x;
        *y = event->data.touch.y;
        return true;
    default:
        return false;
    }
}

bool m3_point_in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

void m3_adjust_for_scroll(AromaNode *node, int *x, int *y)
{
    if (!node || !x || !y)
        return;
    AromaNode *cur = node->parent_node;
    while (cur) {
        if (aroma_container_is_scrollable(cur)) {
            int sx = 0, sy = 0;
            aroma_container_get_effective_scroll(cur, &sx, &sy);
            *x += sx;
            *y += sy;
        }
        cur = cur->parent_node;
    }
}

void m3_overlay_bounds(AromaNode *parent, AromaRect *out)
{
    if (!out)
        return;
    memset(out, 0, sizeof(*out));

    AromaNode *bounds_node = parent;
    AromaRect *rect = aroma_node_get_rect(parent);
    if (!rect || rect->width <= 0 || rect->height <= 0) {
        bounds_node = aroma_node_get_window(parent);
        rect = aroma_node_get_rect(bounds_node);
    }
    if (!rect || rect->width <= 0 || rect->height <= 0) {
        out->width = 360;
        out->height = 640;
        return;
    }

    *out = *rect;

    /* Root nodes span the entire native surface, while their children are
     * laid out below the framework titlebar (content_inset_top).  Fullscreen
     * overlays must use the same content origin or they draw under the
     * titlebar and clip their headers. */
    if (bounds_node && bounds_node->node_type == NODE_TYPE_ROOT &&
        bounds_node->parent_node == NULL &&
        bounds_node->content_inset_top > 0 &&
        out->height > bounds_node->content_inset_top) {
        out->y += bounds_node->content_inset_top;
        out->height -= bounds_node->content_inset_top;
    }
}

bool m3_has_active_window(void)
{
    for (int i = 0; i < g_window_count; ++i) {
        if (g_windows[i].is_active)
            return true;
    }
    return false;
}

bool m3_node_is_visible(AromaNode *node)
{
    if (!node)
        return false;

    for (AromaNode *cur = node; cur; cur = cur->parent_node) {
        if (cur->is_hidden)
            return false;
    }

    AromaRect *nr = aroma_node_get_rect(node);
    if (!nr || nr->width <= 0 || nr->height <= 0)
        return true;

    int left = nr->x;
    int top = nr->y;
    int w = nr->width;
    int h = nr->height;

    for (AromaNode *cur = node->parent_node; cur; cur = cur->parent_node) {
        if (aroma_container_is_scrollable(cur)) {
            int sx = 0, sy = 0;
            aroma_container_get_effective_scroll(cur, &sx, &sy);
            left -= sx;
            top -= sy;
        }
        if (aroma_container_is_scrollable(cur) ||
            aroma_container_clips_children(cur)) {
            AromaRect clip_r;
            if (!aroma_container_get_clip_children_bounds(cur, &clip_r)) {
                AromaRect *cr = aroma_node_get_rect(cur);
                if (!cr || cr->width <= 0 || cr->height <= 0)
                    continue;
                clip_r = *cr;
            }
            if (left >= clip_r.x + clip_r.width ||
                top >= clip_r.y + clip_r.height ||
                left + w <= clip_r.x || top + h <= clip_r.y) {
                return false;
            }
        }
    }
    return true;
}

/* Clamp a frame delta so a long stall cannot make a transition jump. */
float m3_frame_dt(uint64_t *last_ms)
{
    if (!last_ms)
        return 0.016f;
    uint64_t now = aroma_time_now_ms();
    float dt = *last_ms ? (float)(now - *last_ms) / 1000.0f : 0.016f;
    *last_ms = now;
    if (dt <= 0.0f)
        return 0.0f;
    return dt > 0.05f ? 0.05f : dt;
}

static void m3_ticker_cb(void *user_data)
{
    AromaM3Ticker *ticker = (AromaM3Ticker *)user_data;
    if (!ticker || !ticker->node)
        return;
    /* Stop animating widgets that scrolled out of view.  The container will
     * draw the widget again when it scrolls back in, and that draw call
     * re-arms the ticker.  This avoids waking the CPU at 60 Hz for hidden
     * spinners on long pages. */
    if (!m3_node_is_visible(ticker->node)) {
        m3_ticker_cancel(ticker);
        return;
    }
    aroma_node_invalidate(ticker->node);
    aroma_ui_request_frame();
}

void m3_ticker_set_period(AromaM3Ticker *ticker, AromaNode *node, bool active,
                          uint32_t period_ms)
{
    if (!ticker)
        return;
    if (period_ms == 0)
        period_ms = 8;
    ticker->node = node;
    if (active) {
        if (ticker->timer && ticker->period_ms != period_ms) {
            aroma_timer_cancel(ticker->timer);
            ticker->timer = NULL;
        }
        if (!ticker->timer && node) {
            ticker->period_ms = period_ms;
            ticker->timer =
                aroma_timer_create(period_ms, true, m3_ticker_cb, ticker);
        }
    } else if (ticker->timer) {
        aroma_timer_cancel(ticker->timer);
        ticker->timer = NULL;
        ticker->period_ms = 0;
    }
}

void m3_ticker_set(AromaM3Ticker *ticker, AromaNode *node, bool active)
{
    m3_ticker_set_period(ticker, node, active, 8);
}

void m3_ticker_cancel(AromaM3Ticker *ticker)
{
    if (!ticker)
        return;
    if (ticker->timer) {
        aroma_timer_cancel(ticker->timer);
        ticker->timer = NULL;
    }
    ticker->period_ms = 0;
    ticker->node = NULL;
}

void m3_push_clip(AromaNode *node, int x, int y, int width, int height,
                  AromaM3ClipState *out_state)
{
    if (out_state)
        memset(out_state, 0, sizeof(*out_state));
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->graphics_set_clip || !gfx->graphics_clear_clip)
        return;

    int ox = 0, oy = 0;
    drawlist_proxy_get_offset(&ox, &oy);

    const AromaNode *clipped_anc = NULL;
    AromaRect anc_clip = {0};
    for (const AromaNode *cur = node ? node->parent_node : NULL; cur;
         cur = cur->parent_node) {
        if (aroma_container_is_scrollable((AromaNode *)cur) ||
            aroma_container_clips_children((AromaNode *)cur)) {
            AromaRect r;
            if (!aroma_container_get_clip_children_bounds((AromaNode *)cur, &r)) {
                AromaRect *cr = aroma_node_get_rect((AromaNode *)cur);
                if (!cr || cr->width <= 0 || cr->height <= 0)
                    continue;
                r = *cr;
            }
            clipped_anc = cur;
            anc_clip = r;
            break;
        }
    }

    int sx = x, sy = y, sw = width, sh = height;
    if (clipped_anc) {
        /* anc_clip is in parent space of clipped_anc; express in current local draw coords. */
        int anc_ox = 0, anc_oy = 0;
        for (const AromaNode *p = clipped_anc->parent_node; p; p = p->parent_node) {
            if (aroma_container_is_scrollable((AromaNode *)p)) {
                int psx = 0, psy = 0;
                aroma_container_get_effective_scroll((AromaNode *)p, &psx, &psy);
                anc_ox -= psx;
                anc_oy -= psy;
            }
        }
        int px = anc_clip.x + anc_ox - ox;
        int py = anc_clip.y + anc_oy - oy;
        int pw = anc_clip.width;
        int ph = anc_clip.height;
        int rx0 = sx > px ? sx : px;
        int ry0 = sy > py ? sy : py;
        int rx1 = (sx + sw) < (px + pw) ? (sx + sw) : (px + pw);
        int ry1 = (sy + sh) < (py + ph) ? (sy + sh) : (py + ph);
        sx = rx0;
        sy = ry0;
        sw = rx1 > rx0 ? (rx1 - rx0) : 0;
        sh = ry1 > ry0 ? (ry1 - ry0) : 0;
    }

    gfx->graphics_set_clip(sx, sy, sw, sh);
    if (out_state)
        out_state->active = true;
}

void m3_pop_clip(const AromaM3ClipState *state)
{
    if (!state || !state->active)
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->graphics_clear_clip)
        return;
    /* set_clip/clear_clip are a stack on every graphics backend. Popping is
     * the only way to restore the enclosing container clip; re-setting the
     * parent rect would push a second entry and leak the narrower scissor
     * onto everything drawn afterwards. */
    gfx->graphics_clear_clip();
}
