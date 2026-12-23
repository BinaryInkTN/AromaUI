#include "core/aroma_common.h"
#include "core/aroma_node.h"
#include "core/aroma_event.h"
#include "backends/aroma_abi.h"
#ifdef __ANDROID__
#include "aroma_android.h"
#endif
#include "backends/graphics/aroma_graphics_interface.h"
#include "widgets/aroma_button.h"
#include "aroma_m3_common.h"
#include "core/aroma_style.h"
#include "widgets/aroma_container.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_logger.h"
#include "aroma_dp.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static void __button_fab_recompute(AromaButton *button, AromaNode *node)
{
    if (!button || !button->is_fab)
        return;

    int height;
    switch (button->fab_size)
    {
    case AROMA_BUTTON_FAB_SMALL:
        height = m3_dp(40);
        break;
    case AROMA_BUTTON_FAB_LARGE:
        height = m3_dp(96);
        break;
    default:
        height = m3_dp(56);
        break;
    }

    if (button->label[0] != '\0')
    {
        AromaFont *font = button->font ? button->font : m3_default_font(node);
        float text_w = m3_text_width(0, font, button->label, 1.0f);
        int width = m3_dp(16) + m3_dp(24) + m3_dp(8) +
                    (int)(text_w + 0.5f) + m3_dp(16);
        if (button->icon[0] == '\0')
            width -= m3_dp(24) + m3_dp(8);
        if (width < m3_dp(80))
            width = m3_dp(80);
        button->rect.height = m3_dp(56);
        button->rect.width = width;
    }
    else
    {
        button->rect.width = height;
        button->rect.height = height;
    }
}

static void __button_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaButton *button = (AromaButton *)node->node_widget_ptr;
    if (button->fab_ticker)
    {
        m3_ticker_cancel((AromaM3Ticker *)button->fab_ticker);
        free(button->fab_ticker);
        button->fab_ticker = NULL;
    }
}

static void __button_request_redraw(void *user_data)
{
    if (!user_data)
        return;
    void (*on_redraw)(void *) = (void (*)(void *))user_data;
    on_redraw(NULL);
}

static bool aroma_button_point_in_bounds(AromaButton *button, int x, int y)
{
    if (!button)
        return false;
    return (x >= button->rect.x && x <= (button->rect.x + button->rect.width) &&
            y >= button->rect.y && y <= (button->rect.y + button->rect.height));
}

static uint32_t aroma_button_get_color(AromaButton *button)
{
    if (!button)
        return 0xCCCCCC;
    switch (button->state)
    {
    case BUTTON_STATE_HOVER:
        return button->hover_color;
    case BUTTON_STATE_PRESSED:
        return button->pressed_color;
    case BUTTON_STATE_IDLE:
    case BUTTON_STATE_RELEASED:
    default:
        return button->idle_color;
    }
}

static void aroma_button_update_text_position(AromaButton *button)
{
    if (!button || button->label[0] == '\0')
        return;

    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->measure_text)
        return;

    int line_height = 0;
#ifdef ESP32
    if (!button->font)
    {
        button->text_width = strlen(button->label) * 6 * (int)button->text_scale;
        line_height = 8 * (int)button->text_scale;
    }
    else
#endif
    {
        if (!button->font)
            return;
        float measured_width = gfx->measure_text(0, button->font, button->label, button->text_scale);
        button->text_width = (int)(measured_width + 0.5f);
        line_height = aroma_font_get_line_height(button->font) * (int)button->text_scale;
    }

    button->line_height = (float)line_height;
}

