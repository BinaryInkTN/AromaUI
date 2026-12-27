#include "widgets/aroma_card.h"
#include "widgets/aroma_container.h"
#include "core/aroma_logger.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_style.h"
#include "core/aroma_event.h"
#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include <string.h>
#include <stdlib.h>
#include "aroma_dp.h"
#ifdef __ANDROID__
#include "aroma_android.h"
#endif


typedef struct   AromaCard
{
    AromaRect rect;
    AromaCardType type;
    uint32_t bg_color;
    uint32_t border_color;
    float border_radius;
    uint32_t shadow_color;


    float blur_radius;
    bool use_theme_colors;
    void (*click_callback)(void *user_data);
    void *user_data;

    /* Interactive state. Cards only track hover/press when a tint was set
       via aroma_card_set_states(); otherwise they stay purely decorative. */
    bool interactive;
    float hover_lift;
    float press_lift;
    bool is_hovered;
    bool is_pressed;
} AromaCard;

typedef struct
{
    uint64_t id;
    AromaCard *card;
} CardRegistryEntry;

static CardRegistryEntry *s_card_registry = NULL;
static int s_card_count = 0;
static int s_card_cap = 0;

static void card_registry_add(uint64_t node_id, AromaCard *card)
{
    for (int i = 0; i < s_card_count; i++)
    {
        if (s_card_registry[i].id == node_id)
        {
            s_card_registry[i].card = card;
            return;
        }
    }
    if (s_card_count == s_card_cap)
    {
        int new_cap = s_card_cap ? s_card_cap * 2 : 512;
        CardRegistryEntry *grown = (CardRegistryEntry *)realloc(
            s_card_registry, (size_t)new_cap * sizeof(*grown));
        if (!grown)
            return;
        s_card_registry = grown;
        s_card_cap = new_cap;
    }
    s_card_registry[s_card_count].id = node_id;
    s_card_registry[s_card_count].card = card;
    s_card_count++;
}

static AromaCard *card_registry_get(uint64_t node_id)
{
    for (int i = 0; i < s_card_count; i++)
    {
        if (s_card_registry[i].id == node_id)
            return s_card_registry[i].card;
    }
    return NULL;
}

static void card_registry_remove(uint64_t node_id)
{
    for (int i = 0; i < s_card_count; i++)
    {
        if (s_card_registry[i].id == node_id)
        {
            s_card_registry[i] = s_card_registry[--s_card_count];
            return;
        }
    }
}

#define AROMA_CARD_DEFAULT_FROST_RADIUS_DP 14.0f
#define AROMA_CARD_CORNER_RADIUS_DP 12.0f
#define AROMA_CARD_SHADOW_OFFSET_X_DP 1
#define AROMA_CARD_SHADOW_OFFSET_Y_DP 2

/* Tracks hover/press for interactive cards and repaints on every change.
   Purely decorative cards never register, so there is no cost for them. */
static bool __card_handle_event(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!event || !event->target_node)
        return false;
    AromaCard *card = card_registry_get(event->target_node->node_id);
    if (!card || !card->interactive)
        return false;

    switch (event->event_type)
    {
    case EVENT_TYPE_MOUSE_ENTER:
        card->is_hovered = true;
        aroma_node_invalidate(event->target_node);
        aroma_ui_request_redraw(NULL);
        return true;

    case EVENT_TYPE_MOUSE_EXIT:
        card->is_hovered = false;
        card->is_pressed = false;
        aroma_node_invalidate(event->target_node);
        aroma_ui_request_redraw(NULL);
        return false;

    case EVENT_TYPE_MOUSE_CLICK:
    case EVENT_TYPE_TOUCH_DOWN:
        card->is_pressed = true;
        aroma_node_invalidate(event->target_node);
        aroma_ui_request_redraw(NULL);
        return true;

    case EVENT_TYPE_MOUSE_RELEASE:
    case EVENT_TYPE_TOUCH_UP:
        card->is_pressed = false;
        aroma_node_invalidate(event->target_node);
        aroma_ui_request_redraw(NULL);
        if (card->click_callback)
            card->click_callback(card->user_data);
        return true;

    default:
        break;
    }
    return false;
}

#ifdef __ANDROID__
static inline int card_dp(int dp) { return aroma_android_dp_to_px(dp); }
static inline float card_dp_f(float dp) { return aroma_android_dp_to_px_f(dp); }
#else
static inline int card_dp(int dp) { return dp; }
static inline float card_dp_f(float dp) { return dp; }
#endif

