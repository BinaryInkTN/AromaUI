/*
 * Material You gallery
 *
 * A phone-first showcase for AromaUI's Material 3 widget suite.  The page is
 * one long, responsive gallery: every interactive surface is backed by the
 * public Material 3 widgets in <aroma_widgets.h>, with modal overlays for the
 * components that need one.
 */

#include <aroma.h>

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef __ANDROID__
#include <android_native_app_glue.h>
#endif

#define TOP_BAR_H 112
#define NAV_BAR_H 80
#define PHONE_MAX_W 700
#define CONTENT_MAX_W 560

typedef struct App {
    AromaWindow *window;
    AromaNode *root;
    AromaTheme theme;

    AromaFont *display;
    AromaFont *title;
    AromaFont *body;
    AromaFont *caption;
    AromaFont *icon;

    int screen_w;
    int screen_h;
    int phone;
    int content_x;
    int content_w;
    int content_view_h;
    int page_left;
    int card_w;
    int content_top;

    AromaNode *scroll;
    AromaNode *top_bar;
    AromaNode *nav_bar;
    AromaNode *fixed_rail;
    AromaNode *preview_rail;
    AromaNode *fab;
    AromaNode *fab_badge;

    AromaNode *search_bar;
    AromaNode *segmented;
    AromaNode *text_outlined;
    AromaNode *text_filled;
    AromaNode *range;
    AromaNode *range_label;
    AromaNode *progress;
    AromaNode *progress_label;
    AromaNode *input_status;
    AromaNode *refresh_label;
    AromaNode *seg_status;

    AromaNode *pull;
    AromaNode *bottom_app_bar;
    AromaNode *tooltip;
    AromaNode *bottom_sheet;
    AromaNode *side_sheet;
    AromaNode *search_view;
    AromaNode *drawer;
    AromaNode *snackbar;
    AromaNode *side_switches[3];
    AromaNode *quick_switches[2];
    bool side_settings[3];
    bool quick_settings[2];

    int saves;
    uint64_t refresh_done_ms;

    int tooltip_anchor_x;
    int tooltip_anchor_y;
    int tooltip_anchor_w;
    int tooltip_anchor_h;
} App;

static App g;

static const char *const k_search_items[] = {
    "Floating action button", "Badges", "Top app bar", "Navigation rail",
    "Bottom sheet", "Side sheet", "Textbox", "Slider (range)",
    "Progress indicator", "Search view", "Tooltip", "Pull to refresh"
};
static const char *const k_search_icons[] = {
    AROMA_ICON_ADD, AROMA_ICON_NOTIFICATIONS, AROMA_ICON_MENU,
    AROMA_ICON_WIDGETS, AROMA_ICON_LAYERS, AROMA_ICON_LAYERS,
    AROMA_ICON_EDIT, AROMA_ICON_TUNE, AROMA_ICON_REFRESH,
    AROMA_ICON_SEARCH, AROMA_ICON_PLAY_ARROW, AROMA_ICON_REFRESH
};
#define SEARCH_ITEM_COUNT \
    ((int)(sizeof(k_search_items) / sizeof(k_search_items[0])))

static bool search_query_matches(const char *text, const char *query)
{
    if (!query || !*query)
        return true;
    if (!text)
        return false;
    size_t qlen = strlen(query);
    for (const char *p = text; *p; ++p)
    {
        size_t i = 0;
        while (i < qlen && p[i] &&
               tolower((unsigned char)p[i]) ==
                   tolower((unsigned char)query[i]))
            ++i;
        if (i == qlen)
            return true;
    }
    return false;
}