AromaNode *aroma_button_create(AromaNode *parent, const char *label, int x, int y, int width, int height)
{
    if (!parent || !label || width <= 0 || height <= 0)
    {
        LOG_ERROR("Invalid button parameters");
        return NULL;
    }

#ifdef __ANDROID__
    x = aroma_android_dp_to_px(x);
    y = aroma_android_dp_to_px(y);
    width = aroma_android_dp_to_px(width);
    height = aroma_android_dp_to_px(height);
#endif

    AromaButton *button = (AromaButton *)aroma_widget_alloc(sizeof(AromaButton));
    if (!button)
    {
        LOG_ERROR("Failed to allocate memory for button");
        return NULL;
    }
    memset(button, 0, sizeof(*button));

    AromaNode *button_node = (AromaNode *)__add_child_node(NODE_TYPE_WIDGET, parent, button);
    if (!button_node)
    {
        aroma_widget_free(button);
        LOG_ERROR("Failed to create button node");
        return NULL;
    }

    button_node->destroy_cb = __button_cleanup;
    aroma_node_set_draw_cb(button_node, aroma_button_draw);
    aroma_node_set_accessibility_role(button_node,
                                      AROMA_ACCESSIBILITY_ROLE_BUTTON);

    button->rect.x = x;
    button->rect.y = y;
    button->rect.width = width;
    button->rect.height = height;

    strncpy(button->label, label, AROMA_BUTTON_LABEL_MAX - 1);
    button->label[AROMA_BUTTON_LABEL_MAX - 1] = '\0';
    aroma_node_set_accessibility_label(button_node, button->label);

    button->state = BUTTON_STATE_IDLE;
    AromaTheme theme = aroma_theme_get_global();
    button->idle_color = theme.colors.primary;
    button->hover_color = theme.colors.primary;
    button->pressed_color = theme.colors.primary_dark;
    button->text_color = theme.colors.surface;
    button->use_theme_colors = true;
    button->type = BUTTON_TYPE_FILLED;
    button->font = NULL;

    button->corner_radius = AROMA_DP(12.0f);
    button->shadow_color = 0x22222222;
    button->text_scale = 1.0f;

    button->on_click = NULL;
    button->on_hover = NULL;
    button->user_data = NULL;

    button->text_width = 0;
    button->text_x = 0;
    button->text_y = 0;

    button->icon[0] = '\0';
    button->icon_font = NULL;
    button->icon_padding = AROMA_DP_I(5);
    button->active_pointer_id = -1;
    aroma_button_update_text_position(button);

    LOG_INFO("Button created: label='%s', x=%d, y=%d, w=%d, h=%d", label, x, y, width, height);

#ifdef ESP32
    aroma_node_invalidate(button_node);
#endif

    return button_node;
}

AromaNode *aroma_button_create_fab(AromaNode *parent, int x, int y,
                                  AromaButtonFabSize size,
                                  AromaButtonFabVariant variant)
{
    if (!parent)
        return NULL;

    AromaButton *button = (AromaButton *)aroma_widget_alloc(sizeof(AromaButton));
    if (!button)
        return NULL;
    memset(button, 0, sizeof(*button));

    AromaNode *node = (AromaNode *)__add_child_node(NODE_TYPE_WIDGET, parent, button);
    if (!node)
    {
        aroma_widget_free(button);
        return NULL;
    }

    node->destroy_cb = __button_cleanup;
    aroma_node_set_draw_cb(node, aroma_button_draw);

    button->is_fab = true;
    button->fab_size = size;
    button->fab_variant = variant;
    button->state = BUTTON_STATE_IDLE;
    button->type = BUTTON_TYPE_FILLED;
    button->rect.x = m3_dp(x);
    button->rect.y = m3_dp(y);
    button->corner_radius = m3_dp_f(16);
    button->text_scale = 1.0f;
    button->icon_padding = m3_dp(8);
    button->active_pointer_id = -1;
    button->fab_last_ms = aroma_time_now_ms();
    aroma_node_set_accessibility_role(node, AROMA_ACCESSIBILITY_ROLE_BUTTON);
    button->fab_ticker = calloc(1, sizeof(AromaM3Ticker));
    __button_fab_recompute(button, node);
    aroma_node_invalidate(node);
    return node;
}

static AromaButton *aroma_button_from_node(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return NULL;
    return (AromaButton *)node->node_widget_ptr;
}

void aroma_button_set_fab_size(AromaNode *button_node, AromaButtonFabSize size)
{
    AromaButton *button = aroma_button_from_node(button_node);
    if (!button)
        return;
    if (size != AROMA_BUTTON_FAB_SMALL && size != AROMA_BUTTON_FAB_REGULAR &&
        size != AROMA_BUTTON_FAB_LARGE)
        return;
    button->fab_size = size;
    __button_fab_recompute(button, button_node);
    aroma_node_invalidate(button_node);
}

