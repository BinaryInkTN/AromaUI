static void ide_claim_node(AromaNode *node)
{
    if (node)
        aroma_layout_note_placed(node);
}

static void ide_claim_layout_nodes(void)
{
    if (s_root)
        aroma_node_set_layout_fill(s_root);

    ide_claim_node(s_editor);
    ide_claim_node(s_editor_bg);
    ide_claim_node(s_settings_canvas);
    ide_claim_node(s_panel_bg);
    ide_claim_node(s_panel_canvas);
    ide_claim_node(s_card_outline_bg);
    ide_claim_node(s_outline_canvas);
    ide_claim_node(s_sidebar_canvas);
    ide_claim_node(s_card_sidebar_bg);
    ide_claim_node(s_rail_canvas);
    ide_claim_node(s_card_rail_bg);
    ide_claim_node(s_designer_palette);
    ide_claim_node(s_div_rail_right);
    ide_claim_node(s_div_outline_left);
    ide_claim_node(s_div_panel_top);
    ide_claim_node(s_title_canvas);
    ide_claim_node(s_title_actions_canvas);
    ide_claim_node(s_card_title_bg);
    ide_claim_node(s_tabs_canvas);
    ide_claim_node(s_card_tabs_bg);
    ide_claim_node(s_breadcrumb_canvas);
    ide_claim_node(s_card_breadcrumb_bg);
    ide_claim_node(s_status_canvas);
    ide_claim_node(s_card_status_bg);
    ide_claim_node(s_div_title_bottom);
    ide_claim_node(s_div_status_top);
    ide_claim_node(s_designer_toolbar);
    ide_claim_node(s_designer_canvas);
    ide_claim_node(s_designer_preview);
    ide_claim_node(s_designer_overlay);
}

#define HOME_BG M3_SURFACE_DIM
#define HOME_TITLEBAR M3_SURFACE_DIM
#define HOME_CARD M3_SURFACE
#define HOME_CARD_HOVER M3_SURFACE_CONTAINER
#define HOME_CARD_LOW M3_SURFACE_CONTAINER_LOW
#define HOME_BORDER M3_OUTLINE_VARIANT
#define HOME_TEXT M3_ON_SURFACE
#define HOME_TEXT_DIM M3_ON_SURFACE_VARIANT
#define HOME_TEXT_FAINT M3_OUTLINE

#define HOME_BTN_NEW 1
#define HOME_BTN_OPEN 2
#define HOME_BTN_RECENT 3
#define HOME_BTN_CHANGELOG 4
#define HOME_BTN_SETUP 5

typedef struct HomeLayout
{
    int margin;
    int hero_x, hero_y, hero_w, hero_h;
    int logo_x, logo_y, logo_size;
    int title_y, chip_y, tagline_y;
    int primary_x, primary_y, primary_w, primary_h;
    int secondary_x, secondary_y, secondary_w, secondary_h;
    int recent_x, recent_y, recent_w, recent_h;
    int changelog_x, changelog_y, changelog_w, changelog_h;
    int setup_x, setup_y, setup_w, setup_h;
    int footer_y;
} HomeLayout;

static bool home_point_in(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void home_layout(HomeLayout *layout)
{
    memset(layout, 0, sizeof(*layout));
    int margin = win_w >= 900 ? 72 : 24;
    int top = TITLE_H + 24;
    int bottom = win_h - 32;
    int content_h = bottom - top;
    int hero_w = win_w - margin * 2;
    if (hero_w > 560)
        hero_w = 560;
    if (hero_w < 280)
        hero_w = win_w - margin * 2;

    int logo = win_h >= 760 ? 88 : 76;
    int hero_h = logo + 18 + 44 + 6 + 24 + 26 + 48 + 12 + 48 + 20 +
                 (s_home_has_recent_project ? 80 + 16 : 0) + 8 + 32;
    int hero_x = (win_w - hero_w) / 2;
    int hero_y = top + (content_h - hero_h) / 2;
    if (hero_y < top)
        hero_y = top;

    layout->margin = margin;
    layout->hero_x = hero_x;
    layout->hero_y = hero_y;
    layout->hero_w = hero_w;
    layout->hero_h = hero_h;
    layout->logo_x = hero_x + (hero_w - logo) / 2;
    layout->logo_y = hero_y;
    layout->logo_size = logo;

    int y = hero_y + logo + 18;
    layout->title_y = y;
    y += 44 + 6;
    layout->chip_y = y;
    layout->tagline_y = y;
    y += 24 + 26;

    layout->primary_x = hero_x;
    layout->primary_y = y;
    layout->primary_w = hero_w;
    layout->primary_h = 48;
    y += 48 + 12;
    layout->secondary_x = hero_x;
    layout->secondary_y = y;
    layout->secondary_w = hero_w;
    layout->secondary_h = 48;
    y += 48 + 20;

    if (s_home_has_recent_project)
    {
        layout->recent_x = hero_x;
        layout->recent_y = y;
        layout->recent_w = hero_w;
        layout->recent_h = 80;
        y += 80 + 16;
    }
    else
    {
        layout->recent_x = hero_x;
        layout->recent_y = -1;
        layout->recent_w = hero_w;
        layout->recent_h = 0;
    }
    layout->changelog_w = 132;
    layout->changelog_h = 32;
    layout->changelog_x = hero_x + (hero_w - layout->changelog_w) / 2;
    layout->changelog_y = y + 8;
    layout->setup_w = 58;
    layout->setup_h = 18;
    layout->setup_x = layout->margin + 98;
    layout->setup_y = win_h - 29;
    layout->footer_y = win_h - 26;
}

static int home_button_at(int x, int y)
{
    HomeLayout layout;
    home_layout(&layout);
    if (home_point_in(x, y, layout.primary_x, layout.primary_y,
                      layout.primary_w, layout.primary_h))
        return HOME_BTN_NEW;
    if (home_point_in(x, y, layout.secondary_x, layout.secondary_y,
                      layout.secondary_w, layout.secondary_h))
        return HOME_BTN_OPEN;
    if (s_home_has_recent_project &&
        home_point_in(x, y, layout.recent_x, layout.recent_y,
                      layout.recent_w, layout.recent_h))
        return HOME_BTN_RECENT;
    if (home_point_in(x, y, layout.changelog_x, layout.changelog_y,
                      layout.changelog_w, layout.changelog_h))
        return HOME_BTN_CHANGELOG;
    if (home_point_in(x, y, layout.setup_x - 4, layout.setup_y - 3,
                      layout.setup_w + 8, layout.setup_h + 6))
        return HOME_BTN_SETUP;
    return -1;
}

static void home_create_images(void);
static void home_reset_images(void);

static bool home_on_key(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_home_mode || !event || event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;
    if (ide_onboarding_active())
        return ide_onboarding_on_key(event);
    if (changelog_handle_key(event))
        return true;
    if (!s_dialog_open)
        return false;
    return dialog_on_key(event, NULL);
}

static bool ide_home_global_key(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!event || event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;
    if (!s_home_mode)
        return false;
    if (ide_onboarding_active())
        return ide_onboarding_on_key(event);
    if (changelog_handle_key(event))
        return true;
    if (!s_dialog_open)
        return false;
    return dialog_on_key(event, NULL);
}

static bool home_on_move(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_home_mode || s_dialog_open || s_changelog_visible)
        return false;
    if (ide_onboarding_active())
    {
        if (s_home_hover != -1)
        {
            s_home_hover = -1;
            s_home_dirty = true;
        }
        return ide_onboarding_on_move(event);
    }
    int hover = home_button_at(event->data.mouse.x, event->data.mouse.y);
    if (hover != s_home_hover)
    {
        s_home_hover = hover;
        s_home_dirty = true;
    }
    return false;
}