static void rebuild_search_suggestions(AromaNode *view, const char *query)
{
    if (!view)
        return;
    aroma_search_view_clear_suggestions(view);
    for (int i = 0; i < SEARCH_ITEM_COUNT; ++i)
    {
        if (search_query_matches(k_search_items[i], query))
        {
            aroma_search_view_add_suggestion(view, k_search_items[i],
                                             "Material 3 component",
                                             k_search_icons[i], g.icon);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Units                                                                     */
/* ------------------------------------------------------------------------- */

static int dp(int value)
{
#ifdef __ANDROID__
    return aroma_android_dp_to_px(value);
#else
    return value;
#endif
}

/* Widget rects are in physical pixels on Android while the public widget
 * setters take dp, so convert before handing node geometry back to a widget. */
static int px_to_dp(int value)
{
#ifdef __ANDROID__
    return aroma_android_px_to_dp(value);
#else
    return value;
#endif
}

/* Content is authored in screen coordinates but every content node is a direct
   child of the scrolling container, which itself sits below the top app bar.
   Convert screen coordinates to the container's local space. */
static int local_x(AromaNode *parent, int x)
{
    (void)parent;
    return x - g.content_x;
}

static int local_y(AromaNode *parent, int y)
{
    (void)parent;
    return y - TOP_BAR_H;
}

static uint32_t blend(uint32_t a, uint32_t b, float amount)
{
    return aroma_color_blend(a, b, amount);
}

/* ------------------------------------------------------------------------- */
/* Small builders                                                            */
/* ------------------------------------------------------------------------- */

static AromaNode *make_label(AromaNode *parent, const char *text,
                             int x, int y, AromaFont *font, uint32_t color)
{
    AromaNode *label = aroma_label_create(parent, text, local_x(parent, x),
                                          local_y(parent, y),
                                          LABEL_STYLE_LABEL_LARGE);
    if (label && font)
        aroma_label_set_font(label, font);
    if (label)
        aroma_label_set_color(label, color);
    return label;
}

static AromaNode *make_icon(AromaNode *parent, const char *glyph,
                            int x, int y, uint32_t color, float scale)
{
    AromaNode *icon = make_label(parent, glyph, x, y, g.icon, color);
    if (icon && scale != 1.0f)
        aroma_label_set_scale(icon, scale);
    return icon;
}

/* Children of the pull-to-refresh content area already use local coordinates. */
static AromaNode *make_local_label(AromaNode *parent, const char *text,
                                   int x, int y, AromaFont *font,
                                   uint32_t color)
{
    AromaNode *label = aroma_label_create(parent, text, x, y,
                                          LABEL_STYLE_LABEL_LARGE);
    if (label && font)
        aroma_label_set_font(label, font);
    if (label)
        aroma_label_set_color(label, color);
    return label;
}

static AromaNode *make_local_icon(AromaNode *parent, const char *glyph,
                                  int x, int y, uint32_t color)
{
    AromaNode *icon = make_local_label(parent, glyph, x, y, g.icon, color);
    if (icon)
        aroma_label_set_scale(icon, 1.1f);
    return icon;
}

static AromaNode *make_card(AromaNode *parent, int x, int y, int w, int h,
                            AromaCardType type, uint32_t bg)
{
    AromaNode *card = aroma_card_create(parent, local_x(parent, x),
                                        local_y(parent, y), w, h, type);
    if (card && bg != 0)
        aroma_card_set_colors(card, bg, 0);
    return card;
}

static AromaNode *make_button(AromaNode *parent, const char *text,
                              int x, int y, int w, int h,
                              AromaButtonType type,
                              bool (*on_click)(AromaNode *, void *))
{
    AromaNode *button = aroma_ui_button_with_type(
        parent, text, local_x(parent, x), local_y(parent, y), w, h, type,
        on_click, NULL, g.body);
    if (button && button->node_widget_ptr)
    {
        AromaButton *b = (AromaButton *)button->node_widget_ptr;
        /* Buttons autosize to their label when a font is set; restore the
         * grid width the gallery authored. */
        b->rect.width = dp(w);
        b->rect.height = dp(h);
        b->corner_radius = (float)dp(h / 2);
        b->text_scale = 0.92f;
        aroma_node_invalidate(button);
    }
    return button;
}

static void section_heading(const char *title, const char *subtitle, int y)
{
    make_label(g.scroll, title, g.page_left, y, g.title,
               g.theme.colors.text_primary);
    make_label(g.scroll, subtitle, g.page_left, y + 26, g.caption,
               g.theme.colors.text_secondary);
}

/* ------------------------------------------------------------------------- */
/* Snackbar / overlays                                                       */
/* ------------------------------------------------------------------------- */

static void show_snackbar(const char *message)
{
    if (!g.root || !message || !message[0])
        return;
    if (g.snackbar)
    {
        aroma_snackbar_destroy(g.snackbar);
        g.snackbar = NULL;
    }
    g.snackbar = aroma_snackbar_create(g.root, message, 2600);
    if (g.snackbar)
    {
        aroma_snackbar_set_font(g.snackbar, g.body);
        int inset = g.phone ? dp(NAV_BAR_H + 56 + 8) : 0;
        aroma_snackbar_set_bottom_inset(g.snackbar, inset);
        aroma_snackbar_show(g.snackbar);
    }
}

static void hide_overlays(void)
{
    if (g.drawer && aroma_navigation_drawer_is_open(g.drawer))
        aroma_navigation_drawer_hide(g.drawer);
    if (g.bottom_sheet && aroma_bottom_sheet_is_open(g.bottom_sheet))
        aroma_bottom_sheet_hide(g.bottom_sheet);
    if (g.side_sheet && aroma_side_sheet_is_open(g.side_sheet))
        aroma_side_sheet_hide(g.side_sheet);
    if (g.search_view && aroma_search_view_is_open(g.search_view))
        aroma_search_view_hide(g.search_view);
    if (g.tooltip && aroma_tooltip_is_visible(g.tooltip))
        aroma_tooltip_hide(g.tooltip);
}

static void open_drawer(void)
{
    hide_overlays();
    if (g.drawer)
        aroma_navigation_drawer_show(g.drawer);
}

static void open_search(void)
{
    hide_overlays();
    if (g.search_view)
    {
        aroma_search_view_set_query(g.search_view, "");
        rebuild_search_suggestions(g.search_view, "");
        aroma_search_view_show(g.search_view);
    }
}

static void open_bottom_sheet(void)
{
    hide_overlays();
    if (g.bottom_sheet)
        aroma_bottom_sheet_show(g.bottom_sheet);
}

static void open_side_sheet(void)
{
    hide_overlays();
    if (g.side_sheet)
        aroma_side_sheet_show(g.side_sheet);
}

static void show_tooltip(int anchor_x, int anchor_y, int anchor_w, int anchor_h)
{
    if (!g.tooltip)
        return;
    hide_overlays();
    g.tooltip_anchor_x = anchor_x;
    g.tooltip_anchor_y = anchor_y;
    g.tooltip_anchor_w = anchor_w;
    g.tooltip_anchor_h = anchor_h;
    int content_inset = g.root ? px_to_dp(g.root->content_inset_top) : 0;
    aroma_tooltip_set_anchor(g.tooltip, anchor_x, anchor_y, anchor_w,
                                  anchor_h,
                                  anchor_y > content_inset + g.screen_h / 2
                                      ? AROMA_TOOLTIP_TOP
                                      : AROMA_TOOLTIP_BOTTOM);
    aroma_tooltip_show_now(g.tooltip);
}

/* ------------------------------------------------------------------------- */
/* Callbacks                                                                 */
/* ------------------------------------------------------------------------- */

static void update_badges(void)
{
    if (g.fab_badge)
        aroma_badge_set_count(g.fab_badge, g.saves);
    if (g.nav_bar)
        aroma_navigation_bar_set_badge(g.nav_bar, 1, g.saves);
    if (g.fixed_rail)
        aroma_navigation_rail_set_badge(g.fixed_rail, 1, g.saves);
    if (g.preview_rail)
        aroma_navigation_rail_set_badge(g.preview_rail, 1, g.saves);
}

static void on_fab(void *userdata)
{
    (void)userdata;
    g.saves++;
    if (g.saves > 99)
        g.saves = 99;
    update_badges();
    show_snackbar("Saved to your Material You library");
}

static void on_more_drawer(void *userdata)
{
    (void)userdata;
    open_drawer();
}

static void on_more_search(void *userdata)
{
    (void)userdata;
    open_search();
}

static bool on_search_view_change(AromaNode *node, const char *text,
                                  void *userdata)
{
    (void)userdata;
    rebuild_search_suggestions(node, text);
    return true;
}

static int scroll_target(int screen_y)
{
    return screen_y <= TOP_BAR_H ? 0 : dp(screen_y - TOP_BAR_H);
}

static int search_target_y(const char *text)
{
    static const struct {
        const char *name;
        int y;
    } targets[] = {
        { "Floating action button", 324 },
        { "Badges", 324 },
        { "Top app bar", 0 },
        { "Navigation rail", 1188 },
        { "Bottom sheet", 2116 },
        { "Side sheet", 2116 },
        { "Textbox", 540 },
        { "Slider (range)", 540 },
        { "Progress indicator", 996 },
        { "Search view", 2116 },
        { "Tooltip", 2116 },
        { "Pull to refresh", 1832 }
    };
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i)
    {
        if (text && strcmp(text, targets[i].name) == 0)
            return targets[i].y;
    }
    return -1;
}

static void sync_navigation_selection(int page)
{
    if (g.nav_bar)
        aroma_navigation_bar_set_selected(g.nav_bar, page);
    if (g.fixed_rail)
        aroma_navigation_rail_set_selected(g.fixed_rail, page);
    if (g.preview_rail)
        aroma_navigation_rail_set_selected(g.preview_rail, page);
}

static void on_nav_page(int index)
{
    hide_overlays();
    if (index == 0)
    {
        aroma_container_set_scroll(g.scroll, 0, 0);
    }
    else if (index == 1)
    {
        aroma_container_set_scroll(g.scroll, 0, scroll_target(540));
    }
    sync_navigation_selection(index);
}

static void on_nav_select(AromaNode *node, int index, void *userdata)
{
    (void)node;
    (void)userdata;
    if (index == 2)
        open_search();
    else if (index == 3)
        open_drawer();
    else
        on_nav_page(index);
}

static void on_rail_select(AromaNode *node, int index, void *userdata)
{
    (void)node;
    (void)userdata;
    if (index == 2)
        open_search();
    else if (index == 3)
        open_drawer();
    else
    {
        if (index == 0)
            aroma_container_set_scroll(g.scroll, 0, 0);
        else
            aroma_container_set_scroll(g.scroll, 0, scroll_target(540));
        sync_navigation_selection(index);
    }
}

static void on_preview_rail_select(AromaNode *node, int index, void *userdata)
{
    (void)node;
    (void)userdata;
    if (index == 2)
        open_search();
    else if (index == 3)
        open_drawer();
    else
        show_snackbar(index == 0 ? "Preview rail: Home"
                                 : "Preview rail: Components");
}

static void on_drawer_select(AromaNode *node, int index, void *userdata)
{
    (void)userdata;
    if (index <= 1)
    {
        aroma_navigation_drawer_hide(node);
        if (index == 0)
            aroma_container_set_scroll(g.scroll, 0, 0);
        else
            aroma_container_set_scroll(g.scroll, 0, scroll_target(540));
        sync_navigation_selection(index);
    }
    else if (index == 2)
    {
        aroma_navigation_drawer_hide(node);
        open_search();
    }
    else if (index == 3)
    {
        aroma_navigation_drawer_hide(node);
        show_snackbar("Profile · AromaUI Material 3");
    }
    else
    {
        aroma_navigation_drawer_hide(node);
        show_snackbar("Settings are part of the full AromaUI catalog");
    }
}

static void on_drawer_dismiss(void *userdata)
{
    (void)userdata;
}

static void on_search_select(AromaNode *view, int index, const char *text,
                             void *userdata)
{
    (void)index;
    (void)userdata;
    aroma_search_view_hide(view);
    if (g.search_bar && text)
        aroma_search_bar_set_text(g.search_bar, text);
    int target_y = search_target_y(text);
    if (target_y >= 0)
    {
        aroma_container_set_scroll(g.scroll, 0, scroll_target(target_y));
        sync_navigation_selection(target_y >= 540 ? 1 : 0);
    }
    show_snackbar(text ? text : "Component selected");
}

static void on_search_dismiss(void *userdata)
{
    (void)userdata;
}

static void on_bottom_sheet_apply(void *userdata)
{
    (void)userdata;
    for (int i = 0; i < 2; ++i)
    {
        if (g.quick_switches[i])
            g.quick_settings[i] = aroma_switch_get_state(g.quick_switches[i]);
    }
    if (g.bottom_sheet)
        aroma_bottom_sheet_hide(g.bottom_sheet);
    show_snackbar("Quick settings preview saved");
}

static void restore_quick_settings(void)
{
    for (int i = 0; i < 2; ++i)
        aroma_switch_set_state(g.quick_switches[i], g.quick_settings[i]);
}

static void on_bottom_sheet_cancel(void *userdata)
{
    (void)userdata;
    restore_quick_settings();
    if (g.bottom_sheet)
        aroma_bottom_sheet_hide(g.bottom_sheet);
}

static void on_bottom_sheet_dismiss(void *userdata)
{
    (void)userdata;
    restore_quick_settings();
}

static void on_side_sheet_apply(void *userdata)
{
    (void)userdata;
    for (int i = 0; i < 3; ++i)
    {
        if (g.side_switches[i])
            g.side_settings[i] = aroma_switch_get_state(g.side_switches[i]);
    }
    if (g.side_sheet)
        aroma_side_sheet_hide(g.side_sheet);
    show_snackbar("Appearance preview settings saved");
}

static void on_side_sheet_reset(void *userdata)
{
    (void)userdata;
    g.side_settings[0] = true;
    g.side_settings[1] = false;
    g.side_settings[2] = false;
    for (int i = 0; i < 3; ++i)
        aroma_switch_set_state(g.side_switches[i], g.side_settings[i]);
    if (g.side_sheet)
        aroma_side_sheet_hide(g.side_sheet);
    show_snackbar("Appearance preview reset");
}

static void restore_side_settings(void)
{
    for (int i = 0; i < 3; ++i)
        aroma_switch_set_state(g.side_switches[i], g.side_settings[i]);
}

static void on_side_sheet_dismiss(void *userdata)
{
    (void)userdata;
    restore_side_settings();
}

static void on_tooltip_done(void *userdata)
{
    (void)userdata;
    if (g.tooltip)
        aroma_tooltip_hide(g.tooltip);
}

static void on_tooltip_dismiss(void *userdata)
{
    (void)userdata;
}

static void on_segment_change(AromaNode *node, int index, void *userdata)
{
    (void)node;
    (void)userdata;
    static const char *names[] = { "Design", "Code", "Preview" };
    if (g.seg_status)
    {
        char text[64];
        snprintf(text, sizeof(text), "Showing %s components",
                 (index >= 0 && index < 3) ? names[index] : "all");
        aroma_label_set_text(g.seg_status, text);
    }
}

static void on_range_change(AromaNode *node, float start, float end,
                            void *userdata)
{
    (void)node;
    (void)userdata;
    if (g.range_label)
    {
        char text[64];
        snprintf(text, sizeof(text), "Range  %d – %d", (int)lroundf(start),
                 (int)lroundf(end));
        aroma_label_set_text(g.range_label, text);
    }
    if (g.progress)
        aroma_progressbar_set_progress(g.progress, (start + end) / 200.0f);
    if (g.progress_label)
    {
        char text[32];
        snprintf(text, sizeof(text), "%d%%", (int)lroundf((start + end) / 2.0f));
        aroma_label_set_text(g.progress_label, text);
    }
}

static void update_input_status(const char *text)
{
    if (!g.input_status)
        return;
    char out[96];
    if (text && text[0])
        snprintf(out, sizeof(out), "Hello, %s", text);
    else
        snprintf(out, sizeof(out), "Type a name in either textbox");
    aroma_label_set_text(g.input_status, out);
}

static bool on_text_change(AromaNode *node, const char *text, void *userdata)
{
    (void)node;
    (void)userdata;
    update_input_status(text);
    return true;
}

static bool on_text_focus(AromaNode *node, bool focused, void *userdata)
{
    (void)userdata;
#ifdef __ANDROID__
    if (focused && node && g.scroll)
    {
        AromaRect *field_rect = aroma_node_get_rect(node);
        AromaRect *scroll_rect = aroma_node_get_rect(g.scroll);
        if (field_rect && scroll_rect)
        {
            int scroll_x = 0, scroll_y = 0;
            aroma_container_get_scroll(g.scroll, &scroll_x, &scroll_y);
            int field_top = field_rect->y - scroll_y;
            int field_bottom = field_top + field_rect->height;
            int desired_top = scroll_rect->y + dp(80);
            /* Keep the focused field well above the soft keyboard instead of
               letting the IME cover the Inputs card. */
            int safe_bottom = dp(g.screen_h - 320);
            if (safe_bottom < desired_top + field_rect->height)
                safe_bottom = desired_top + field_rect->height;
            if (field_bottom > safe_bottom || field_top < scroll_rect->y + dp(8))
            {
                int new_scroll_y = field_rect->y - desired_top;
                if (new_scroll_y < 0)
                    new_scroll_y = 0;
                aroma_container_set_scroll(g.scroll, scroll_x, new_scroll_y);
            }
        }
    }
#else
    (void)node;
    (void)focused;
#endif
    return true;
}

static bool on_text_submit(AromaNode *node, const char *text, void *userdata)
{
    (void)node;
    (void)userdata;
    if (text && text[0])
    {
        char msg[96];
        snprintf(msg, sizeof(msg), "Textbox submitted: %s", text);
        show_snackbar(msg);
    }
    return true;
}

static bool on_search_bar_change(AromaNode *node, const char *text,
                                 void *userdata)
{
    (void)node;
    (void)userdata;
    if (g.search_bar)
        aroma_search_bar_set_trailing_icon(
            g.search_bar, text && text[0] ? AROMA_ICON_CLOSE : NULL, g.icon);
    if (g.seg_status)
    {
        if (text && text[0])
        {
            char msg[96];
            snprintf(msg, sizeof(msg), "Searching: %s", text);
            aroma_label_set_text(g.seg_status, msg);
        }
        else
            aroma_label_set_text(g.seg_status, "Showing all components");
    }
    return true;
}

static void on_search_bar_trailing(void *userdata)
{
    (void)userdata;
    if (g.search_bar)
    {
        aroma_search_bar_set_text(g.search_bar, "");
        on_search_bar_change(g.search_bar, "", NULL);
        aroma_search_bar_set_focused(g.search_bar, false);
    }
}

static void on_pull_refresh(void *userdata)
{
    (void)userdata;
    g.refresh_done_ms = aroma_time_now_ms() + 1250;
    if (g.refresh_label)
        aroma_label_set_text(g.refresh_label, "Refreshing the gallery…");
}

static void on_bottom_app_action(void *userdata)
{
    const char *what = (const char *)userdata;
    show_snackbar(what ? what : "Bottom app bar action");
}

static void on_bottom_app_fab(void *userdata)
{
    (void)userdata;
    show_snackbar("Bottom app bar FAB pressed");
}

static void on_rail_menu(void *userdata)
{
    (void)userdata;
    open_drawer();
}

static bool on_content_tooltip(AromaNode *button, void *userdata)
{
    (void)userdata;
    if (!g.tooltip || !button)
        return true;

    AromaRect *rect = aroma_node_get_rect(button);
    if (!rect)
        return true;

    int sx = 0;
    int sy = 0;
    aroma_container_get_effective_scroll(g.scroll, &sx, &sy);
    int content_inset = g.root ? px_to_dp(g.root->content_inset_top) : 0;
    /* Child rects and root-level overlays share window coordinates; the
     * scroll offset is the only translation between them. */
    int ax = px_to_dp(rect->x);
    int ay = px_to_dp(rect->y - sy);
    int aw = px_to_dp(rect->width);
    int ah = px_to_dp(rect->height);

    int min_ay = content_inset + TOP_BAR_H + 16;
    int max_ay = content_inset + g.screen_h - 88;
    if (ay < min_ay)
        ay = min_ay;
    if (ay > max_ay)
        ay = max_ay;
    (void)sx;
    show_tooltip(ax, ay, aw, ah);
    return true;
}

static bool on_open_bottom_sheet(AromaNode *button, void *userdata)
{
    (void)button;
    (void)userdata;
    open_bottom_sheet();
    return true;
}

static bool on_open_side_sheet(AromaNode *button, void *userdata)
{
    (void)button;
    (void)userdata;
    open_side_sheet();
    return true;
}

static bool on_open_search_view(AromaNode *button, void *userdata)
{
    (void)button;
    (void)userdata;
    open_search();
    return true;
}

static bool on_open_drawer(AromaNode *button, void *userdata)
{
    (void)button;
    (void)userdata;
    open_drawer();
    return true;
}

static bool on_open_tooltip_button(AromaNode *button, void *userdata)
{
    return on_content_tooltip(button, userdata);
}

/* ------------------------------------------------------------------------- */
/* Page construction                                                         */
/* ------------------------------------------------------------------------- */

static void build_top_bar(void)
{
    g.top_bar = aroma_top_app_bar_create(g.root, 0, 0, g.screen_w, TOP_BAR_H,
                                         "Material You",
                                         AROMA_TOP_APP_BAR_MEDIUM);
    if (!g.top_bar)
        return;
    aroma_top_app_bar_set_subtitle(g.top_bar, "AromaUI · Material 3 gallery");
    aroma_top_app_bar_set_font(g.top_bar, g.body);
    aroma_top_app_bar_set_leading_icon(g.top_bar, AROMA_ICON_MENU, g.icon);
    aroma_top_app_bar_set_on_leading_click(g.top_bar, on_more_drawer, NULL);
    aroma_top_app_bar_add_action(g.top_bar, AROMA_ICON_SEARCH, g.icon,
                                 on_more_search, NULL);
    aroma_top_app_bar_setup_events(g.top_bar, aroma_ui_request_redraw, NULL);
}

static void build_intro(void)
{
    uint32_t hero_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                             0.14f);
    uint32_t icon_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                             0.24f);

    AromaNode *hero = make_card(g.scroll, g.page_left, 128, g.card_w, 108,
                                CARD_TYPE_FILLED, hero_bg);
    if (!hero)
        return;

    make_label(g.scroll, "Material You", g.page_left + 20, 140, g.display,
               g.theme.colors.text_primary);
    make_label(g.scroll, "An expressive Material 3 gallery.",
               g.page_left + 20, 180, g.caption,
               g.theme.colors.text_secondary);
    make_label(g.scroll, "Explore theme-aware AromaUI components.",
               g.page_left + 20, 204, g.caption,
               g.theme.colors.text_secondary);

    AromaNode *icon_card = make_card(g.scroll, g.page_left + g.card_w - 64, 150,
                                     48, 48, CARD_TYPE_FILLED, icon_bg);
    if (icon_card)
    {
        aroma_card_set_corner_radius(icon_card, (float)dp(24));
        make_icon(g.scroll, AROMA_ICON_COLOR_LENS,
                  g.page_left + g.card_w - 54, 160,
                  g.theme.colors.primary, 1.2f);
    }

    g.search_bar = aroma_search_bar_create(
        g.scroll, local_x(g.scroll, g.page_left), local_y(g.scroll, 252),
        g.card_w, 56, "Search components");
    if (g.search_bar)
    {
        aroma_search_bar_set_font(g.search_bar, g.body);
        aroma_search_bar_set_leading_icon(g.search_bar, AROMA_ICON_SEARCH,
                                          g.icon);
        aroma_search_bar_set_on_change(g.search_bar, on_search_bar_change,
                                       NULL);
        aroma_search_bar_set_on_submit(g.search_bar, on_search_bar_change,
                                       NULL);
        aroma_search_bar_set_on_trailing_click(g.search_bar,
                                                on_search_bar_trailing, NULL);
        aroma_search_bar_setup_events(g.search_bar, aroma_ui_request_redraw,
                                      NULL);
    }
}