void aroma_button_set_fab_variant(AromaNode *button_node,
                                  AromaButtonFabVariant variant)
{
    AromaButton *button = aroma_button_from_node(button_node);
    if (!button)
        return;
    if (variant != AROMA_BUTTON_FAB_PRIMARY && variant != AROMA_BUTTON_FAB_TONAL &&
        variant != AROMA_BUTTON_FAB_SURFACE)
        return;
    button->fab_variant = variant;
    aroma_node_invalidate(button_node);
}

void aroma_button_set_fab_on_click(AromaNode *button_node, void (*callback)(void *),
                                   void *user_data)
{
    AromaButton *button = aroma_button_from_node(button_node);
    if (!button)
        return;
    button->fab_on_click = callback;
    button->fab_user_data = user_data;
}

void aroma_button_set_disabled(AromaNode *button_node, bool disabled)
{
    AromaButton *button = aroma_button_from_node(button_node);
    if (!button)
        return;
    button->disabled = disabled;
    aroma_node_set_accessibility_state(button_node,
                                       AROMA_ACCESSIBILITY_STATE_DISABLED,
                                       disabled);
    if (disabled)
    {
        button->state = BUTTON_STATE_IDLE;
        button->active_pointer_id = -1;
    }
    aroma_node_invalidate(button_node);
}

void aroma_button_set_fab_colors(AromaNode *button_node, uint32_t background,
                                 uint32_t foreground)
{
    AromaButton *button = aroma_button_from_node(button_node);
    if (!button)
        return;
    button->fab_custom_colors = true;
    button->fab_background = background;
    button->fab_foreground = foreground;
    aroma_node_invalidate(button_node);
}

void aroma_button_set_on_click(AromaNode *button_node, bool (*on_click)(AromaNode *, void *), void *user_data)
{
    if (!button_node)
    {
        LOG_ERROR("Invalid button node");
        return;
    }

    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
    {
        LOG_ERROR("Button widget pointer is NULL");
        return;
    }
    if (aroma_node_is_hidden(button_node))
        return;

    button->on_click = on_click;
    button->user_data = user_data;
    LOG_INFO("Button click callback registered");
}

void aroma_button_set_on_hover(AromaNode *button_node, bool (*on_hover)(AromaNode *, void *), void *user_data)
{
    if (!button_node)
    {
        LOG_ERROR("Invalid button node");
        return;
    }

    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
    {
        LOG_ERROR("Button widget pointer is NULL");
        return;
    }

    button->on_hover = on_hover;
    button->user_data = user_data;
    LOG_INFO("Button hover callback registered");
}

void aroma_button_set_colors(AromaNode *button_node, uint32_t idle_color, uint32_t hover_color,
                             uint32_t pressed_color, uint32_t text_color)
{
    if (!button_node)
    {
        LOG_ERROR("Invalid button node");
        return;
    }

    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
    {
        LOG_ERROR("Button widget pointer is NULL");
        return;
    }

    button->idle_color = idle_color;
    button->hover_color = hover_color;
    button->pressed_color = pressed_color;
    button->text_color = text_color;
    button->use_theme_colors = false;
    if (button->is_fab)
    {
        button->fab_custom_colors = true;
        button->fab_background = idle_color;
        button->fab_foreground = text_color;
    }
    LOG_INFO("Button colors updated");
    aroma_node_invalidate(button_node);
}

static void __aroma_button_autosize(AromaButton *button)
{
    if (!button)
        return;

    int content_width = 0;

    if (button->font && button->label[0] != '\0')
    {
        int raw_w = aroma_font_get_line_width(button->font, button->label);
        content_width += (int)(raw_w * button->text_scale);
    }

    if (button->icon_font && button->icon[0] != '\0')
    {
        int raw_icon_w = aroma_font_get_line_width(button->icon_font, button->icon);
        int raw_icon_h = aroma_font_get_line_height(button->icon_font);

        float scale = 1.0f;
        if (raw_icon_h > 0 && button->rect.height > 0)
        {
            scale = (button->rect.height * 0.6f) / (float)raw_icon_h;
        }

        content_width += (int)(raw_icon_w * scale);

        if (button->font && button->label[0] != '\0')
        {
            content_width += button->icon_padding;
        }
    }

    if (content_width > 0)
    {
        button->rect.width = content_width + AROMA_DP_I(24);
    }
}