static bool home_on_exit(AromaEvent *event, void *user_data)
{
    (void)event;
    (void)user_data;
    if (ide_onboarding_active())
        ide_onboarding_clear_hover();
    if (s_home_hover != -1)
    {
        s_home_hover = -1;
        s_home_dirty = true;
    }
    return false;
}

static bool home_on_scroll(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_home_mode || s_dialog_open || s_changelog_visible ||
        !ide_onboarding_active())
        return false;
    return ide_onboarding_on_scroll(event);
}

static bool home_titlebar_click(AromaEvent *event)
{
    if (!event || event->data.mouse.y < 0 || event->data.mouse.y >= TITLE_H)
        return false;
    if (event->data.mouse.x >= win_w - 96)
    {
        int x = event->data.mouse.x;
        if (x >= win_w - 40)
            aroma_ui_request_exit();
        else if (x >= win_w - 66)
        {
            toggle_window_fullscreen(&s_home_fullscreen);
            s_home_dirty = true;
        }
        else
            aroma_ui_set_window_minimized(aroma_ui_get_window_at(0), true);
        return true;
    }
    if (event->data.mouse.button == 2)
    {
        aroma_ui_request_exit();
        return true;
    }
    if (event->data.mouse.button == 3)
    {
        s_home_window_menu_x = event->data.mouse.x;
        if (s_home_window_menu_x > win_w - 170)
            s_home_window_menu_x = win_w - 170;
        aroma_node_set_hidden(s_home_window_menu_canvas, false);
        aroma_canvas_reset(s_home_window_menu_canvas);
        fill(s_home_window_menu_canvas, s_home_window_menu_x, TITLE_H, 170,
             MENU_ITEM_H * 3 + 12, 6, M3_SURFACE_HIGH);
        text(s_home_window_menu_canvas, "Minimize", s_home_window_menu_x + 12,
             TITLE_H + 6, C_TEXT_SOFT, font_ui(11));
        text(s_home_window_menu_canvas, "Maximize / Restore",
             s_home_window_menu_x + 12, TITLE_H + 6 + MENU_ITEM_H,
             C_TEXT_SOFT, font_ui(11));
        text(s_home_window_menu_canvas, "Close", s_home_window_menu_x + 12,
             TITLE_H + 6 + MENU_ITEM_H * 2, C_TEXT_SOFT, font_ui(11));
        return true;
    }
    uint64_t click_now = now_ms();
    if (click_now - s_home_last_click_ms < 350)
    {
        aroma_ui_toggle_window_maximized(aroma_ui_get_window_at(0));
        s_home_last_click_ms = 0;
    }
    else
    {
        s_home_last_click_ms = click_now;
        aroma_ui_begin_window_drag(aroma_ui_get_window_at(0));
    }
    return true;
}

static bool home_window_menu_on_click(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!event)
        return true;
    int item = (event->data.mouse.y - TITLE_H) / MENU_ITEM_H;
    aroma_node_set_hidden(s_home_window_menu_canvas, true);
    if (item == 0)
        aroma_ui_set_window_minimized(aroma_ui_get_window_at(0), true);
    else if (item == 1)
        aroma_ui_toggle_window_maximized(aroma_ui_get_window_at(0));
    else if (item == 2)
        aroma_ui_request_exit();
    return true;
}