static void build_actions(void)
{
    uint32_t card_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                             0.05f);
    int y = 376;
    int card_h = 140;

    section_heading("Actions", "Expressive floating actions and badge counts.",
                    324);
    AromaNode *card = make_card(g.scroll, g.page_left, y, g.card_w, card_h,
                                CARD_TYPE_FILLED, card_bg);
    if (!card)
        return;

    AromaNode *small = aroma_button_create_fab(
        g.scroll, local_x(g.scroll, g.page_left + 20), local_y(g.scroll, y + 24),
        AROMA_BUTTON_FAB_SMALL, AROMA_BUTTON_FAB_TONAL);
    if (small)
    {
        aroma_button_set_icon(small, AROMA_ICON_ADD, g.icon);
        aroma_button_set_fab_on_click(small, on_fab, NULL);
        aroma_button_setup_events(small, aroma_ui_request_redraw, NULL);
    }

    AromaNode *regular = aroma_button_create_fab(
        g.scroll, local_x(g.scroll, g.page_left + 76), local_y(g.scroll, y + 16),
        AROMA_BUTTON_FAB_REGULAR, AROMA_BUTTON_FAB_PRIMARY);
    if (regular)
    {
        aroma_button_set_icon(regular, AROMA_ICON_FAVORITE, g.icon);
        aroma_button_set_fab_on_click(regular, on_fab, NULL);
        aroma_button_setup_events(regular, aroma_ui_request_redraw, NULL);
    }

    AromaNode *extended = aroma_button_create_fab(
        g.scroll, local_x(g.scroll, g.page_left + 148), local_y(g.scroll, y + 16),
        AROMA_BUTTON_FAB_REGULAR, AROMA_BUTTON_FAB_TONAL);
    if (extended)
    {
        aroma_button_set_icon(extended, AROMA_ICON_EDIT, g.icon);
        aroma_button_set_label(extended, "Compose");
        aroma_button_set_font(extended, g.body);
        aroma_button_set_fab_on_click(extended, on_fab, NULL);
        aroma_button_setup_events(extended, aroma_ui_request_redraw, NULL);
    }

    make_label(g.scroll, "Small", g.page_left + 20, y + 78, g.caption,
               g.theme.colors.text_secondary);
    make_label(g.scroll, "Regular", g.page_left + 82, y + 78, g.caption,
               g.theme.colors.text_secondary);
    make_label(g.scroll, "Extended", g.page_left + 158, y + 78, g.caption,
               g.theme.colors.text_secondary);

    make_label(g.scroll, "Badge lives on the fixed action button below",
               g.page_left + 20, y + 108, g.caption,
               g.theme.colors.text_secondary);
}