void aroma_button_set_font(AromaNode *button_node, AromaFont *font)
{
    if (!button_node)
        return;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
        return;

    button->font = font;
    if (button->is_fab)
    {
        __button_fab_recompute(button, button_node);
    }
    else
    {
        __aroma_button_autosize(button);
        aroma_button_update_text_position(button);
    }
    aroma_node_invalidate(button_node);
}

void aroma_button_set_type(AromaNode *button_node, AromaButtonType type)
{
    if (!button_node)
        return;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
        return;
    if (type < BUTTON_TYPE_FILLED || type > BUTTON_TYPE_ELEVATED)
        return;

    button->type = type;
    aroma_node_invalidate(button_node);
}

AromaButtonType aroma_button_get_type(AromaNode *button_node)
{
    if (!button_node || !button_node->node_widget_ptr)
        return BUTTON_TYPE_FILLED;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    return button->type;
}

void aroma_button_set_icon(AromaNode *button_node, const char *icon, AromaFont *icon_font)
{
    if (!button_node)
        return;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
        return;

    if (icon)
    {
        snprintf(button->icon, sizeof(button->icon), "%s", icon);
    }
    else
    {
        button->icon[0] = '\0';
    }

    button->icon_font = icon_font;
    if (button->is_fab)
    {
        __button_fab_recompute(button, button_node);
    }
    else
    {
        __aroma_button_autosize(button);
    }
    aroma_node_invalidate(button_node);
}

void aroma_button_set_text_scale(AromaNode *button_node, float scale)
{
    if (!button_node || scale <= 0)
        return;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
        return;

    button->text_scale = scale;
    aroma_button_update_text_position(button);
    aroma_node_invalidate(button_node);
}

void aroma_button_apply_style(AromaNode *button_node, const struct AromaStyle *style)
{
    if (!button_node || !style)
        return;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
        return;

    button->idle_color = style->idle_color;
    button->hover_color = style->hover_color;
    button->pressed_color = style->active_color;
    button->text_color = style->text_color;
    button->use_theme_colors = false;
    aroma_node_invalidate(button_node);
}
bool aroma_button_handle_mouse_event(AromaNode *button_node, int mouse_x, int mouse_y, bool is_clicked)
{
    if (!button_node)
        return false;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button || button->disabled)
        return false;

    int adjusted_x = mouse_x;
    int adjusted_y = mouse_y;

    AromaNode *cur = button_node->parent_node;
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

    bool is_in_bounds = aroma_button_point_in_bounds(button, adjusted_x, adjusted_y);

    AromaButtonState prev_state = button->state;

    if (is_in_bounds)
    {
        if (is_clicked)
        {
            button->state = BUTTON_STATE_PRESSED;
        }
        else if (button->state == BUTTON_STATE_PRESSED)
        {
            button->state = BUTTON_STATE_RELEASED;
            if (button->on_click)
            {
                LOG_INFO("Button clicked: %s", button->label);
                button->on_click(button_node, button->user_data);
            }
            if (button->is_fab && button->fab_on_click)
                button->fab_on_click(button->fab_user_data);
        }
        else
        {
            button->state = button->is_fab ? BUTTON_STATE_HOVER : BUTTON_STATE_IDLE;
            if (prev_state != BUTTON_STATE_HOVER && button->on_hover)
            {
                LOG_INFO("Button hovered: %s", button->label);
                button->on_hover(button_node, button->user_data);
            }
        }
    }
    else
    {
        button->state = BUTTON_STATE_IDLE;
    }

    if (button->state != prev_state)
        aroma_node_invalidate(button_node);

    return is_in_bounds;
}
void aroma_button_update_label(AromaNode *button_node, const char *label)
{
    if (!button_node)
        return;
    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
        return;

    snprintf(button->label, sizeof(button->label), "%s", label ? label : "");
    aroma_node_set_accessibility_label(button_node, button->label);
    if (button->is_fab)
    {
        __button_fab_recompute(button, button_node);
    }
    else
    {
        aroma_button_update_text_position(button);
    }
    aroma_node_invalidate(button_node);
}