void ide_home_init(IncenseRegistry *registry, IdeAssets *assets)
{
    s_assets = assets;
    ide_settings_load();
    settings_apply_theme();
    settings_apply_windows();
    changelog_reset();
    s_home_canvas = find_widget(registry, "home_canvas");
    s_home_mode = true;
    s_home_project_path[0] = '\0';
    s_home_error[0] = '\0';
    s_home_dirty = true;
    s_home_hover = -1;
    s_home_drawn_w = s_home_drawn_h = 0;
    s_home_pending_dialog = 0;
    s_home_fullscreen = false;

    char recent_file[PATH_MAX];
    home_recent_file(recent_file, sizeof(recent_file));
    if (recent_file[0])
    {
        FILE *file = fopen(recent_file, "r");
        if (file)
        {
            char recent_path[PATH_MAX];
            if (fgets(recent_path, sizeof(recent_path), file))
            {
                trim_line(recent_path);
                ide_home_set_recent_project(recent_path);
            }
            fclose(file);
        }
    }

    if (s_home_canvas)
    {
        aroma_node_set_layout_fill(s_home_canvas);
        subscribe_node(s_home_canvas, EVENT_TYPE_MOUSE_CLICK, ide_home_on_click);
        subscribe_node(s_home_canvas, EVENT_TYPE_KEY_PRESS, home_on_key);
        subscribe_node(s_home_canvas, EVENT_TYPE_MOUSE_MOVE, home_on_move);
        subscribe_node(s_home_canvas, EVENT_TYPE_MOUSE_EXIT, home_on_exit);
        subscribe_node(s_home_canvas, EVENT_TYPE_MOUSE_SCROLL, home_on_scroll);
    }

    s_dialog_open = false;
    s_dialog_canvas = NULL;
    wizard_reset_images();
    home_create_images();

    s_home_host = find_widget(registry, "home_root");
    if (s_home_host)
        aroma_node_set_layout_fill(s_home_host);
    else
        s_home_host = g_windows[0].root_node;
    if (s_home_host)
    {
        s_home_window_menu_canvas = aroma_canvas_create(s_home_host, 0, 0,
                                                        win_w, win_h);
        if (s_home_window_menu_canvas)
        {
            aroma_node_set_z_index(s_home_window_menu_canvas, 210);
            aroma_node_set_hidden(s_home_window_menu_canvas, true);
            aroma_node_set_layout_fill(s_home_window_menu_canvas);
            subscribe_node(s_home_window_menu_canvas, EVENT_TYPE_MOUSE_CLICK,
                           home_window_menu_on_click);
        }
        s_dialog_canvas = aroma_canvas_create(s_home_host, 0, 0, win_w, win_h);
        if (s_dialog_canvas)
        {
            aroma_node_set_z_index(s_dialog_canvas, 180);
            aroma_node_set_hidden(s_dialog_canvas, true);
            aroma_node_set_layout_fill(s_dialog_canvas);
            subscribe_node(s_dialog_canvas, EVENT_TYPE_MOUSE_CLICK, dialog_on_click);
            subscribe_node(s_dialog_canvas, EVENT_TYPE_MOUSE_MOVE, dialog_on_move);
            subscribe_node(s_dialog_canvas, EVENT_TYPE_MOUSE_EXIT, dialog_on_exit);
            subscribe_node(s_dialog_canvas, EVENT_TYPE_MOUSE_SCROLL, props_on_scroll);
            subscribe_node(s_dialog_canvas, EVENT_TYPE_KEY_PRESS, dialog_on_key);
        }
        changelog_create_canvas(s_home_host);
    }

    aroma_event_set_global_key_handler(ide_home_global_key, NULL);
    ide_onboarding_init();
}

void ide_home_fail(const char *message)
{
    s_home_mode = true;
    s_home_project_path[0] = '\0';
    s_home_dirty = true;
    snprintf(s_home_error, sizeof(s_home_error), "%s",
             message && message[0] ? message : "Could not open the project");
}

static void home_reset_images(void)
{
    s_home_logo_image = NULL;
    s_home_title_logo = NULL;
}

static void home_create_images(void)
{
    home_reset_images();
    if (!s_home_canvas)
        return;

    char path[PATH_MAX];
    if (!ide_asset_path("aroma_studio_logo.png", path, sizeof(path)))
        return;

    HomeLayout layout;
    home_layout(&layout);


    s_home_title_logo = aroma_image_create(s_home_canvas, path, 14, 9, 18, 18);
    if (s_home_title_logo)
    {
        aroma_node_set_z_index(s_home_title_logo, 6);
        aroma_image_set_scale_mode(s_home_title_logo, AROMA_IMAGE_SCALE_FIT);
        aroma_image_set_corner_radius(s_home_title_logo, 4.0f);
        aroma_node_set_hidden(s_home_title_logo, false);
    }
}

static void home_update_images(const HomeLayout *layout)
{
    if (!s_home_canvas)
        return;
 
    if (s_home_title_logo)
    {
        aroma_image_set_position(s_home_title_logo, 14, 9);
        aroma_image_set_size(s_home_title_logo, 18, 18);
        aroma_layout_note_placed(s_home_title_logo);
        aroma_node_invalidate(s_home_title_logo);
    }
}

static void home_draw_button(const HomeLayout *layout, int code,
                             const char *label, const char *glyph,
                             const char *shortcut, bool primary)
{
    bool hot = s_home_hover == code;
    int x, y, w, h;
    if (primary)
    {
        x = layout->primary_x;
        y = layout->primary_y;
        w = layout->primary_w;
        h = layout->primary_h;
    }
    else
    {
        x = layout->secondary_x;
        y = layout->secondary_y;
        w = layout->secondary_w;
        h = layout->secondary_h;
    }
    uint32_t bg = primary ? (hot ? M3_PRIMARY : C_PRIMARY)
                          : (hot ? M3_SURFACE_CONTAINER : M3_SURFACE);
    uint32_t fg = primary ? M3_ON_PRIMARY : M3_ON_SURFACE;
    uint32_t shortcut_col =
        (fg & 0x00FFFFFFu) | (primary ? 0xCC000000u : 0x99000000u);
    if (!primary)
        fill(s_home_canvas, x, y, w, h, h / 2,
             hot ? M3_OUTLINE : M3_OUTLINE_VARIANT);
    fill(s_home_canvas, primary ? x : x + 1, primary ? y : y + 1,
         primary ? w : w - 2, primary ? h : h - 2,
         primary ? h / 2 : (h - 2) / 2, bg);
    if (primary && hot)
        fill(s_home_canvas, x, y, w, h, h / 2, 0x14FFFFFFu);
    icon_center(s_home_canvas, glyph, x + 22, y + h / 2, 18,
                primary ? fg : C_PRIMARY);
    text(s_home_canvas, label, x + 42, y + (h - 18) / 2, fg, font_ui(14));
    if (shortcut && shortcut[0])
    {
        int sw = text_width(font_ui(10), shortcut);
        text(s_home_canvas, shortcut, x + w - 16 - sw, y + (h - 12) / 2,
             shortcut_col, font_ui(10));
    }
}

static void home_draw_link(int code, int x, int y, int w, int h,
                           const char *glyph, const char *label)
{
    bool hot = s_home_hover == code;
    if (hot)
        fill(s_home_canvas, x - 6, y, w + 12, h, 8, HOME_CARD);
    icon_center(s_home_canvas, glyph, x + 8, y + h / 2, 15, C_PRIMARY);
    text(s_home_canvas, label, x + 22, y + (h - 14) / 2, C_PRIMARY,
         font_ui(11));
    icon_center(s_home_canvas, AROMA_ICON_ARROW_FORWARD, x + w - 4,
                y + h / 2, 12, C_PRIMARY);
}

#define CHANGELOG_LINE_MAX 512

static int s_changelog_scroll;
static int s_changelog_max_scroll;
static int s_changelog_drawn_w;
static int s_changelog_drawn_h;

typedef struct ChangelogCtx
{
    AromaNode *canvas;
    bool draw;
    int x;
    int y;
    int width;
    int view_top;
    int view_h;
    int scroll;
} ChangelogCtx;