static void build_inputs(void)
{
    uint32_t card_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                             0.05f);
    int y = 592;
    section_heading("Inputs", "Selection, text and range controls.",
                    540);

    AromaNode *card = make_card(g.scroll, g.page_left, y, g.card_w, 376,
                                CARD_TYPE_FILLED, card_bg);
    if (!card)
        return;

    static const char *segments[] = { "Design", "Code", "Preview" };
    g.segmented = aroma_segmented_create_ex(
        g.scroll, local_x(g.scroll, g.page_left + 16), local_y(g.scroll, y + 20),
        g.card_w - 32, 40, segments, 3, false);
    if (g.segmented)
    {
        aroma_segmented_set_font(g.segmented, g.caption);
        aroma_segmented_set_item_selected(g.segmented, 0, true);
        aroma_segmented_set_on_change(g.segmented, on_segment_change,
                                             NULL);
        aroma_segmented_setup_events(g.segmented,
                                            aroma_ui_request_redraw, NULL);
    }
    g.seg_status = make_label(g.scroll, "Showing all components",
                              g.page_left + 18, y + 68, g.caption,
                              g.theme.colors.text_secondary);

    g.text_outlined = aroma_textbox_create_ex(
        g.scroll, local_x(g.scroll, g.page_left + 16), local_y(g.scroll, y + 94),
        g.card_w - 32, 56, "Project name", AROMA_TEXTBOX_OUTLINED);
    if (g.text_outlined)
    {
        aroma_textbox_set_font(g.text_outlined, g.body);
        aroma_textbox_set_placeholder_ex(g.text_outlined, "Material gallery");
        aroma_textbox_set_supporting_text(g.text_outlined,
                                             "Outlined textbox");
        aroma_textbox_set_trailing_icon(g.text_outlined,
                                           AROMA_ICON_EDIT, g.icon);
        aroma_textbox_set_on_change(g.text_outlined, on_text_change, NULL);
        aroma_textbox_set_on_submit(g.text_outlined, on_text_submit, NULL);
        aroma_textbox_set_on_focus_changed(g.text_outlined, on_text_focus,
                                           NULL);
        aroma_textbox_setup_events_ex(g.text_outlined,
                                      aroma_ui_request_redraw, NULL);
    }

    g.text_filled = aroma_textbox_create_ex(
        g.scroll, local_x(g.scroll, g.page_left + 16), local_y(g.scroll, y + 168),
        g.card_w - 32, 56, "Display name", AROMA_TEXTBOX_FILLED);
    if (g.text_filled)
    {
        aroma_textbox_set_font(g.text_filled, g.body);
        aroma_textbox_set_placeholder_ex(g.text_filled, "AromaUI fan");
        aroma_textbox_set_leading_icon(g.text_filled, AROMA_ICON_PERSON,
                                          g.icon);
        aroma_textbox_set_on_change(g.text_filled, on_text_change, NULL);
        aroma_textbox_set_on_submit(g.text_filled, on_text_submit, NULL);
        aroma_textbox_set_on_focus_changed(g.text_filled, on_text_focus,
                                           NULL);
        aroma_textbox_setup_events_ex(g.text_filled,
                                      aroma_ui_request_redraw, NULL);
    }

    g.input_status = make_label(g.scroll, "Type a name in either textbox",
                                g.page_left + 18, y + 240, g.caption,
                                g.theme.colors.text_secondary);

    g.range_label = make_label(g.scroll, "Range  25 – 75",
                               g.page_left + 18, y + 282, g.body,
                               g.theme.colors.text_primary);
    g.range = aroma_slider_create_range(
        g.scroll, local_x(g.scroll, g.page_left + 8), local_y(g.scroll, y + 310),
        g.card_w - 16, 48, 0, 100, 25, 75);
    if (g.range)
    {
        aroma_slider_set_step(g.range, 1.0f);
        aroma_slider_set_ticks(g.range, 5);
        aroma_slider_set_on_range_change(g.range, on_range_change, NULL);
        aroma_slider_setup_events(g.range, aroma_ui_request_redraw,
                                        NULL);
    }
}

