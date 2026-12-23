#ifndef AROMA_M3_COMMON_H
#define AROMA_M3_COMMON_H

#include "aroma_common.h"
#include "aroma_font.h"
#include "core/aroma_event.h"

#ifndef AROMA_M3_LABEL_MAX
#define AROMA_M3_LABEL_MAX 64
#endif
#include "core/aroma_node.h"
#include "core/aroma_style.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include "aroma_timer.h"
#include "aroma_time.h"
#include "aroma_dp.h"
#include "backends/aroma_abi.h"

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_M3_PI 3.14159265358979323846f
#define AROMA_M3_TAU 6.28318530717958647692f

typedef struct AromaM3Ticker {
    AromaTimer *timer;
    AromaNode *node;
    uint32_t period_ms;
} AromaM3Ticker;

typedef struct AromaM3ClipState {
    bool active;
} AromaM3ClipState;

static inline float m3_clampf(float value, float lo, float hi)
{
    if (value < lo)
        return lo;
    if (value > hi)
        return hi;
    return value;
}

static inline int m3_clampi(int value, int lo, int hi)
{
    if (value < lo)
        return lo;
    if (value > hi)
        return hi;
    return value;
}

static inline float m3_lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

static inline float m3_ease_out_cubic(float t)
{
    t = m3_clampf(t, 0.0f, 1.0f);
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

/* Frame-rate independent exponential approach.  Returns true while the
 * value is still meaningfully away from its target, so callers can keep a
 * ticker alive only for as long as a transition is actually running. */
static inline bool m3_approach(float *value, float target, float dt,
                               float responsiveness)
{
    if (!value || responsiveness <= 0.0f)
        return false;
    if (dt <= 0.0f)
        return fabsf(target - *value) >= 0.0025f;
    float factor = 1.0f - expf(-responsiveness * dt);
    *value += (target - *value) * factor;
    if (fabsf(target - *value) < 0.0025f) {
        *value = target;
        return false;
    }
    return true;
}

static inline bool m3_mix_active(float value)
{
    return fabsf(value) > 0.0025f;
}

static inline uint32_t m3_alpha(uint32_t color, float alpha)
{
    /* Renderers treat a zero alpha byte as the legacy opaque 0xRRGGBB
     * colour convention.  Never quantize a translucent/transparent request
     * down to zero, or fades turn into fully opaque flashes. */
    if (alpha <= 0.0f)
        return (color & 0x00FFFFFFu) | 0x01000000u;
    if (alpha >= 1.0f)
        return (color & 0x00FFFFFFu) | 0xFF000000u;
    uint32_t a = (uint32_t)(alpha * 255.0f + 0.5f);
    if (a == 0u)
        a = 1u;
    if (a > 255u)
        a = 255u;
    return (color & 0x00FFFFFFu) | (a << 24);
}

static inline int m3_dp(int value)
{
    return AROMA_DP_I(value);
}

static inline float m3_dp_f(float value)
{
    return AROMA_DP(value);
}

AromaTheme m3_theme(void);
bool m3_is_dark(void);

uint32_t m3_on_color(uint32_t background);
uint32_t m3_primary_container(void);
uint32_t m3_on_primary_container(void);
uint32_t m3_secondary_container(void);
uint32_t m3_on_secondary_container(void);
uint32_t m3_surface_container(int level);
uint32_t m3_surface_container_low(void);
uint32_t m3_surface_container_high(void);
uint32_t m3_surface_container_highest(void);
uint32_t m3_outline_variant(void);
uint32_t m3_outline(void);
uint32_t m3_state_color(uint32_t base, uint32_t content, float opacity);
void m3_draw_back_glyph(size_t window_id, int cx, int cy, uint32_t color);
void m3_draw_close_glyph(size_t window_id, int cx, int cy, uint32_t color);
void m3_draw_plus_glyph(size_t window_id, int cx, int cy, uint32_t color);
void m3_draw_search_glyph(size_t window_id, int cx, int cy, uint32_t color);

AromaFont *m3_default_font(AromaNode *node);
float m3_text_width(size_t window_id, AromaFont *font, const char *text,
                    float scale);
void m3_draw_text(size_t window_id, AromaFont *font, const char *text,
                  int x, int y, int max_width, uint32_t color, float scale);
void m3_draw_text_centered(size_t window_id, AromaFont *font, const char *text,
                           int x, int y, int width, int height,
                           uint32_t color, float scale);
void m3_draw_text_wrapped(size_t window_id, AromaFont *font, const char *text,
                          int x, int y, int width, int line_height,
                          int max_lines, uint32_t color, float scale);
void m3_draw_icon(size_t window_id, AromaFont *font, const char *glyph,
                  int center_x, int center_y, int size, uint32_t color);
void m3_draw_shadow(size_t window_id, int x, int y, int width, int height,
                    float corner_radius, float elevation);
void m3_draw_badge(size_t window_id, int right, int top, int count, bool dot,
                   int max_count, AromaFont *font, uint32_t background,
                   uint32_t foreground);

void m3_request_redraw(void *user_data);
void m3_set_platform_keyboard(bool show);
bool m3_node_is_visible(AromaNode *node);
float m3_frame_dt(uint64_t *last_ms);
bool m3_event_point(AromaEvent *event, int *x, int *y);
bool m3_point_in_rect(int x, int y, int rx, int ry, int rw, int rh);
void m3_adjust_for_scroll(AromaNode *node, int *x, int *y);
void m3_overlay_bounds(AromaNode *parent, AromaRect *out);
bool m3_has_active_window(void);

void m3_ticker_set(AromaM3Ticker *ticker, AromaNode *node, bool active);
void m3_ticker_set_period(AromaM3Ticker *ticker, AromaNode *node, bool active,
                          uint32_t period_ms);
void m3_ticker_cancel(AromaM3Ticker *ticker);
void m3_push_clip(AromaNode *node, int x, int y, int width, int height,
                  AromaM3ClipState *out_state);
void m3_pop_clip(const AromaM3ClipState *state);

#ifdef __cplusplus
}
#endif

#endif