void aroma_button_set_label(AromaNode *button_node, const char *label)
{
    aroma_button_update_label(button_node, label);
}

static void aroma_button_apply_type_theme(AromaButton *button)
{
    if (!button)
        return;
    AromaTheme theme = aroma_theme_get_global();
    switch (button->type)
    {
    case BUTTON_TYPE_TONAL:
        button->idle_color = theme.colors.primary_light;
        button->hover_color = theme.colors.primary_light;
        button->pressed_color = aroma_color_adjust(theme.colors.primary_light, -0.12f);
        button->text_color = theme.colors.primary;
        button->shadow_color = 0;
        break;
    case BUTTON_TYPE_OUTLINED:
    case BUTTON_TYPE_TEXT:
        button->idle_color = theme.colors.surface;
        button->hover_color = aroma_color_blend(theme.colors.surface, theme.colors.primary, 0.12f);
        button->pressed_color = aroma_color_blend(theme.colors.surface, theme.colors.primary, 0.20f);
        button->text_color = theme.colors.primary;
        button->shadow_color = 0;
        break;
    case BUTTON_TYPE_ELEVATED:
        button->idle_color = theme.colors.surface;
        button->hover_color = theme.colors.surface;
        button->pressed_color = aroma_color_adjust(theme.colors.surface, -0.08f);
        button->text_color = theme.colors.primary;
        button->shadow_color = 0x44000000;
        break;
    case BUTTON_TYPE_FILLED:
    default:
        button->idle_color = theme.colors.primary;
        button->hover_color = theme.colors.primary;
        button->pressed_color = theme.colors.primary_dark;
        button->text_color = theme.colors.surface;
        button->shadow_color = 0x22222222;
        break;
    }
}