static void build_progress(void)
{
    uint32_t card_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                             0.05f);
    int y = 1048;
    section_heading("Progress", "Both indeterminate and determinate states.",
                    996);

    AromaNode *card = make_card(g.scroll, g.page_left, y, g.card_w, 112,
                                CARD_TYPE_FILLED, card_bg);
    if (!card)
        return;

    AromaNode *indeterminate = aroma_progressbar_create_circular(
        g.scroll, local_x(g.scroll, g.page_left + 20), local_y(g.scroll, y + 30),
        48, 5);
    if (indeterminate)
        aroma_progressbar_set_indeterminate(indeterminate, true);

    make_label(g.scroll, "Syncing", g.page_left + 84, y + 34, g.body,
               g.theme.colors.text_primary);
    make_label(g.scroll, "Tonal track", g.page_left + 84, y + 58,
               g.caption, g.theme.colors.text_secondary);

    g.progress = aroma_progressbar_create_circular(
        g.scroll, local_x(g.scroll, g.page_left + 196), local_y(g.scroll, y + 30),
        48, 5);
    if (g.progress)
    {
        aroma_progressbar_set_progress(g.progress, 0.5f);
        aroma_progressbar_set_indeterminate(g.progress, false);
    }
    g.progress_label = make_label(g.scroll, "50%", g.page_left + 244, y + 34,
                                  g.body, g.theme.colors.text_primary);
}

static void build_navigation(void)
{
    uint32_t card_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                             0.05f);
    int y = 1240;
    section_heading("Navigation", "Rails and sheets for larger canvases.",
                    1188);

    AromaNode *card = make_card(g.scroll, g.page_left, y, g.card_w, 356,
                                CARD_TYPE_FILLED, card_bg);
    if (!card)
        return;

    static const char *rail_labels[] = { "Home", "Inputs", "Search", "Profile" };
    g.preview_rail = aroma_navigation_rail_create(
        g.scroll, local_x(g.scroll, g.page_left + 12), local_y(g.scroll, y + 20), 88, 308,
        rail_labels, 4);
    if (g.preview_rail)
    {
        aroma_navigation_rail_set_icon(g.preview_rail, 0, AROMA_ICON_HOME,
                                       g.icon);
        aroma_navigation_rail_set_icon(g.preview_rail, 1, AROMA_ICON_WIDGETS,
                                       g.icon);
        aroma_navigation_rail_set_icon(g.preview_rail, 2, AROMA_ICON_SEARCH,
                                       g.icon);
        aroma_navigation_rail_set_icon(g.preview_rail, 3, AROMA_ICON_PERSON,
                                       g.icon);
        aroma_navigation_rail_set_menu_icon(g.preview_rail, AROMA_ICON_MENU,
                                            g.icon);
        aroma_navigation_rail_set_on_menu_click(g.preview_rail, on_rail_menu,
                                                NULL);
        aroma_navigation_rail_set_on_select(g.preview_rail,
                                            on_preview_rail_select, NULL);
        aroma_navigation_rail_set_font(g.preview_rail, g.caption);
        aroma_navigation_rail_set_icon_font(g.preview_rail, g.icon);
        aroma_navigation_rail_setup_events(g.preview_rail,
                                           aroma_ui_request_redraw, NULL);
    }

    int rx = g.page_left + g.card_w / 3;
    int rw = g.card_w - (rx - g.page_left) - 20;
    make_label(g.scroll, "Navigation rail", rx, y + 24, g.body,
               g.theme.colors.text_primary);
    make_label(g.scroll, "Compact destinations", rx, y + 50, g.caption,
               g.theme.colors.text_secondary);

    make_button(g.scroll, "Open drawer", rx, y + 88, rw, 44,
                BUTTON_TYPE_OUTLINED, on_open_drawer);
    make_button(g.scroll, "Open side sheet", rx, y + 144, rw, 44,
                BUTTON_TYPE_TONAL, on_open_side_sheet);
    make_button(g.scroll, "Open bottom sheet", rx, y + 200, rw, 44,
                BUTTON_TYPE_OUTLINED, on_open_bottom_sheet);

    make_label(g.scroll, "Overlays animate above the gallery.",
               rx, y + 274, g.caption, g.theme.colors.text_secondary);
}