void aroma_card_draw(AromaNode *card_node, size_t window_id)
{
    if (!card_node)
        return;
    if (aroma_node_is_hidden(card_node))
        return;

    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return;

    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx)
        return;

    AromaRect *r = (AromaRect *)card_node->node_widget_ptr;
    if (r)
    {
        card->rect = *r;
    }

    if (card->use_theme_colors)
    {
        AromaTheme theme = aroma_theme_get_global();
        if (card->type == CARD_TYPE_FILLED) {
            card->bg_color = aroma_color_blend(theme.colors.surface, theme.colors.primary, 0.2f);
        } else if (card->type == CARD_TYPE_GLASS) {
            uint8_t r, g, b;
            aroma_color_extract_rgb(theme.colors.surface, &r, &g, &b);
            card->bg_color = aroma_color_rgba(r, g, b, 180);
        } else {
            card->bg_color = theme.colors.surface;
        }
        card->border_color = theme.colors.border;

        if (card->type == CARD_TYPE_GLASS) {
            uint8_t r, g, b;
            aroma_color_extract_rgb(theme.colors.border, &r, &g, &b);
            card->border_color = aroma_color_rgba(255, 255, 255, 60);
        }
    }

    if (card->type == CARD_TYPE_ELEVATED && card->shadow_color != 0)
    {
        gfx->fill_rectangle(window_id,
                            card->rect.x + card_dp(AROMA_CARD_SHADOW_OFFSET_X_DP), card->rect.y + card_dp(AROMA_CARD_SHADOW_OFFSET_Y_DP),
                            card->rect.width, card->rect.height,
                            card->shadow_color, true, card->border_radius);
    }


    if (card->type == CARD_TYPE_GLASS && card->blur_radius > 0.0f &&
        gfx->blur_backdrop)
    {
        gfx->blur_backdrop(window_id,
                           card->rect.x, card->rect.y,
                           card->rect.width, card->rect.height,
                           card->blur_radius, card->border_radius);
    }

    uint32_t fill = card->bg_color;
    if (card->interactive)
    {
        if (card->is_pressed)
            fill = aroma_color_adjust(fill, card->press_lift);
        else if (card->is_hovered)
            fill = aroma_color_adjust(fill, card->hover_lift);
    }

    gfx->fill_rectangle(window_id,
                        card->rect.x, card->rect.y,
                        card->rect.width, card->rect.height,
                        fill, true, card->border_radius);

    if (card->type == CARD_TYPE_OUTLINED || card->type == CARD_TYPE_GLASS)
    {
        gfx->draw_hollow_rectangle(window_id,
                                   card->rect.x, card->rect.y,
                                   card->rect.width, card->rect.height,
                                   card->border_color, card_dp(1) < 1 ? 1 : card_dp(1), true, card->border_radius);
    }
}

AromaNode *aroma_card_create(AromaNode *parent, int x, int y, int width, int height, AromaCardType type)
{
    if (!parent)
        return NULL;

    AromaNode *node = aroma_container_create(parent, x, y, width, height);
    if (!node)
        return NULL;

    aroma_node_set_layout_mode(node, AROMA_LAYOUT_MODE_NONE);
    aroma_node_set_flex_direction(node, 0);
    aroma_node_set_justify_content(node, 0);
    aroma_node_set_align_items(node, 0);

    AromaCard *card = (AromaCard *)calloc(1, sizeof(AromaCard));
    if (!card)
        return node;

    AromaRect *node_rect = aroma_node_get_rect(node);
    if (node_rect)
        card->rect = *node_rect;
    card->type = type;

    AromaTheme theme = aroma_theme_get_global();
    if (type == CARD_TYPE_FILLED) {
        card->bg_color = aroma_color_blend(theme.colors.surface, theme.colors.primary_light, 0.08f);
    } else if (type == CARD_TYPE_GLASS) {
        uint8_t r, g, b;
        aroma_color_extract_rgb(theme.colors.surface, &r, &g, &b);
        card->bg_color = aroma_color_rgba(r, g, b, 180);
    } else {
        card->bg_color = theme.colors.surface;
    }

    card->border_color = theme.colors.border;
    if (type == CARD_TYPE_GLASS) {
        card->border_color = aroma_color_rgba(255, 255, 255, 60);
    }
    card->border_radius = card_dp_f(AROMA_CARD_CORNER_RADIUS_DP);
    card->shadow_color = 0x40000000;

    card->blur_radius = (type == CARD_TYPE_GLASS) ? card_dp_f(AROMA_CARD_DEFAULT_FROST_RADIUS_DP) : 0.0f;
    card->use_theme_colors = true;
    card->click_callback = NULL;
    card->user_data = NULL;
    card->interactive = false;
    card->hover_lift = 0.06f;
    card->press_lift = -0.10f;
    card->is_hovered = false;
    card->is_pressed = false;

    card_registry_add(node->node_id, card);

    aroma_node_set_draw_cb(node, aroma_card_draw);

    return node;
}