static void changelog_panel_rect(int *px, int *py, int *pw, int *ph)
{
    int top = TITLE_H + 12;
    int w = win_w - 40;
    int h = win_h - top - 12;
    *px = 20;
    *py = top;
    *pw = w > 0 ? w : 0;
    *ph = h > 0 ? h : 0;
}

static size_t changelog_utf8_step(const char *s, size_t avail)
{
    unsigned char c = (unsigned char)s[0];
    size_t want = c < 0x80u ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3
                                                 : (c >> 3) == 30  ? 4
                                                                   : 1;
    if (want > avail)
        return 1;
    for (size_t i = 1; i < want; i++)
        if (((unsigned char)s[i] & 0xC0u) != 0x80u)
            return 1;
    return want;
}

static void changelog_emit(ChangelogCtx *c, const char *str, int indent,
                           AromaFont *font, uint32_t color, int line_h)
{
    int sy = c->view_top + c->y - c->scroll;
    if (c->draw && sy >= c->view_top - 2 &&
        sy + line_h <= c->view_top + c->view_h + 2)
        text(c->canvas, str, c->x + indent, sy, color, font);
    c->y += line_h;
}

static void changelog_wrap(ChangelogCtx *c, const char *src, int indent,
                           AromaFont *font, uint32_t color, int line_h)
{
    char clean[CHANGELOG_LINE_MAX];
    size_t n = 0;
    for (const char *p = src; p && *p && n + 1 < sizeof(clean); p++)
        if (*p != '`')
            clean[n++] = *p;
    clean[n] = '\0';

    int max_w = c->width - indent;
    if (max_w < 1)
        max_w = 1;

    char cur[CHANGELOG_LINE_MAX];
    size_t cur_len = 0;
    cur[0] = '\0';

    const char *p = clean;
    while (*p)
    {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        const char *end = p;
        while (*end && *end != ' ')
            end++;
        size_t wl = (size_t)(end - p);

        char trial[CHANGELOG_LINE_MAX * 2];
        size_t trial_len = cur_len + (cur_len ? 1 : 0) + wl;
        bool fits = false;
        if (trial_len < sizeof(trial))
        {
            size_t t = cur_len;
            memcpy(trial, cur, cur_len);
            if (cur_len)
                trial[t++] = ' ';
            memcpy(trial + t, p, wl);
            trial[t + wl] = '\0';
            fits = text_width(font, trial) <= max_w;
        }

        if (fits)
        {
            memcpy(cur, trial, trial_len + 1);
            cur_len = trial_len;
            p = end;
            continue;
        }
        if (cur_len)
        {
            changelog_emit(c, cur, indent, font, color, line_h);
            cur[0] = '\0';
            cur_len = 0;
            continue;
        }

        size_t off = 0;
        while (off < wl)
        {
            char piece[CHANGELOG_LINE_MAX];
            size_t take = 0;
            while (off + take < wl)
            {
                size_t step = changelog_utf8_step(p + off + take,
                                                  wl - off - take);
                if (take + step >= sizeof(piece))
                    break;
                memcpy(piece, p + off, take + step);
                piece[take + step] = '\0';
                if (take > 0 && text_width(font, piece) > max_w)
                    break;
                take += step;
            }
            if (take == 0)
                take = 1;
            memcpy(piece, p + off, take);
            piece[take] = '\0';
            changelog_emit(c, piece, indent, font, color, line_h);
            off += take;
        }
        p = end;
    }
    if (cur_len)
        changelog_emit(c, cur, indent, font, color, line_h);
}

static int changelog_layout(AromaNode *canvas, bool draw, int x, int view_top,
                            int view_h, int width, int scroll)
{
    ChangelogCtx c = {canvas, draw, x, 0, width, view_top, view_h, scroll};
    AromaFont *ui13 = font_ui(13);
    AromaFont *ui16 = font_ui(16);
    const char *p = k_changelog_md;
    while (p && *p)
    {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line_buf[CHANGELOG_LINE_MAX];
        size_t copy = len;
        if (copy >= sizeof(line_buf))
            copy = sizeof(line_buf) - 1;
        memcpy(line_buf, p, copy);
        line_buf[copy] = '\0';
        while (copy > 0 && line_buf[copy - 1] == '\r')
            line_buf[--copy] = '\0';
        p = eol ? eol + 1 : p + len;

        if (line_buf[0] == '\0' || strncmp(line_buf, "# ", 2) == 0)
            continue;
        if (strncmp(line_buf, "## ", 3) == 0)
        {
            if (c.y > 0)
                c.y += 12;
            changelog_wrap(&c, line_buf + 3, 0, ui16, C_TEXT, 26);
            c.y += 2;
        }
        else if (strncmp(line_buf, "### ", 4) == 0)
        {
            c.y += 8;
            changelog_wrap(&c, line_buf + 4, 0, ui13, C_PRIMARY, 22);
        }
        else if (strncmp(line_buf, "- ", 2) == 0)
        {
            int sy = c.view_top + c.y - c.scroll;
            if (draw && sy >= view_top - 2 && sy + 20 <= view_top + view_h + 2)
                fill(canvas, x + 4, sy + 8, 4, 4, 2, C_TEXT_FAINT);
            changelog_wrap(&c, line_buf + 2, 16, ui13, C_TEXT_SOFT, 20);
        }
        else
        {
            changelog_wrap(&c, line_buf, 0, ui13, C_TEXT_SOFT, 20);
        }
    }
    return c.y;
}