static void build_bottom_app_bar(void)
{
    uint32_t card_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                             0.05f);
    int y = 1676;
    section_heading("Bottom app bar", "Actions around an embedded FAB.", 1624);

    AromaNode *card = make_card(g.scroll, g.page_left, y, g.card_w, 128,
                                CARD_TYPE_FILLED, card_bg);
    if (!card)
        return;

    g.bottom_app_bar = aroma_bottom_app_bar_create(
        g.scroll, local_x(g.scroll, g.page_left + 16), local_y(g.scroll, y + 24),
        g.card_w - 32, 80);
    if (g.bottom_app_bar)
    {
        aroma_bottom_app_bar_add_action(g.bottom_app_bar, AROMA_ICON_SEARCH,
                                        g.icon, on_bottom_app_action,
                                        "Search action");
        aroma_bottom_app_bar_add_action(g.bottom_app_bar, AROMA_ICON_FAVORITE,
                                        g.icon, on_bottom_app_action,
                                        "Favorite action");
        aroma_bottom_app_bar_add_action(g.bottom_app_bar, AROMA_ICON_SHARE,
                                        g.icon, on_bottom_app_action,
                                        "Share action");
        aroma_bottom_app_bar_set_fab(g.bottom_app_bar, AROMA_ICON_ADD, g.icon,
                                     on_bottom_app_fab, NULL);
        aroma_bottom_app_bar_setup_events(g.bottom_app_bar,
                                          aroma_ui_request_redraw, NULL);
    }
}

static void build_pull_to_refresh(void)
{
    int y = 1884;
    section_heading("Pull to refresh", "Drag down to refresh the gallery.",
                    1832);

    g.pull = aroma_pull_to_refresh_create(
        g.scroll, local_x(g.scroll, g.page_left), local_y(g.scroll, y),
        g.card_w, 200);
    if (!g.pull)
        return;

    aroma_pull_to_refresh_set_threshold(g.pull, 72);
    aroma_pull_to_refresh_set_on_refresh(g.pull, on_pull_refresh, NULL);
    aroma_pull_to_refresh_setup_events(g.pull, aroma_ui_request_redraw, NULL);

    AromaNode *content = aroma_pull_to_refresh_get_content_area(g.pull);
    if (!content)
        return;

    uint32_t inner_bg = blend(g.theme.colors.surface, g.theme.colors.primary,
                              0.08f);
    AromaNode *card = aroma_card_create(content, 12, 12, g.card_w - 24, 176,
                                        CARD_TYPE_FILLED);
    if (card)
        aroma_card_set_colors(card, inner_bg, 0);

    make_local_label(content, "Pull to refresh", 28, 30, g.body,
                     g.theme.colors.text_primary);
    make_local_label(content, "Drag the card down to refresh.",
                     28, 56, g.caption, g.theme.colors.text_secondary);
    make_local_icon(content, AROMA_ICON_REFRESH, g.card_w - 56, 30,
                    g.theme.colors.primary);
    g.refresh_label = make_local_label(content, "Updated just now", 28, 96,
                                       g.caption,
                                       g.theme.colors.text_secondary);
    make_local_label(content, "More components are below.",
                     28, 126, g.caption, g.theme.colors.text_secondary);
}

static void build_overlays_section(void)
{
    int y = 2168;
    section_heading("Sheets & tooltips",
                    "Modal surfaces, search and contextual help.", 2116);

    int half = (g.card_w - 8) / 2;
    int right = g.page_left + half + 8;

    make_button(g.scroll, "Bottom sheet", g.page_left, y, half, 44,
                BUTTON_TYPE_OUTLINED, on_open_bottom_sheet);
    make_button(g.scroll, "Side sheet", right, y, half, 44,
                BUTTON_TYPE_TONAL, on_open_side_sheet);
    make_button(g.scroll, "Search view", g.page_left, y + 56, half, 44,
                BUTTON_TYPE_TONAL, on_open_search_view);
    make_button(g.scroll, "Tooltip", right, y + 56, half, 44,
                BUTTON_TYPE_OUTLINED, on_open_tooltip_button);
    make_button(g.scroll, "Navigation drawer", g.page_left, y + 112,
                g.card_w, 44, BUTTON_TYPE_OUTLINED, on_open_drawer);
}

static void build_footer(void)
{
    int y = 2544;
    AromaNode *divider = aroma_divider_create(
        g.scroll, local_x(g.scroll, g.page_left), local_y(g.scroll, y),
        g.card_w, DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, g.theme.colors.border);

    make_label(g.scroll, "Material You · AromaUI", g.page_left, y + 18,
               g.caption, g.theme.colors.primary);
    make_label(g.scroll, "17 expressive components", g.page_left, y + 42,
               g.caption, g.theme.colors.text_secondary);
    make_label(g.scroll, "You're all caught up.", g.page_left, y + 66,
               g.caption, g.theme.colors.text_secondary);
}

static void build_surfaces(void)
{
    int y = 2402;
    section_heading("Surfaces", "Tonal and outlined containers.", 2350);

    uint32_t filled_bg = blend(g.theme.colors.surface,
                               g.theme.colors.primary, 0.18f);
    int half = (g.card_w - 10) / 2;
    int right = g.page_left + half + 10;

    AromaNode *filled = make_card(g.scroll, g.page_left, y, half, 112,
                                  CARD_TYPE_FILLED, filled_bg);
    if (filled)
    {
        make_label(g.scroll, "Filled card", g.page_left + 16, y + 18, g.body,
                   g.theme.colors.text_primary);
        make_label(g.scroll, "Tonal surface", g.page_left + 16, y + 46,
                   g.caption, g.theme.colors.text_secondary);
        make_label(g.scroll, "Material 3", g.page_left + 16, y + 76,
                   g.caption, g.theme.colors.primary);
    }

    AromaNode *outlined = make_card(g.scroll, right, y, half, 112,
                                    CARD_TYPE_OUTLINED, 0);
    if (outlined)
    {
        make_label(g.scroll, "Outlined card", right + 16, y + 18, g.body,
                   g.theme.colors.text_primary);
        make_label(g.scroll, "Low emphasis", right + 16, y + 46,
                   g.caption, g.theme.colors.text_secondary);
        make_label(g.scroll, "Theme outline", right + 16, y + 76,
                   g.caption, g.theme.colors.primary);
    }
}

static void side_sheet_switch_row(AromaNode *content, int y,
                                  int index, const char *title,
                                  const char *subtitle, bool on)
{
    make_local_label(content, title, 0, y, g.body,
                     g.theme.colors.text_primary);
    make_local_label(content, subtitle, 0, y + 24, g.caption,
                     g.theme.colors.text_secondary);
    g.side_switches[index] =
        aroma_ui_switch(content, 220, y + 2, 52, 32, on, NULL, NULL);
}

static void build_side_sheet_content(void)
{
    AromaNode *content = aroma_side_sheet_get_content_area(g.side_sheet);
    if (!content)
        return;

    make_local_label(content, "Tune the gallery atmosphere.", 0, 0, g.body,
                     g.theme.colors.text_primary);
    make_local_label(content, "Example appearance preferences for this session.",
                     0, 24,
                     g.caption, g.theme.colors.text_secondary);

    AromaNode *divider = aroma_divider_create(
        content, 0, 56, 272, DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, g.theme.colors.border);

    side_sheet_switch_row(content, 72, 0, "Dynamic color",
                          "Follow the system palette", g.side_settings[0]);
    divider = aroma_divider_create(content, 0, 128, 272,
                                   DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, g.theme.colors.border);

    side_sheet_switch_row(content, 140, 1, "Reduced motion",
                          "Simplify transitions", g.side_settings[1]);
    divider = aroma_divider_create(content, 0, 196, 272,
                                   DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, g.theme.colors.border);

    side_sheet_switch_row(content, 208, 2, "High contrast",
                          "Stronger borders", g.side_settings[2]);
    divider = aroma_divider_create(content, 0, 264, 272,
                                   DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, g.theme.colors.border);

    make_local_label(content, "PREVIEW", 0, 284, g.caption,
                     g.theme.colors.primary);

    AromaNode *preview = aroma_card_create(content, 0, 306, 272, 104,
                                           CARD_TYPE_FILLED);
    if (preview)
        aroma_card_set_colors(
            preview,
            blend(g.theme.colors.surface, g.theme.colors.primary, 0.12f), 0);

    make_local_label(content, "Aa", 16, 320, g.title,
                     g.theme.colors.primary);
    make_local_label(content, "Material You", 64, 320, g.body,
                     g.theme.colors.text_primary);
    make_local_label(content, "Dynamic palette preview", 64, 346, g.caption,
                     g.theme.colors.text_secondary);
    make_local_label(content, "Shape, type and tone adapt together.", 16, 378,
                     g.caption, g.theme.colors.text_secondary);
}