void aroma_card_set_colors(AromaNode *card_node, uint32_t bg_color, uint32_t border_color)
{
    if (!card_node)
        return;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return;
    if (card->type == CARD_TYPE_GLASS)
    {
        uint8_t r, g, b;
        aroma_color_extract_rgb(bg_color, &r, &g, &b);
        bg_color = aroma_color_rgba(r, g, b, 180);
        aroma_color_extract_rgb(border_color, &r, &g, &b);
        border_color = aroma_color_rgba(r, g, b, 72);
    }
    card->bg_color = bg_color;
    card->border_color = border_color;
    card->use_theme_colors = false;
    aroma_node_invalidate(card_node);
}

void aroma_card_set_corner_radius(AromaNode *card_node, float radius_px)
{
    if (!card_node)
        return;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return;
    card->border_radius = radius_px < 0.0f ? 0.0f : radius_px;
    aroma_node_invalidate(card_node);
}

void aroma_card_set_click_callback(AromaNode *card_node, void (*callback)(void *user_data), void *user_data)
{
    if (!card_node)
        return;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return;
    card->click_callback = callback;
    card->user_data = user_data;
}

void aroma_card_set_states(AromaNode *card_node, float hover_lift, float press_lift)
{
    if (!card_node)
        return;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return;

    card->hover_lift = hover_lift;
    card->press_lift = press_lift;

    if (card->interactive)
        return;
    card->interactive = true;

    /* Subscribe once, the first time a card is made interactive. */
    aroma_event_subscribe(card_node->node_id, EVENT_TYPE_MOUSE_ENTER,
                          __card_handle_event, NULL, 35);
    aroma_event_subscribe(card_node->node_id, EVENT_TYPE_MOUSE_EXIT,
                          __card_handle_event, NULL, 35);
    aroma_event_subscribe(card_node->node_id, EVENT_TYPE_MOUSE_CLICK,
                          __card_handle_event, NULL, 70);
    aroma_event_subscribe(card_node->node_id, EVENT_TYPE_MOUSE_RELEASE,
                          __card_handle_event, NULL, 70);
    aroma_event_subscribe(card_node->node_id, EVENT_TYPE_TOUCH_DOWN,
                          __card_handle_event, NULL, 70);
    aroma_event_subscribe(card_node->node_id, EVENT_TYPE_TOUCH_UP,
                          __card_handle_event, NULL, 70);
}

void aroma_card_set_backdrop_blur(AromaNode *card_node, float radius_px)
{
    if (!card_node)
        return;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return;
    card->blur_radius = radius_px < 0.0f ? 0.0f : radius_px;
    aroma_node_invalidate(card_node);
}

float aroma_card_get_backdrop_blur(AromaNode *card_node)
{
    if (!card_node)
        return 0.0f;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return 0.0f;
    return card->blur_radius;
}
bool aroma_card_is_card(AromaNode *node)
{
    if (!node)
        return false;
    return card_registry_get(node->node_id) != NULL;
}

bool aroma_card_get_fill_color(AromaNode *card_node, uint32_t *out_color)
{
    if (!card_node || !out_color)
        return false;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (!card)
        return false;
    if (card->use_theme_colors) {
        AromaTheme theme = aroma_theme_get_global();
        if (card->type == CARD_TYPE_FILLED)
            *out_color = aroma_color_blend(theme.colors.surface,
                                           theme.colors.primary, 0.2f);
        else
            *out_color = theme.colors.surface;
    } else {
        *out_color = card->bg_color;
    }
    return true;
}

void aroma_card_destroy(AromaNode *card_node)
{
    if (!card_node)
        return;
    AromaCard *card = card_registry_get(card_node->node_id);
    if (card)
    {
        card_registry_remove(card_node->node_id);
        free(card);
    }
}