static void changelog_draw(void)
{
    AromaNode *canvas = s_changelog_canvas;
    if (!canvas)
        return;
    aroma_canvas_reset(canvas);
    if (!s_changelog_visible)
    {
        aroma_node_invalidate(canvas);
        return;
    }
    s_changelog_drawn_w = win_w;
    s_changelog_drawn_h = win_h;

    fill(canvas, 0, TITLE_H, win_w, win_h - TITLE_H, 0, M3_SCRIM);

    int px, py, pw, ph;
    changelog_panel_rect(&px, &py, &pw, &ph);
    fill(canvas, px, py, pw, ph, 16, M3_SURFACE);
    text_fit(canvas, "Changelog", px + 18, py + 11, pw - 18 - 44, C_TEXT,
             font_ui(16));
    icon_center(canvas, AROMA_ICON_CLOSE, px + pw - 24, py + 20, 16,
                C_TEXT_SOFT);
    fill(canvas, px + 12, py + 40, pw - 24, 1, 0, C_BORDER);

    int view_top = py + 50;
    int view_h = ph - 62;
    int text_x = px + 20;
    int text_w = pw - 52;

    if (view_h < 24 || text_w < 40)
    {
        s_changelog_max_scroll = 0;
        s_changelog_scroll = 0;
        aroma_node_invalidate(canvas);
        return;
    }

    int total = changelog_layout(canvas, false, text_x, view_top, view_h,
                                 text_w, 0);
    s_changelog_max_scroll = total > view_h ? total - view_h : 0;
    if (s_changelog_scroll > s_changelog_max_scroll)
        s_changelog_scroll = s_changelog_max_scroll;
    if (s_changelog_scroll < 0)
        s_changelog_scroll = 0;

    changelog_layout(canvas, true, text_x, view_top, view_h, text_w,
                     s_changelog_scroll);

    if (s_changelog_max_scroll > 0 && total > 0)
    {
        int track_x = px + pw - 12;
        int bar_h = view_h * view_h / total;
        if (bar_h < 24)
            bar_h = 24;
        if (bar_h > view_h)
            bar_h = view_h;
        int bar_y = view_top + (view_h - bar_h) * s_changelog_scroll /
                                   s_changelog_max_scroll;
        fill(canvas, track_x, bar_y, 4, bar_h, 2, C_TEXT_FAINT);
    }
    aroma_node_invalidate(canvas);
}

static void changelog_scroll_by(int delta)
{
    int next = s_changelog_scroll + delta;
    if (next > s_changelog_max_scroll)
        next = s_changelog_max_scroll;
    if (next < 0)
        next = 0;
    if (next == s_changelog_scroll)
        return;
    s_changelog_scroll = next;
    changelog_draw();
}

static void changelog_restore_focus(void)
{
    if (!s_changelog_canvas ||
        aroma_ui_get_focused_node() != s_changelog_canvas)
        return;
    if (s_home_mode)
    {
        if (s_home_canvas)
            aroma_ui_set_focused_node(s_home_canvas);
    }
    else if (s_dialog_open && s_dialog_canvas)
        aroma_ui_set_focused_node(s_dialog_canvas);
    else if (s_designer_visible && s_designer_overlay)
        aroma_ui_set_focused_node(s_designer_overlay);
    else if (s_designer_visible && s_designer_canvas)
        aroma_ui_set_focused_node(s_designer_canvas);
    else if (s_editor)
        aroma_code_editor_focus(s_editor);
}

static bool changelog_on_click(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!event)
        return true;
    if (!s_changelog_visible)
        return false;

    int mx = event->data.mouse.x;
    int my = event->data.mouse.y;

    if (my < TITLE_H)
    {
        if (!s_home_mode)
        {
            changelog_hide();
            return true;
        }
        if (event->data.mouse.button == 3)
            changelog_hide();
        return home_titlebar_click(event);
    }

    int px, py, pw, ph;
    changelog_panel_rect(&px, &py, &pw, &ph);
    bool inside = mx >= px && mx < px + pw && my >= py && my < py + ph;
    bool on_close = inside && mx >= px + pw - 44 && my < py + 40;
    if (!inside || on_close)
        changelog_hide();
    return true;
}

static bool changelog_on_move(AromaEvent *event, void *user_data)
{
    (void)event;
    (void)user_data;
    return s_changelog_visible;
}

static bool changelog_on_scroll(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_changelog_visible || !event ||
        event->event_type != EVENT_TYPE_MOUSE_SCROLL)
        return false;
    float steps = event->data.mouse.scroll_y;
    if (steps != steps)
        return true;
    if (steps > -1.0f && steps < 1.0f)
        steps = steps < 0.0f ? -1.0f : (steps > 0.0f ? 1.0f : 0.0f);
    if (steps > 20.0f)
        steps = 20.0f;
    if (steps < -20.0f)
        steps = -20.0f;
    changelog_scroll_by(-(int)steps * 40);
    return true;
}