static void build_bottom_sheet_content(void)
{
    AromaNode *content = aroma_bottom_sheet_get_content_area(g.bottom_sheet);
    if (!content)
        return;

    int switch_x = g.screen_w - 100;
    make_local_label(content, "Tonal surfaces", 0, 0, g.body,
                     g.theme.colors.text_primary);
    make_local_label(content, "Softer container colors", 0, 24, g.caption,
                     g.theme.colors.text_secondary);
    g.quick_switches[0] =
        aroma_ui_switch(content, switch_x, 2, 52, 32,
                        g.quick_settings[0], NULL, NULL);

    AromaNode *divider = aroma_divider_create(
        content, 0, 52, g.screen_w - 48, DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, g.theme.colors.border);

    make_local_label(content, "Rounded corners", 0, 68, g.body,
                     g.theme.colors.text_primary);
    make_local_label(content, "28 dp sheet radius", 0, 92, g.caption,
                     g.theme.colors.text_secondary);
    g.quick_switches[1] =
        aroma_ui_switch(content, switch_x, 70, 52, 32,
                        g.quick_settings[1], NULL, NULL);
}

static void build_overlays(void)
{
    static const char *drawer_labels[] = {
        "Gallery", "Components", "Search", "Profile", "Settings"
    };

    g.tooltip = aroma_tooltip_create_ex(g.root, 0, 0, 280,
                                          "Material You",
                                          "Every surface, control and overlay "
                                          "pulls from the active theme and "
                                          "shares the same M3 motion language.");
    if (g.tooltip)
    {
        aroma_tooltip_set_font(g.tooltip, g.body);
        aroma_tooltip_add_action(g.tooltip, "Got it", on_tooltip_done,
                                      NULL);
        aroma_tooltip_set_on_dismiss(g.tooltip, on_tooltip_dismiss, NULL);
        aroma_tooltip_setup_events(g.tooltip, aroma_ui_request_redraw,
                                        NULL);
    }

    g.bottom_sheet = aroma_bottom_sheet_create(g.root, 344,
                                               AROMA_BOTTOM_SHEET_MODAL);
    if (g.bottom_sheet)
    {
        aroma_bottom_sheet_set_title(g.bottom_sheet, "Quick settings");
        aroma_bottom_sheet_set_message(
            g.bottom_sheet,
            "Preview common display settings with Material 3 switches.");
        aroma_bottom_sheet_set_font(g.bottom_sheet, g.body);
        aroma_bottom_sheet_add_action(g.bottom_sheet, "Cancel",
                                      on_bottom_sheet_cancel, NULL);
        aroma_bottom_sheet_add_action(g.bottom_sheet, "Apply",
                                      on_bottom_sheet_apply, NULL);
        aroma_bottom_sheet_set_on_dismiss(g.bottom_sheet,
                                          on_bottom_sheet_dismiss, NULL);
        aroma_bottom_sheet_setup_events(g.bottom_sheet,
                                        aroma_ui_request_redraw, NULL);
        build_bottom_sheet_content();
    }

    g.side_sheet = aroma_side_sheet_create(g.root, 320,
                                            AROMA_SIDE_SHEET_MODAL);
    if (g.side_sheet)
    {
        aroma_side_sheet_set_title(g.side_sheet, "Appearance");
        aroma_side_sheet_set_font(g.side_sheet, g.body);
        aroma_side_sheet_set_icon_font(g.side_sheet, g.icon);
        aroma_side_sheet_set_show_close(g.side_sheet, true);
        aroma_side_sheet_add_action(g.side_sheet, "Apply",
                                    on_side_sheet_apply, NULL);
        aroma_side_sheet_add_action(g.side_sheet, "Reset",
                                    on_side_sheet_reset, NULL);
        aroma_side_sheet_set_on_dismiss(g.side_sheet,
                                         on_side_sheet_dismiss, NULL);
        aroma_side_sheet_setup_events(g.side_sheet, aroma_ui_request_redraw,
                                      NULL);
        build_side_sheet_content();
    }

    g.search_view = aroma_search_view_create(g.root, "Search components");
    if (g.search_view)
    {
        aroma_search_view_set_font(g.search_view, g.body);
        aroma_search_view_set_icon_font(g.search_view, g.icon);
        for (int i = 0; i < SEARCH_ITEM_COUNT; ++i)
        {
            aroma_search_view_add_suggestion(g.search_view, k_search_items[i],
                                             "Material 3 component",
                                             k_search_icons[i], g.icon);
        }
        aroma_search_view_set_on_change(g.search_view, on_search_view_change,
                                        NULL);
        aroma_search_view_set_on_submit(g.search_view, on_search_view_change,
                                        NULL);
        aroma_search_view_set_on_select(g.search_view, on_search_select, NULL);
        aroma_search_view_set_on_dismiss(g.search_view, on_search_dismiss,
                                         NULL);
        aroma_search_view_setup_events(g.search_view,
                                       aroma_ui_request_redraw, NULL);
    }

    g.drawer = aroma_navigation_drawer_create(g.root, 0, 0, 320, g.screen_h,
                                              AROMA_NAVIGATION_DRAWER_MODAL,
                                              drawer_labels, 5);
    if (g.drawer)
    {
        aroma_navigation_drawer_set_header(g.drawer, "AromaUI",
                                           "Material You components");
        aroma_navigation_drawer_set_icon(g.drawer, 0, AROMA_ICON_HOME, g.icon);
        aroma_navigation_drawer_set_icon(g.drawer, 1, AROMA_ICON_WIDGETS,
                                          g.icon);
        aroma_navigation_drawer_set_icon(g.drawer, 2, AROMA_ICON_SEARCH,
                                          g.icon);
        aroma_navigation_drawer_set_icon(g.drawer, 3, AROMA_ICON_PERSON,
                                          g.icon);
        aroma_navigation_drawer_set_icon(g.drawer, 4, AROMA_ICON_SETTINGS,
                                          g.icon);
        aroma_navigation_drawer_set_font(g.drawer, g.body);
        aroma_navigation_drawer_set_icon_font(g.drawer, g.icon);
        aroma_navigation_drawer_set_on_select(g.drawer, on_drawer_select,
                                               NULL);
        aroma_navigation_drawer_set_on_dismiss(g.drawer, on_drawer_dismiss,
                                                NULL);
        aroma_navigation_drawer_setup_events(g.drawer,
                                             aroma_ui_request_redraw, NULL);
    }
}