static void aroma_button_draw_fab(AromaButton *button, AromaNode *node,
                                  size_t window_id)
{
    if (!button || !node || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    uint64_t now = aroma_time_now_ms();
    float dt = button->fab_last_ms ? (float)(now - button->fab_last_ms) / 1000.0f : 0.016f;
    button->fab_last_ms = now;
    if (dt > 0.05f)
        dt = 0.05f;
    float factor = 1.0f - expf(-16.0f * dt);
    bool hovered = button->state == BUTTON_STATE_HOVER ||
                   button->state == BUTTON_STATE_PRESSED;
    bool pressed = button->state == BUTTON_STATE_PRESSED;
    float hover_target = hovered && !button->disabled ? 1.0f : 0.0f;
    float press_target = pressed && !button->disabled ? 1.0f : 0.0f;
    button->fab_hover_mix += (hover_target - button->fab_hover_mix) * factor;
    button->fab_press_mix += (press_target - button->fab_press_mix) * factor;
    bool animating = fabsf(button->fab_hover_mix - hover_target) > 0.003f ||
                     fabsf(button->fab_press_mix - press_target) > 0.003f;
    if (button->fab_ticker)
        m3_ticker_set((AromaM3Ticker *)button->fab_ticker, node, animating);

    AromaTheme theme = m3_theme();
    uint32_t bg, fg;
    if (button->fab_custom_colors)
    {
        bg = button->fab_background;
        fg = button->fab_foreground;
    }
    else
    {
        switch (button->fab_variant)
        {
        case AROMA_BUTTON_FAB_TONAL:
            bg = m3_secondary_container();
            fg = m3_on_secondary_container();
            break;
        case AROMA_BUTTON_FAB_SURFACE:
            bg = m3_surface_container_high();
            fg = theme.colors.primary;
            break;
        case AROMA_BUTTON_FAB_PRIMARY:
        default:
            bg = m3_primary_container();
            fg = m3_on_primary_container();
            break;
        }
    }

    if (button->disabled)
    {
        bg = aroma_color_blend(theme.colors.surface, fg, 0.12f);
        fg = aroma_color_blend(fg, theme.colors.surface, 0.38f);
    }
    else
    {
        bg = m3_state_color(bg, fg, 0.08f * button->fab_hover_mix +
                                    0.12f * button->fab_press_mix);
    }

    float radius;
    if (button->label[0] != '\0')
        radius = m3_dp_f(16);
    else if (button->fab_size == AROMA_BUTTON_FAB_SMALL)
        radius = m3_dp_f(12);
    else if (button->fab_size == AROMA_BUTTON_FAB_LARGE)
        radius = m3_dp_f(28);
    else
        radius = m3_dp_f(16);

    float elevation = 2.0f + button->fab_hover_mix * 1.5f -
                      button->fab_press_mix * 0.8f;
    if (button->disabled)
        elevation = 0.0f;
    m3_draw_shadow(window_id, button->rect.x, button->rect.y, button->rect.width,
                   button->rect.height, radius, elevation);

    gfx->fill_rectangle(window_id, button->rect.x, button->rect.y,
                        button->rect.width, button->rect.height, bg, true, radius);

    AromaFont *font = button->font ? button->font : m3_default_font(node);
    AromaFont *icon_font = button->icon_font ? button->icon_font : font;
    int icon_size;
    if (button->label[0] != '\0' || button->fab_size != AROMA_BUTTON_FAB_LARGE)
        icon_size = m3_dp(24);
    else
        icon_size = m3_dp(36);

    float text_scale = 1.0f;
    if (font)
    {
        int natural = aroma_font_get_px_size(font);
        if (natural > 0)
            text_scale = (float)m3_dp(14) / (float)natural;
        if (text_scale > 1.15f)
            text_scale = 1.15f;
        if (text_scale < 0.6f)
            text_scale = 0.6f;
    }

    if (button->label[0] != '\0' && font)
    {
        float text_w = m3_text_width(window_id, font, button->label, text_scale);
        int content_w = (button->icon[0] ? icon_size + m3_dp(8) : 0) +
                        (int)(text_w + 0.5f);
        int start_x = button->rect.x + (button->rect.width - content_w) / 2;
        int cy = button->rect.y + button->rect.height / 2;
        if (button->icon[0] && icon_font)
        {
            m3_draw_icon(window_id, icon_font, button->icon,
                         start_x + icon_size / 2, cy, icon_size, fg);
            start_x += icon_size + m3_dp(8);
        }
        int line_h = (int)(aroma_font_get_line_height(font) * text_scale + 0.5f);
        int text_x = start_x;
        int max_w = button->rect.x + button->rect.width - m3_dp(16) - text_x;
        m3_draw_text(window_id, font, button->label, text_x,
                     cy - line_h / 2, max_w, fg, text_scale);
    }
    else
    {
        int cy = button->rect.y + button->rect.height / 2;
        int cx = button->rect.x + button->rect.width / 2;
        if (button->icon[0] && icon_font)
            m3_draw_icon(window_id, icon_font, button->icon, cx, cy, icon_size, fg);
    }
}

void aroma_button_draw(AromaNode *button_node, size_t window_id)
{
    if (!button_node)
    {
        LOG_ERROR("Invalid button node for drawing");
        return;
    }

    AromaButton *button = (AromaButton *)button_node->node_widget_ptr;
    if (!button)
    {
        LOG_ERROR("Button widget pointer is NULL");
        return;
    }

    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx)
    {
        LOG_ERROR("Graphics interface not available");
        return;
    }

    if (button->is_fab)
    {
        aroma_button_draw_fab(button, button_node, window_id);
        return;
    }

    if (button->use_theme_colors)
    {
        aroma_button_apply_type_theme(button);
    }

    uint32_t button_color;
    switch (button->state)
    {
    case BUTTON_STATE_PRESSED:
        button_color = button->pressed_color;
        break;
    case BUTTON_STATE_HOVER:
        button_color = button->hover_color;
        break;
    default:
        button_color = button->idle_color;
        break;
    }

    bool draw_bg = true;
    bool draw_border = false;
    if (button->type == BUTTON_TYPE_OUTLINED || button->type == BUTTON_TYPE_TEXT)
    {
        draw_bg = (button->state == BUTTON_STATE_PRESSED);
        draw_border = (button->type == BUTTON_TYPE_OUTLINED);
    }

    if (draw_bg && button->shadow_color != 0)
    {
        gfx->fill_rectangle(
            window_id,
            button->rect.x + (int)AROMA_DP(1),
            button->rect.y + (int)AROMA_DP(2),
            button->rect.width,
            button->rect.height,
            button->shadow_color,
            true,
            button->corner_radius);
    }

    if (draw_bg)
    {
        gfx->fill_rectangle(
            window_id,
            button->rect.x,
            button->rect.y,
            button->rect.width,
            button->rect.height,
            button_color,
            true,
            button->corner_radius);
    }

    if (draw_border && gfx->draw_hollow_rectangle)
    {
        gfx->draw_hollow_rectangle(
            window_id,
            button->rect.x,
            button->rect.y,
            button->rect.width,
            button->rect.height,
            button->use_theme_colors
                ? aroma_theme_get_global().colors.border
                : button->idle_color,
            (int)AROMA_DP(1) < 1 ? 1 : (int)AROMA_DP(1),
            true,
            button->corner_radius);
    }
    if (button->label[0] != '\0' || button->icon[0] != '\0')
    {
        if (gfx->render_text)
        {

            const int padding = AROMA_DP_I(6);

            float icon_scale = button->text_scale;
            float icon_w = 0;
            float icon_h_scaled = 0;

            if (button->icon[0] != '\0' && button->icon_font)
            {
                int raw_h = aroma_font_get_line_height(button->icon_font);
                if (raw_h > 0 && button->rect.height > 0)
                {
                    float target = button->rect.height * 0.6f;
                    icon_scale = target / (float)raw_h;
                }
                icon_h_scaled = raw_h * icon_scale;
                icon_w = (float)aroma_font_get_px_size(button->icon_font) * icon_scale;
            }

            float gap = (button->label[0] != '\0' && button->icon[0] != '\0') ? (float)button->icon_padding : 0;


            float raw_text_w = 0.0f;
            if (button->label[0] != '\0' && button->font)
            {
                if (button->text_scale > 0.0001f && button->text_width > 0.0f)
                    raw_text_w = button->text_width / button->text_scale;
                else
                    raw_text_w = (float)aroma_font_get_line_width(button->font,
                                                                  button->label);
            }
            float eff_scale = button->text_scale;
            if (raw_text_w > 0.0f)
            {
                float avail_w = (float)button->rect.width - 2.0f * (float)padding;
                if (avail_w < 1.0f)
                    avail_w = 1.0f;
                float room = avail_w - icon_w - gap;
                if (room < 1.0f)
                    room = 1.0f;
                float fit = room / raw_text_w;
                if (fit < eff_scale)
                    eff_scale = fit;
                if (eff_scale < 0.5f)
                    eff_scale = 0.5f;
            }
            float eff_text_w = raw_text_w * eff_scale;
            int eff_line_h = button->font
                                 ? (int)(aroma_font_get_line_height(button->font) * eff_scale + 0.5f)
                                 : (int)(button->line_height + 0.5f);
            if (eff_line_h < 1)
                eff_line_h = 1;

            float total_w = icon_w + gap + eff_text_w;

            float content_start_x = button->rect.x + (button->rect.width - total_w) / 2.0f;
            if (content_start_x < button->rect.x + padding)
                content_start_x = button->rect.x + padding;


            bool clipped = false;
            if (gfx->graphics_set_clip && gfx->graphics_clear_clip)
            {
                gfx->graphics_set_clip(button->rect.x, button->rect.y,
                                       button->rect.width, button->rect.height);
                clipped = true;
            }

            float current_x = content_start_x;

            if (button->icon[0] != '\0' && button->icon_font)
            {
                float icon_y = button->rect.y + (button->rect.height - icon_h_scaled) / 2.0f;

                gfx->render_text(window_id, button->icon_font, button->icon,
                                 current_x, icon_y,
                                 button->text_color, icon_scale);

                current_x += icon_w + gap;
            }

            if (button->label[0] != '\0')
            {
                float text_y = button->rect.y + (button->rect.height - (float)eff_line_h) / 2.0f;

                gfx->render_text(window_id, button->font, button->label,
                                 current_x, text_y,
                                 button->text_color, eff_scale);
            }

            if (clipped)
                gfx->graphics_clear_clip();
        }
    }
}