static bool changelog_handle_key(AromaEvent *event)
{
    if (!s_changelog_visible || !event ||
        event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;
    uint32_t key = event->data.key.key_code;
    if (key == 0xFF1B || key == 27)
        changelog_hide();
    return true;
}

static bool changelog_on_key(AromaEvent *event, void *user_data)
{
    (void)user_data;
    return changelog_handle_key(event);
}

static bool changelog_create_canvas(AromaNode *host)
{
    if (s_changelog_canvas)
        return true;
    if (!host)
        return false;
    AromaNode *canvas = aroma_canvas_create(host, 0, 0, win_w, win_h);
    if (!canvas)
        return false;
    aroma_node_set_z_index(canvas, CHANGELOG_Z_INDEX);
    aroma_node_set_hidden(canvas, true);
    aroma_node_set_layout_fill(canvas);
    subscribe_node(canvas, EVENT_TYPE_MOUSE_CLICK, changelog_on_click);
    subscribe_node(canvas, EVENT_TYPE_MOUSE_MOVE, changelog_on_move);
    subscribe_node(canvas, EVENT_TYPE_MOUSE_SCROLL, changelog_on_scroll);
    subscribe_node(canvas, EVENT_TYPE_KEY_PRESS, changelog_on_key);
    s_changelog_canvas = canvas;
    return true;
}

static bool changelog_ensure_canvas(void)
{
    if (s_changelog_canvas)
        return true;
    AromaNode *host = s_home_mode ? s_home_host : s_root;
    if (!host)
        host = g_windows[0].root_node;
    return changelog_create_canvas(host);
}

static void changelog_show(void)
{
    if (!changelog_ensure_canvas())
    {
        if (s_home_mode)
        {
            snprintf(s_home_error, sizeof(s_home_error),
                     "Could not open the changelog");
            s_home_dirty = true;
        }
        else
            toast("Changelog is unavailable");
        return;
    }

    if (s_home_mode)
    {
        if (s_home_window_menu_canvas)
            aroma_node_set_hidden(s_home_window_menu_canvas, true);
    }
    else
        close_menu();

    s_changelog_scroll = 0;
    s_changelog_visible = true;
    aroma_node_set_z_index(s_changelog_canvas, CHANGELOG_Z_INDEX);
    aroma_node_set_hidden(s_changelog_canvas, false);
    aroma_ui_set_focused_node(s_changelog_canvas);

    if (s_home_mode)
    {
        s_home_hover = -1;
        s_home_dirty = true;
        ide_home_draw();
    }
    changelog_draw();
}

static void changelog_hide(void)
{
    bool was_visible = s_changelog_visible;
    s_changelog_visible = false;
    s_changelog_scroll = 0;
    if (s_changelog_canvas)
    {
        aroma_canvas_reset(s_changelog_canvas);
        aroma_node_set_hidden(s_changelog_canvas, true);
        aroma_node_invalidate(s_changelog_canvas);
        if (was_visible)
            changelog_restore_focus();
    }
    if (s_home_mode)
    {
        s_home_dirty = true;
        ide_home_draw();
    }
}

static void changelog_tick(void)
{
    if (s_changelog_visible && s_changelog_canvas &&
        (s_changelog_drawn_w != win_w || s_changelog_drawn_h != win_h))
        changelog_draw();
}

static void changelog_reset(void)
{
    s_changelog_canvas = NULL;
    s_changelog_visible = false;
    s_changelog_scroll = 0;
    s_changelog_max_scroll = 0;
    s_changelog_drawn_w = 0;
    s_changelog_drawn_h = 0;
}

void ide_home_draw(void)
{
    if (!s_home_canvas || !s_home_mode || !s_assets)
        return;
    ide_onboarding_tick();
    if (!s_home_dirty && s_home_drawn_w == win_w && s_home_drawn_h == win_h)
        return;
    s_home_dirty = false;
    s_home_drawn_w = win_w;
    s_home_drawn_h = win_h;

    aroma_canvas_reset(s_home_canvas);
    HomeLayout layout;
    home_layout(&layout);

    AromaFont *ui10 = font_ui(10);
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui12 = font_ui(12);
    AromaFont *ui13 = font_ui(13);
    AromaFont *ui34 = font_ui(34);

    fill(s_home_canvas, 0, 0, win_w, win_h, 0, HOME_BG);
    uint32_t glow = (M3_PRIMARY & 0x00FFFFFFu) | 0x0A000000u;
    uint32_t glow_soft = (M3_PRIMARY & 0x00FFFFFFu) | 0x06000000u;
    fill(s_home_canvas, win_w / 2 - 320, TITLE_H - 260, 640, 640, 320,
         glow_soft);
    fill(s_home_canvas, win_w / 2 - 200, TITLE_H - 150, 400, 400, 200, glow);

    fill(s_home_canvas, 0, 0, win_w, TITLE_H, 0, HOME_TITLEBAR);
    fill(s_home_canvas, 0, TITLE_H - 1, win_w, 1, 0, HOME_BORDER);
    text(s_home_canvas,
         ide_onboarding_active() ? "Aroma Studio Setup" : "Aroma Studio", 40,
         10, HOME_TEXT, ui12);
    icon_center(s_home_canvas, AROMA_ICON_REMOVE, win_w - 80, 18, 15,
                C_TEXT_SOFT);
    icon_center(s_home_canvas,
                s_home_fullscreen ? AROMA_ICON_FULLSCREEN_EXIT
                                  : AROMA_ICON_FULLSCREEN,
                win_w - 54, 18, 14, C_TEXT_SOFT);
    icon_center(s_home_canvas, AROMA_ICON_CLOSE, win_w - 28, 18, 13,
                C_TEXT_SOFT);

    int aw = text_width(ui34, "Aroma ");
    int sw = text_width(ui34, "Studio");
    int title_x = layout.hero_x + (layout.hero_w - aw - sw) / 2;
    text(s_home_canvas, "Aroma ", title_x, layout.title_y, HOME_TEXT, ui34);
    text(s_home_canvas, "Studio", title_x + aw, layout.title_y, HOME_TEXT,
         ui34);

    text_center(s_home_canvas, "A native UI studio for every platform.",
                layout.hero_x, layout.tagline_y, layout.hero_w, 24,
                HOME_TEXT_DIM, ui13);

    home_draw_button(&layout, HOME_BTN_NEW, "New project", AROMA_ICON_ADD,
                     "Ctrl N", true);
    home_draw_button(&layout, HOME_BTN_OPEN, "Open project",
                     AROMA_ICON_FOLDER_OPEN, "Ctrl O", false);

    if (s_home_has_recent_project)
    {
        bool hot = s_home_hover == HOME_BTN_RECENT;
        fill(s_home_canvas, layout.recent_x, layout.recent_y,
             layout.recent_w, layout.recent_h, 16,
             hot ? C_PRIMARY : HOME_BORDER);
        fill(s_home_canvas, layout.recent_x + 1, layout.recent_y + 1,
             layout.recent_w - 2, layout.recent_h - 2, 15,
             hot ? HOME_CARD_HOVER : HOME_CARD);
        fill(s_home_canvas, layout.recent_x + 16,
             layout.recent_y + layout.recent_h / 2 - 18, 36, 36, 18,
             M3_SECONDARY_CONTAINER);
        icon_center(s_home_canvas, AROMA_ICON_HISTORY,
                    layout.recent_x + 34, layout.recent_y + layout.recent_h / 2,
                    18, C_PRIMARY);
        text(s_home_canvas, "Recent project", layout.recent_x + 64,
             layout.recent_y + 13, C_PRIMARY, ui10);
        text_fit(s_home_canvas, s_home_recent_project_name,
                 layout.recent_x + 64, layout.recent_y + 29,
                 layout.recent_w - 110, HOME_TEXT, font_ui(13));
        text_fit(s_home_canvas, s_home_recent_project_path,
                 layout.recent_x + 64, layout.recent_y + 50,
                 layout.recent_w - 110, HOME_TEXT_FAINT, ui10);
        icon_center(s_home_canvas, AROMA_ICON_ARROW_FORWARD,
                    layout.recent_x + layout.recent_w - 24,
                    layout.recent_y + layout.recent_h / 2, 15,
                    hot ? C_PRIMARY : HOME_TEXT_FAINT);
    }

    home_draw_link(HOME_BTN_CHANGELOG, layout.changelog_x,
                   layout.changelog_y, layout.changelog_w,
                   layout.changelog_h, AROMA_ICON_DESCRIPTION, "What's new");

    if (s_home_error[0])
        text_fit(s_home_canvas, s_home_error, layout.hero_x,
                 layout.changelog_y + 36, layout.hero_w, M3_ERROR, ui10);

    text(s_home_canvas, "AromaUI Studio", layout.margin, layout.footer_y,
         HOME_TEXT_FAINT, ui10);
    const char *footer_right = "Alpha 0.0.1";
    int frw = text_width(ui10, footer_right);
    text(s_home_canvas, footer_right, win_w - layout.margin - frw,
         layout.footer_y, HOME_TEXT_FAINT, ui10);

    bool setup_hot = s_home_hover == HOME_BTN_SETUP;
    if (setup_hot)
        fill(s_home_canvas, layout.setup_x - 6, layout.setup_y - 3,
             layout.setup_w + 12, layout.setup_h + 6, 8,
             M3_SURFACE_CONTAINER_HIGH);
    icon_center(s_home_canvas, AROMA_ICON_TUNE, layout.setup_x + 6,
                layout.setup_y + layout.setup_h / 2, 12,
                setup_hot ? C_PRIMARY : HOME_TEXT_FAINT);
    text(s_home_canvas, "Setup", layout.setup_x + 16, layout.setup_y,
         setup_hot ? C_PRIMARY : HOME_TEXT_FAINT, ui10);

    if (ide_onboarding_active())
    {
        if (s_home_logo_image)
            aroma_node_set_hidden(s_home_logo_image, true);
        ide_onboarding_draw(s_home_canvas);
    }
    else if (s_home_logo_image)
    {
        aroma_node_set_hidden(s_home_logo_image, false);
    }

    if (s_dialog_open && !ide_onboarding_active())
        draw_dialog();

    home_update_images(&layout);
    aroma_node_invalidate(s_home_canvas);
}

static void home_dialog_start_dir(const char *preferred, char *out,
                                  size_t out_size)
{
    struct stat st;
    if (preferred && preferred[0] && stat(preferred, &st) == 0 &&
        S_ISDIR(st.st_mode))
    {
        char cwd[PATH_MAX];
        if (preferred[0] != '/' && getcwd(cwd, sizeof(cwd)))
        {
            if (preferred[0] == '.' && preferred[1] == '/')
                preferred += 2;
            if (strcmp(preferred, ".") == 0)
                snprintf(out, out_size, "%s", cwd);
            else
                snprintf(out, out_size, "%s/%s", cwd, preferred);
        }
        else
        {
            snprintf(out, out_size, "%s", preferred);
        }
        return;
    }
    const char *home = getenv("HOME");
    if (home && home[0] && stat(home, &st) == 0 && S_ISDIR(st.st_mode))
    {
        snprintf(out, out_size, "%s", home);
        return;
    }
    snprintf(out, out_size, "%s", ".");
}

static void home_pick_project(const char *preferred_dir)
{
    char start[PATH_MAX];
    home_dialog_start_dir(preferred_dir, start, sizeof(start));

    char *selected = NULL;
    AromaFileDialogResult result = aroma_file_dialog_pick_folder(
        "Open an Aroma project", start, &selected);

    if (result == AROMA_FILE_DIALOG_CANCEL)
    {
        aroma_file_dialog_free(selected);
        return;
    }
    if (result == AROMA_FILE_DIALOG_ERROR)
    {
        aroma_file_dialog_free(selected);
        open_dialog(IDE_DIALOG_OPEN_PROJECT, start);
        return;
    }
    if (!selected || !selected[0])
    {
        aroma_file_dialog_free(selected);
        return;
    }

    char json_path[PATH_MAX + 16];
    snprintf(json_path, sizeof(json_path), "%s/aroma.json", selected);
    if (access(json_path, R_OK) != 0)
    {
        snprintf(s_home_error, sizeof(s_home_error),
                 "No aroma.json project file found in %s", selected);
    }
    else
    {
        snprintf(s_home_project_path, sizeof(s_home_project_path), "%s",
                 selected);
        s_home_mode = false;

        snprintf(s_home_recent_project_path, sizeof(s_home_recent_project_path),
                 "%s", selected);
        snprintf(s_home_recent_project_name, sizeof(s_home_recent_project_name),
                 "%s", base_name(selected));
        s_home_has_recent_project = true;
        ide_home_set_recent_project(selected);
    }
    aroma_file_dialog_free(selected);
}

static void home_recent_file(char *out, size_t out_size)
{
    const char *home = getenv("HOME");
    if (!home || !home[0])
    {
        out[0] = '\0';
        return;
    }
    snprintf(out, out_size, "%s/.config/aromaui/studio_recent_project", home);
}

void ide_home_set_recent_project(const char *path)
{
    if (!path || !path[0])
        return;
    char json_path[PATH_MAX + 16];
    snprintf(json_path, sizeof(json_path), "%s/aroma.json", path);
    if (access(json_path, R_OK) != 0)
        return;
    snprintf(s_home_recent_project_path, sizeof(s_home_recent_project_path),
             "%s", path);
    snprintf(s_home_recent_project_name, sizeof(s_home_recent_project_name),
             "%s", base_name(path));
    s_home_has_recent_project = true;

    char recent_file[PATH_MAX];
    home_recent_file(recent_file, sizeof(recent_file));
    if (recent_file[0])
    {
        char dir[PATH_MAX];
        snprintf(dir, sizeof(dir), "%s", recent_file);
        char *slash = strrchr(dir, '/');
        if (slash)
        {
            *slash = '\0';
            mkdir(dir, 0755);
        }
        FILE *file = fopen(recent_file, "w");
        if (file)
        {
            fprintf(file, "%s\n", path);
            fclose(file);
        }
    }
}

bool ide_home_on_click(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (getenv("IDE_DEBUG_CLICKS") && event)
        fprintf(stderr, "[home-click] mouse=(%d,%d) button=%u target=%llu\n",
                event->data.mouse.x, event->data.mouse.y,
                (unsigned)event->data.mouse.button,
                (unsigned long long)(event->target_node
                                         ? event->target_node->node_id
                                         : 0));
    if (!s_home_mode)
        return false;
    if (home_titlebar_click(event))
        return true;
    if (ide_onboarding_active())
        return ide_onboarding_on_click(event);
    if (s_changelog_visible)
        return true;
    if (s_dialog_open)
        return false;

    int button = home_button_at(event->data.mouse.x, event->data.mouse.y);
    if (button < 0)
        return false;

    s_home_error[0] = '\0';
    s_home_dirty = true;

    if (button == HOME_BTN_NEW)
    {
        open_new_project_dialog(NULL, 0);
        return true;
    }
    if (button == HOME_BTN_OPEN)
    {
        home_pick_project(NULL);
        return true;
    }
    if (button == HOME_BTN_CHANGELOG)
    {
        changelog_show();
        return true;
    }
    if (button == HOME_BTN_SETUP)
    {
        ide_onboarding_show();
        return true;
    }
    if (button == HOME_BTN_RECENT)
    {
        if (access(s_home_recent_project_path, R_OK) == 0)
        {
            char json_path[PATH_MAX + 16];
            snprintf(json_path, sizeof(json_path), "%s/aroma.json",
                     s_home_recent_project_path);
            if (access(json_path, R_OK) == 0)
            {
                snprintf(s_home_project_path, sizeof(s_home_project_path),
                         "%s", s_home_recent_project_path);
                s_home_mode = false;
            }
            else
            {
                snprintf(s_home_error, sizeof(s_home_error),
                         "Recent project no longer valid");
            }
        }
        else
        {
            snprintf(s_home_error, sizeof(s_home_error),
                     "Recent project folder not found");
        }
        return true;
    }
    return true;
}

bool ide_home_active(void)
{
    return s_home_mode;
}

const char *ide_home_project_path(void)
{
    if (!s_home_project_path[0])
        return NULL;
    return s_home_project_path;
}

int ide_home_pending_dialog(void)
{
    return s_home_pending_dialog;
}

void ide_home_pending_dialog_clear(void)
{
    s_home_pending_dialog = 0;
}

void ide_home_open_pending_dialog(void)
{
    if (s_home_pending_dialog)
    {
        int mode = s_home_pending_dialog;
        s_home_pending_dialog = 0;
        open_dialog(mode, "");
    }
}

void ide_after_mount(IncenseRegistry *registry, IdeAssets *assets)
{
    s_assets = assets;
    settings_apply_windows();

    s_home_canvas = NULL;
    s_home_host = NULL;
    changelog_reset();
    s_dialog_canvas = NULL;
    s_dialog_open = false;
    s_home_pending_dialog = 0;
    home_reset_images();
    wizard_reset_images();
    aroma_ui_set_window_close_callback(ide_window_closed, NULL);
    AromaWindow *main_window = aroma_ui_get_window_at(0);
    aroma_ui_set_window_decorated(main_window, false);
    aroma_event_set_global_key_handler(ide_global_key, NULL);
    IncenseRegisterCallback("new_note", INCENSE_CALLBACK_VOID_PTR,
                            preview_new_note, NULL);
    ide_lsp_refresh_all();
    cache_nodes(registry);
    ide_plugins_load();

    s_tab_count = 0;
    s_active_file = -1;
    s_sidebar_mode = 0;
    s_panel_tab = 0;
    s_lsp_connected = true;

    tree_build();
    workspace_search(s_search_query);
    project_init_state();

    log_add("initialize", "Opening Aroma project %s", ide_workspace_root);
    log_add("initialize", "aroma-language-server ready in 24 ms");
    log_add("window/logMessage", "Incense schema v2 loaded");
    log_add("window/logMessage", "C11 parser indexed %d files", ide_file_count);
    log_add("workspace/diagnostic", "Published diagnostics for %d workspace files",
            ide_file_count);

    ide_layout_recalc();

    bool has_files = ide_file_count > 0;
    if (has_files && s_root && assets && assets->editor)
    {
        s_editor = aroma_code_editor_create(s_root, EDITOR_X, EDITOR_Y, editor_w,
                                            editor_h);
        if (s_editor)
        {
            AromaFont *editor_font = font_mono(s_setting_font_size);
            aroma_code_editor_set_font(s_editor,
                                       editor_font ? editor_font
                                                   : assets->editor);
            apply_editor_palette();
            aroma_code_editor_set_line_numbers(s_editor,
                                               s_setting_line_numbers);
            aroma_code_editor_set_minimap(s_editor, s_setting_minimap);
            aroma_code_editor_set_tab_width(s_editor, s_setting_tab_width);
            aroma_code_editor_set_word_wrap(s_editor, s_setting_word_wrap);
            aroma_code_editor_set_auto_indent(s_editor, s_setting_auto_indent);
            aroma_code_editor_set_bracket_match(s_editor,
                                                s_setting_bracket_match);
            aroma_code_editor_set_on_change(s_editor, editor_on_change, NULL);
            aroma_code_editor_set_on_cursor_changed(s_editor, editor_on_cursor, NULL);
            aroma_code_editor_set_on_save(s_editor, editor_on_save, NULL);
            aroma_code_editor_set_on_completion_request(s_editor,
                                                        editor_on_completion, NULL);
            aroma_code_editor_set_on_hover_request(s_editor, editor_on_hover, NULL);
            aroma_code_editor_set_on_definition_request(s_editor,
                                                        editor_on_definition, NULL);
            aroma_code_editor_setup_events(s_editor);
            aroma_node_set_z_index(s_editor, 5);
        }
    }

    create_overlays();
    ide_claim_layout_nodes();
    ide_sync_layout_nodes();
    setup_events();

    static const char *const initial_paths[] = {
        "ui/app.aroma", "src/main.c", "src/notes.c", "README.md"};
    int initial_active = -1;
    for (size_t i = 0; i < sizeof(initial_paths) / sizeof(initial_paths[0]); i++)
    {
        int index = ide_workspace_file_by_path(initial_paths[i]);
        if (index < 0)
            continue;
        bool already = false;
        for (int tab = 0; tab < s_tab_count; tab++)
        {
            if (s_tabs[tab] == index)
                already = true;
        }
        if (already || s_tab_count >= EDITOR_TAB_LIMIT)
            continue;
        s_tabs[s_tab_count++] = index;
        ide_files[index].open = true;
        if (initial_active < 0)
            initial_active = index;
    }
    if (initial_active < 0 && ide_file_count > 0)
    {
        s_tabs[s_tab_count++] = 0;
        ide_files[0].open = true;
        initial_active = 0;
    }
    if (s_editor && initial_active >= 0)
    {
        ide_open_file(initial_active, true);
        if (!s_designer_visible)
        {
            aroma_code_editor_goto_line_col(s_editor, 8, 5);
            aroma_code_editor_focus(s_editor);
        }
    }

    draw_all();
}