static void build_navigation_chrome(void)
{
    if (g.phone)
    {
        static const char *nav_labels[] = { "Home", "Widgets", "Search",
                                            "Profile" };
        g.nav_bar = aroma_navigation_bar_create(g.root, 0,
                                                g.screen_h - NAV_BAR_H,
                                                g.screen_w, NAV_BAR_H,
                                                nav_labels, 4);
        if (g.nav_bar)
        {
            aroma_navigation_bar_set_icon(g.nav_bar, 0, AROMA_ICON_HOME,
                                          g.icon);
            aroma_navigation_bar_set_icon(g.nav_bar, 1, AROMA_ICON_WIDGETS,
                                          g.icon);
            aroma_navigation_bar_set_icon(g.nav_bar, 2, AROMA_ICON_SEARCH,
                                          g.icon);
            aroma_navigation_bar_set_icon(g.nav_bar, 3, AROMA_ICON_PERSON,
                                          g.icon);
            aroma_navigation_bar_set_font(g.nav_bar, g.caption);
            aroma_navigation_bar_set_icon_font(g.nav_bar, g.icon);
            aroma_navigation_bar_set_selected(g.nav_bar, 0);
            aroma_navigation_bar_set_badge_dot(g.nav_bar, 3, true);
            aroma_navigation_bar_set_on_select(g.nav_bar, on_nav_select, NULL);
            aroma_navigation_bar_setup_events(g.nav_bar,
                                              aroma_ui_request_redraw, NULL);
        }
    }
    else
    {
        static const char *rail_labels[] = { "Home", "Widgets", "Search",
                                             "Profile" };
        g.fixed_rail = aroma_navigation_rail_create(
            g.root, 0, TOP_BAR_H, 88, g.screen_h - TOP_BAR_H,
            rail_labels, 4);
        if (g.fixed_rail)
        {
            aroma_navigation_rail_set_icon(g.fixed_rail, 0, AROMA_ICON_HOME,
                                           g.icon);
            aroma_navigation_rail_set_icon(g.fixed_rail, 1, AROMA_ICON_WIDGETS,
                                           g.icon);
            aroma_navigation_rail_set_icon(g.fixed_rail, 2, AROMA_ICON_SEARCH,
                                           g.icon);
            aroma_navigation_rail_set_icon(g.fixed_rail, 3, AROMA_ICON_PERSON,
                                           g.icon);
            aroma_navigation_rail_set_menu_icon(g.fixed_rail, AROMA_ICON_MENU,
                                                g.icon);
            aroma_navigation_rail_set_on_menu_click(g.fixed_rail, on_rail_menu,
                                                    NULL);
            aroma_navigation_rail_set_font(g.fixed_rail, g.caption);
            aroma_navigation_rail_set_icon_font(g.fixed_rail, g.icon);
            aroma_navigation_rail_set_selected(g.fixed_rail, 0);
            aroma_navigation_rail_set_badge_dot(g.fixed_rail, 3, true);
            aroma_navigation_rail_set_on_select(g.fixed_rail, on_rail_select,
                                                NULL);
            aroma_navigation_rail_setup_events(g.fixed_rail,
                                               aroma_ui_request_redraw, NULL);
        }
    }

    int fab_x = g.screen_w - 16 - 56;
    int fab_y = g.screen_h - (g.phone ? NAV_BAR_H : 0) - 16 - 56;
    g.fab = aroma_button_create_fab(g.root, fab_x, fab_y, AROMA_BUTTON_FAB_REGULAR,
                             AROMA_BUTTON_FAB_PRIMARY);
    if (g.fab)
    {
        aroma_button_set_icon(g.fab, AROMA_ICON_ADD, g.icon);
        aroma_button_set_fab_on_click(g.fab, on_fab, NULL);
        aroma_button_setup_events(g.fab, aroma_ui_request_redraw, NULL);
    }
    g.fab_badge = aroma_badge_create(g.root, fab_x + 40, fab_y - 4, 3);
    if (g.fab_badge)
        aroma_badge_set_font(g.fab_badge, g.caption);
}

static void build_page(void)
{
    build_intro();
    build_actions();
    build_inputs();
    build_progress();
    build_navigation();
    build_bottom_app_bar();
    build_pull_to_refresh();
    build_overlays_section();
    build_surfaces();
    build_footer();
}

/* ------------------------------------------------------------------------- */
/* App lifecycle                                                             */
/* ------------------------------------------------------------------------- */

static void detect_layout(void)
{
    g.screen_w = 400;
    g.screen_h = 860;
#ifdef __ANDROID__
    int available_w = 0;
    int available_h = 0;
    aroma_android_get_available_size_dp(&available_w, &available_h);
    if (available_w >= 300 && available_h >= 500)
    {
        g.screen_w = available_w;
        g.screen_h = available_h;
    }
#endif
    g.phone = g.screen_w < PHONE_MAX_W;
    g.content_top = TOP_BAR_H;
    g.content_view_h = g.screen_h - TOP_BAR_H - (g.phone ? NAV_BAR_H : 0);

    if (g.phone)
    {
        g.content_x = 0;
        g.content_w = g.screen_w;
    }
    else
    {
        g.content_x = 88;
        g.content_w = g.screen_w - 88;
    }

    g.card_w = g.content_w - 32;
    if (g.card_w > CONTENT_MAX_W)
        g.card_w = CONTENT_MAX_W;
    if (g.card_w < 280)
        g.card_w = g.content_w - 16;
    g.page_left = g.content_x + (g.content_w - g.card_w) / 2;
}

static void destroy_fonts(void)
{
    if (g.display)
        aroma_font_destroy(g.display);
    if (g.title)
        aroma_font_destroy(g.title);
    if (g.body)
        aroma_font_destroy(g.body);
    if (g.caption)
        aroma_font_destroy(g.caption);
    if (g.icon)
        aroma_font_destroy(g.icon);
}

static void cleanup(void)
{
    if (g.window)
        aroma_ui_destroy_window(g.window);
    destroy_fonts();
    aroma_ui_shutdown();
}

int main(void)
{
    memset(&g, 0, sizeof(g));
    g.saves = 3;
    g.side_settings[0] = true;
    g.quick_settings[0] = true;
    g.quick_settings[1] = true;

#ifdef __ANDROID__
    aroma_android_set_orientation_portrait();
#endif
    if (!aroma_ui_init())
        return 1;

    g.theme = aroma_theme_create_material_preset(AROMA_THEME_MATERIAL_PURPLE);
    aroma_ui_set_theme(&g.theme);
    detect_layout();

    /* Font constructors accept design sizes in sp on Android and convert
       them to physical pixels internally. */
    g.display = aroma_font_create_from_memory(aroma_ubuntu_ttf,
                                              aroma_ubuntu_ttf_len, 32);
    g.title = aroma_font_create_from_memory(aroma_ubuntu_ttf,
                                            aroma_ubuntu_ttf_len, 20);
    g.body = aroma_font_create_from_memory(aroma_ubuntu_ttf,
                                           aroma_ubuntu_ttf_len, 16);
    g.caption = aroma_font_create_from_memory(aroma_ubuntu_ttf,
                                              aroma_ubuntu_ttf_len, 13);
    g.icon = aroma_font_create_from_memory(icon_ttf, icon_ttf_len, 24);
    if (!g.display || !g.title || !g.body || !g.caption || !g.icon)
    {
        cleanup();
        return 1;
    }

    g.window = aroma_ui_create_window("Material You",
                                      g.screen_w, g.screen_h);
    if (!g.window)
    {
        cleanup();
        return 1;
    }
    g.root = (AromaNode *)g.window;

    build_top_bar();

    g.scroll = aroma_container_create(g.root, g.content_x, g.content_top,
                                      g.content_w, g.content_view_h);
    if (!g.scroll)
    {
        cleanup();
        return 1;
    }
    aroma_container_set_scrollable(g.scroll, true);
    aroma_container_set_scroll_direction(g.scroll, AROMA_SCROLL_VERTICAL);
    aroma_container_set_clip_children(g.scroll, true);
    aroma_container_show_scrollbar(g.scroll, false);

    build_page();
    build_navigation_chrome();
    build_overlays();

    update_badges();

    while (aroma_ui_is_running())
    {
        aroma_ui_process_events();

        if (g.refresh_done_ms != 0 &&
            aroma_time_now_ms() >= g.refresh_done_ms)
        {
            g.refresh_done_ms = 0;
            if (g.pull)
                aroma_pull_to_refresh_set_refreshing(g.pull, false);
            if (g.refresh_label)
                aroma_label_set_text(g.refresh_label, "Updated just now");
            show_snackbar("Gallery refreshed");
        }

        aroma_ui_render(g.window);
#ifndef __ANDROID__
        usleep(16000);
#endif
    }

    cleanup();
    return 0;
}

#ifdef __ANDROID__
void android_main(struct android_app *state)
{
    aroma_android_set_app(state);
    main();
}
#endif