void aroma_button_destroy(AromaNode *button_node)
{
    if (!button_node)
        return;
    __destroy_node(button_node);
    LOG_INFO("Button destroyed");
}

static bool __button_default_mouse_handler(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node)
        return false;
    AromaButton *btn = (AromaButton *)event->target_node->node_widget_ptr;
    if (!btn || btn->disabled)
        return false;

    AromaButtonState prev_state = btn->state;
    bool in_bounds = false;
    int x = 0, y = 0;
    bool handle_logic = false;
    bool is_down = false;

    switch (event->event_type)
    {
    case EVENT_TYPE_MOUSE_CLICK:
        if (btn->active_pointer_id != -1)
            return false;
        handle_logic = true;
        is_down = true;
        x = event->data.mouse.x;
        y = event->data.mouse.y;
        break;
    case EVENT_TYPE_MOUSE_RELEASE:
        if (btn->active_pointer_id != -1)
            return false;
        handle_logic = true;
        is_down = false;
        x = event->data.mouse.x;
        y = event->data.mouse.y;
        break;
    case EVENT_TYPE_MOUSE_MOVE:
    case EVENT_TYPE_MOUSE_ENTER:
        if (btn->active_pointer_id != -1)
            return false;
        handle_logic = true;
        is_down = (btn->state == BUTTON_STATE_PRESSED);
        x = event->data.mouse.x;
        y = event->data.mouse.y;
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (btn->active_pointer_id != -1)
            return false;
        if (btn->state != BUTTON_STATE_IDLE)
        {
            btn->state = BUTTON_STATE_IDLE;
            aroma_node_invalidate(event->target_node);
        }
        __button_request_redraw(user_data);
        return false;

    case EVENT_TYPE_TOUCH_DOWN:
        if (btn->active_pointer_id == -1)
        {
            btn->active_pointer_id = event->data.touch.id;
            handle_logic = true;
            is_down = true;
            x = event->data.touch.x;
            y = event->data.touch.y;
        }
        break;
    case EVENT_TYPE_TOUCH_UP:
        if (btn->active_pointer_id == event->data.touch.id)
        {
            btn->active_pointer_id = -1;
            handle_logic = true;
            is_down = false;
            x = event->data.touch.x;
            y = event->data.touch.y;
        }
        break;
    case EVENT_TYPE_TOUCH_MOVE:
        if (btn->active_pointer_id == event->data.touch.id)
        {
            handle_logic = true;
            is_down = true;
            x = event->data.touch.x;
            y = event->data.touch.y;
        }
        break;
    default:
        break;
    }

    if (handle_logic)
    {
        in_bounds = aroma_button_handle_mouse_event(event->target_node, x, y, is_down);
    }

    if (btn->state != prev_state && user_data)
        __button_request_redraw(user_data);
    return in_bounds;
}

bool aroma_button_setup_events(AromaNode *button_node, void (*on_redraw_callback)(void *), void *user_data)
{
    if (!button_node)
        return false;
    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_MOUSE_CLICK, __button_default_mouse_handler, (void *)on_redraw_callback, 90);
    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_MOUSE_RELEASE, __button_default_mouse_handler, (void *)on_redraw_callback, 90);
    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_MOUSE_MOVE, __button_default_mouse_handler, (void *)on_redraw_callback, 80);
    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_MOUSE_ENTER, __button_default_mouse_handler, (void *)on_redraw_callback, 80);
    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_MOUSE_EXIT, __button_default_mouse_handler, (void *)on_redraw_callback, 80);

    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_TOUCH_DOWN, __button_default_mouse_handler, (void *)on_redraw_callback, 90);
    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_TOUCH_UP, __button_default_mouse_handler, (void *)on_redraw_callback, 90);
    aroma_event_subscribe(button_node->node_id, EVENT_TYPE_TOUCH_MOVE, __button_default_mouse_handler, (void *)on_redraw_callback, 80);
    return true;
}