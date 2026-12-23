static int android_dev_visible_rows(void);
static void android_dev_clamp_scroll(void);
static void draw_title_actions(void);

static int title_menu_text_width(int index)
{
    if (index < 0 || index >= TITLE_MENU_COUNT)
        return 0;
    static AromaFont *ui11;
    if (!ui11)
        ui11 = font_ui(13);
    return text_width(ui11, k_menus[index]);
}

static int title_menu_x(int index)
{
    int x = TITLE_MENU_X;
    for (int i = 0; i < index; i++)
        x += title_menu_text_width(i) + TITLE_MENU_GAP;
    return x;
}

static int title_menu_end(void)
{
    return title_menu_x(TITLE_MENU_COUNT - 1) +
           title_menu_text_width(TITLE_MENU_COUNT - 1);
}
static int title_action_right(void)
{
    /* Leave the framework titlebar's window controls untouched. */
    return win_w - TITLE_WINDOW_CTRL_W * TITLE_WINDOW_CTRL_COUNT - 12;
}

static int title_search_x(void)
{
    return title_action_right() - TITLE_CTRL_W * TITLE_CTRL_COUNT - 12 -
           TITLE_SEARCH_W;
}

static bool title_search_visible(void)
{
    return title_search_x() > title_menu_end() + 120;
}

static int title_run_x(void)
{
    return title_search_x() - 14 - TITLE_RUN_W;
}

static int title_build_x(void)
{
    return title_run_x() - TITLE_ACTION_GAP - TITLE_BUILD_W;
}

static bool title_actions_visible(void)
{
    return title_search_visible() && title_build_x() > title_menu_end() + 120;
}

static int title_ctrl_center(int index)
{
    return title_action_right() -
           (TITLE_CTRL_COUNT - 1 - index) * TITLE_CTRL_W - TITLE_CTRL_W / 2;
}

#define RAIL_TOP 52
#define RAIL_ITEM_H 44
#define RAIL_ITEM_COUNT 2
#define RAIL_SETTINGS_INDEX RAIL_ITEM_COUNT
#define RAIL_SETTINGS_H 36

static int rail_settings_y(void)
{
    int y = win_h - STATUS_H - 80;
    int min_y = RAIL_TOP + RAIL_ITEM_COUNT * RAIL_ITEM_H + 8;
    return y < min_y ? min_y : y;
}

static int rail_hit(int x, int y)
{
    if (x < 0 || x >= s_rail_w)
        return -1;
    if (y >= RAIL_TOP && y < RAIL_TOP + RAIL_ITEM_COUNT * RAIL_ITEM_H)
        return (y - RAIL_TOP) / RAIL_ITEM_H;
    int settings_y = rail_settings_y();
    if (y >= settings_y && y < settings_y + RAIL_SETTINGS_H)
        return RAIL_SETTINGS_INDEX;
    return -1;
}

static int sidebar_action_count(void)
{
    if (s_sidebar_mode == 3)
        return 0;
    return s_sidebar_mode == 0 ? 3 : 2;
}

static int sidebar_action_x(int i, int count)
{
    int right = SIDEBAR_DRAW_X + s_sidebar_w - 38;
    return right - (count - i) * 22 + 4;
}

static bool sidebar_detach_hit(int x, int y)
{
    int right = SIDEBAR_DRAW_X + s_sidebar_w;
    return y >= 42 && y < 64 && x >= right - 30 && x < right - 4;
}

static int sidebar_action_hit(int x, int y)
{
    if (y < 42 || y >= 64)
        return -1;
    int count = sidebar_action_count();
    for (int i = 0; i < count; i++)
    {
        int ax = sidebar_action_x(i, count);
        if (x >= ax - 2 && x < ax + 20)
            return i;
    }
    return -1;
}

static void debug_click(const char *where, const AromaEvent *event)
{
    static int enabled = -1;
    if (enabled < 0)
        enabled = getenv("IDE_DEBUG_CLICKS") != NULL;
    if (!enabled || !event)
        return;
    fprintf(stderr, "[ide-click] %s mouse=(%d,%d) win=%dx%d\n", where,
            event->data.mouse.x, event->data.mouse.y, win_w, win_h);
}

static void draw_title(void)
{
    draw_title_actions();
    if (!s_title_canvas)
        return;
    aroma_canvas_reset(s_title_canvas);
    fill(s_title_canvas, 0, 0, win_w, TITLE_H, 12, M3_SURFACE);
    fill(s_title_canvas, 0, 12, win_w, TITLE_H - 12, 0, M3_SURFACE);
    line(s_title_canvas, 0, TITLE_H - 1, win_w, TITLE_H - 1, C_BORDER, 1);
    AromaFont *ui10 = font_ui(10);
    AromaFont *ui11 = font_ui(11);

    for (int i = 0; i < TITLE_MENU_COUNT; i++)
    {
        int mx = title_menu_x(i);
        int mw = title_menu_text_width(i);
        if (s_title_hover == i)
            fill(s_title_canvas, mx - 12, 4, mw + 24, 28, 10, C_HOVER_SOFT);
        text(s_title_canvas, k_menus[i], mx, 9,
             i == s_title_hover ? C_TEXT : C_TEXT_SOFT, font_ui(13));
    }

    int path_left = title_menu_end() + 24;
    int path_right = title_actions_visible()
                         ? title_build_x() - 16
                         : (title_search_visible()
                                ? title_search_x() - 16
                                : win_w - TITLE_CTRL_W * TITLE_CTRL_COUNT - 16);
    if (path_right > path_left + 48)
        text_fit(s_title_canvas, ide_workspace_project_name(), path_left, 12,
                 path_right - path_left, C_TEXT_DIM, ui10);

    if (title_actions_visible())
    {
        int by = 4;
        int bh = 28;
        int bx = title_build_x();
        int rx = title_run_x();
        uint32_t build_bg = s_btn_hover == 0 ? M3_SURFACE_CONTAINER_HIGH
                                             : M3_SECONDARY_CONTAINER;
        uint32_t build_fg = s_btn_hover == 0 ? C_TEXT_SOFT : C_ON_SELECT;
        fill(s_title_canvas, bx, by, TITLE_BUILD_W, bh, 14, build_bg);
        icon_center(s_title_canvas, AROMA_ICON_BUILD, bx + 16, by + bh / 2, 12,
                    build_fg);
        text(s_title_canvas, "Build", bx + 30, by + 8, build_fg, ui10);

        uint32_t run_bg = s_btn_hover == 1 ? M3_PRIMARY_CONTAINER : M3_PRIMARY;
        uint32_t run_fg = s_btn_hover == 1 ? M3_ON_PRIMARY_CONTAINER : M3_ON_PRIMARY;
        fill(s_title_canvas, rx, by, TITLE_RUN_W, bh, 14, run_bg);
        icon_center(s_title_canvas, AROMA_ICON_PLAY_ARROW, rx + 16, by + bh / 2,
                    12, run_fg);
        text(s_title_canvas, "Run", rx + 30, by + 8, run_fg, ui10);
    }

    if (title_search_visible())
    {
        int search_w = TITLE_SEARCH_W;
        int search_h = 28;
        int search_x = title_search_x();
        int search_y = 4;
        fill(s_title_canvas, search_x, search_y, search_w, search_h, 14,
             s_title_search_hover ? M3_SURFACE_CONTAINER_HIGHEST
                                  : M3_SURFACE_CONTAINER_HIGH);
        icon_center(s_title_canvas, AROMA_ICON_SEARCH, search_x + 16,
                    search_y + search_h / 2, 13, C_TEXT_DIM);
        text_fit(s_title_canvas, "Search entire project", search_x + 34,
                 search_y + 9, search_w - 44, C_TEXT_DIM, ui10);
    }

    for (int i = 0; i < TITLE_CTRL_COUNT; i++)
    {
        int cx = title_ctrl_center(i);
        if (s_title_ctrl_hover == i)
            fill(s_title_canvas, cx - 14, 4, 28, 28, 14,
                 C_HOVER_SOFT);
    }
    icon_center(s_title_canvas, AROMA_ICON_SETTINGS, title_ctrl_center(0), 18,
                14, s_settings_visible ? M3_PRIMARY : C_TEXT_DIM);
    icon_center(s_title_canvas, AROMA_ICON_FILTER_LIST, title_ctrl_center(1),
                18, 14, s_panel_visible ? C_TEXT : C_TEXT_DIM);
    icon_center(s_title_canvas, AROMA_ICON_PHONE_ANDROID, title_ctrl_center(2), 18, 14,
                s_project.target == 1 ? M3_SUCCESS : C_TEXT_DIM);
}

/* The framework titlebar owns the top strip of the window.  Draw the IDE's
 * own menu/action controls into a transparent overlay just below it in the
 * z-order so they remain usable without giving up the native-like chrome. */
static void draw_title_actions(void)
{
    AromaNode *c = s_title_actions_canvas;
    if (!c)
        return;
    aroma_canvas_reset(c);
    AromaFont *ui10 = font_ui(10);
    AromaFont *ui11 = font_ui(11);

    for (int i = 0; i < TITLE_MENU_COUNT; i++)
    {
        int mx = title_menu_x(i);
        int mw = title_menu_text_width(i);
        if (s_title_hover == i)
            fill(c, mx - 12, 4, mw + 24, 28, 10, C_HOVER_SOFT);
        text(c, k_menus[i], mx, 9,
             i == s_title_hover ? C_TEXT : C_TEXT_SOFT, font_ui(13));
    }

    int path_left = title_menu_end() + 24;
    int path_right = title_actions_visible()
                         ? title_build_x() - 16
                         : (title_search_visible()
                                ? title_search_x() - 16
                                : title_ctrl_center(0) - 16);
    if (path_right > path_left + 48)
        text_fit(c, ide_workspace_project_name(), path_left, 12,
                 path_right - path_left, C_TEXT_DIM, ui10);

    if (title_actions_visible())
    {
        int by = 4;
        int bh = 28;
        int bx = title_build_x();
        int rx = title_run_x();
        uint32_t build_bg = s_btn_hover == 0 ? M3_SURFACE_CONTAINER_HIGH
                                             : M3_SECONDARY_CONTAINER;
        uint32_t build_fg = s_btn_hover == 0 ? C_TEXT_SOFT : C_ON_SELECT;
        fill(c, bx, by, TITLE_BUILD_W, bh, 14, build_bg);
        icon_center(c, AROMA_ICON_BUILD, bx + 16, by + bh / 2, 12, build_fg);
        text(c, "Build", bx + 30, by + 8, build_fg, ui10);

        uint32_t run_bg = s_btn_hover == 1 ? M3_PRIMARY_CONTAINER : M3_PRIMARY;
        uint32_t run_fg = s_btn_hover == 1 ? M3_ON_PRIMARY_CONTAINER : M3_ON_PRIMARY;
        fill(c, rx, by, TITLE_RUN_W, bh, 14, run_bg);
        icon_center(c, AROMA_ICON_PLAY_ARROW, rx + 16, by + bh / 2, 12, run_fg);
        text(c, "Run", rx + 30, by + 8, run_fg, ui10);
    }

    if (title_search_visible())
    {
        int search_w = TITLE_SEARCH_W;
        int search_h = 28;
        int search_x = title_search_x();
        int search_y = 4;
        fill(c, search_x, search_y, search_w, search_h, 14,
             s_title_search_hover ? M3_SURFACE_CONTAINER_HIGHEST
                                  : M3_SURFACE_CONTAINER_HIGH);
        icon_center(c, AROMA_ICON_SEARCH, search_x + 16,
                    search_y + search_h / 2, 13, C_TEXT_DIM);
        text_fit(c, "Search entire project", search_x + 34, search_y + 9,
                 search_w - 44, C_TEXT_DIM, ui10);
    }

    for (int i = 0; i < TITLE_CTRL_COUNT; i++)
    {
        int cx = title_ctrl_center(i);
        if (s_title_ctrl_hover == i)
            fill(c, cx - 14, 4, 28, 28, 14, C_HOVER_SOFT);
    }
    icon_center(c, AROMA_ICON_SETTINGS, title_ctrl_center(0), 18, 14,
                s_settings_visible ? M3_PRIMARY : C_TEXT_DIM);
    icon_center(c, AROMA_ICON_FILTER_LIST, title_ctrl_center(1), 18, 14,
                s_panel_visible ? C_TEXT : C_TEXT_DIM);
    icon_center(c, AROMA_ICON_PHONE_ANDROID, title_ctrl_center(2), 18, 14,
                s_project.target == 1 ? M3_SUCCESS : C_TEXT_DIM);
}

static void draw_rail(void)
{
    if (!s_rail_canvas)
        return;
    aroma_canvas_reset(s_rail_canvas);
    fill(s_rail_canvas, 0, TITLE_H, s_rail_w, win_h - STATUS_H - TITLE_H, 0, C_RAIL);

    static const char *const icons[RAIL_ITEM_COUNT] = {
        AROMA_ICON_FOLDER_OPEN,
        AROMA_ICON_SEARCH,
    };

    for (int i = 0; i < RAIL_ITEM_COUNT; i++)
    {
        int y = RAIL_TOP + i * RAIL_ITEM_H;
        bool active = s_sidebar_mode == i;
        bool hovered = s_rail_hover == i;
        if (active)
            fill(s_rail_canvas, 11, y + 7, 32, 28, 14, M3_SECONDARY_CONTAINER);
        else if (hovered)
            fill(s_rail_canvas, 11, y + 7, 32, 28, 14, C_HOVER_SOFT);
        icon_center(s_rail_canvas, icons[i], 27, y + 21, 22,
                    active ? M3_ON_SECONDARY_CONTAINER
                           : (hovered ? C_TEXT : C_TEXT_DIM));
    }

    int settings_y = rail_settings_y();
    bool settings_active = s_settings_visible;
    bool settings_hover = s_rail_hover == RAIL_SETTINGS_INDEX;
    if (settings_active)
        fill(s_rail_canvas, 11, settings_y + 4, 32, 28, 14,
             M3_SECONDARY_CONTAINER);
    else if (settings_hover)
        fill(s_rail_canvas, 11, settings_y + 4, 32, 28, 14, C_HOVER_SOFT);
    icon_center(s_rail_canvas, AROMA_ICON_SETTINGS, 27, settings_y + 18, 22,
                settings_active ? M3_ON_SECONDARY_CONTAINER
                                : (settings_hover ? C_TEXT : C_TEXT_DIM));
}

static void draw_sidebar_header(void)
{
    static const char *const titles[2] = {
        "EXPLORER", "SEARCH"};
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui10 = font_ui(10);

    int sx = SIDEBAR_DRAW_X;

    text(s_sidebar_canvas, titles[s_sidebar_mode], sx + 14, 44, C_TEXT_SOFT, ui11);
    text_fit(s_sidebar_canvas, ide_workspace_project_name(), sx + 14, 62,
             s_sidebar_w - 28, C_TEXT_FAINT, ui10);

    int icon_count = sidebar_action_count();
    const char *icons[3];
    if (s_sidebar_mode == 0)
    {
        icons[0] = AROMA_ICON_ADD;
        icons[1] = AROMA_ICON_REFRESH;
        icons[2] = AROMA_ICON_UNFOLD_LESS;
    }
    else
    {
        icons[0] = AROMA_ICON_REFRESH;
        icons[1] = AROMA_ICON_UNFOLD_LESS;
        icons[2] = AROMA_ICON_UNFOLD_LESS;
    }
    for (int i = 0; i < icon_count; i++)
    {
        int x = sidebar_action_x(i, icon_count);
        if (s_sidebar_action_hover == i)
            fill(s_sidebar_canvas, x - 1, 43, 20, 20, 10, C_HOVER_SOFT);
        icon_center(s_sidebar_canvas, icons[i], x + 9, 53, 14,
                    s_sidebar_action_hover == i ? C_TEXT : C_TEXT_DIM);
    }

    int detach_x = sx + s_sidebar_w - 26;
    if (s_sidebar_detach_hover)
        fill(s_sidebar_canvas, detach_x - 1, 43, 20, 20, 10, C_HOVER_SOFT);
    icon_center(s_sidebar_canvas,
                s_sidebar_detached ? AROMA_ICON_OPEN_IN_NEW
                                   : AROMA_ICON_OPEN_WITH,
                detach_x + 9, 53, 14,
                s_sidebar_detach_hover ? C_TEXT : C_TEXT_DIM);

    line(s_sidebar_canvas, sx, 88, sx + s_sidebar_w, 88, C_BORDER, 1);
}

static void draw_explorer(void)
{
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui10 = font_ui(10);
    int bottom = sidebar_bottom();
    int visible = tree_row_capacity();
    if (s_tree_scroll > s_tree_row_count - visible)
        s_tree_scroll = s_tree_row_count - visible;
    if (s_tree_scroll < 0)
        s_tree_scroll = 0;

    for (int row = 0; row < visible; row++)
    {
        int display_row = row + s_tree_scroll;
        if (display_row >= s_tree_row_count)
            break;
        int y = TREE_TOP + row * TREE_ROW_HEIGHT;
        if (y + TREE_ROW_HEIGHT > bottom)
            break;
        if (display_row >= IDE_MAX_TREE_NODES)
            break;
        int node_index = s_tree_rows[display_row];
        if (node_index < 0 || node_index >= s_tree_node_count)
            continue;
        IdeTreeItem *node = &s_tree_nodes[node_index];
        int icon_x = SIDEBAR_DRAW_X + 12 + node->depth * 14;
        bool active = !node->is_dir && node->file_index == s_active_file;
        bool hovered = s_sidebar_row_hover == display_row;
        if (active)
            fill(s_sidebar_canvas, SIDEBAR_DRAW_X + 6, y - 1, s_sidebar_w - 12,
                 TREE_ROW_HEIGHT, 8, C_SELECT);
        else if (hovered)
            fill(s_sidebar_canvas, SIDEBAR_DRAW_X + 6, y - 1, s_sidebar_w - 12,
                 TREE_ROW_HEIGHT, 8, C_HOVER_SOFT);

        if (node->is_dir)
        {
            icon_center(s_sidebar_canvas,
                        node->expanded ? AROMA_ICON_EXPAND_MORE
                                       : AROMA_ICON_CHEVRON_RIGHT,
                        icon_x + 2, y + 10, 13,
                        hovered ? C_TEXT : C_TEXT_DIM);
            icon_center(s_sidebar_canvas,
                        node->expanded ? AROMA_ICON_FOLDER_OPEN
                                       : AROMA_ICON_FOLDER,
                        icon_x + 17, y + 10, 16,
                        hovered ? C_TEXT_SOFT : C_TEXT_DIM);
            int text_w = s_sidebar_w - (icon_x - SIDEBAR_DRAW_X) - 46;
            text_fit(s_sidebar_canvas, node->name, icon_x + 30, y + 3, text_w,
                     hovered ? C_TEXT : C_TEXT_SOFT, ui11);
        }
        else
        {
            icon_center(s_sidebar_canvas, file_icon(node->file_index),
                        icon_x + 9, y + 10, 16,
                        active ? C_ON_SELECT : C_TEXT_DIM);
            int text_w = s_sidebar_w - (icon_x - SIDEBAR_DRAW_X) - 42;
            text_fit(s_sidebar_canvas, node->name, icon_x + 22, y + 3, text_w,
                     active ? C_ON_SELECT : C_TEXT_SOFT, ui11);
            if (node->file_index >= 0 && node->file_index < ide_file_count &&
                ide_files[node->file_index].dirty)
                fill(s_sidebar_canvas, SIDEBAR_DRAW_X + s_sidebar_w - 14,
                     y + 8, 5, 5, 2, C_PRIMARY);
        }
    }

    if (s_tree_row_count > visible)
    {
        int track_y = TREE_TOP;
        int track_height = visible * TREE_ROW_HEIGHT;
        fill(s_sidebar_canvas, SIDEBAR_DRAW_X + s_sidebar_w - 4, track_y, 2,
             track_height, 1, 0x55636366u);
        int thumb_height = track_height * visible / s_tree_row_count;
        if (thumb_height < 20)
            thumb_height = 20;
        int maximum = s_tree_row_count - visible;
        int thumb_y = track_y;
        if (maximum > 0)
            thumb_y += (track_height - thumb_height) * s_tree_scroll / maximum;
        fill(s_sidebar_canvas, SIDEBAR_DRAW_X + s_sidebar_w - 4, thumb_y, 2,
             thumb_height, 1, M3_OUTLINE);
    }

    if (s_panel_visible || s_script_y[0] >= 0)
        return;

    int tasks_y = status_y - 146;
    if (TREE_TOP + s_tree_row_count * TREE_ROW_HEIGHT > tasks_y - 8)
        return;
    line(s_sidebar_canvas, SIDEBAR_DRAW_X, tasks_y,
         SIDEBAR_DRAW_X + s_sidebar_w, tasks_y, C_BORDER, 1);
    tasks_y += 10;
    icon_center(s_sidebar_canvas, AROMA_ICON_EXPAND_MORE, SIDEBAR_DRAW_X + 14,
                tasks_y + 9, 14, C_TEXT_DIM);
    text(s_sidebar_canvas, "PROJECT TASKS", SIDEBAR_DRAW_X + 26, tasks_y + 2,
         C_TEXT_SOFT, ui11);
    tasks_y += 24;

    static const char *const scripts[4] = {"Build project", "Run project",
                                           "Clean build", "Language server"};
    for (int i = 0; i < 4; i++)
    {
        s_script_y[i] = tasks_y;
        if (s_script_hover == i)
            fill(s_sidebar_canvas, SIDEBAR_DRAW_X + 2, tasks_y - 2,
                 SIDEBAR_W - 4, 22, 3, C_HOVER_SOFT);
        icon_center(s_sidebar_canvas, AROMA_ICON_PLAY_ARROW, SIDEBAR_DRAW_X + 26,
                    tasks_y + 9, 12, C_PRIMARY);
        text(s_sidebar_canvas, scripts[i], SIDEBAR_DRAW_X + 44, tasks_y + 2,
             C_TEXT_SOFT, ui10);
        tasks_y += 22;
    }
}

static void draw_search(void)
{
    int sx = SIDEBAR_DRAW_X;
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui10 = font_ui(10);
    fill(s_sidebar_canvas, sx + 10, 94, 240, 36, 18,
         M3_SURFACE_CONTAINER_HIGH);
    icon_center(s_sidebar_canvas, AROMA_ICON_SEARCH, sx + 26, 112, 14,
                C_TEXT_DIM);
    text_fit(s_sidebar_canvas, s_search_query[0] ? s_search_query : "Search workspace",
             sx + 40, 103, 180, s_search_query[0] ? C_TEXT : C_TEXT_DIM, ui11);
    icon_center(s_sidebar_canvas, AROMA_ICON_TUNE, sx + 236, 112, 14,
                C_TEXT_FAINT);

    text(s_sidebar_canvas, s_search_summary, sx + 10, 138, C_TEXT_DIM, ui10);

    int bottom = sidebar_bottom();
    int row_height = 38;
    int visible = (bottom - 164) / row_height;
    int maximum = s_search_hit_count - visible;
    if (maximum < 0)
        maximum = 0;
    if (s_search_scroll > maximum)
        s_search_scroll = maximum;
    if (s_search_scroll < 0)
        s_search_scroll = 0;

    if (s_search_hit_count == 0)
    {
        icon_center(s_sidebar_canvas, AROMA_ICON_SEARCH, sx + 130, 210, 24,
                    C_TEXT_FAINT);
        text_center(s_sidebar_canvas, s_search_query[0] ? "No matches in this project"
                                                       : "Click the field to search",
                    sx + 10, 232, 240, 18, C_TEXT_DIM, ui11);
        return;
    }

    int y = 164;
    for (int row = 0; row < visible; row++)
    {
        int index = row + s_search_scroll;
        if (index >= s_search_hit_count)
            break;
        s_search_y[index] = y;
        const SearchHit *hit = &s_search_hits[index];
        if (hit->file < 0 || hit->file >= ide_file_count)
            continue;
        if (s_sidebar_row_hover == index)
            fill(s_sidebar_canvas, sx + 6, y - 4, 248, 36, 8, C_HOVER_SOFT);
        icon_center(s_sidebar_canvas, file_icon(hit->file), sx + 18, y + 4, 14,
                    C_TEXT_DIM);
        text_fit(s_sidebar_canvas, ide_files[hit->file].name, sx + 32, y - 2, 150,
                 C_TEXT_SOFT, ui11);
        char location[24];
        snprintf(location, sizeof(location), ":%d", hit->line);
        int location_width = text_width(ui10, location);
        text(s_sidebar_canvas, location, sx + s_sidebar_w - 10 - location_width, y,
             C_TEXT_FAINT, ui10);
        text_fit(s_sidebar_canvas, hit->snippet, sx + 30, y + 14, 212, C_TEXT_DIM,
                 ui10);
        y += row_height;
    }
}

static const char *const k_setting_cat_labels[SETTING_CAT_COUNT] = {
    "Editor", "Theme", "Window", "Output", "File", "About"};
static const char *const k_setting_cat_icons[SETTING_CAT_COUNT] = {
    AROMA_ICON_EDIT, AROMA_ICON_PALETTE, AROMA_ICON_OPACITY,
    AROMA_ICON_DASHBOARD, AROMA_ICON_DESCRIPTION,
    AROMA_ICON_INFO};
static const int k_setting_cat_rows[SETTING_CAT_COUNT] = {7, 3, 3, 3, 4, 1};

#define SETTINGS_WIN_W 900
#define SETTINGS_WIN_H 620
#define SETTINGS_WIN_HEADER_H 64
#define SETTINGS_WIN_SIDEBAR_X 5
#define SETTINGS_WIN_SIDEBAR_Y 84
#define SETTINGS_WIN_SIDEBAR_W 184
#define SETTINGS_WIN_SIDEBAR_H (SETTINGS_WIN_H - SETTINGS_WIN_SIDEBAR_Y - 58)
#define SETTINGS_WIN_CONTENT_X 224
#define SETTINGS_WIN_CONTENT_W (SETTINGS_WIN_W - SETTINGS_WIN_CONTENT_X - 24)
#define SETTINGS_WIN_ROWS_Y 150
#define SETTINGS_WIN_ROW_H 52
#define SETTINGS_WIN_FOOTER_H 58
#define SETTINGS_WIN_SEARCH_Y 65
#define SETTINGS_WIN_SEARCH_H (SETTINGS_WIN_H - SETTINGS_WIN_SEARCH_Y - SETTINGS_WIN_FOOTER_H)
#define SETTINGS_WIN_SEARCH_BOX_X 304
#define SETTINGS_WIN_SEARCH_BOX_Y 17
#define SETTINGS_WIN_SEARCH_BOX_W 300
#define SETTINGS_WIN_SEARCH_BOX_H 30
#define SETTINGS_SEARCH_X 0
#define SETTINGS_SEARCH_W SETTINGS_WIN_W
#define SETTINGS_SEARCH_TOP 8
#define SETTINGS_SEARCH_ROW_H 52
#define SETTINGS_SEARCH_VISIBLE 8
#define SETTINGS_SEARCH_MAX 64

static const char *const k_setting_cat_desc[SETTING_CAT_COUNT] = {
    "Text editor behavior",
    "Appearance and color theme",
    "Window transparency and in-development features",
    "Build and run output",
    "Saving and formatting",
    "About AromaUI Studio"};

enum
{
    SETTINGS_LABEL_TEXT = 0,
    SETTINGS_LABEL_SOFT,
    SETTINGS_LABEL_DIM,
    SETTINGS_LABEL_FAINT,
    SETTINGS_LABEL_ACCENT
};

typedef struct
{
    AromaNode *node;
    int role;
} SettingsLabelRef;

#define SETTINGS_LABEL_MAX 160
static SettingsLabelRef s_settings_labels[SETTINGS_LABEL_MAX];
static int s_settings_label_count;

typedef enum
{
    SETTINGS_DD_TAB_WIDTH = 0,
    SETTINGS_DD_FONT_SIZE,
    SETTINGS_DD_ACCENT,
    SETTINGS_DD_FONT_FAMILY,
    SETTINGS_DD_OPACITY,
    SETTINGS_DD_PRESET
} SettingsDropdownKind;

typedef struct
{
    SettingsDropdownKind kind;
} SettingsDropdownBinding;

#define SETTINGS_DROPDOWN_MAX 8
static SettingsDropdownBinding s_settings_dropdowns[SETTINGS_DROPDOWN_MAX];
static int s_settings_dropdown_count;

static AromaNode *s_settings_close_button;
static AromaNode *s_settings_search_box;
static AromaNode *s_settings_search_canvas;

#define SETTINGS_SEARCH_CTRL_W 130

typedef struct
{
    const char *title;
    const char *desc;
    int category;
    int row;
    bool *flag;       /* switch setting, or NULL */
    int dd_kind;      /* SettingsDropdownKind, or -1 */
    AromaNode *widget; /* the real widget on the category page */
} SettingsSearchEntry;

typedef struct
{
    int category;
    int row;
    const char *title;
    const char *desc;
    bool *flag;
    int dd_kind;
    AromaNode *widget;
} SettingsSearchResult;

static SettingsSearchEntry s_settings_search_entries[SETTINGS_SEARCH_MAX];
static int s_settings_search_entry_count;
static SettingsSearchResult s_settings_search_results[SETTINGS_SEARCH_MAX];
static int s_settings_search_result_count;
static char s_settings_search_query[128];
static int s_settings_search_hover = -1;
static int s_settings_search_scroll;
static int s_settings_building_category;
static bool s_settings_search_active;
static bool s_settings_search_resetting;

static uint32_t settings_label_color(int role)
{
    switch (role)
    {
    case SETTINGS_LABEL_SOFT:
        return C_TEXT_SOFT;
    case SETTINGS_LABEL_DIM:
        return C_TEXT_DIM;
    case SETTINGS_LABEL_FAINT:
        return C_TEXT_FAINT;
    case SETTINGS_LABEL_ACCENT:
        return M3_PRIMARY;
    case SETTINGS_LABEL_TEXT:
    default:
        return C_TEXT;
    }
}

static bool settings_no_hit(AromaNode *node, int x, int y, void *user_data)
{
    (void)node;
    (void)x;
    (void)y;
    (void)user_data;
    return false;
}

static AromaNode *settings_add_label(AromaNode *parent, const char *value,
                                     int x, int y, AromaFont *font, int role)
{
    AromaNode *label = aroma_ui_label(parent, value, x, y,
                                      LABEL_STYLE_LABEL_LARGE, font);
    if (!label)
        return NULL;
    aroma_node_set_z_index(label, 2);
    aroma_layout_note_placed(label);
    aroma_label_set_color(label, settings_label_color(role));
    if (s_settings_label_count < SETTINGS_LABEL_MAX)
    {
        s_settings_labels[s_settings_label_count].node = label;
        s_settings_labels[s_settings_label_count].role = role;
        s_settings_label_count++;
    }
    return label;
}

static void settings_refresh_label_colors(void)
{
    if (!s_settings_window_root)
        return;
    for (int i = 0; i < s_settings_label_count; i++)
    {
        if (s_settings_labels[i].node)
            aroma_label_set_color(s_settings_labels[i].node,
                                  settings_label_color(s_settings_labels[i].role));
    }
    if (s_settings_close_button)
        aroma_iconbutton_set_colors(s_settings_close_button, C_TITLE, C_TEXT_SOFT);
}

static float settings_window_opacity(void)
{
    int index = s_setting_opacity_index;
    if (index < 0)
        index = 0;
    if (index > 4)
        index = 4;
    float opacity = s_setting_transparency ? k_setting_opacity_values[index]
                                           : 1.0f;
    if (opacity < 0.0f)
        opacity = 0.0f;
    if (opacity > 1.0f)
        opacity = 1.0f;
    return opacity;
}

static void settings_window_apply_opacity(float opacity)
{
    if (opacity < 0.0f)
        opacity = 0.0f;
    if (opacity > 1.0f)
        opacity = 1.0f;
    s_settings_window_anim_opacity = opacity;
    if (s_settings_window)
        aroma_ui_set_window_opacity(s_settings_window, opacity);
}

static void settings_window_fade_step(AromaNode *target, float value,
                                      void *user_data)
{
    (void)target;
    (void)user_data;
    if (!s_settings_window || s_settings_window_closing == false)
        return;
    settings_window_apply_opacity(value);
}

static void settings_window_open_fade_step(AromaNode *target, float value,
                                           void *user_data)
{
    (void)target;
    (void)user_data;
    if (!s_settings_window || !s_settings_window_opening)
        return;
    settings_window_apply_opacity(settings_window_opacity() * value);
}

static void settings_window_open_finished(AromaNode *target, void *user_data)
{
    (void)target;
    (void)user_data;
    if (!s_settings_window || !s_settings_window_opening)
        return;
    s_settings_window_opening = false;
    settings_window_apply_opacity(settings_window_opacity());
}

static void settings_window_close_finished(AromaNode *target, void *user_data);

static void settings_apply_windows(void)
{
    float opacity = settings_window_opacity();
    AromaWindow *main_window = aroma_ui_get_window_at(0);
    if (main_window)
        aroma_ui_set_window_opacity(main_window, opacity);
    if (!s_settings_window)
        return;

    if (s_settings_window_opening)
    {
        if (s_settings_window_root)
            aroma_animation_stop(s_settings_window_root);
        s_settings_window_opening = false;
    }
    if (!s_settings_window_closing)
        settings_window_apply_opacity(opacity);
}

static void settings_apply_experimental(void)
{
    if (s_settings_experimental_badge)
        aroma_node_set_hidden(s_settings_experimental_badge,
                              !s_setting_experimental);
    if (s_settings_sidebar)
        aroma_sidebar_set_transition(s_settings_sidebar, AROMA_ANIM_FADE, 160u);
}

static int settings_tab_width_index(void)
{
    int index = s_setting_tab_width / 2 - 1;
    if (index < 0)
        index = 0;
    if (index > 2)
        index = 2;
    return index;
}

static int settings_font_size_index(void)
{
    static const int sizes[] = {10, 11, 12, 14, 16};
    for (int i = 0; i < 5; i++)
    {
        if (sizes[i] == s_setting_font_size)
            return i;
    }
    return 2;
}

static const char *const k_dd_tab[] = {"2 spaces", "4 spaces", "8 spaces"};
static const char *const k_dd_size[] = {"10", "11", "12", "14", "16"};
static const char *const k_dd_accent[] = {"Blue", "Purple", "Green", "Orange",
                                          "Red"};
static const char *const k_dd_preset[] = {
    "Aroma Light", "Aroma Dark", "Solarized Light", "Solarized Dark",
    "Dracula", "One Dark", "Nord", "Monokai", "GitHub Light", "GitHub Dark",
    "Gruvbox Dark", "Tokyo Night"};
_Static_assert(sizeof(k_dd_preset) / sizeof(k_dd_preset[0]) ==
                   IDE_THEME_PRESET_COUNT,
               "k_dd_preset must list every theme preset");
static const char *const k_dd_family[] = {"Monospace", "Sans", "Serif"};
static const char *const k_dd_opacity[] = {"80%", "86%", "90%", "94%", "100%"};

static const char *const *settings_dropdown_labels(int kind, int *count)
{
    switch (kind)
    {
    case SETTINGS_DD_TAB_WIDTH:
        *count = 3;
        return k_dd_tab;
    case SETTINGS_DD_FONT_SIZE:
        *count = 5;
        return k_dd_size;
    case SETTINGS_DD_ACCENT:
        *count = 5;
        return k_dd_accent;
    case SETTINGS_DD_FONT_FAMILY:
        *count = 3;
        return k_dd_family;
    case SETTINGS_DD_PRESET:
        *count = IDE_THEME_PRESET_COUNT;
        return k_dd_preset;
    case SETTINGS_DD_OPACITY:
    default:
        *count = 5;
        return k_dd_opacity;
    }
}

static int settings_dropdown_index(int kind)
{
    int idx = 0;
    switch (kind)
    {
    case SETTINGS_DD_TAB_WIDTH:
        return settings_tab_width_index();
    case SETTINGS_DD_FONT_SIZE:
        return settings_font_size_index();
    case SETTINGS_DD_ACCENT:
        idx = s_setting_accent;
        break;
    case SETTINGS_DD_FONT_FAMILY:
        idx = s_setting_font_family;
        break;
    case SETTINGS_DD_OPACITY:
        idx = s_setting_opacity_index;
        break;
    case SETTINGS_DD_PRESET:
        idx = s_setting_preset;
        break;
    }
    int count = 0;
    settings_dropdown_labels(kind, &count);
    if (idx < 0)
        idx = 0;
    if (idx >= count)
        idx = count - 1;
    return idx;
}

/* The Dark switch (or a config reload) can move the active preset; keep the
 * Theme preset dropdown showing the preset that is really active. */
static void settings_sync_preset_dropdown(void)
{
    static bool syncing = false;
    if (syncing)
        return;
    syncing = true;
    for (int i = 0; i < s_settings_search_entry_count; i++)
    {
        SettingsSearchEntry *e = &s_settings_search_entries[i];
        if (e->dd_kind == (int)SETTINGS_DD_PRESET && e->widget)
            aroma_dropdown_set_selected(e->widget,
                                        settings_dropdown_index(SETTINGS_DD_PRESET));
    }
    syncing = false;
}

static bool settings_switch_changed(AromaNode *node, void *user_data)
{
    bool *value = (bool *)user_data;
    if (value)
        *value = aroma_switch_get_state(node);
    settings_apply_all();
    settings_sync_preset_dropdown();
    return true;
}

static void settings_dropdown_apply(int kind, int index)
{
    switch (kind)
    {
    case SETTINGS_DD_TAB_WIDTH:
        if (index < 0)
            index = 0;
        if (index > 2)
            index = 2;
        s_setting_tab_width = 2 + index * 2;
        break;
    case SETTINGS_DD_FONT_SIZE:
    {
        static const int sizes[] = {10, 11, 12, 14, 16};
        if (index >= 0 && index < 5)
            s_setting_font_size = sizes[index];
        break;
    }
    case SETTINGS_DD_ACCENT:
        if (index < 0)
            index = 0;
        if (index > 4)
            index = 4;
        s_setting_accent = index;
        break;
    case SETTINGS_DD_FONT_FAMILY:
        if (index < 0)
            index = 0;
        if (index > 2)
            index = 2;
        s_setting_font_family = index;
        break;
    case SETTINGS_DD_OPACITY:
        if (index < 0)
            index = 0;
        if (index > 4)
            index = 4;
        s_setting_opacity_index = index;
        break;
    case SETTINGS_DD_PRESET:
        if (index < 0)
            index = 0;
        if (index >= IDE_THEME_PRESET_COUNT)
            index = IDE_THEME_PRESET_COUNT - 1;
        s_setting_preset = index;
        s_setting_theme_dark = k_theme_presets[index].dark;
        break;
    default:
        break;
    }
}

static void settings_dropdown_changed(int index, const char *option,
                                      void *user_data)
{
    (void)option;
    SettingsDropdownBinding *binding = (SettingsDropdownBinding *)user_data;
    if (!binding)
        return;
    settings_dropdown_apply(binding->kind, index);
    settings_apply_all();
}

static void settings_close_button_clicked(void *user_data)
{
    (void)user_data;
    s_settings_close_requested = true;
}

static bool settings_search_contains(const char *haystack, const char *needle)
{
    if (!haystack || !needle || !needle[0])
        return false;

    for (const char *h = haystack; *h; h++)
    {
        const char *a = h;
        const char *b = needle;
        while (*a && *b)
        {
            char ca = *a;
            char cb = *b;
            if (ca >= 'A' && ca <= 'Z')
                ca = (char)(ca + ('a' - 'A'));
            if (cb >= 'A' && cb <= 'Z')
                cb = (char)(cb + ('a' - 'A'));
            if (ca != cb)
                break;
            a++;
            b++;
        }
        if (!*b)
            return true;
    }
    return false;
}

static SettingsSearchEntry *settings_search_register(const char *title,
                                                     const char *desc, int row)
{
    if (!title || s_settings_search_entry_count >= SETTINGS_SEARCH_MAX)
        return NULL;
    SettingsSearchEntry *entry =
        &s_settings_search_entries[s_settings_search_entry_count++];
    entry->title = title;
    entry->desc = desc ? desc : "";
    entry->category = s_settings_building_category;
    entry->row = row;
    entry->flag = NULL;
    entry->dd_kind = -1;
    entry->widget = NULL;
    return entry;
}

static void settings_search_add_result(int category, int row,
                                       const char *title, const char *desc,
                                       const SettingsSearchEntry *entry)
{
    if (!title || s_settings_search_result_count >= SETTINGS_SEARCH_MAX)
        return;
    SettingsSearchResult *result =
        &s_settings_search_results[s_settings_search_result_count++];
    result->category = category;
    result->row = row;
    result->title = title;
    result->desc = desc ? desc : "";
    result->flag = entry ? entry->flag : NULL;
    result->dd_kind = entry ? entry->dd_kind : -1;
    result->widget = entry ? entry->widget : NULL;
}

static void settings_search_compute(void)
{
    s_settings_search_result_count = 0;
    if (!s_settings_search_query[0])
        return;

    for (int c = 0; c < SETTING_CAT_COUNT; c++)
    {
        if (settings_search_contains(k_setting_cat_labels[c],
                                     s_settings_search_query) ||
            settings_search_contains(k_setting_cat_desc[c],
                                     s_settings_search_query))
        {
            settings_search_add_result(c, -1, k_setting_cat_labels[c],
                                       k_setting_cat_desc[c], NULL);
        }

        for (int i = 0; i < s_settings_search_entry_count; i++)
        {
            SettingsSearchEntry *entry = &s_settings_search_entries[i];
            if (entry->category != c)
                continue;
            if (settings_search_contains(entry->title,
                                         s_settings_search_query) ||
                settings_search_contains(entry->desc,
                                         s_settings_search_query))
            {
                settings_search_add_result(entry->category, entry->row,
                                           entry->title, entry->desc, entry);
            }
        }
    }
}

/* The results canvas is opaque, full width and above the sidebar, so showing
 * it hides the sidebar visually.  The sidebar node itself is deliberately not
 * hidden: toggling widget visibility while the search box has keyboard focus
 * can disturb focus.  Only act when the state really changes (this runs on
 * every keystroke). */
static bool s_settings_search_shown;

static void settings_search_set_visible(bool visible)
{
    if (visible == s_settings_search_shown)
        return;
    s_settings_search_shown = visible;
    if (s_settings_search_canvas)
        aroma_node_set_hidden(s_settings_search_canvas, !visible);
}

static void settings_search_draw(void)
{
    if (!s_settings_search_canvas)
        return;

    aroma_canvas_reset(s_settings_search_canvas);
    if (!s_settings_search_active)
        return;

    AromaNode *c = s_settings_search_canvas;
    fill(c, SETTINGS_SEARCH_X, SETTINGS_WIN_SEARCH_Y,
         SETTINGS_SEARCH_W, SETTINGS_WIN_SEARCH_H, 0, C_BG);

    if (s_settings_search_result_count == 0)
    {
        text(c, "No settings found", SETTINGS_SEARCH_X + 12,
             SETTINGS_WIN_SEARCH_Y + 20, C_TEXT, font_ui(12));
        text_fit(c, "Try a different search term.", SETTINGS_SEARCH_X + 12,
                 SETTINGS_WIN_SEARCH_Y + 42, SETTINGS_SEARCH_W - 24,
                 C_TEXT_DIM, font_ui(10));
        return;
    }

    int visible = s_settings_search_result_count;
    if (visible > SETTINGS_SEARCH_VISIBLE)
        visible = SETTINGS_SEARCH_VISIBLE;

    int max_scroll = s_settings_search_result_count - visible;
    if (s_settings_search_scroll > max_scroll)
        s_settings_search_scroll = max_scroll;
    if (s_settings_search_scroll < 0)
        s_settings_search_scroll = 0;

    for (int slot = 0; slot < visible; slot++)
    {
        int index = s_settings_search_scroll + slot;
        SettingsSearchResult *result = &s_settings_search_results[index];
        int y = SETTINGS_WIN_SEARCH_Y + SETTINGS_SEARCH_TOP +
                slot * SETTINGS_SEARCH_ROW_H;
        if (s_settings_search_hover == index)
        {
            fill(c, SETTINGS_SEARCH_X + 4, y,
                 SETTINGS_SEARCH_W - 8, SETTINGS_SEARCH_ROW_H - 2, 8,
                 C_SIDEBAR);
        }

        bool has_ctrl = result->flag != NULL || result->dd_kind >= 0;
        int tw = SETTINGS_SEARCH_W - 28 -
                 (has_ctrl ? SETTINGS_SEARCH_CTRL_W : 0);
        text_fit(c, result->title, SETTINGS_SEARCH_X + 14, y + 8, tw,
                 C_TEXT, font_ui(12));

        char detail[256];
        if (result->row >= 0)
        {
            snprintf(detail, sizeof(detail), "%s  ·  %s",
                     k_setting_cat_labels[result->category], result->desc);
        }
        else
        {
            snprintf(detail, sizeof(detail), "%s", result->desc);
        }
        text_fit(c, detail, SETTINGS_SEARCH_X + 14, y + 27, tw,
                 C_TEXT_DIM, font_ui(10));

        if (result->flag)
        {
            bool on = *result->flag;
            int sx = SETTINGS_SEARCH_X + SETTINGS_SEARCH_W - 14 - 44;
            int sy = y + (SETTINGS_SEARCH_ROW_H - 2 - 24) / 2;
            fill(c, sx, sy, 44, 24, 12, on ? M3_PRIMARY : C_BORDER);
            fill(c, on ? sx + 22 : sx + 2, sy + 2, 20, 20, 10, 0xFFFFFFFFu);
        }
        else if (result->dd_kind >= 0)
        {
            int count = 0;
            const char *const *labels =
                settings_dropdown_labels(result->dd_kind, &count);
            int idx = settings_dropdown_index(result->dd_kind);
            int bw = 110, bh = 28;
            int bx = SETTINGS_SEARCH_X + SETTINGS_SEARCH_W - 14 - bw;
            int by = y + (SETTINGS_SEARCH_ROW_H - 2 - bh) / 2;
            fill(c, bx, by, bw, bh, 8, C_BORDER);
            fill(c, bx + 1, by + 1, bw - 2, bh - 2, 7, C_BG);
            text_fit(c, labels[idx], bx + 10, by + 7, bw - 32, C_TEXT,
                     font_ui(11));
            line(c, bx + bw - 19, by + 11, bx + bw - 14, by + 16, C_TEXT_DIM, 2);
            line(c, bx + bw - 14, by + 16, bx + bw - 9, by + 11, C_TEXT_DIM, 2);
        }

        line(c, SETTINGS_SEARCH_X + 14, y + SETTINGS_SEARCH_ROW_H - 1,
             SETTINGS_SEARCH_X + SETTINGS_SEARCH_W - 14,
             y + SETTINGS_SEARCH_ROW_H - 1, C_BORDER_SOFT, 1);
    }

    if (s_settings_search_result_count > visible)
    {
        char footer[64];
        snprintf(footer, sizeof(footer), "%d-%d of %d results",
                 s_settings_search_scroll + 1,
                 s_settings_search_scroll + visible,
                 s_settings_search_result_count);
        text_fit(c, footer, SETTINGS_SEARCH_X + 14,
                 SETTINGS_WIN_SEARCH_Y + SETTINGS_WIN_SEARCH_H - 24,
                 SETTINGS_SEARCH_W - 28, C_TEXT_FAINT, font_ui(10));
    }
}

static void settings_select_category(int category)
{
    if (category < 0 || category >= SETTING_CAT_COUNT)
        return;

    s_setting_category = category;
    s_setting_tab_scroll = 0;
    s_setting_row_hover = -1;
    if (s_settings_title_label)
        aroma_label_set_text(s_settings_title_label, k_setting_cat_labels[category]);
    if (s_settings_desc_label)
        aroma_label_set_text(s_settings_desc_label, k_setting_cat_desc[category]);
    if (s_settings_sidebar)
        aroma_sidebar_set_selected(s_settings_sidebar, category);
}

static void settings_search_clear(void)
{
    if (!s_settings_search_box && !s_settings_search_active)
        return;

    s_settings_search_resetting = true;
    if (s_settings_search_box)
        aroma_textbox_set_text(s_settings_search_box, "");
    s_settings_search_resetting = false;

    s_settings_search_query[0] = '\0';
    s_settings_search_active = false;
    s_settings_search_result_count = 0;
    s_settings_search_hover = -1;
    s_settings_search_scroll = 0;
    settings_search_set_visible(false);
}

/* Flip a switch / cycle a dropdown directly from a search result, keeping
 * the real widget on its category page in sync. */
static void settings_search_toggle(int index)
{
    if (index < 0 || index >= s_settings_search_result_count)
        return;
    SettingsSearchResult *r = &s_settings_search_results[index];

    if (r->flag)
    {
        *r->flag = !*r->flag;
        if (r->widget)
            aroma_switch_set_state(r->widget, *r->flag);
    }
    else if (r->dd_kind >= 0)
    {
        int count = 0;
        settings_dropdown_labels(r->dd_kind, &count);
        int next = (settings_dropdown_index(r->dd_kind) + 1) % count;
        settings_dropdown_apply(r->dd_kind, next);
        if (r->widget)
            aroma_dropdown_set_selected(r->widget, next);
    }
    else
    {
        return;
    }

    settings_apply_all();
    settings_search_draw();
}

static void settings_search_activate(int index)
{
    if (index < 0 || index >= s_settings_search_result_count)
        return;

    SettingsSearchResult result = s_settings_search_results[index];
    settings_search_clear();
    settings_select_category(result.category);
    if (s_settings_search_box)
        aroma_textbox_set_focused(s_settings_search_box, false);
    settings_window_redraw();
}

static bool settings_search_changed(AromaNode *node, const char *text,
                                    void *user_data)
{
    (void)node;
    (void)user_data;
    if (s_settings_search_resetting)
        return true;

    snprintf(s_settings_search_query, sizeof(s_settings_search_query), "%s",
             text ? text : "");
    s_settings_search_active = s_settings_search_query[0] != '\0';
    s_settings_search_hover = -1;
    s_settings_search_scroll = 0;

    if (s_settings_search_active)
    {
        settings_search_compute();
        settings_search_set_visible(true);
    }
    else
    {
        s_settings_search_result_count = 0;
        settings_search_set_visible(false);
    }

    settings_search_draw();
    settings_window_redraw();
    return true;
}

static bool settings_search_on_click(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_settings_search_active || !event)
        return false;

    int x = event->data.mouse.x - SETTINGS_SEARCH_X;
    int y = event->data.mouse.y - SETTINGS_WIN_SEARCH_Y;
    if (x < 0 || x >= SETTINGS_SEARCH_W ||
        y < 0 || y >= SETTINGS_WIN_SEARCH_H)
    {
        return false;
    }

    int slot = (y - SETTINGS_SEARCH_TOP) / SETTINGS_SEARCH_ROW_H;
    int index = s_settings_search_scroll + slot;
    if (y >= SETTINGS_SEARCH_TOP && slot >= 0 && slot < SETTINGS_SEARCH_VISIBLE &&
        index >= 0 && index < s_settings_search_result_count)
    {
        SettingsSearchResult *r = &s_settings_search_results[index];
        bool in_ctrl = x >= SETTINGS_SEARCH_W - SETTINGS_SEARCH_CTRL_W;
        if (in_ctrl && (r->flag || r->dd_kind >= 0))
            settings_search_toggle(index);
        else
            settings_search_activate(index);
    }
    return true;
}

static bool settings_search_on_move(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_settings_search_active || !event)
        return false;

    int x = event->data.mouse.x - SETTINGS_SEARCH_X;
    int y = event->data.mouse.y - SETTINGS_WIN_SEARCH_Y;
    int hover = -1;
    if (x >= 0 && x < SETTINGS_SEARCH_W &&
        y >= SETTINGS_SEARCH_TOP && y < SETTINGS_WIN_SEARCH_H)
    {
        int slot = (y - SETTINGS_SEARCH_TOP) / SETTINGS_SEARCH_ROW_H;
        int index = s_settings_search_scroll + slot;
        if (slot >= 0 && slot < SETTINGS_SEARCH_VISIBLE &&
            index >= 0 && index < s_settings_search_result_count)
        {
            hover = index;
        }
    }

    if (hover != s_settings_search_hover)
    {
        s_settings_search_hover = hover;
        settings_search_draw();
    }
    return true;
}

static bool settings_search_on_scroll(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_settings_search_active || !event)
        return false;

    int x = event->data.mouse.x - SETTINGS_SEARCH_X;
    int y = event->data.mouse.y - SETTINGS_WIN_SEARCH_Y;
    if (x < 0 || x >= SETTINGS_SEARCH_W ||
        y < 0 || y >= SETTINGS_WIN_SEARCH_H)
    {
        return false;
    }

    float delta = event->data.mouse.scroll_y;
    if (delta == 0.0f)
        return true;

    int step = delta > 0.0f ? -1 : 1;
    int max_scroll = s_settings_search_result_count - SETTINGS_SEARCH_VISIBLE;
    if (max_scroll <= 0)
        return true;

    int next = s_settings_search_scroll + step;
    if (next < 0)
        next = 0;
    if (next > max_scroll)
        next = max_scroll;
    if (next != s_settings_search_scroll)
    {
        s_settings_search_scroll = next;
        s_settings_search_hover = -1;
        settings_search_draw();
    }
    return true;
}

static bool settings_search_on_exit(AromaEvent *event, void *user_data)
{
    (void)event;
    (void)user_data;
    if (s_settings_search_active && s_settings_search_hover != -1)
    {
        s_settings_search_hover = -1;
        settings_search_draw();
    }
    return false;
}

static bool settings_search_on_key(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_settings_search_active || !event ||
        event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;

    uint32_t key = event->data.key.key_code;
    if (key == 0xFF1B || key == 27)
    {
        settings_search_clear();
        if (s_settings_search_box)
            aroma_textbox_set_focused(s_settings_search_box, false);
        settings_window_redraw();
        return true;
    }

    if (key == 0xFF52 || key == 0xFF54)
    {
        if (s_settings_search_result_count == 0)
            return true;

        int index = s_settings_search_hover;
        if (index < 0)
            index = s_settings_search_scroll;
        index += key == 0xFF54 ? 1 : -1;
        if (index < 0)
            index = 0;
        if (index >= s_settings_search_result_count)
            index = s_settings_search_result_count - 1;
        s_settings_search_hover = index;

        int visible = s_settings_search_result_count;
        if (visible > SETTINGS_SEARCH_VISIBLE)
            visible = SETTINGS_SEARCH_VISIBLE;
        if (index < s_settings_search_scroll)
            s_settings_search_scroll = index;
        if (index >= s_settings_search_scroll + visible)
            s_settings_search_scroll = index - visible + 1;

        settings_search_draw();
        settings_window_redraw();
        return true;
    }

    if (key == 13 || key == 10 || key == 0xFF0D)
    {
        if (s_settings_search_result_count > 0)
        {
            int index = s_settings_search_hover;
            if (index < 0)
                index = s_settings_search_scroll;
            SettingsSearchResult *r = &s_settings_search_results[index];
            if (r->flag || r->dd_kind >= 0)
                settings_search_toggle(index);
            else
                settings_search_activate(index);
        }
        return true;
    }

    return false;
}

bool settings_search_handle_key(AromaEvent *event)
{
    return settings_search_on_key(event, NULL);
}

static void settings_add_switch_row(AromaNode *parent, int row,
                                    const char *title, const char *desc,
                                    bool value, bool *binding)
{
    int x = SETTINGS_WIN_CONTENT_X;
    int y = SETTINGS_WIN_ROWS_Y + row * SETTINGS_WIN_ROW_H;
    settings_add_label(parent, title, x + 8, y + 8, font_ui(12),
                       SETTINGS_LABEL_TEXT);
    settings_add_label(parent, desc, x + 8, y + 27, font_ui(10),
                       SETTINGS_LABEL_DIM);
    SettingsSearchEntry *entry = settings_search_register(title, desc, row);

    AromaNode *sw = aroma_ui_switch(parent, x + SETTINGS_WIN_CONTENT_W - 62,
                                    y + 12, 46, 24, value,
                                    settings_switch_changed, binding);
    if (entry)
    {
        entry->flag = binding;
        entry->widget = sw;
    }
    if (sw)
    {
        aroma_node_set_z_index(sw, 4);
        aroma_layout_note_placed(sw);
    }
}

static void settings_add_dropdown_row(AromaNode *parent, int row,
                                      const char *title, const char *desc,
                                      char **options, int option_count,
                                      int selected, SettingsDropdownKind kind)
{
    int x = SETTINGS_WIN_CONTENT_X;
    int y = SETTINGS_WIN_ROWS_Y + row * SETTINGS_WIN_ROW_H;
    settings_add_label(parent, title, x + 8, y + 8, font_ui(12),
                       SETTINGS_LABEL_TEXT);
    settings_add_label(parent, desc, x + 8, y + 27, font_ui(10),
                       SETTINGS_LABEL_DIM);
    SettingsSearchEntry *entry = settings_search_register(title, desc, row);

    SettingsDropdownBinding *binding = NULL;
    if (s_settings_dropdown_count < SETTINGS_DROPDOWN_MAX)
    {
        binding = &s_settings_dropdowns[s_settings_dropdown_count++];
        binding->kind = kind;
    }

    AromaNode *dd = aroma_ui_dropdown(
        parent, x + SETTINGS_WIN_CONTENT_W - 182, y + 9, 170, 32,
        options, option_count, settings_dropdown_changed, binding,
        font_ui(11));
    if (entry)
    {
        entry->dd_kind = (int)kind;
        entry->widget = dd;
    }
    if (dd)
    {
        aroma_node_set_z_index(dd, 4);
        aroma_layout_note_placed(dd);
        aroma_dropdown_set_max_visible_rows(dd, 6);
        aroma_dropdown_set_selected(dd, selected);
    }
}

static void settings_sidebar_on_select(AromaNode *node, int index,
                                       void *user_data)
{
    (void)node;
    (void)user_data;
    if (index < 0 || index >= SETTING_CAT_COUNT)
        return;
    if (s_settings_search_active)
        settings_search_clear();
    settings_select_category(index);
    settings_window_redraw();
}

static bool settings_window_header_drag(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_settings_window || !event || s_settings_window_closing)
        return false;
    if (event->event_type != EVENT_TYPE_MOUSE_CLICK)
        return false;
    int button = event->data.mouse.button;
    if (button == 2 || button == 3)
        return false;
    int x = event->data.mouse.x;
    int y = event->data.mouse.y;
    if (x >= SETTINGS_WIN_SEARCH_BOX_X - 30 &&
        x < SETTINGS_WIN_SEARCH_BOX_X + SETTINGS_WIN_SEARCH_BOX_W &&
        y >= SETTINGS_WIN_SEARCH_BOX_Y - 6 &&
        y < SETTINGS_WIN_SEARCH_BOX_Y + SETTINGS_WIN_SEARCH_BOX_H + 6)
    {
        return false;
    }
    if (x >= 0 && x < SETTINGS_WIN_W - 58 &&
        y >= 0 && y < SETTINGS_WIN_HEADER_H)
    {
        aroma_ui_begin_window_drag(s_settings_window);
        return true;
    }
    return false;
}

static void draw_settings_window(void)
{
    if (!s_settings_window_canvas)
        return;

    aroma_canvas_reset(s_settings_window_canvas);
    AromaNode *c = s_settings_window_canvas;

    fill(c, 0, 0, SETTINGS_WIN_W, SETTINGS_WIN_H, 12, C_BG);
    fill(c, 0, 12, SETTINGS_WIN_W, SETTINGS_WIN_H - 12, 0, C_BG);

    fill(c, 0, 0, SETTINGS_WIN_W, SETTINGS_WIN_HEADER_H, 12, C_TITLE);
    fill(c, 0, 12, SETTINGS_WIN_W, SETTINGS_WIN_HEADER_H - 12, 0, C_TITLE);
    line(c, 0, SETTINGS_WIN_HEADER_H - 1, SETTINGS_WIN_W,
         SETTINGS_WIN_HEADER_H - 1, C_BORDER, 1);

    fill(c, 0, SETTINGS_WIN_HEADER_H, SETTINGS_WIN_SIDEBAR_W + 12,
         SETTINGS_WIN_H - SETTINGS_WIN_HEADER_H - SETTINGS_WIN_FOOTER_H,
         0, C_SIDEBAR);
    line(c, SETTINGS_WIN_SIDEBAR_W + 12, SETTINGS_WIN_HEADER_H,
         SETTINGS_WIN_SIDEBAR_W + 12,
         SETTINGS_WIN_H - SETTINGS_WIN_FOOTER_H, C_BORDER_SOFT, 1);

    int cat = s_setting_category;
    if (cat < 0 || cat >= SETTING_CAT_COUNT)
        cat = 0;
    int rows = k_setting_cat_rows[cat];
    for (int i = 0; i < rows; i++)
    {
        int ry = SETTINGS_WIN_ROWS_Y + i * SETTINGS_WIN_ROW_H;
        line(c, SETTINGS_WIN_CONTENT_X, ry + SETTINGS_WIN_ROW_H - 1,
             SETTINGS_WIN_CONTENT_X + SETTINGS_WIN_CONTENT_W,
             ry + SETTINGS_WIN_ROW_H - 1, C_BORDER_SOFT, 1);
    }

    line(c, 0, SETTINGS_WIN_H - SETTINGS_WIN_FOOTER_H, SETTINGS_WIN_W,
         SETTINGS_WIN_H - SETTINGS_WIN_FOOTER_H, C_BORDER, 1);
}

static void settings_window_redraw(void)
{
    draw_settings_window();
    if (s_settings_search_active)
        settings_search_draw();
    if (s_settings_window_canvas)
        aroma_node_invalidate(s_settings_window_canvas);
    if (s_settings_search_canvas)
        aroma_node_invalidate(s_settings_search_canvas);
    if (s_settings_window)
        aroma_ui_request_redraw(s_settings_window);
}

static void settings_window_finish_close(void)
{
    s_settings_window_opening = false;
    s_settings_window_closing = false;
    s_settings_window_anim_opacity = 0.0f;
    s_settings_visible = false;
    s_settings_close_requested = false;
    s_setting_row_hover = -1;
    s_settings_win_close_hover = false;
    s_setting_tab_scroll = 0;

    if (s_settings_window)
    {
        aroma_ui_destroy_window(s_settings_window);
        s_settings_window = NULL;
    }

    s_settings_window_canvas = NULL;
    s_settings_window_root = NULL;
    s_settings_sidebar = NULL;
    s_settings_title_label = NULL;
    s_settings_desc_label = NULL;
    s_settings_experimental_badge = NULL;
    s_settings_close_button = NULL;
    s_settings_search_box = NULL;
    s_settings_search_canvas = NULL;
    s_settings_search_active = false;
    s_settings_search_resetting = false;
    s_settings_search_result_count = 0;
    s_settings_search_hover = -1;
    s_settings_search_scroll = 0;
    s_settings_label_count = 0;
    s_settings_dropdown_count = 0;

    draw_rail();
    draw_title();
    draw_all();
}

static void settings_window_close_finished(AromaNode *target, void *user_data)
{
    (void)target;
    (void)user_data;
    if (!s_settings_window_closing)
        return;
    settings_window_finish_close();
}

static void settings_window_close(void)
{
    if (s_settings_window_closing)
        return;
    if (!s_settings_visible && !s_settings_window)
        return;

    s_settings_visible = false;
    s_settings_close_requested = false;
    s_setting_row_hover = -1;
    s_settings_win_close_hover = false;
    s_setting_tab_scroll = 0;

    if (!s_settings_window || !s_settings_window_root)
    {
        settings_window_finish_close();
        return;
    }

    if (s_settings_window_opening)
    {
        aroma_animation_stop(s_settings_window_root);
        s_settings_window_opening = false;
    }

    s_settings_window_closing = true;
    float start = s_settings_window_anim_opacity;
    if (start <= 0.001f)
    {
        settings_window_finish_close();
        return;
    }

    AromaAnimation *anim = aroma_animation_start_custom(
        s_settings_window_root, start, 0.0f, 150u,
        settings_window_fade_step, NULL);
    if (!anim)
    {
        settings_window_finish_close();
        return;
    }
    aroma_animation_set_visual(anim, false);
    aroma_animation_set_easing(anim, AROMA_EASE_IN_QUAD);
    aroma_animation_set_on_complete(anim, settings_window_close_finished);
}

static void settings_window_begin_open_fade(AromaNode *target, void *user_data)
{
    (void)target;
    (void)user_data;
    if (!s_settings_window || !s_settings_window_root ||
        !s_settings_window_opening)
        return;

    AromaAnimation *anim = aroma_animation_start_custom(
        s_settings_window_root, 0.0f, 1.0f, 220u,
        settings_window_open_fade_step, NULL);
    if (!anim)
    {
        s_settings_window_opening = false;
        s_settings_window_anim_opacity = 1.0f;
        settings_window_apply_opacity(settings_window_opacity());
        return;
    }
    aroma_animation_set_visual(anim, false);
    aroma_animation_set_easing(anim, AROMA_EASE_OUT_CUBIC);
    aroma_animation_set_on_complete(anim, settings_window_open_finished);
}

static void settings_window_open(void)
{
    if (s_settings_window_closing)
        settings_window_finish_close();
    if (s_settings_window && !s_settings_visible)
        settings_window_finish_close();
    if (s_settings_visible && s_settings_window)
    {
        settings_window_redraw();
        return;
    }

    s_settings_window = aroma_ui_create_window_with_titlebar("Settings",
                                                              SETTINGS_WIN_W,
                                                              SETTINGS_WIN_H,
                                                              false);
    if (!s_settings_window)
    {
        toast("Could not open Settings window");
        return;
    }

    s_settings_window_opening = false;
    s_settings_window_closing = false;
    s_settings_window_anim_opacity = 0.0f;
    aroma_ui_set_window_opacity(s_settings_window, 0.0f);
    aroma_ui_set_window_decorated(s_settings_window, false);

    s_settings_window_root = NULL;
    for (int i = 0; i < AROMA_MAX_WINDOWS; i++)
    {
        if (g_windows[i].is_active && g_windows[i].window == s_settings_window)
        {
            s_settings_window_root = g_windows[i].root_node;
            break;
        }
    }
    if (!s_settings_window_root)
    {
        aroma_ui_destroy_window(s_settings_window);
        s_settings_window = NULL;
        toast("Could not open Settings window");
        return;
    }

    s_settings_label_count = 0;
    s_settings_dropdown_count = 0;
    s_settings_search_entry_count = 0;
    s_settings_search_result_count = 0;
    s_settings_search_query[0] = '\0';
    s_settings_search_hover = -1;
    s_settings_search_scroll = 0;
    s_settings_search_active = false;
    s_settings_search_resetting = false;
    s_settings_search_shown = false;

    s_settings_window_canvas = aroma_canvas_create(
        s_settings_window_root, 0, 0, SETTINGS_WIN_W, SETTINGS_WIN_H);
    if (!s_settings_window_canvas)
    {
        aroma_ui_destroy_window(s_settings_window);
        s_settings_window = NULL;
        s_settings_window_root = NULL;
        toast("Could not open Settings window");
        return;
    }
    aroma_node_set_z_index(s_settings_window_canvas, 0);
    aroma_layout_note_placed(s_settings_window_canvas);
    aroma_node_set_layout_fill(s_settings_window_canvas);
    subscribe_node(s_settings_window_canvas, EVENT_TYPE_MOUSE_CLICK,
                   settings_window_header_drag);

    AromaNode *header_title = settings_add_label(
        s_settings_window_root, "Settings", 48, 12, font_ui(16),
        SETTINGS_LABEL_TEXT);
    AromaNode *header_subtitle = settings_add_label(
        s_settings_window_root, "IDE preferences", 48, 35, font_ui(10),
        SETTINGS_LABEL_DIM);
    if (header_title)
        aroma_node_set_hit_test_cb(header_title, settings_no_hit, NULL);
    if (header_subtitle)
        aroma_node_set_hit_test_cb(header_subtitle, settings_no_hit, NULL);

    AromaNode *search_icon = settings_add_label(
        s_settings_window_root, AROMA_ICON_SEARCH,
        SETTINGS_WIN_SEARCH_BOX_X - 26, 23, font_icon(16),
        SETTINGS_LABEL_FAINT);
    if (search_icon)
        aroma_node_set_hit_test_cb(search_icon, settings_no_hit, NULL);

    s_settings_search_box = aroma_ui_textbox(
        s_settings_window_root, SETTINGS_WIN_SEARCH_BOX_X,
        SETTINGS_WIN_SEARCH_BOX_Y, SETTINGS_WIN_SEARCH_BOX_W,
        SETTINGS_WIN_SEARCH_BOX_H, "Search settings",
        settings_search_changed, NULL, font_ui(11));
    if (s_settings_search_box)
    {
        aroma_node_set_z_index(s_settings_search_box, 6);
        aroma_layout_note_placed(s_settings_search_box);
        aroma_textbox_set_icon_font(s_settings_search_box, font_icon(14));
        subscribe_node(s_settings_search_box, EVENT_TYPE_KEY_PRESS,
                       settings_search_on_key);
        subscribe_node(s_settings_window_root, EVENT_TYPE_KEY_PRESS,
                       settings_search_on_key);
    }

    s_settings_close_button = aroma_ui_iconbutton(
        s_settings_window_root, AROMA_ICON_CLOSE, SETTINGS_WIN_W - 48, 17,
        30, ICON_BUTTON_STANDARD, settings_close_button_clicked, NULL,
        font_icon(16));
    if (s_settings_close_button)
    {
        aroma_node_set_z_index(s_settings_close_button, 5);
        aroma_layout_note_placed(s_settings_close_button);
        aroma_iconbutton_set_colors(s_settings_close_button, C_TITLE,
                                    C_TEXT_SOFT);
    }

    s_settings_sidebar = aroma_ui_sidebar_with_icons(
        s_settings_window_root, SETTINGS_WIN_SIDEBAR_X,
        SETTINGS_WIN_SIDEBAR_Y, SETTINGS_WIN_SIDEBAR_W,
        SETTINGS_WIN_SIDEBAR_H, (const char **)k_setting_cat_labels,
        (const char **)k_setting_cat_icons, SETTING_CAT_COUNT,
        settings_sidebar_on_select, NULL, font_ui(12), font_icon(18));
    if (!s_settings_sidebar)
    {
        settings_window_close();
        toast("Could not build Settings sidebar");
        return;
    }
    aroma_node_set_z_index(s_settings_sidebar, 3);
    aroma_layout_note_placed(s_settings_sidebar);
    aroma_sidebar_set_style(s_settings_sidebar, true, 14, 4, 10);
    int selected = s_setting_category;
    if (selected < 0 || selected >= SETTING_CAT_COUNT)
        selected = 0;
    aroma_sidebar_set_selected(s_settings_sidebar, selected);

    s_settings_title_label = settings_add_label(
        s_settings_window_root, k_setting_cat_labels[selected],
        SETTINGS_WIN_CONTENT_X, 84, font_ui(16), SETTINGS_LABEL_TEXT);
    s_settings_desc_label = settings_add_label(
        s_settings_window_root, k_setting_cat_desc[selected],
        SETTINGS_WIN_CONTENT_X, 109, font_ui(10), SETTINGS_LABEL_DIM);

    s_settings_search_canvas = aroma_canvas_create(
        s_settings_window_root, SETTINGS_SEARCH_X, SETTINGS_WIN_SEARCH_Y,
        SETTINGS_SEARCH_W, SETTINGS_WIN_SEARCH_H);
    if (s_settings_search_canvas)
    {
        aroma_node_set_z_index(s_settings_search_canvas, 5);
        aroma_layout_note_placed(s_settings_search_canvas);
        aroma_node_set_hidden(s_settings_search_canvas, true);
        subscribe_node(s_settings_search_canvas, EVENT_TYPE_MOUSE_CLICK,
                       settings_search_on_click);
        subscribe_node(s_settings_search_canvas, EVENT_TYPE_MOUSE_MOVE,
                       settings_search_on_move);
        subscribe_node(s_settings_search_canvas, EVENT_TYPE_MOUSE_SCROLL,
                       settings_search_on_scroll);
        subscribe_node(s_settings_search_canvas, EVENT_TYPE_MOUSE_EXIT,
                       settings_search_on_exit);
        settings_search_draw();
    }
    else
    {
        settings_window_close();
        toast("Could not build Settings search");
        return;
    }

    for (int i = 0; i < SETTING_CAT_COUNT; i++)
    {
        int height = k_setting_cat_rows[i] * SETTINGS_WIN_ROW_H;
        AromaNode *content = aroma_container_create(
            s_settings_window_root, SETTINGS_WIN_CONTENT_X,
            SETTINGS_WIN_ROWS_Y, SETTINGS_WIN_CONTENT_W, height);
        if (!content)
            continue;
        aroma_node_set_z_index(content, 1);
        aroma_layout_note_placed(content);
        s_settings_building_category = i;

        if (i == SETTING_CAT_EDITOR)
        {
            settings_add_switch_row(content, 0, "Line numbers",
                                    "Show line numbers in the editor",
                                    s_setting_line_numbers,
                                    &s_setting_line_numbers);
            settings_add_switch_row(content, 1, "Minimap", "Show code minimap",
                                    s_setting_minimap, &s_setting_minimap);
            char *tab_options[] = {"2 spaces", "4 spaces", "8 spaces"};
            settings_add_dropdown_row(content, 2, "Tab width",
                                      "Spaces per indentation level",
                                      tab_options, 3,
                                      settings_tab_width_index(),
                                      SETTINGS_DD_TAB_WIDTH);
            char *size_options[] = {"10", "11", "12", "14", "16"};
            settings_add_dropdown_row(content, 3, "Font size",
                                      "Editor font size in px", size_options, 5,
                                      settings_font_size_index(),
                                      SETTINGS_DD_FONT_SIZE);
            settings_add_switch_row(content, 4, "Word wrap", "Wrap long lines",
                                    s_setting_word_wrap, &s_setting_word_wrap);
            settings_add_switch_row(content, 5, "Auto indent",
                                    "Automatic indentation",
                                    s_setting_auto_indent,
                                    &s_setting_auto_indent);
            settings_add_switch_row(content, 6, "Bracket matching",
                                    "Highlight matching brackets",
                                    s_setting_bracket_match,
                                    &s_setting_bracket_match);
        }
        else if (i == SETTING_CAT_THEME)
        {
            char *preset_options[IDE_THEME_PRESET_COUNT];
            for (int pi = 0; pi < IDE_THEME_PRESET_COUNT; pi++)
                preset_options[pi] = (char *)k_theme_presets[pi].name;
            settings_add_dropdown_row(content, 0, "Theme preset",
                                      "Colors for the interface and editor",
                                      preset_options, IDE_THEME_PRESET_COUNT,
                                      s_setting_preset, SETTINGS_DD_PRESET);
            settings_add_switch_row(content, 1, "Dark theme",
                                    "Use dark color theme",
                                    s_setting_theme_dark,
                                    &s_setting_theme_dark);
            char *accent_options[] = {"Blue", "Purple", "Green", "Orange",
                                      "Red"};
            int accent = s_setting_accent;
            if (accent < 0)
                accent = 0;
            if (accent > 4)
                accent = 4;
            settings_add_dropdown_row(content, 2, "Accent color",
                                      "UI accent color (Aroma presets)", accent_options, 5,
                                      accent, SETTINGS_DD_ACCENT);
            char *font_options[] = {"Monospace", "Sans", "Serif"};
            int family = s_setting_font_family;
            if (family < 0)
                family = 0;
            if (family > 2)
                family = 2;
            settings_add_dropdown_row(content, 3, "Font family",
                                      "UI font family", font_options, 3, family,
                                      SETTINGS_DD_FONT_FAMILY);
        }
        else if (i == SETTING_CAT_WINDOW)
        {
            settings_add_switch_row(content, 0, "Transparency",
                                    "Make application windows translucent",
                                    s_setting_transparency,
                                    &s_setting_transparency);
            char *opacity_options[] = {"80%", "86%", "90%", "94%", "100%"};
            int opacity = s_setting_opacity_index;
            if (opacity < 0)
                opacity = 0;
            if (opacity > 4)
                opacity = 4;
            settings_add_dropdown_row(content, 1, "Window opacity",
                                      "Translucency used when transparency is on",
                                      opacity_options, 5, opacity,
                                      SETTINGS_DD_OPACITY);
            settings_add_switch_row(content, 2, "Experimental features",
                                    "Enable in-development UI effects and badges",
                                    s_setting_experimental,
                                    &s_setting_experimental);
        }
        else if (i == SETTING_CAT_OUTPUT)
        {
            settings_add_switch_row(content, 0, "Show build output",
                                    "Display build output in panel",
                                    s_setting_show_build_output,
                                    &s_setting_show_build_output);
            settings_add_switch_row(content, 1, "Show run output",
                                    "Display run output in panel",
                                    s_setting_show_run_output,
                                    &s_setting_show_run_output);
            settings_add_switch_row(content, 2, "Auto-scroll output",
                                    "Scroll output to bottom automatically",
                                    s_setting_auto_scroll_output,
                                    &s_setting_auto_scroll_output);
        }
        else if (i == SETTING_CAT_FILE)
        {
            settings_add_switch_row(content, 0, "Auto save",
                                    "Save files automatically",
                                    s_setting_auto_save, &s_setting_auto_save);
            settings_add_switch_row(content, 1, "Save on focus change",
                                    "Save when editor loses focus",
                                    s_setting_save_on_focus,
                                    &s_setting_save_on_focus);
            settings_add_switch_row(content, 2, "Trim trailing whitespace",
                                    "Remove trailing whitespace on save",
                                    s_setting_trim_trailing,
                                    &s_setting_trim_trailing);
            settings_add_switch_row(content, 3, "Final newline",
                                    "Ensure file ends with newline",
                                    s_setting_final_newline,
                                    &s_setting_final_newline);
        }
        else if (i == SETTING_CAT_ABOUT)
        {
            settings_add_label(content, "AromaUI Studio", 232, 158,
                               font_ui(13), SETTINGS_LABEL_TEXT);
            settings_add_label(content, "Alpha 0.0.1", 232, 180, font_ui(10),
                               SETTINGS_LABEL_DIM);
            settings_add_label(content, "Built with AromaUI", 232, 210,
                               font_ui(10), SETTINGS_LABEL_SOFT);
            settings_add_label(content, "Modern native interfaces, live in C",
                               232, 226, font_ui(10), SETTINGS_LABEL_FAINT);
        }

        AromaNode *content_nodes[1] = {content};
        aroma_sidebar_set_content(s_settings_sidebar, i, content_nodes, 1);
    }

    settings_add_label(s_settings_window_root, "Changes apply immediately.",
                       SETTINGS_WIN_CONTENT_X, SETTINGS_WIN_H - 32,
                       font_ui(10), SETTINGS_LABEL_FAINT);
    s_settings_experimental_badge = settings_add_label(
        s_settings_window_root, "EXPERIMENTAL",
        SETTINGS_WIN_W - 148, SETTINGS_WIN_H - 32, font_ui(9),
        SETTINGS_LABEL_ACCENT);
    if (s_settings_experimental_badge)
        aroma_node_set_hidden(s_settings_experimental_badge,
                              !s_setting_experimental);

    s_setting_row_hover = -1;
    s_settings_win_close_hover = false;
    s_setting_tab_scroll = 0;
    s_settings_visible = true;
    s_settings_close_requested = false;

    AromaWindow *main_window = aroma_ui_get_window_at(0);
    if (main_window)
        aroma_ui_set_window_opacity(main_window, settings_window_opacity());
    settings_apply_experimental();
    settings_window_redraw();

    s_settings_window_opening = true;
    settings_window_apply_opacity(0.0f);

    AromaAnimation *hold = aroma_animation_start_custom(
        s_settings_window_root, 0.0f, 0.0f, 1u, NULL, NULL);
    if (!hold)
    {
        settings_window_begin_open_fade(NULL, NULL);
        return;
    }
    aroma_animation_set_visual(hold, false);
    aroma_animation_set_on_complete(hold, settings_window_begin_open_fade);
}

static void settings_apply_ui_fonts(void)
{
    if (!s_assets)
        return;

    AromaFont **fonts = ui_font_set();
    for (int i = 0; i < IDE_UI_FONT_COUNT; i++)
    {
        AromaFont *font = fonts ? fonts[i] : NULL;
        if (!font)
            font = s_assets->ui[i];
        if (font)
            IncenseRegisterFontSize(ide_ui_font_sizes[i], font);
    }
}

static void settings_apply_theme(void)
{
    ide_theme_apply_preset();

    AromaTheme theme = s_theme_is_dark ? aroma_theme_create_material_black()
                                       : aroma_theme_create_default();
    theme.colors.primary = M3_PRIMARY;
    theme.colors.primary_dark = M3_PRIMARY_CONTAINER;
    theme.colors.primary_light = M3_ON_PRIMARY_CONTAINER;
    theme.colors.secondary = M3_SECONDARY_CONTAINER;
    theme.colors.background = M3_SURFACE;
    theme.colors.surface = M3_SURFACE_CONTAINER_LOW;
    theme.colors.text_primary = M3_ON_SURFACE;
    theme.colors.text_secondary = M3_ON_SURFACE_VARIANT;
    theme.colors.border = M3_OUTLINE_VARIANT;
    theme.colors.error = M3_ERROR;
    aroma_ui_set_theme(&theme);
    s_ide_theme = theme;
    if (s_editor_bg)
        aroma_card_set_colors(s_editor_bg, C_EDITOR, C_BORDER);
    settings_refresh_label_colors();
    settings_apply_ui_fonts();
    apply_editor_palette();
    if (s_markdown_visible)
        markdown_preview_create();
}

static void settings_apply_editor(void)
{
    if (!s_editor)
        return;
    aroma_code_editor_set_font(s_editor, font_mono(s_setting_font_size));
    aroma_code_editor_set_line_numbers(s_editor, s_setting_line_numbers);
    aroma_code_editor_set_tab_width(s_editor, s_setting_tab_width);
    aroma_code_editor_set_word_wrap(s_editor, s_setting_word_wrap);
    aroma_code_editor_set_auto_indent(s_editor, s_setting_auto_indent);
    aroma_code_editor_set_bracket_match(s_editor, s_setting_bracket_match);
    aroma_code_editor_set_minimap(s_editor, s_setting_minimap);
}

static void settings_apply_all(void)
{
    settings_apply_theme();
    settings_apply_windows();
    settings_apply_experimental();
    settings_apply_editor();
    draw_all();
    if (s_settings_visible)
        settings_window_redraw();
    ide_settings_save();
}

static bool settings_on_click(int x, int y)
{
    int sx = SIDEBAR_DRAW_X;
    int cat_w = s_sidebar_w / 2;
    int item_x = sx + cat_w + 20;

    int cy = TITLE_H + 80;
    int cat_h = 44;

    if (x >= sx && x < sx + cat_w && y >= cy)
    {
        int cat = (y - cy) / cat_h;
        if (cat >= 0 && cat < SETTING_CAT_COUNT)
        {
            s_setting_category = cat;
            s_setting_row_hover = -1;
            s_setting_scroll = 0;
            draw_sidebar();
            return true;
        }
    }

    int iy = TITLE_H + 80;
    int item_h = 46;
    int bottom = s_panel_visible ? panel_y : status_y;
    int visible = (bottom - iy) / item_h;
    if (visible < 1)
        visible = 1;

    const int *cat_rows = k_setting_cat_rows;

    typedef struct
    {
        int cat;
        int row;
        bool is_header;
    } SettingEntry;
    static SettingEntry entries[64];
    int entry_count = 0;
    for (int c = 0; c < SETTING_CAT_COUNT; c++)
    {
        entries[entry_count].cat = c;
        entries[entry_count].row = -1;
        entries[entry_count].is_header = true;
        entry_count++;
        for (int r = 0; r < cat_rows[c]; r++)
        {
            entries[entry_count].cat = c;
            entries[entry_count].row = r;
            entries[entry_count].is_header = false;
            entry_count++;
        }
    }
    int total = entry_count;

    int max_scroll = total - visible;
    if (max_scroll < 0)
        max_scroll = 0;
    if (s_setting_scroll > max_scroll)
        s_setting_scroll = max_scroll;
    if (s_setting_scroll < 0)
        s_setting_scroll = 0;

    int item_y = iy;
    int entry_idx = 0;
    for (int i = s_setting_scroll; i < total; i++)
    {
        int c = entries[i].cat;
        int r = entries[i].row;
        bool is_header = entries[i].is_header;

        if (is_header)
        {
            item_y += 22;
            entry_idx++;
            continue;
        }

        int ry = item_y;
            if (y >= ry - 2 && y < ry + item_h && x >= item_x &&
                x < sx + s_sidebar_w - 40)
            {
                s_setting_row_hover = i;
                return true;
            }
            item_y += item_h;
            entry_idx++;
        }
    return false;
}

static void draw_sidebar(void)
{
    if (!s_sidebar_canvas || s_sidebar_hidden)
        return;
    aroma_canvas_reset(s_sidebar_canvas);
    fill(s_sidebar_canvas, SIDEBAR_DRAW_X, TITLE_H, s_sidebar_w,
         sidebar_bottom() - TITLE_H, 0, C_SIDEBAR);
    for (int i = 0; i < 4; i++)
        s_script_y[i] = -1;
    for (int i = 0; i < SEARCH_MAX_HITS; i++)
        s_search_y[i] = -1;
    for (int i = 0; i < 4; i++)
        s_run_y[i] = -1;

    draw_sidebar_header();
    switch (s_sidebar_mode)
    {
    case 0:
        draw_explorer();
        break;
    case 1:
        draw_search();
        break;
    default:
        break;
    }
}

static void draw_tabs(void)
{
    if (!s_tabs_canvas)
        return;
    aroma_canvas_reset(s_tabs_canvas);
    fill(s_tabs_canvas, EDITOR_X, TITLE_H, editor_w, TAB_H, 0, C_TAB_BG);
    AromaFont *ui12 = font_ui(12);

    int width = tab_width();
    int tabs_right = right_x - TAB_ACTION_W;
    for (int i = 0; i < s_tab_count; i++)
    {
        int x = EDITOR_X + i * width;
        if (x >= tabs_right)
            break;
        int draw_width = width;
        if (x + draw_width > tabs_right)
            draw_width = tabs_right - x;
        if (draw_width <= 0)
            break;
        int file_index = s_tabs[i];
        bool active = file_index == s_active_file;
        bool hovered = s_tab_hover == i;
        if (active && draw_width > 8)
        {
            /* rounded "pill" tab with a hairline instead of an underline */
            fill(s_tabs_canvas, x + 3, TITLE_H + 4, draw_width - 6,
                 TAB_H - 8, 9, C_BORDER);
            fill(s_tabs_canvas, x + 4, TITLE_H + 5, draw_width - 8,
                 TAB_H - 10, 8, C_TAB_ACTIVE);
        }
        else if (hovered && draw_width > 4)
        {
            fill(s_tabs_canvas, x + 2, TITLE_H + 4, draw_width - 4, TAB_H - 8, 8,
                 C_HOVER_SOFT);
        }

        icon_center(s_tabs_canvas, file_icon(file_index), x + 14, TITLE_H + 18, 14,
                    active ? C_PRIMARY : C_TEXT_DIM);
        text_fit(s_tabs_canvas, base_name(ide_files[file_index].path), x + 28,
                 TITLE_H + 10, draw_width > 90 ? draw_width - 90 : 0,
                 active ? C_TEXT : C_TEXT_SOFT, ui12);

        if (active && draw_width >= 28)
        {
            icon_center(s_tabs_canvas, AROMA_ICON_CLOSE, x + draw_width - 18,
                        TITLE_H + 18, 12, C_TEXT_SOFT);
        }
        else if (hovered && s_tab_close_hover && i == s_tab_hover &&
                 draw_width >= 26)
        {
            fill(s_tabs_canvas, x + draw_width - 26, TITLE_H + 9, 18, 18, 9, C_HOVER);
            icon_center(s_tabs_canvas, AROMA_ICON_CLOSE, x + draw_width - 17,
                        TITLE_H + 18, 12, C_TEXT);
        }
        else if (ide_files[file_index].dirty)
        {
            fill(s_tabs_canvas, x + draw_width - 22, TITLE_H + 15, 7, 7, 4, C_PRIMARY);
        }
    }

    line(s_tabs_canvas, EDITOR_X, TITLE_H + TAB_H - 1, right_x,
         TITLE_H + TAB_H - 1, C_BORDER, 1);

    icon_center(s_tabs_canvas, AROMA_ICON_FULLSCREEN, right_x - 31,
                TITLE_H + 18, 14, C_TEXT_DIM);
    icon_center(s_tabs_canvas, AROMA_ICON_MORE_HORIZ, right_x - 14,
                TITLE_H + 18, 16, C_TEXT_DIM);
}

static void draw_breadcrumb(void)
{
    if (!s_breadcrumb_canvas)
        return;
    aroma_canvas_reset(s_breadcrumb_canvas);
    fill(s_breadcrumb_canvas, EDITOR_X, TITLE_H + TAB_H, editor_w, BREADCRUMB_H,
         0, C_BREADCRUMB);
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui10 = font_ui(10);

    if (s_active_file >= 0)
    {
        IdeFile *file = &ide_files[s_active_file];
        icon_center(s_breadcrumb_canvas, file_icon(s_active_file), EDITOR_X + 16,
                    TITLE_H + TAB_H + 14, 13, file_icon_color(s_active_file));
        int x = EDITOR_X + 30;
        const char *part = file->path;
        while (part && *part)
        {
            const char *slash = strchr(part, '/');
            int length = slash ? (int)(slash - part) : (int)strlen(part);
            if (length <= 0)
                break;
            char segment[80];
            int copy = length < (int)sizeof(segment) - 1 ? length : (int)sizeof(segment) - 1;
            memcpy(segment, part, (size_t)copy);
            segment[copy] = '\0';
            text(s_breadcrumb_canvas, segment, x, TITLE_H + TAB_H + 7,
                 slash ? C_TEXT_DIM : C_TEXT_SOFT, ui11);
            x += text_width(ui11, segment);
            if (slash)
            {
                icon_center(s_breadcrumb_canvas, AROMA_ICON_CHEVRON_RIGHT, x + 8,
                            TITLE_H + TAB_H + 14, 12, C_TEXT_FAINT);
                x += 17;
                part = slash + 1;
            }
            else
            {
                break;
            }
        }

        const char *label = language_label(file->language);
        int label_width = text_width(ui10, label);
        bool md_file = markdown_is_active_file();
        const char *toggle = s_designer_available
                                 ? (s_designer_visible ? "Code" : "Design")
                                 : (md_file ? (s_markdown_visible ? "Source"
                                                                  : "Preview")
                                            : NULL);
        int pill_w = toggle ? text_width(ui10, toggle) + 34 : 0;
        int design_reserved = toggle ? pill_w + 12 : 0;
        text(s_breadcrumb_canvas, label,
             right_x - 16 - design_reserved - label_width,
             TITLE_H + TAB_H + 8, C_TEXT_FAINT, ui10);
        if (toggle)
        {
            int pill_x = right_x - 16 - pill_w;
            int pill_y = TITLE_H + TAB_H + 3;
            fill(s_breadcrumb_canvas, pill_x, pill_y, pill_w, 22, 11,
                 M3_SECONDARY_CONTAINER);
            icon_center(s_breadcrumb_canvas,
                        md_file ? (s_markdown_visible ? AROMA_ICON_CODE
                                                      : AROMA_ICON_DESCRIPTION)
                                : (s_designer_visible ? AROMA_ICON_CODE
                                                      : AROMA_ICON_WIDGETS),
                        pill_x + 12, pill_y + 11, 13, C_ON_SELECT);
            text(s_breadcrumb_canvas, toggle, pill_x + 23, pill_y + 7,
                 C_ON_SELECT, ui10);
        }
        else
        {
            icon_center(s_breadcrumb_canvas, AROMA_ICON_WIDGETS, right_x - 20,
                        TITLE_H + TAB_H + 14, 13, C_TEXT_DIM);
        }
    }

    line(s_breadcrumb_canvas, EDITOR_X, EDITOR_Y - 1, right_x, EDITOR_Y - 1,
         C_BORDER, 1);
}

#define OUTLINE_ROWS_TOP (TITLE_H + 54)
#define OUTLINE_ROW_H 20
#define OUTLINE_FOOTER_H 84

static int outline_rows_bottom(void)
{
    if (s_designer_visible)
        return status_y - OUTLINE_FOOTER_H;
    return status_y - 10;
}

static int outline_visible_rows(void)
{
    int rows = (outline_rows_bottom() - OUTLINE_ROWS_TOP) / OUTLINE_ROW_H;
    return rows > 1 ? rows : 1;
}

static int outline_row_count(void)
{
    if (s_designer_visible)
        return s_design_doc.node_count;
    return s_outline_count;
}

static void outline_clamp_scroll(void)
{
    int count = outline_row_count();
    int visible = outline_visible_rows();
    int max_scroll = count - visible;
    if (max_scroll < 0)
        max_scroll = 0;
    if (s_outline_scroll > max_scroll)
        s_outline_scroll = max_scroll;
    if (s_outline_scroll < 0)
        s_outline_scroll = 0;
}

static void draw_outline(void)
{
    if (!s_outline_canvas || win_w - right_x <= 0)
        return;

    aroma_canvas_reset(s_outline_canvas);
    int w = win_w - right_x;
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui10 = font_ui(10);
    AromaFont *ui9 = font_ui(9);

    fill(s_outline_canvas, right_x, TITLE_H, w, status_y - TITLE_H, 0,
         C_SIDEBAR);

    uint32_t handle_col = s_resizing_outline ? C_PRIMARY : C_BORDER;
    fill(s_outline_canvas, right_x, TITLE_H, 3, status_y - TITLE_H, 0, handle_col);

    icon_center(s_outline_canvas, AROMA_ICON_LIST, right_x + 16,
                TITLE_H + 15, 12, C_TEXT_DIM);
    text(s_outline_canvas, "OUTLINE", right_x + 28, TITLE_H + 9, C_TEXT, ui10);
    if (s_designer_visible)
    {
        text_fit(s_outline_canvas, "UI DESIGNER", right_x + 14,
                 TITLE_H + 26, w - 28, C_PRIMARY, ui9);
    }
    else if (s_active_file >= 0 && s_active_file < ide_file_count)
    {
        text_fit(s_outline_canvas, base_name(ide_files[s_active_file].path),
                 right_x + 14, TITLE_H + 26, w - 28, C_TEXT_FAINT, ui9);
    }
    line(s_outline_canvas, right_x + 10, TITLE_H + 44, right_x + w - 10,
         TITLE_H + 44, C_BORDER, 1);

    outline_clamp_scroll();
    int count = outline_row_count();
    int visible = outline_visible_rows();
    int bottom = outline_rows_bottom();
    int row_y = OUTLINE_ROWS_TOP;

    if (count == 0)
    {
        icon_center(s_outline_canvas, s_designer_visible ? AROMA_ICON_WIDGETS
                                                         : AROMA_ICON_CODE,
                    right_x + w / 2, TITLE_H + 120, 18, C_TEXT_FAINT);
        text_fit(s_outline_canvas,
                 s_designer_visible ? "No widgets on this page"
                                    : "No symbols in this file",
                 right_x + 12, TITLE_H + 138, w - 24, C_TEXT_FAINT, ui10);
    }

    for (int row = s_outline_scroll; row < count && row_y < bottom; row++)
    {
        bool selected = false;
        bool hovered = row == s_outline_hover;
        const char *label = NULL;
        const char *icon = AROMA_ICON_CODE;
        char detail[64];
        detail[0] = '\0';
        int indent = 0;

        if (s_designer_visible)
        {
            const IdeDesignNode *node = &s_design_doc.nodes[row];
            selected = row == s_design_doc.selected;
            label = node->tag;
            indent = node->depth * 9;
            if (indent > 36)
                indent = 36;
            icon = (row == s_design_doc.root) ? AROMA_ICON_LAYERS
                                              : AROMA_ICON_WIDGETS;
        }
        else
        {
            const AromaCodeSymbol *symbol = &s_outline[row];
            label = symbol->name;
            snprintf(detail, sizeof(detail), "%d", symbol->line);
            icon = AROMA_ICON_CODE;
        }

        if (selected)
            fill(s_outline_canvas, right_x + 6, row_y - 2, w - 12,
                 OUTLINE_ROW_H, 8, C_SELECT);
        else if (hovered)
            fill(s_outline_canvas, right_x + 6, row_y - 2, w - 12,
                 OUTLINE_ROW_H, 8, C_HOVER_SOFT);

        if (label)
        {
            int text_x = right_x + 20 + indent;
            int right_pad = detail[0] ? 34 : 8;
            icon_center(s_outline_canvas, icon, right_x + 15 + indent,
                        row_y + 7, 11,
                        selected ? C_ON_SELECT : C_TEXT_FAINT);
            text_fit(s_outline_canvas, label, text_x, row_y,
                     right_x + w - right_pad - text_x,
                     selected ? C_ON_SELECT : C_TEXT_SOFT, ui10);
            if (detail[0])
                text(s_outline_canvas, detail, right_x + w - 26, row_y + 1,
                     selected ? C_ON_SELECT : C_TEXT_FAINT, ui9);
        }
        row_y += OUTLINE_ROW_H;
    }

    if (count > visible)
    {
        int track_y = OUTLINE_ROWS_TOP - 2;
        int track_h = visible * OUTLINE_ROW_H;
        int thumb_h = track_h * visible / count;
        if (thumb_h < 24)
            thumb_h = 24;
        int max_scroll = count - visible;
        int thumb_y = track_y;
        if (max_scroll > 0)
            thumb_y += (track_h - thumb_h) * s_outline_scroll / max_scroll;
        fill(s_outline_canvas, right_x + w - 5, track_y, 3, track_h, 2,
             C_HOVER_SOFT);
        fill(s_outline_canvas, right_x + w - 5, thumb_y, 3, thumb_h, 2,
             C_TEXT_FAINT);
    }

    if (s_designer_visible)
    {
        int footer_y = status_y - OUTLINE_FOOTER_H;
        line(s_outline_canvas, right_x + 10, footer_y, right_x + w - 10,
             footer_y, C_BORDER, 1);
        if (s_design_doc.selected > 0 &&
            s_design_doc.selected < s_design_doc.node_count)
        {
            const IdeDesignNode *node = &s_design_doc.nodes[s_design_doc.selected];
            char detail[64];
            text_fit(s_outline_canvas, node->tag, right_x + 14, footer_y + 15,
                     w - 28, C_PRIMARY, ui11);
            snprintf(detail, sizeof(detail), "%d, %d  ·  %dx%d", node->x,
                     node->y, node->width, node->height);
            text_fit(s_outline_canvas, detail, right_x + 14, footer_y + 32,
                     w - 28, C_TEXT_SOFT, ui9);
            text_fit(s_outline_canvas, "Double-click to edit properties",
                     right_x + 14, footer_y + 48, w - 28, C_TEXT_FAINT, ui9);
        }
        else
        {
            text_fit(s_outline_canvas, "Nothing selected", right_x + 14,
                     footer_y + 17, w - 28, C_TEXT_FAINT, ui10);
            text_fit(s_outline_canvas, "Click a layer to select it",
                     right_x + 14, footer_y + 36, w - 28, C_TEXT_FAINT, ui9);
        }
    }
        else
        {
            char detail[64];
            snprintf(detail, sizeof(detail), "%d symbol%s", count,
                     count == 1 ? "" : "s");
        text(s_outline_canvas, detail, right_x + 14, status_y - 22,
             C_TEXT_FAINT, ui9);
    }
}

static void draw_problem_content(void)
{
    AromaNode *canvas = s_panel_draw_canvas;
    if (!canvas)
        return;
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui10 = font_ui(10);
    build_problem_list();
    int shown = s_problem_total;
    if (shown > PANEL_VISIBLE_ROWS)
        shown = PANEL_VISIBLE_ROWS;

    int px = s_panel_draw_px;
    if (shown == 0)
    {
        icon_center(canvas, AROMA_ICON_CHECK_CIRCLE, px + 24,
                    s_panel_draw_py + PANEL_HEADER_H + 38, 16, C_GREEN);
        text(canvas, "No problems detected in the workspace", px + 38,
             s_panel_draw_py + PANEL_HEADER_H + 28, C_TEXT_DIM, ui11);
        return;
    }

    int y = s_panel_draw_py + PANEL_HEADER_H + 8;
    for (int i = 0; i < shown; i++)
    {
        int file_index = s_problem_file[i];
        int diag_index = s_problem_diag[i];
        AromaCodeDiagnostic *diag = &ide_files[file_index].diagnostics[diag_index];
        if (s_panel_problem_hover == i)
            fill(canvas, px + 8, y - 2, s_panel_draw_w - 24, 20, 3,
                 C_HOVER_SOFT);

        const char *glyph = AROMA_ICON_INFO_OUTLINE;
        uint32_t color = C_CYAN;
        if (diag->severity == AROMA_CODE_DIAGNOSTIC_ERROR)
        {
            glyph = AROMA_ICON_ERROR;
            color = C_RED;
        }
        else if (diag->severity == AROMA_CODE_DIAGNOSTIC_WARNING)
        {
            glyph = AROMA_ICON_WARNING;
            color = C_YELLOW;
        }
        icon_center(canvas, glyph, px + 20, y + 8, 14, color);

        char location[64];
        snprintf(location, sizeof(location), "%s:%d", base_name(ide_files[file_index].path),
                 diag->line);
        int location_width = text_width(ui10, location);
        text(canvas, location, s_panel_draw_right_x - 26 - location_width, y + 1,
             C_TEXT_FAINT, ui10);
        text_fit(canvas, diag->message, px + 36, y,
                 s_panel_draw_right_x - px - 50 - location_width, C_TEXT_SOFT,
                 ui11);
        y += 21;
    }
}

static void draw_output_content(void)
{
    project_draw_output_panel();
}

static void draw_trace_content(void)
{
    AromaNode *canvas = s_panel_draw_canvas;
    if (!canvas)
        return;
    AromaFont *mono = font_mono(10);
    AromaFont *ui10 = font_ui(10);
    int count = s_log_count;
    int first = count > LOG_VISIBLE ? count - LOG_VISIBLE : 0;
    int px = s_panel_draw_px;
    int y = s_panel_draw_py + PANEL_HEADER_H + 8;
    for (int i = first; i < count; i++)
    {
        LogEntry *entry = &s_logs[i];
        text(canvas, entry->time_text, px + 12, y, C_TEXT_FAINT, mono);
        text_fit(canvas, entry->method, px + 72, y, 176, entry->color, ui10);
        text_fit(canvas, entry->message, px + 254, y,
                 s_panel_draw_right_x - px - 274, C_TEXT_DIM, ui10);
        y += 17;
    }
    if (count == 0)
        text(canvas, "Waiting for language server messages...", px + 12,
             s_panel_draw_py + PANEL_HEADER_H + 20, C_TEXT_DIM, ui10);
}

static void draw_panel(void)
{
    AromaNode *canvas = panel_get_canvas();
    if (!canvas)
        return;
    aroma_canvas_reset(canvas);
    if (!s_panel_visible)
        return;

    int pw = s_panel_detached ? s_panel_detached_w : panel_w;
    int ph = s_panel_detached ? s_panel_detached_h : panel_h;
    if (pw <= 0)
        pw = panel_w;
    if (ph <= 0)
        ph = panel_h;
    int px = s_panel_detached ? 0 : SIDEBAR_X;
    int py = s_panel_detached ? s_panel_detached_inset : panel_y;
    int right_x = px + pw;

    s_panel_draw_canvas = canvas;
    s_panel_draw_px = px;
    s_panel_draw_py = py;
    s_panel_draw_right_x = right_x;
    s_panel_draw_w = pw;
    s_panel_draw_h = ph;

    fill(canvas, px, py, pw, ph, 0, C_PANEL);
    fill(canvas, px, py, pw, PANEL_HEADER_H, 0, M3_SURFACE_CONTAINER);

    AromaFont *ui11 = font_ui(11);
    int problems = 0;
    count_diagnostics(NULL, NULL, &problems);

    int tab_bar_y = py + 4;
    int tab_text_y = py + 8;

    for (int i = 0; i < 3; i++)
    {
        char label[48];
        if (i == 0)
            snprintf(label, sizeof(label), "%s  %d", k_panel_tabs[i], problems);
        else
            snprintf(label, sizeof(label), "%s", k_panel_tabs[i]);
        int tab_x = px + 8 + i * 110;
        bool active = s_panel_tab == i;
        int width = text_width(ui11, k_panel_tabs[i]);
        if (s_panel_tab_hover == i && !active)
            fill(canvas, tab_x - 6, tab_bar_y - 2, width + 12, 24, 8,
                 C_HOVER_SOFT);
        text(canvas, label, tab_x, tab_text_y,
             active ? C_PRIMARY : C_TEXT_DIM, ui11);
        if (active)
            fill(canvas, tab_x, py + PANEL_HEADER_H - 3,
                 width, 3, 2, C_PRIMARY);
    }

    if (s_panel_icon_hover == 1)
        fill(canvas, right_x - 58, tab_bar_y - 2, 24, 24, 12, C_HOVER_SOFT);
    if (s_panel_icon_hover == 2)
        fill(canvas, right_x - 32, tab_bar_y - 2, 24, 24, 12, C_HOVER_SOFT);
    icon_center(canvas, AROMA_ICON_REFRESH, right_x - 46, tab_text_y + 6,
                14, C_TEXT_DIM);
    if (s_panel_detached)
        icon_center(canvas, AROMA_ICON_OPEN_IN_NEW, right_x - 20, tab_text_y + 6,
                    12, C_TEXT_DIM);
    else
        icon_center(canvas, AROMA_ICON_OPEN_WITH, right_x - 20, tab_text_y + 6,
                    12, C_TEXT_DIM);

    line(canvas, px, py + PANEL_HEADER_H - 1, right_x,
         py + PANEL_HEADER_H - 1, C_BORDER, 1);

    switch (s_panel_tab)
    {
    case 0:
        draw_problem_content();
        break;
    case 1:
        draw_output_content();
        break;
    case 2:
        draw_trace_content();
        break;
    default:
        break;
    }

    if (!s_panel_detached && !s_menu_hover)
        fill(canvas, SIDEBAR_X, panel_y - 2, panel_w, 2, 0,
             s_resizing_panel ? C_PRIMARY : C_BORDER);

    if (s_panel_detached)
    {
        aroma_node_invalidate(s_panel_detached_canvas);
        aroma_ui_request_redraw(s_panel_detached_window);
    }
}

static AromaNode *panel_get_canvas(void)
{
    if (s_panel_detached && s_panel_detached_canvas)
        return s_panel_detached_canvas;
    return s_panel_canvas;
}

static AromaNode *window_root_node(AromaWindow *window)
{
    if (!window)
        return NULL;
    extern AromaWindowHandle g_windows[AROMA_MAX_WINDOWS];
    extern int g_window_count;
    for (int i = 0; i < g_window_count; i++)
    {
        if (g_windows[i].window == window)
            return g_windows[i].root_node;
    }
    return NULL;
}

static void ide_refit_after_dock_change(void)
{
    ide_layout_recalc();
    ide_sync_layout_nodes();
    if (s_editor)
    {
        int ed_w = editor_w;
        aroma_code_editor_set_bounds(s_editor, EDITOR_X, EDITOR_Y, ed_w,
                                     editor_h);
    }
    markdown_preview_fit();
    if (s_editor_bg)
        aroma_node_invalidate(s_editor_bg);
    draw_all();
}

static void panel_restore_attached(bool destroy_window, bool announce)
{
    (void)announce;
    s_panel_detached = false;
    s_panel_detached_canvas = NULL;
    s_panel_detached_w = 0;
    s_panel_detached_h = 0;
    s_panel_detached_inset = 0;

    if (destroy_window && s_panel_detached_window)
        aroma_ui_destroy_window(s_panel_detached_window);
    s_panel_detached_window = NULL;

    if (s_panel_canvas)
        aroma_node_set_hidden(s_panel_canvas, !s_panel_visible);
    if (s_panel_bg)
        aroma_node_set_hidden(s_panel_bg, !s_panel_visible);
    if (s_div_panel_top)
        aroma_node_set_hidden(s_div_panel_top, !s_panel_visible);

    s_panel_draw_canvas = s_panel_canvas;
    ide_refit_after_dock_change();
    if (s_panel_visible && s_panel_canvas)
        aroma_ui_set_focused_node(s_panel_canvas);
}

static void panel_detach(void)
{
    if (s_panel_detached)
        return;

    if (!s_panel_visible)
        s_panel_visible = true;

    int detach_w = panel_w < 520 ? 520 : panel_w;
    int detach_h = panel_h < 260 ? 260 : panel_h;

    if (s_panel_canvas)
        aroma_node_set_hidden(s_panel_canvas, true);
    if (s_panel_bg)
        aroma_node_set_hidden(s_panel_bg, true);
    if (s_div_panel_top)
        aroma_node_set_hidden(s_div_panel_top, true);

    s_panel_detached_window =
        aroma_ui_create_window_with_titlebar("Panel", detach_w, detach_h, true);
    AromaNode *root = window_root_node(s_panel_detached_window);
    if (!root)
    {
        if (s_panel_detached_window)
            aroma_ui_destroy_window(s_panel_detached_window);
        s_panel_detached_window = NULL;
        if (s_panel_canvas)
            aroma_node_set_hidden(s_panel_canvas, !s_panel_visible);
        if (s_panel_bg)
            aroma_node_set_hidden(s_panel_bg, !s_panel_visible);
        if (s_div_panel_top)
            aroma_node_set_hidden(s_div_panel_top, !s_panel_visible);
        toast("Could not detach the panel");
        return;
    }

    s_panel_detached_canvas = aroma_canvas_create(root, 0, 0, detach_w,
                                                  detach_h);
    if (!s_panel_detached_canvas)
    {
        aroma_ui_destroy_window(s_panel_detached_window);
        s_panel_detached_window = NULL;
        if (s_panel_canvas)
            aroma_node_set_hidden(s_panel_canvas, false);
        if (s_panel_bg)
            aroma_node_set_hidden(s_panel_bg, false);
        if (s_div_panel_top)
            aroma_node_set_hidden(s_div_panel_top, !s_panel_visible);
        toast("Could not detach the panel");
        return;
    }

    aroma_node_set_layout_fill(s_panel_detached_canvas);
    s_panel_detached_inset = root->content_inset_top;
    /* The canvas was added after the window's initial layout pass.  Lay it out
     * once so its origin moves below the framework titlebar. */
    aroma_node_update_layout(root, 0, 0, detach_w,
                             detach_h + s_panel_detached_inset);
    subscribe_node(s_panel_detached_canvas, EVENT_TYPE_KEY_PRESS, panel_on_key);
    subscribe_node(s_panel_detached_canvas, EVENT_TYPE_MOUSE_MOVE, panel_on_move);
    subscribe_node(s_panel_detached_canvas, EVENT_TYPE_MOUSE_CLICK, panel_on_click);
    subscribe_node(s_panel_detached_canvas, EVENT_TYPE_MOUSE_EXIT, panel_on_exit);
    subscribe_node(root, EVENT_TYPE_KEY_PRESS, panel_on_key);
    subscribe_node(root, EVENT_TYPE_WINDOW_RESIZE, panel_detached_on_resize);
    subscribe_node(root, EVENT_TYPE_FOCUS_GAINED, panel_detached_on_focus_gained);

    s_panel_detached = true;
    s_panel_detached_w = detach_w;
    s_panel_detached_h = detach_h;
    s_panel_draw_canvas = s_panel_detached_canvas;

    ide_refit_after_dock_change();
    aroma_ui_set_focused_node(s_panel_detached_canvas);
    aroma_node_invalidate(s_panel_detached_canvas);
    aroma_ui_request_redraw(s_panel_detached_window);
    aroma_ui_request_frame();
}

static bool panel_detached_on_resize(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_panel_detached || !s_panel_detached_canvas)
        return false;
    panel_sync_detached_size();
    aroma_ui_set_focused_node(s_panel_detached_canvas);
    return true;
}

static bool panel_detached_on_focus_gained(AromaEvent *event, void *user_data)
{
    (void)event;
    (void)user_data;
    if (!s_panel_detached || !s_panel_detached_canvas)
        return false;
    aroma_ui_set_focused_node(s_panel_detached_canvas);
    return true;
}

static void panel_attach(void)
{
    if (!s_panel_detached)
        return;
    panel_restore_attached(true, true);
}

static void panel_toggle_detach(void)
{
    if (s_panel_detached)
        panel_attach();
    else
        panel_detach();
}

static void panel_sync_detached_size(void)
{
    if (!s_panel_detached || !s_panel_detached_canvas)
        return;
    AromaRect *r = aroma_node_get_rect(s_panel_detached_canvas);
    if (!r || r->width <= 0 || r->height <= 0)
        return;
    if (r->width == s_panel_detached_w && r->height == s_panel_detached_h)
        return;
    s_panel_detached_w = r->width;
    s_panel_detached_h = r->height;
    if (s_panel_visible)
        draw_panel();
    if (s_panel_detached_window)
        aroma_ui_request_redraw(s_panel_detached_window);
}

static bool sidebar_detached_on_resize(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_sidebar_detached || !s_sidebar_detached_canvas)
        return false;
    AromaRect *r = aroma_node_get_rect(s_sidebar_detached_canvas);
    if (r && r->width > 0 && r->height > 0)
    {
        s_sidebar_w = r->width;
        ide_layout_recalc();
        ide_sync_layout_nodes();
    }
    aroma_ui_set_focused_node(s_sidebar_detached_canvas);
    draw_sidebar();
    return true;
}

static bool sidebar_detached_on_focus_gained(AromaEvent *event,
                                             void *user_data)
{
    (void)event;
    (void)user_data;
    if (!s_sidebar_detached || !s_sidebar_detached_canvas)
        return false;
    aroma_ui_set_focused_node(s_sidebar_detached_canvas);
    return true;
}

static void sidebar_restore_attached(bool destroy_window, bool announce)
{
    (void)announce;
    s_sidebar_detached = false;

    if (s_sidebar_canvas_saved)
    {
        s_sidebar_canvas = s_sidebar_canvas_saved;
        s_sidebar_canvas_saved = NULL;
    }

    if (destroy_window && s_sidebar_detached_window)
        aroma_ui_destroy_window(s_sidebar_detached_window);
    s_sidebar_detached_window = NULL;
    s_sidebar_detached_canvas = NULL;

    if (s_sidebar_canvas)
        aroma_node_set_hidden(s_sidebar_canvas, false);
    if (s_card_sidebar_bg)
        aroma_node_set_hidden(s_card_sidebar_bg, false);
    if (s_div_rail_right)
        aroma_node_set_hidden(s_div_rail_right, false);

    ide_refit_after_dock_change();
}

static void sidebar_detach(void)
{
    if (s_sidebar_detached)
        return;

    s_sidebar_canvas_saved = s_sidebar_canvas;
    if (!s_sidebar_canvas_saved)
        return;

    if (s_sidebar_canvas_saved)
        aroma_node_set_hidden(s_sidebar_canvas_saved, true);
    if (s_card_sidebar_bg)
        aroma_node_set_hidden(s_card_sidebar_bg, true);
    if (s_div_rail_right)
        aroma_node_set_hidden(s_div_rail_right, true);

    int detach_h = win_h - STATUS_H;
    if (detach_h < 420)
        detach_h = 420;

    s_sidebar_detached_window = aroma_ui_create_window_with_titlebar(
        "Sidebar", s_sidebar_w, detach_h, true);
    AromaNode *root = window_root_node(s_sidebar_detached_window);
    if (!root)
    {
        if (s_sidebar_detached_window)
            aroma_ui_destroy_window(s_sidebar_detached_window);
        s_sidebar_detached_window = NULL;
        s_sidebar_canvas = s_sidebar_canvas_saved;
        s_sidebar_canvas_saved = NULL;
        if (s_sidebar_canvas)
            aroma_node_set_hidden(s_sidebar_canvas, false);
        if (s_card_sidebar_bg)
            aroma_node_set_hidden(s_card_sidebar_bg, false);
        if (s_div_rail_right)
            aroma_node_set_hidden(s_div_rail_right, false);
        toast("Could not detach the sidebar");
        return;
    }

    s_sidebar_detached_canvas = aroma_canvas_create(root, 0, 0, s_sidebar_w,
                                                    detach_h);
    if (!s_sidebar_detached_canvas)
    {
        aroma_ui_destroy_window(s_sidebar_detached_window);
        s_sidebar_detached_window = NULL;
        s_sidebar_canvas = s_sidebar_canvas_saved;
        s_sidebar_canvas_saved = NULL;
        if (s_sidebar_canvas)
            aroma_node_set_hidden(s_sidebar_canvas, false);
        if (s_card_sidebar_bg)
            aroma_node_set_hidden(s_card_sidebar_bg, false);
        if (s_div_rail_right)
            aroma_node_set_hidden(s_div_rail_right, false);
        toast("Could not detach the sidebar");
        return;
    }

    aroma_node_set_layout_fill(s_sidebar_detached_canvas);
    /* Match the panel's detached window: run the first layout pass after the
     * canvas is attached so it starts below the framework titlebar. */
    aroma_node_update_layout(root, 0, 0, s_sidebar_w,
                             detach_h + root->content_inset_top);
    subscribe_node(s_sidebar_detached_canvas, EVENT_TYPE_MOUSE_MOVE,
                   sidebar_on_move);
    subscribe_node(s_sidebar_detached_canvas, EVENT_TYPE_MOUSE_CLICK,
                   sidebar_on_click);
    subscribe_node(s_sidebar_detached_canvas, EVENT_TYPE_MOUSE_EXIT,
                   sidebar_on_exit);
    subscribe_node(s_sidebar_detached_canvas, EVENT_TYPE_MOUSE_SCROLL,
                   sidebar_on_scroll);
    subscribe_node(root, EVENT_TYPE_WINDOW_RESIZE, sidebar_detached_on_resize);
    subscribe_node(root, EVENT_TYPE_FOCUS_GAINED, sidebar_detached_on_focus_gained);

    s_sidebar_canvas = s_sidebar_detached_canvas;
    s_sidebar_detached = true;

    ide_refit_after_dock_change();
    aroma_ui_set_focused_node(s_sidebar_detached_canvas);
    aroma_node_invalidate(s_sidebar_detached_canvas);
    aroma_ui_request_redraw(s_sidebar_detached_window);
    aroma_ui_request_frame();
}

static void sidebar_attach(void)
{
    if (!s_sidebar_detached)
        return;
    sidebar_restore_attached(true, true);
}

static void sidebar_toggle_detach(void)
{
    if (!s_sidebar_detached && s_sidebar_hidden)
        return;
    if (s_sidebar_detached)
        sidebar_attach();
    else
        sidebar_detach();
}

static void preview_new_note(void *user_data)
{
    (void)user_data;
}

static void markdown_preview_destroy(void)
{
    if (s_markdown_webview)
    {
        __destroy_node(s_markdown_webview);
        s_markdown_webview = NULL;
    }
    s_markdown_visible = false;
    s_md_x = s_md_y = s_md_w = s_md_h = -1;
    if (s_editor && !s_designer_visible)
    {
        aroma_code_editor_set_bounds(s_editor, EDITOR_X, EDITOR_Y,
                                     editor_w, editor_h);
        aroma_node_set_hidden(s_editor, false);
    }
}

static void ide_window_closed(AromaWindow *window, void *user_data)
{
    (void)user_data;

    if (window == s_settings_window)
    {
        s_settings_window = NULL;
        s_settings_visible = false;
        s_settings_close_requested = false;
        s_settings_window_opening = false;
        s_settings_window_closing = false;
        s_settings_window_anim_opacity = 0.0f;
        s_settings_window_canvas = NULL;
        s_settings_window_root = NULL;
        s_settings_sidebar = NULL;
        s_settings_title_label = NULL;
        s_settings_desc_label = NULL;
        s_settings_experimental_badge = NULL;
        s_settings_close_button = NULL;
        s_settings_search_box = NULL;
        s_settings_search_canvas = NULL;
        s_settings_search_active = false;
        s_settings_search_resetting = false;
        s_settings_search_result_count = 0;
        s_settings_search_hover = -1;
        s_settings_search_scroll = 0;
        s_settings_label_count = 0;
        s_settings_dropdown_count = 0;
        draw_rail();
        draw_title();
        draw_all();
    }
    if (window == s_panel_detached_window)
    {
        panel_restore_attached(false, true);
    }
    if (window == s_sidebar_detached_window)
    {
        sidebar_restore_attached(false, true);
    }
}

static void draw_status(void)
{
    if (!s_status_canvas)
        return;
    aroma_canvas_reset(s_status_canvas);
    fill(s_status_canvas, 0, status_y, win_w, STATUS_H, 0, M3_SURFACE_CONTAINER);
    AromaFont *ui11 = font_ui(11);
    AromaFont *mono = font_mono(11);
    int center_y = status_y + STATUS_H / 2;
    int text_y = status_y + 9;

    int errors = 0;
    int warnings = 0;
    count_diagnostics(&errors, &warnings, NULL);
    icon_center(s_status_canvas, AROMA_ICON_ERROR, 16, center_y, 12, C_STATUS_TEXT);
    char error_text[16];
    snprintf(error_text, sizeof(error_text), "%d", errors);
    text(s_status_canvas, error_text, 28, text_y, C_STATUS_TEXT, mono);
    icon_center(s_status_canvas, AROMA_ICON_WARNING, 52, center_y, 12, C_STATUS_TEXT);
    char warning_text[16];
    snprintf(warning_text, sizeof(warning_text), "%d", warnings);
    text(s_status_canvas, warning_text, 64, text_y, C_STATUS_TEXT, mono);

    icon_center(s_status_canvas, AROMA_ICON_CHECK_CIRCLE, 96, center_y, 12,
                C_STATUS_TEXT);
    text(s_status_canvas, s_lsp_connected ? "LSP: Connected" : "LSP: Starting",
         108, text_y, C_STATUS_TEXT, ui11);

    char cursor_text[48];
    snprintf(cursor_text, sizeof(cursor_text), "Ln %d, Col %d", s_line, s_column);
    char selection_text[32];
    selection_text[0] = '\0';
    if (s_selection_chars > 0)
        snprintf(selection_text, sizeof(selection_text), "Sel %d", s_selection_chars);

    int right = win_w - 96;
    int width = text_width(ui11, "LF");
    right -= width;
    text(s_status_canvas, "LF", right, text_y, C_STATUS_SOFT, ui11);
    right -= 16;

    width = text_width(ui11, "UTF-8");
    right -= width;
    text(s_status_canvas, "UTF-8", right, text_y, C_STATUS_SOFT, ui11);
    right -= 16;

    char tab_text[32];
    snprintf(tab_text, sizeof(tab_text), "Spaces: %d", s_setting_tab_width);
    width = text_width(ui11, tab_text);
    right -= width;
    text(s_status_canvas, tab_text, right, text_y, C_STATUS_SOFT, ui11);
    right -= 16;

    if (selection_text[0])
    {
        width = text_width(mono, selection_text);
        right -= width;
        text(s_status_canvas, selection_text, right, text_y, C_STATUS_SOFT, mono);
        right -= 16;
    }

    width = text_width(mono, cursor_text);
    right -= width;
    text(s_status_canvas, cursor_text, right, text_y, C_STATUS_TEXT, mono);

    const char *language = s_active_file >= 0
                               ? language_label(ide_files[s_active_file].language)
                               : "AromaUI";
    int language_width = text_width(ui11, language);
    int language_x = right - 16 - language_width;
    int center_right = right_x;
    if (language_x >= 260 + 40)
    {
        text(s_status_canvas, language, language_x, text_y, C_STATUS_SOFT, ui11);
        if (language_x - 12 < center_right)
            center_right = language_x - 12;
    }
    else
    {
        center_right = right - 12;
    }
    if (center_right < 260)
        center_right = 260;

    char status_center[256];
    if (s_project.target == 1)
        snprintf(status_center, sizeof(status_center),
                 "%s  ·  Android: %s  ·  %d files",
                 ide_workspace_project_name(),
                 s_project.android_serial[0] ? s_project.android_serial
                                             : "no device",
                 ide_file_count);
    else
        snprintf(status_center, sizeof(status_center),
                 "%s  ·  Linux  ·  %d files",
                 ide_workspace_project_name(), ide_file_count);
    if (center_right > 260)
        text_fit(s_status_canvas, status_center, 260, text_y,
                 center_right - 260, C_STATUS_SOFT, ui11);
    if (s_status_hover == 1)
        fill(s_status_canvas, win_w - 62, status_y + 4, 24, 24, 12,
             C_HOVER_SOFT);
    icon_center(s_status_canvas, AROMA_ICON_DASHBOARD, win_w - 50, center_y, 14,
                C_STATUS_TEXT);
    icon_center(s_status_canvas, AROMA_ICON_ADD_ALERT, win_w - 22, center_y, 13,
                C_STATUS_TEXT);
}

static int menu_item_y(int index)
{
    int y = MENU_panel_y + 6;
    for (int i = 0; i < index; i++)
    {
        y += MENU_DROPDOWN_ITEM_H;
        if (i == k_menu_separator_before[s_menu_index] - 1)
            y += 8;
    }
    return y;
}

static int menu_panel_x(void)
{
    int x = title_menu_x(s_menu_index) - 4;
    if (x + MENU_panel_w > win_w - 10)
        x = win_w - MENU_panel_w - 10;
    if (x < 8)
        x = 8;
    return x;
}

static int s_dialog_x;
static int s_dialog_y;
static int s_dialog_w;
static int s_dialog_h;

static int s_wiz_x;
static int s_wiz_y;
static int s_wiz_w;
static int s_wiz_h;

#define WIZ_STEPPER_Y (s_wiz_y + 72)
#define WIZ_CONTENT_Y (s_wiz_y + 152)
#define WIZ_FOOTER_Y (s_wiz_y + s_wiz_h - 58)

#define PROPS_ROW_H 22
#define PROPS_HEADER_H 74
#define PROPS_FOOTER_H 44
#define PROPS_VALUE_X 220

static void dialog_reset_geometry(void)
{
    s_dialog_w = 592;
    s_dialog_h = 194;
    s_dialog_x = (win_w - s_dialog_w) / 2;
    s_dialog_y = (win_h - s_dialog_h) / 2;
}

static int props_count(void)
{
    int sel = s_design_doc.selected;
    if (sel < 0 || sel >= s_design_doc.node_count)
        return 0;
    const WidgetPropMap *wmap = widget_prop_find(s_design_doc.nodes[sel].tag);
    int n = 0;
    for (int i = 0; i < wmap->count; i++)
        if (prop_schema_find_index(wmap->keys[i]) >= 0)
            n++;
    return n;
}

static int props_schema_at(int row)
{
    int sel = s_design_doc.selected;
    if (row < 0 || sel < 0 || sel >= s_design_doc.node_count)
        return -1;
    const WidgetPropMap *wmap = widget_prop_find(s_design_doc.nodes[sel].tag);
    int n = 0;
    for (int i = 0; i < wmap->count; i++)
    {
        int idx = prop_schema_find_index(wmap->keys[i]);
        if (idx < 0)
            continue;
        if (n == row)
            return idx;
        n++;
    }
    return -1;
}

static void props_update_geometry(void)
{
    int rows = props_count();
    (void)rows;
    s_dialog_w = win_w < 380 ? win_w : 360;
    s_dialog_h = win_h - TITLE_H - STATUS_H;
    if (s_dialog_h < 194)
        s_dialog_h = 194;
    s_dialog_x = win_w - s_dialog_w;
    s_dialog_y = TITLE_H;
}

static int props_visible_rows(void)
{
    int v = (s_dialog_h - PROPS_HEADER_H - PROPS_FOOTER_H) / PROPS_ROW_H;
    return v < 1 ? 1 : v;
}

static void props_clamp_scroll(void)
{
    int count = props_count();
    int vis = props_visible_rows();
    if (s_dialog_prop_sel >= count)
        s_dialog_prop_sel = count - 1;
    if (s_dialog_prop_sel < 0)
        s_dialog_prop_sel = 0;
    if (s_dialog_prop_sel < s_dialog_prop_scroll)
        s_dialog_prop_scroll = s_dialog_prop_sel;
    if (s_dialog_prop_sel >= s_dialog_prop_scroll + vis)
        s_dialog_prop_scroll = s_dialog_prop_sel - vis + 1;
    if (s_dialog_prop_scroll > count - vis)
        s_dialog_prop_scroll = count - vis;
    if (s_dialog_prop_scroll < 0)
        s_dialog_prop_scroll = 0;
}

static const char *const *props_options(int schema_idx, int *count)
{
    *count = 0;
    int sel = s_design_doc.selected;
    if (schema_idx < 0 || sel < 0 || sel >= s_design_doc.node_count)
        return NULL;
    return prop_dropdown_options(s_design_doc.nodes[sel].tag,
                                 k_prop_schema_all[schema_idx].key, count);
}

static bool props_apply(int schema_idx, const char *value)
{
    int index = s_design_doc.selected;
    if (schema_idx < 0 || index < 0 || index >= s_design_doc.node_count)
        return false;
    const PropSchemaEntry *schema = &k_prop_schema_all[schema_idx];
    if (!value)
        value = "";

    bool has_unit = false;
    if (schema->is_numeric)
    {
        if (!value[0])
        {
            snprintf(s_dialog_error, sizeof(s_dialog_error),
                     "%s needs a number", schema->label);
            return false;
        }
        char *end = NULL;
        strtod(value, &end);
        if (end == value || (*end && strcmp(end, "%") != 0 &&
                             strcmp(end, "px") != 0))
        {
            snprintf(s_dialog_error, sizeof(s_dialog_error),
                     "%s must be a number", schema->label);
            return false;
        }
        has_unit = *end != '\0';
    }

    const char *current = ide_design_attr(&s_design_doc, index, schema->key);
    if (current && strcmp(current, value) == 0)
    {
        s_dialog_error[0] = '\0';
        return true;
    }

    bool quoted = !schema->is_numeric || has_unit;
    if (!ide_design_set_attr(&s_design_doc, index, schema->key, value, quoted))
    {
        snprintf(s_dialog_error, sizeof(s_dialog_error),
                 "Could not set %s (too many properties?)", schema->key);
        return false;
    }
    ide_design_layout(&s_design_doc);
    s_dialog_error[0] = '\0';
    designer_after_mutation();
    return true;
}

static void props_cycle(int schema_idx, int dir)
{
    int count = 0;
    const char *const *opts = props_options(schema_idx, &count);
    if (!opts || count <= 0)
        return;
    const char *cur = ide_design_attr(&s_design_doc, s_design_doc.selected,
                                      k_prop_schema_all[schema_idx].key);
    int at = -1;
    for (int i = 0; cur && i < count; i++)
        if (strcmp(cur, opts[i]) == 0)
            at = i;
    int next = at < 0 ? (dir > 0 ? 0 : count - 1)
                      : (at + dir + count) % count;
    props_apply(schema_idx, opts[next]);
}

static void props_begin_edit(int row)
{
    int schema_idx = props_schema_at(row);
    if (schema_idx < 0)
        return;
    int count = 0;
    if (props_options(schema_idx, &count) && count > 0)
    {
        props_cycle(schema_idx, 1);
        return;
    }
    const char *cur = ide_design_attr(&s_design_doc, s_design_doc.selected,
                                      k_prop_schema_all[schema_idx].key);
    snprintf(s_dialog_prop_value, sizeof(s_dialog_prop_value), "%s",
             cur ? cur : "");
    s_dialog_prop_edit_row = row;
    s_dialog_error[0] = '\0';
}

static bool props_on_key(uint32_t key)
{
    bool enter = key == 13 || key == 10 || key == 0xFF0D || key == 0xFF8D;
    bool esc = key == 27 || key == 0xFF1B;
    bool bs = key == 8 || key == 0xFF08 || key == 0x7F;
    int sel = s_design_doc.selected;

    if (esc)
    {
        close_dialog();
        return true;
    }

    if (!s_designer_visible || sel < 0 || sel >= s_design_doc.node_count)
    {
        if (enter)
            close_dialog();
        return true;
    }

    if (s_dialog_prop_edit_row >= 0)
    {
        if (enter)
        {
            properties_dialog_submit();
            return true;
        }
        else if (bs)
        {
            size_t len = strlen(s_dialog_prop_value);
            if (len > 0)
                s_dialog_prop_value[len - 1] = '\0';
            s_dialog_error[0] = '\0';
        }
        else if (key >= 32 && key <= 126)
        {
            size_t len = strlen(s_dialog_prop_value);
            if (len + 1 < sizeof(s_dialog_prop_value) &&
                len + 1 < IDE_DESIGN_VALUE_MAX)
            {
                s_dialog_prop_value[len] = (char)key;
                s_dialog_prop_value[len + 1] = '\0';
            }
            s_dialog_error[0] = '\0';
        }
        draw_dialog();
        return true;
    }

    int count = props_count();
    int vis = props_visible_rows();
    int schema_idx = props_schema_at(s_dialog_prop_sel);
    if (key == 0xFF52)
        s_dialog_prop_sel--;
    else if (key == 0xFF54 || key == 9 || key == 0xFF09)
        s_dialog_prop_sel++;
    else if (key == 0xFF55)
        s_dialog_prop_sel -= vis;
    else if (key == 0xFF56)
        s_dialog_prop_sel += vis;
    else if (key == 0xFF50)
        s_dialog_prop_sel = 0;
    else if (key == 0xFF57)
        s_dialog_prop_sel = count - 1;
    else if (key == 0xFF51 || key == 0xFF53)
        props_cycle(schema_idx, key == 0xFF53 ? 1 : -1);
    else if (enter)
        props_begin_edit(s_dialog_prop_sel);
    props_clamp_scroll();
    draw_dialog();
    return true;
}

static bool props_hit_test(AromaNode *node, int x, int y, void *user_data)
{
    (void)node;
    (void)user_data;
    props_update_geometry();
    return x >= s_dialog_x && x < s_dialog_x + s_dialog_w &&
           y >= s_dialog_y && y < s_dialog_y + s_dialog_h;
}

static bool props_on_click(int x, int y)
{
    props_update_geometry();
    if (x < s_dialog_x || x >= s_dialog_x + s_dialog_w || y < s_dialog_y ||
        y >= s_dialog_y + s_dialog_h)
    {
        return false;
    }
    if (y < s_dialog_y + PROPS_HEADER_H &&
        x >= s_dialog_x + s_dialog_w - 42)
    {
        close_dialog();
        return true;
    }
    aroma_ui_set_focused_node(s_dialog_canvas);
    int y0 = s_dialog_y + PROPS_HEADER_H;
    int vis = props_visible_rows();
    if (y < y0 || y >= y0 + vis * PROPS_ROW_H)
        return true;
    int row = s_dialog_prop_scroll + (y - y0) / PROPS_ROW_H;
    if (row >= props_count())
        return true;

    if (s_dialog_prop_edit_row >= 0 && s_dialog_prop_edit_row != row)
    {
        properties_dialog_submit();
        if (s_dialog_prop_edit_row >= 0)
            return true;
    }
    if (s_dialog_prop_edit_row == row)
        return true;
    s_dialog_prop_sel = row;
    props_begin_edit(row);
    props_clamp_scroll();
    draw_dialog();
    return true;
}

static void wizard_on_scroll(AromaEvent *event);

static bool props_on_scroll(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_dialog_open || !event || event->event_type != EVENT_TYPE_MOUSE_SCROLL)
        return false;
    if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
    {
        wizard_on_scroll(event);
        return true;
    }
    if (s_dialog_mode == IDE_DIALOG_PROPERTIES)
        props_update_geometry();
    int x = event->data.mouse.x;
    int y = event->data.mouse.y;
    if (x < s_dialog_x || x >= s_dialog_x + s_dialog_w ||
        y < s_dialog_y || y >= s_dialog_y + s_dialog_h)
        return false;

    float steps = event->data.mouse.scroll_y;
    if (steps > -1.0f && steps < 1.0f)
        steps = steps < 0.0f ? -1.0f : (steps > 0.0f ? 1.0f : 0.0f);

    if (s_dialog_mode == IDE_DIALOG_ANDROID_DEVICES)
    {
        s_android_device_scroll -= (int)steps * 2;
        android_dev_clamp_scroll();
        draw_dialog();
        return true;
    }
    if (s_dialog_mode == IDE_DIALOG_PLUGINS)
    {
        s_plugin_scroll -= (int)steps;
        plugin_clamp_scroll();
        draw_dialog();
        return true;
    }
    if (s_dialog_mode != IDE_DIALOG_PROPERTIES)
        return false;

    s_dialog_prop_scroll -= (int)steps * 3;
    int count = props_count();
    int max_scroll = count - props_visible_rows();
    if (s_dialog_prop_scroll < 0)
        s_dialog_prop_scroll = 0;
    if (s_dialog_prop_scroll > max_scroll)
        s_dialog_prop_scroll = max_scroll;
    props_clamp_scroll();
    draw_dialog();
    return true;
}

static void close_dialog(void)
{
    if (s_dialog_mode == IDE_DIALOG_PROPERTIES)
    {
        destroy_prop_widgets();
        s_prop_last_selected = -1;
        s_prop_last_panel_y = 0;
        s_prop_edit_active = false;
        s_prop_dropdown_open = false;
    }
    s_dialog_open = false;
    s_dialog_error[0] = '\0';
    wizard_close_widgets();
    if (s_dialog_canvas)
    {
        aroma_node_set_hit_test_cb(s_dialog_canvas, NULL, NULL);
        aroma_node_set_hidden(s_dialog_canvas, true);
    }
    draw_dialog();
    if (s_designer_visible && s_designer_overlay)
        aroma_ui_set_focused_node(s_designer_overlay);
    else if (s_designer_visible && s_designer_canvas)
        aroma_ui_set_focused_node(s_designer_canvas);
    else if (s_editor)
        aroma_code_editor_focus(s_editor);
}

static void open_dialog(IdeDialogMode mode, const char *initial)
{
    s_dialog_mode = mode;
    s_dialog_open = true;
    s_dialog_error[0] = '\0';
    snprintf(s_dialog_text, sizeof(s_dialog_text), "%s", initial ? initial : "");
    if (mode == IDE_DIALOG_NEW_FILE && !s_dialog_text[0])
        snprintf(s_dialog_text, sizeof(s_dialog_text), "ui/new_screen.aroma");
    s_dialog_length = strlen(s_dialog_text);
    if (mode == IDE_DIALOG_NEW_PROJECT)
        wizard_open();
    if (mode == IDE_DIALOG_COMMAND_PALETTE)
        cmd_palette_init();
    if (mode == IDE_DIALOG_PROPERTIES)
    {
        s_dialog_text[0] = '\0';
        s_dialog_length = 0;
        s_dialog_prop_scroll = 0;
        s_dialog_prop_sel = 0;
        s_dialog_prop_edit_row = -1;
        s_dialog_prop_value[0] = '\0';
        s_prop_last_panel_y = 0;
        props_update_geometry();
    }
    else if (mode == IDE_DIALOG_PLUGINS)
    {
        plugin_dialog_geometry();
        plugin_dialog_reset();
    }
    else if (mode == IDE_DIALOG_ANDROID_DEVICES)
    {
        android_dev_dialog_geometry();
        s_android_device_scroll = 0;
        s_android_device_hover = -1;
    }
    else if (mode != IDE_DIALOG_NEW_PROJECT)
    {
        dialog_reset_geometry();
    }
    if (s_dialog_canvas)
    {
        aroma_node_set_hit_test_cb(s_dialog_canvas,
                                   mode == IDE_DIALOG_PROPERTIES
                                       ? props_hit_test
                                       : NULL,
                                   NULL);
        aroma_node_set_hidden(s_dialog_canvas, false);
        if (mode != IDE_DIALOG_PROPERTIES)
            aroma_ui_set_focused_node(s_dialog_canvas);
    }
    if (mode == IDE_DIALOG_PROPERTIES && s_designer_visible &&
        s_designer_canvas)
        aroma_ui_set_focused_node(s_designer_canvas);
    draw_dialog();
}

/* Writes <project>/.studio/bug-reports/bug-<epoch>.txt with the user's
 * description plus context that makes the report reproducible. */
static bool bug_report_write(const char *description, char *path_out,
                             size_t path_cap)
{
    const char *root = ide_workspace_root_path();
    if (!root || !root[0])
        root = ".";
    char dir[IDE_PATH_MAX + 32];
    snprintf(dir, sizeof(dir), "%s/.studio", root);
    if (mkdir(dir, 0755) != 0 && errno != EEXIST)
        return false;
    snprintf(dir, sizeof(dir), "%s/.studio/bug-reports", root);
    if (mkdir(dir, 0755) != 0 && errno != EEXIST)
        return false;

    time_t now = time(NULL);
    FILE *f = NULL;
    /* "wx" never overwrites: two reports in the same second get -2, -3, ... */
    for (int attempt = 1; attempt <= 99 && !f; attempt++)
    {
        int n;
        if (attempt == 1)
            n = snprintf(path_out, path_cap, "%s/bug-%lld.txt", dir,
                         (long long)now);
        else
            n = snprintf(path_out, path_cap, "%s/bug-%lld-%d.txt", dir,
                         (long long)now, attempt);
        if (n < 0 || (size_t)n >= path_cap)
        {
            errno = ENAMETOOLONG;
            return false;
        }
        f = fopen(path_out, "wx");
        if (!f && errno != EEXIST)
            return false;
    }
    if (!f)
        return false;

    char stamp[32] = "";
    struct tm tmv;
    if (localtime_r(&now, &tmv))
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmv);

    fprintf(f, "AromaUI Studio bug report\n");
    fprintf(f, "Time: %s\n", stamp);
    const char *project_name = ide_workspace_project_name();
    fprintf(f, "Project: %s (%s)\n\n",
            project_name && project_name[0] ? project_name : "(unnamed)", root);
    fprintf(f, "Description:\n%s\n\n", description);
    fprintf(f, "Window: %dx%d\n", win_w, win_h);
    fprintf(f, "LSP: %s\n", s_lsp_connected ? "connected" : "not connected");
    if (s_active_file >= 0 && s_active_file < ide_file_count)
        fprintf(f, "Active file: %s%s\n", ide_files[s_active_file].path,
                ide_files[s_active_file].dirty ? " (unsaved changes)" : "");
    else
        fprintf(f, "Active file: none\n");
    if (s_designer_visible && s_design_doc.valid)
    {
        fprintf(f, "Designer: open, %d nodes, zoom %s",
                s_design_doc.node_count,
                s_designer_zoom_scale > 0 ? "" : "fit");
        if (s_designer_zoom_scale > 0)
            fprintf(f, "%d%%", (s_designer_zoom_scale * 100) / 256);
        fprintf(f, "\n");
        int sel = s_design_doc.selected;
        if (sel >= 0 && sel < s_design_doc.node_count)
            fprintf(f, "Selected widget: %s\n", s_design_doc.nodes[sel].tag);
    }
    else
        fprintf(f, "Designer: not open\n");

    fprintf(f, "\nRecent log (newest last):\n");
    int first = s_log_count > 25 ? s_log_count - 25 : 0;
    for (int i = first; i < s_log_count && i < LOG_CAPACITY; i++)
        fprintf(f, "[%s] %s %s\n", s_logs[i].time_text, s_logs[i].method,
                s_logs[i].message);

    if (fclose(f) != 0)
    {
        remove(path_out);
        return false;
    }
    return true;
}

static void dialog_submit(void)
{
    char value[IDE_PATH_MAX];
    snprintf(value, sizeof(value), "%s", s_dialog_text);
    char *start = value;
    while (*start == ' ' || *start == '\t')
        start++;
    char *end = start + strlen(start);
    while (end > start && (end[-1] == ' ' || end[-1] == '\t'))
        *--end = '\0';
    if (!start[0])
    {
        snprintf(s_dialog_error, sizeof(s_dialog_error), "Enter a value first");
        draw_dialog();
        return;
    }

    if (s_dialog_mode == IDE_DIALOG_BUG_REPORT)
    {
        char report_path[IDE_PATH_MAX + 64];
        if (!bug_report_write(start, report_path, sizeof(report_path)))
        {
            snprintf(s_dialog_error, sizeof(s_dialog_error),
                     "Could not save the report: %s", strerror(errno));
            draw_dialog();
            return;
        }
        close_dialog();
        log_add("studio/bugReport", "Saved %s", report_path);
        toast("Bug report saved to %s", report_path);
        return;
    }

    if (s_dialog_mode == IDE_DIALOG_SEARCH)
    {
        workspace_search(start);
        s_sidebar_mode = 1;
        close_dialog();
        draw_sidebar();
        draw_rail();
        return;
    }

    if (s_dialog_mode == IDE_DIALOG_NEW_FILE)
    {
        int index = ide_workspace_create_file(start);
        if (index < 0)
        {
            snprintf(s_dialog_error, sizeof(s_dialog_error), "%s",
                     ide_workspace_last_error());
            draw_dialog();
            return;
        }
        tree_build();
        workspace_search(s_search_query);
        close_dialog();
        ide_open_file(index, false);
        log_add("workspace/applyEdit", "Created %s", ide_files[index].path);
        draw_all();
        return;
    }

    if (s_dialog_mode == IDE_DIALOG_OPEN_FILE)
    {
        int index = ide_workspace_file_by_path(start);
        if (index < 0)
        {
            for (int i = 0; i < ide_file_count; i++)
            {
                if (strcmp(ide_files[i].name, start) == 0)
                {
                    index = i;
                    break;
                }
            }
        }
        if (index < 0)
        {
            snprintf(s_dialog_error, sizeof(s_dialog_error),
                     "No file matches that path in this project");
            draw_dialog();
            return;
        }
        close_dialog();
        ide_open_file(index, false);
        draw_all();
    }

    if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
    {
        char name[PROJECT_NAME_MAX];
        char path[PROJECT_PATH_MAX];
        name[0] = '\0';
        path[0] = '\0';

        const char *pipe = strchr(start, '|');
        if (pipe)
        {
            size_t nlen = (size_t)(pipe - start);
            if (nlen >= sizeof(name))
                nlen = sizeof(name) - 1;
            memcpy(name, start, nlen);
            name[nlen] = '\0';
            snprintf(path, sizeof(path), "%s", pipe + 1);
        }
        else
        {
            size_t nlen = strlen(start);
            if (nlen >= sizeof(name))
                nlen = sizeof(name) - 1;
            memcpy(name, start, nlen);
            name[nlen] = '\0';
            snprintf(path, sizeof(path), "%s", ide_workspace_root);
        }

        if (s_home_mode)
        {
            if (!project_create_extended(name, path, 1, true, true))
            {
                snprintf(s_dialog_error, sizeof(s_dialog_error),
                         "Could not create project %s", name);
                draw_dialog();
                return;
            }
            snprintf(s_home_project_path, sizeof(s_home_project_path), "%s/%s", path, name);
            s_home_mode = false;
            close_dialog();
            return;
        }

        if (project_create(name, path))
        {
            close_dialog();
            draw_all();
            project_show_in_sidebar();
        }
        else
        {
            int n = snprintf(s_dialog_error, sizeof(s_dialog_error),
                             "Failed to create project: ");
            if (n > 0 && (size_t)n < sizeof(s_dialog_error))
            {
                size_t rem = sizeof(s_dialog_error) - (size_t)n - 1;
                size_t cpy = strlen(name) < rem ? strlen(name) : rem;
                memcpy(s_dialog_error + n, name, cpy);
                s_dialog_error[n + cpy] = '\0';
            }
            draw_dialog();
        }
        return;
    }

    if (s_dialog_mode == IDE_DIALOG_OPEN_PROJECT)
    {
        if (s_home_mode)
        {
            char json_path[PROJECT_PATH_MAX + 16];
            snprintf(json_path, sizeof(json_path), "%s/aroma.json", start);
            if (access(json_path, R_OK) != 0)
            {
                snprintf(s_dialog_error, sizeof(s_dialog_error),
                         "No aroma.json project file found in that folder");
                draw_dialog();
                return;
            }
            snprintf(s_home_project_path, sizeof(s_home_project_path), "%s", start);
            s_home_mode = false;

            snprintf(s_home_recent_project_path, sizeof(s_home_recent_project_path),
                     "%s", start);
            snprintf(s_home_recent_project_name, sizeof(s_home_recent_project_name),
                     "%s", base_name(start));
            s_home_has_recent_project = true;
            ide_home_set_recent_project(start);

            close_dialog();
            return;
        }
        if (project_open(start))
        {
            close_dialog();
            draw_all();
            project_show_in_sidebar();
        }
        else
        {
            draw_dialog();
        }
        return;
    }

    if (s_dialog_mode == IDE_DIALOG_COMMAND_PALETTE)
    {
        close_dialog();
        if (strcmp(start, "build") == 0 || strcmp(start, "> build") == 0)
        {
            project_build();
        }
        else if (strcmp(start, "run") == 0 || strcmp(start, "> run") == 0)
        {
            project_run();
        }
        else if (strcmp(start, "new file") == 0 || strcmp(start, "> new file") == 0)
        {
            open_dialog(IDE_DIALOG_NEW_FILE, "");
        }
        else if (strcmp(start, "open file") == 0 || strcmp(start, "> open file") == 0)
        {
            open_dialog(IDE_DIALOG_OPEN_FILE, "");
        }
        else if (strcmp(start, "new project") == 0 ||
                 strcmp(start, "> new project") == 0)
        {
            open_dialog(IDE_DIALOG_NEW_PROJECT, "");
        }
        else if (strcmp(start, "open project") == 0 ||
                 strcmp(start, "> open project") == 0)
        {
            open_dialog(IDE_DIALOG_OPEN_PROJECT, "");
        }
        else
        {
            int n = snprintf(s_dialog_error, sizeof(s_dialog_error),
                             "Unknown command: ");
            if (n > 0 && (size_t)n < sizeof(s_dialog_error))
            {
                size_t rem = sizeof(s_dialog_error) - (size_t)n - 1;
                size_t cpy = strlen(start) < rem ? strlen(start) : rem;
                memcpy(s_dialog_error + n, start, cpy);
                s_dialog_error[n + cpy] = '\0';
            }
            draw_dialog();
            return;
        }
        return;
    }

    if (s_dialog_mode == IDE_DIALOG_PROPERTIES)
    {
        properties_dialog_submit();
        return;
    }
}

static void properties_dialog_submit(void)
{
    if (!s_designer_visible || s_design_doc.selected < 0 ||
        s_design_doc.selected >= s_design_doc.node_count)
    {
        close_dialog();
        return;
    }
    if (s_dialog_prop_edit_row >= 0)
    {
        int schema_idx = props_schema_at(s_dialog_prop_edit_row);
        if (schema_idx >= 0 && props_apply(schema_idx, s_dialog_prop_value))
            s_dialog_prop_edit_row = -1;
    }
    draw_dialog();
}

static void draw_properties_dialog(void)
{
    if (!s_dialog_canvas)
        return;
    aroma_canvas_reset(s_dialog_canvas);
    if (!s_dialog_open)
        return;

    props_update_geometry();
    props_clamp_scroll();

    AromaFont *ui12 = font_ui(12);
    AromaFont *ui10 = font_ui(10);

    fill(s_dialog_canvas, s_dialog_x - 4, s_dialog_y, s_dialog_w + 4,
         s_dialog_h, 0, C_PANEL);
    line(s_dialog_canvas, s_dialog_x, s_dialog_y, s_dialog_x,
         s_dialog_y + s_dialog_h, C_BORDER, 1);
    fill(s_dialog_canvas, s_dialog_x, s_dialog_y, s_dialog_w, PROPS_HEADER_H,
         0, M3_SURFACE_LOW);

    text(s_dialog_canvas, "PROPERTIES", s_dialog_x + 18, s_dialog_y + 22,
         C_TEXT, ui12);
    icon_center(s_dialog_canvas, AROMA_ICON_CLOSE, s_dialog_x + s_dialog_w - 20,
                s_dialog_y + 20, 14, C_TEXT_DIM);

    int index = s_design_doc.selected;
    if (index < 0 || index >= s_design_doc.node_count)
    {
        text(s_dialog_canvas, "No widget selected", s_dialog_x + 18,
             s_dialog_y + 44, C_TEXT_DIM, ui10);
        text(s_dialog_canvas, "Select a widget in the designer",
             s_dialog_x + 18, s_dialog_y + 60, C_TEXT_FAINT, ui10);
        text(s_dialog_canvas, "Press Escape to close", s_dialog_x + 18,
             s_dialog_y + s_dialog_h - 30, C_TEXT_FAINT, ui10);
        return;
    }

    IdeDesignNode *node = &s_design_doc.nodes[index];
    text(s_dialog_canvas, node->tag, s_dialog_x + 18, s_dialog_y + 44,
         C_TEXT_SOFT, ui10);

    int prop_count = props_count();
    int visible_rows = props_visible_rows();
    int y0 = s_dialog_y + PROPS_HEADER_H;
    int value_w = s_dialog_w - PROPS_VALUE_X - 44;

    for (int i = 0; i < visible_rows; i++)
    {
        int row = s_dialog_prop_scroll + i;
        if (row >= prop_count)
            break;
        int schema_idx = props_schema_at(row);
        if (schema_idx < 0)
            continue;
        const PropSchemaEntry *schema = &k_prop_schema_all[schema_idx];
        const char *cur_val = ide_design_attr(&s_design_doc, index, schema->key);
        if (!cur_val)
            cur_val = "";
        bool editing = s_dialog_prop_edit_row == row;
        bool selected = s_dialog_prop_sel == row;
        int ry = y0 + i * PROPS_ROW_H;

        if (selected)
            fill(s_dialog_canvas, s_dialog_x + 20, ry, s_dialog_w - 40,
                 PROPS_ROW_H - 2, 8, C_SELECT);
        if (editing)
            fill(s_dialog_canvas, s_dialog_x + PROPS_VALUE_X - 6, ry + 1,
                 value_w + 12, PROPS_ROW_H - 4, 3, M3_SURFACE);

        text(s_dialog_canvas, schema->label ? schema->label : schema->key,
             s_dialog_x + 32, ry + 5, selected ? C_TEXT : C_TEXT_SOFT, ui10);
        if (editing)
        {
            char shown[IDE_DESIGN_VALUE_MAX + 4];
            snprintf(shown, sizeof(shown), "%s_", s_dialog_prop_value);
            text_fit(s_dialog_canvas, shown, s_dialog_x + PROPS_VALUE_X,
                     ry + 5, value_w, C_TEXT, ui10);
        }
        else
            text_fit(s_dialog_canvas, cur_val[0] ? cur_val : "-",
                     s_dialog_x + PROPS_VALUE_X, ry + 5, value_w,
                     cur_val[0] ? C_TEXT : C_TEXT_FAINT, ui10);

        int opt_count = 0;
        if (props_options(schema_idx, &opt_count) && opt_count > 0)
            text(s_dialog_canvas, "<  >", s_dialog_x + s_dialog_w - 52,
                 ry + 5, C_TEXT_DIM, ui10);
    }

    if (prop_count > visible_rows)
    {
        int track_h = visible_rows * PROPS_ROW_H;
        int thumb_h = track_h * visible_rows / prop_count;
        if (thumb_h < 12)
            thumb_h = 12;
        int travel = track_h - thumb_h;
        int max_scroll = prop_count - visible_rows;
        int thumb_y = y0 + (max_scroll > 0
                                ? s_dialog_prop_scroll * travel / max_scroll
                                : 0);
        fill(s_dialog_canvas, s_dialog_x + s_dialog_w - 10, thumb_y, 4,
             thumb_h, 2, C_PRIMARY);
    }

    text(s_dialog_canvas,
         s_dialog_prop_edit_row >= 0
             ? "Type a value   Enter: apply   Esc: cancel"
             : "Up/Down: select   Enter/click: edit   Left/Right: options   Esc: close",
         s_dialog_x + 18, s_dialog_y + s_dialog_h - 32, C_TEXT_FAINT, ui10);
    if (s_dialog_error[0])
        text_fit(s_dialog_canvas, s_dialog_error, s_dialog_x + 18,
                 s_dialog_y + s_dialog_h - 16, s_dialog_w - 36, M3_PINK,
                 ui10);
}

static bool wizard_mkdir_p(const char *path)
{
    if (!path || !path[0])
        return false;
    char buffer[PROJECT_PATH_MAX];
    if (snprintf(buffer, sizeof(buffer), "%s", path) >= (int)sizeof(buffer))
        return false;
    for (char *p = buffer + 1; *p; p++)
    {
        if (*p != '/')
            continue;
        *p = '\0';
        if (mkdir(buffer, 0755) != 0 && errno != EEXIST)
            return false;
        *p = '/';
    }
    return mkdir(buffer, 0755) == 0 || errno == EEXIST;
}

static bool wizard_write_file(const char *root, const char *relative,
                              const char *contents)
{
    char path[PROJECT_PATH_MAX];
    if (snprintf(path, sizeof(path), "%s/%s", root, relative) >=
        (int)sizeof(path))
        return false;
    FILE *file = fopen(path, "wb");
    if (!file)
        return false;
    size_t length = strlen(contents);
    bool ok = fwrite(contents, 1, length, file) == length;
    if (fclose(file) != 0)
        ok = false;
    return ok;
}

static void wizard_cmake_identifier(const char *name, char *out,
                                    size_t out_size)
{
    size_t used = 0;
    for (const char *p = name; *p && used + 1 < out_size; p++)
    {
        unsigned char c = (unsigned char)*p;
        if (isalnum(c) || c == '_' || c == '-')
            out[used++] = (char)c;
        else
            out[used++] = '_';
    }
    if (used == 0 && out_size > 1)
        out[used++] = 'a';
    out[used] = '\0';
}

#define WIZARD_THEME_BLOCK \
    "    Theme {\n" \
    "        base: material_black\n" \
    "        primary: #FF64D2FF\n" \
    "        primary_dark: #FF0E7490\n" \
    "        primary_light: #FFA5E8FF\n" \
    "        secondary: #FFC9A7FF\n" \
    "        background: #FF0E1116\n" \
    "        surface: #FF151A21\n" \
    "        text_primary: #FFF2F5F8\n" \
    "        text_secondary: #FFA7B0BA\n" \
    "        border: #FF2C3642\n" \
    "        error: #FFFFB4AB\n" \
    "    }\n"

static void wizard_default_markup(int template_id, const char *title,
                                  char *out, size_t out_size)
{
    if (template_id == 1)
    {
        snprintf(out, out_size,
                 "Window {\n"
                 "    width: 960\n"
                 "    height: 640\n"
                 "    title: \"%s\"\n"
                 WIZARD_THEME_BLOCK
                 "\n"
                 "    Card { x: 0 y: 0 width: 960 height: 640 type: filled color: \"#0E1116\" corner_radius: 0 }\n"
                 "    Card { x: 0 y: 0 width: 240 height: 640 type: filled color: \"#121820\" corner_radius: 0 }\n"
                 "    Card { x: 239 y: 0 width: 1 height: 640 type: filled color: \"#232C36\" corner_radius: 0 }\n"
                 "\n"
                 "    Icon { x: 24 y: 24 size: 20 icon_size: 20 text: \"AROMA_ICON_NOTE\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"Notes\" x: 54 y: 22 size: 22 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Workspace\" x: 54 y: 50 size: 11 color: \"#707B86\" }\n"
                 "    Button { text: \"New note\" x: 20 y: 88 width: 200 height: 42 type: filled size: 14 color: \"#64D2FF\" text_color: \"#0E1116\" on_click: \"new_note\" }\n"
                 "\n"
                 "    Label { text: \"LIBRARY\" x: 24 y: 152 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 16 y: 174 width: 208 height: 38 type: filled color: \"#17333F\" corner_radius: 10 }\n"
                 "    Icon { x: 32 y: 186 size: 16 icon_size: 16 text: \"AROMA_ICON_NOTE\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"All notes\" x: 58 y: 184 size: 12 color: \"#EAF8FF\" }\n"
                 "    Icon { x: 32 y: 224 size: 16 icon_size: 16 text: \"AROMA_ICON_STAR\" color: \"#707B86\" }\n"
                 "    Label { text: \"Favorites\" x: 58 y: 222 size: 12 color: \"#A7B0BA\" }\n"
                 "    Icon { x: 32 y: 260 size: 16 icon_size: 16 text: \"AROMA_ICON_ARCHIVE\" color: \"#707B86\" }\n"
                 "    Label { text: \"Archive\" x: 58 y: 258 size: 12 color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Label { text: \"TAGS\" x: 24 y: 310 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 24 y: 338 width: 8 height: 8 type: filled color: \"#64D2FF\" corner_radius: 4 }\n"
                 "    Label { text: \"Work\" x: 40 y: 334 size: 12 color: \"#A7B0BA\" }\n"
                 "    Card { x: 24 y: 370 width: 8 height: 8 type: filled color: \"#C9A7FF\" corner_radius: 4 }\n"
                 "    Label { text: \"Personal\" x: 40 y: 366 size: 12 color: \"#A7B0BA\" }\n"
                 "    Card { x: 24 y: 402 width: 8 height: 8 type: filled color: \"#7BE0B0\" corner_radius: 4 }\n"
                 "    Label { text: \"Ideas\" x: 40 y: 398 size: 12 color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Label { text: \"WEEKLY ACTIVITY\" x: 24 y: 448 size: 10 color: \"#707B86\" }\n"
                 "    Chart { x: 20 y: 472 width: 200 height: 96 type: \"bar\" series: \"2,4,3,6,4,7,5\" line_color: \"#64D2FF\" bar_gap: 8 grid: 0 frame: 0 pad_left: 0 pad_top: 0 pad_right: 0 pad_bottom: 0 size: 9 }\n"
                 "    Label { text: \"12 notes · 3 shared\" x: 24 y: 582 size: 10 color: \"#707B86\" }\n"
                 "    Label { id: \"status\" text: \"Ready\" x: 24 y: 610 size: 10 color: \"#707B86\" }\n"
                 "\n"
                 "    Label { text: \"All notes\" x: 272 y: 30 size: 28 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"12 notes · Updated just now\" x: 272 y: 68 size: 11 color: \"#707B86\" }\n"
                 "    Card { x: 640 y: 28 width: 236 height: 38 type: filled color: \"#1A222C\" corner_radius: 19 }\n"
                 "    Icon { x: 656 y: 40 size: 14 icon_size: 14 text: \"AROMA_ICON_SEARCH\" color: \"#707B86\" }\n"
                 "    Label { text: \"Search notes\" x: 678 y: 38 size: 11 color: \"#707B86\" }\n"
                 "    IconButton { x: 888 y: 28 size: 38 icon_size: 16 icon: \"AROMA_ICON_TUNE\" variant: filled color: \"#1A222C\" icon_color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Card { x: 272 y: 112 width: 656 height: 132 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Card { x: 272 y: 124 width: 4 height: 108 type: filled color: \"#64D2FF\" corner_radius: 2 }\n"
                 "    Label { text: \"Design review notes\" x: 296 y: 132 size: 18 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"The new dashboard direction is ready for review.\" x: 296 y: 164 size: 12 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"Focus on the chart hierarchy and sidebar rhythm.\" x: 296 y: 184 size: 12 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"Updated 12 min ago\" x: 296 y: 214 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 784 y: 132 width: 112 height: 24 type: filled color: \"#17333F\" corner_radius: 12 }\n"
                 "    Label { text: \"Product\" x: 802 y: 137 size: 10 color: \"#64D2FF\" }\n"
                 "\n"
                 "    Card { x: 272 y: 264 width: 320 height: 130 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Weekly planning\" x: 292 y: 282 size: 16 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Priorities for the week and open decisions.\" x: 292 y: 310 size: 11 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"Mon · 4 min read\" x: 292 y: 360 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 512 y: 282 width: 60 height: 22 type: filled color: \"#2A2233\" corner_radius: 11 }\n"
                 "    Label { text: \"Work\" x: 526 y: 287 size: 9 color: \"#C9A7FF\" }\n"
                 "\n"
                 "    Card { x: 608 y: 264 width: 320 height: 130 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Product ideas\" x: 628 y: 282 size: 16 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Small experiments worth testing next sprint.\" x: 628 y: 310 size: 11 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"Sun · 2 min read\" x: 628 y: 360 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 848 y: 282 width: 60 height: 22 type: filled color: \"#17332B\" corner_radius: 11 }\n"
                 "    Label { text: \"Ideas\" x: 860 y: 287 size: 9 color: \"#7BE0B0\" }\n"
                 "\n"
                 "    Card { x: 272 y: 410 width: 320 height: 130 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Reading list\" x: 292 y: 428 size: 16 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Design systems, motion and type references.\" x: 292 y: 456 size: 11 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"Sat · 6 min read\" x: 292 y: 506 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 492 y: 428 width: 80 height: 22 type: filled color: \"#2A2233\" corner_radius: 11 }\n"
                 "    Label { text: \"Personal\" x: 504 y: 433 size: 9 color: \"#C9A7FF\" }\n"
                 "\n"
                 "    Card { x: 608 y: 410 width: 320 height: 130 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Meeting notes\" x: 628 y: 428 size: 16 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Decisions from the weekly design sync.\" x: 628 y: 456 size: 11 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"Fri · 3 min read\" x: 628 y: 506 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 848 y: 428 width: 60 height: 22 type: filled color: \"#2A2233\" corner_radius: 11 }\n"
                 "    Label { text: \"Work\" x: 862 y: 433 size: 9 color: \"#C9A7FF\" }\n"
                 "\n"
                 "    Label { text: \"Showing 4 of 12 notes\" x: 272 y: 566 size: 10 color: \"#707B86\" }\n"
                 "}\n",
                 title);
        return;
    }
    if (template_id == 2)
    {
        snprintf(out, out_size,
                 "Window {\n"
                 "    width: 1000\n"
                 "    height: 700\n"
                 "    title: \"%s\"\n"
                 WIZARD_THEME_BLOCK
                 "\n"
                 "    Card { x: 0 y: 0 width: 1000 height: 700 type: filled color: \"#0E1116\" corner_radius: 0 }\n"
                 "    Card { x: 0 y: 0 width: 232 height: 700 type: filled color: \"#121820\" corner_radius: 0 }\n"
                 "    Card { x: 231 y: 0 width: 1 height: 700 type: filled color: \"#232C36\" corner_radius: 0 }\n"
                 "\n"
                 "    Icon { x: 24 y: 24 size: 20 icon_size: 20 text: \"AROMA_ICON_DASHBOARD\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"Nova\" x: 54 y: 22 size: 22 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Analytics\" x: 54 y: 50 size: 11 color: \"#707B86\" }\n"
                 "\n"
                 "    Label { text: \"MENU\" x: 24 y: 96 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 16 y: 120 width: 200 height: 40 type: filled color: \"#17333F\" corner_radius: 12 }\n"
                 "    Icon { x: 32 y: 132 size: 16 icon_size: 16 text: \"AROMA_ICON_DASHBOARD\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"Overview\" x: 58 y: 130 size: 12 color: \"#EAF8FF\" }\n"
                 "    Icon { x: 32 y: 174 size: 16 icon_size: 16 text: \"AROMA_ICON_MULTILINE_CHART\" color: \"#707B86\" }\n"
                 "    Label { text: \"Reports\" x: 58 y: 172 size: 12 color: \"#A7B0BA\" }\n"
                 "    Icon { x: 32 y: 210 size: 16 icon_size: 16 text: \"AROMA_ICON_GROUP\" color: \"#707B86\" }\n"
                 "    Label { text: \"Customers\" x: 58 y: 208 size: 12 color: \"#A7B0BA\" }\n"
                 "    Icon { x: 32 y: 246 size: 16 icon_size: 16 text: \"AROMA_ICON_SETTINGS\" color: \"#707B86\" }\n"
                 "    Label { text: \"Settings\" x: 58 y: 244 size: 12 color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Label { text: \"WEEKLY ACTIVITY\" x: 24 y: 310 size: 10 color: \"#707B86\" }\n"
                 "    Chart { x: 20 y: 334 width: 192 height: 92 type: \"bar\" series: \"18,24,20,32,28,40,36\" line_color: \"#64D2FF\" bar_gap: 8 grid: 0 frame: 0 pad_left: 0 pad_top: 0 pad_right: 0 pad_bottom: 0 size: 9 }\n"
                 "    Label { text: \"12%% more than last week\" x: 24 y: 434 size: 10 color: \"#7BE0B0\" }\n"
                 "\n"
                 "    Card { x: 16 y: 596 width: 200 height: 72 type: filled color: \"#1A222C\" corner_radius: 14 }\n"
                 "    Card { x: 32 y: 612 width: 32 height: 32 type: filled color: \"#64D2FF\" corner_radius: 16 }\n"
                 "    Label { text: \"A\" x: 43 y: 619 size: 14 color: \"#0E1116\" }\n"
                 "    Label { text: \"Ava Chen\" x: 76 y: 612 size: 12 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Admin\" x: 76 y: 630 size: 10 color: \"#707B86\" }\n"
                 "\n"
                 "    Label { text: \"Overview\" x: 272 y: 30 size: 28 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Welcome back, Ava. Here's your weekly summary.\" x: 272 y: 68 size: 11 color: \"#A7B0BA\" }\n"
                 "    Card { x: 700 y: 28 width: 196 height: 36 type: filled color: \"#1A222C\" corner_radius: 18 }\n"
                 "    Icon { x: 716 y: 40 size: 14 icon_size: 14 text: \"AROMA_ICON_SEARCH\" color: \"#707B86\" }\n"
                 "    Label { text: \"Search\" x: 738 y: 38 size: 11 color: \"#707B86\" }\n"
                 "    IconButton { x: 912 y: 28 size: 36 icon_size: 16 icon: \"AROMA_ICON_NOTIFICATIONS\" variant: filled color: \"#1A222C\" icon_color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Card { x: 272 y: 112 width: 216 height: 112 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Revenue\" x: 292 y: 128 size: 11 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"$48.2k\" x: 292 y: 150 size: 24 color: \"#F2F5F8\" }\n"
                 "    Icon { x: 292 y: 188 size: 12 icon_size: 12 text: \"AROMA_ICON_TRENDING_UP\" color: \"#7BE0B0\" }\n"
                 "    Label { text: \"+12.4%% vs last week\" x: 310 y: 186 size: 10 color: \"#7BE0B0\" }\n"
                 "    Chart { x: 404 y: 136 width: 64 height: 64 type: \"bar\" series: \"4,6,5,8,7,10,12\" line_color: \"#64D2FF\" line_thickness: 2 grid: 0 frame: 0 pad_left: 0 pad_top: 0 pad_right: 0 pad_bottom: 0 }\n"
                 "\n"
                 "    Card { x: 504 y: 112 width: 216 height: 112 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Active users\" x: 524 y: 128 size: 11 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"12,480\" x: 524 y: 150 size: 24 color: \"#F2F5F8\" }\n"
                 "    Icon { x: 524 y: 188 size: 12 icon_size: 12 text: \"AROMA_ICON_TRENDING_UP\" color: \"#7BE0B0\" }\n"
                 "    Label { text: \"+8.1%% vs last week\" x: 542 y: 186 size: 10 color: \"#7BE0B0\" }\n"
                 "    Chart { x: 636 y: 136 width: 64 height: 64 type: \"bar\" series: \"8,9,9,11,10,12,13\" line_color: \"#C9A7FF\" line_thickness: 2 grid: 0 frame: 0 pad_left: 0 pad_top: 0 pad_right: 0 pad_bottom: 0 }\n"
                 "\n"
                 "    Card { x: 736 y: 112 width: 216 height: 112 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Conversion\" x: 756 y: 128 size: 11 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"4.8%%\" x: 756 y: 150 size: 24 color: \"#F2F5F8\" }\n"
                 "    Icon { x: 756 y: 188 size: 12 icon_size: 12 text: \"AROMA_ICON_TRENDING_DOWN\" color: \"#FFB86B\" }\n"
                 "    Label { text: \"-0.6%% vs last week\" x: 774 y: 186 size: 10 color: \"#FFB86B\" }\n"
                 "    Chart { x: 868 y: 136 width: 64 height: 64 type: \"bar\" series: \"7,8,7,6,7,5,4\" line_color: \"#FFB86B\" line_thickness: 2 grid: 0 frame: 0 pad_left: 0 pad_top: 0 pad_right: 0 pad_bottom: 0 }\n"
                 "\n"
                 "    Card { x: 272 y: 240 width: 456 height: 296 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Revenue overview\" x: 292 y: 258 size: 16 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Last 8 weeks\" x: 292 y: 282 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 592 y: 262 width: 8 height: 8 type: filled color: \"#64D2FF\" corner_radius: 4 }\n"
                 "    Label { text: \"Revenue\" x: 606 y: 258 size: 10 color: \"#A7B0BA\" }\n"
                 "    Card { x: 672 y: 262 width: 8 height: 8 type: filled color: \"#C9A7FF\" corner_radius: 4 }\n"
                 "    Label { text: \"Expenses\" x: 686 y: 258 size: 10 color: \"#A7B0BA\" }\n"
                 "    Chart { x: 292 y: 306 width: 416 height: 208 type: \"line\" series: \"28,34,31,42,39,48,45,56; 18,22,20,27,24,30,29,34\" series_colors: \"#64D2FF,#C9A7FF\" x_labels: \"W1,W2,W3,W4,W5,W6,W7,W8\" y_labels: \"0,20,40,60\" y_min: 0 y_max: 60 grid: 1 frame: 0 grid_color: \"#232C36\" text_color: \"#707B86\" line_thickness: 2 pad_left: 32 pad_top: 8 pad_right: 8 pad_bottom: 22 size: 9 }\n"
                 "\n"
                 "    Card { x: 744 y: 240 width: 208 height: 296 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Traffic\" x: 764 y: 258 size: 16 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Sessions by channel\" x: 764 y: 282 size: 10 color: \"#707B86\" }\n"
                 "    Chart { x: 764 y: 306 width: 168 height: 150 type: \"bar\" series: \"42,31,18,9\" line_color: \"#64D2FF\" bar_gap: 10 y_min: 0 y_max: 50 grid: 0 frame: 0 pad_left: 8 pad_top: 8 pad_right: 8 pad_bottom: 28 text_color: \"#707B86\" size: 8 }\n"
                 "    Label { text: \"8,420 sessions\" x: 764 y: 466 size: 10 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"+6.2%% this week\" x: 764 y: 484 size: 10 color: \"#7BE0B0\" }\n"
                 "    Label { text: \"Direct 42%% · Search 31%%\" x: 764 y: 506 size: 9 color: \"#707B86\" }\n"
                 "    Label { text: \"Social 18%% · Email 9%%\" x: 764 y: 524 size: 9 color: \"#707B86\" }\n"
                 "\n"
                 "    Card { x: 272 y: 552 width: 680 height: 116 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Recent activity\" x: 292 y: 568 size: 14 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"View all\" x: 888 y: 568 size: 10 color: \"#64D2FF\" }\n"
                 "    Card { x: 292 y: 592 width: 28 height: 28 type: filled color: \"#17333F\" corner_radius: 14 }\n"
                 "    Icon { x: 300 y: 600 size: 12 icon_size: 12 text: \"AROMA_ICON_PAYMENT\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"New subscription\" x: 330 y: 590 size: 11 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Pro plan · Today\" x: 330 y: 606 size: 9 color: \"#707B86\" }\n"
                 "    Label { text: \"+$24.00\" x: 880 y: 592 size: 11 color: \"#7BE0B0\" }\n"
                 "    Card { x: 292 y: 624 width: 28 height: 28 type: filled color: \"#2A2233\" corner_radius: 14 }\n"
                 "    Icon { x: 300 y: 632 size: 12 icon_size: 12 text: \"AROMA_ICON_SHOPPING_CART\" color: \"#C9A7FF\" }\n"
                 "    Label { text: \"Team workspace\" x: 330 y: 622 size: 11 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"5 seats · Yesterday\" x: 330 y: 638 size: 9 color: \"#707B86\" }\n"
                 "    Label { text: \"+$120.00\" x: 880 y: 624 size: 11 color: \"#7BE0B0\" }\n"
                 "}\n",
                 title);
        return;
    }
    if (template_id == 3)
    {
        snprintf(out, out_size,
                 "Window {\n"
                 "    width: 960\n"
                 "    height: 640\n"
                 "    title: \"%s\"\n"
                 WIZARD_THEME_BLOCK
                 "\n"
                 "    Card { x: 0 y: 0 width: 960 height: 640 type: filled color: \"#0E1116\" corner_radius: 0 }\n"
                 "    Card { x: 0 y: 0 width: 240 height: 640 type: filled color: \"#121820\" corner_radius: 0 }\n"
                 "    Card { x: 239 y: 0 width: 1 height: 640 type: filled color: \"#232C36\" corner_radius: 0 }\n"
                 "\n"
                 "    Icon { x: 24 y: 24 size: 20 icon_size: 20 text: \"AROMA_ICON_SETTINGS\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"Settings\" x: 54 y: 22 size: 22 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Preferences\" x: 54 y: 50 size: 11 color: \"#707B86\" }\n"
                 "\n"
                 "    Label { text: \"PREFERENCES\" x: 24 y: 96 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 16 y: 120 width: 208 height: 38 type: filled color: \"#17333F\" corner_radius: 10 }\n"
                 "    Icon { x: 32 y: 132 size: 16 icon_size: 16 text: \"AROMA_ICON_TUNE\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"General\" x: 58 y: 130 size: 12 color: \"#EAF8FF\" }\n"
                 "    Icon { x: 32 y: 174 size: 16 icon_size: 16 text: \"AROMA_ICON_PALETTE\" color: \"#707B86\" }\n"
                 "    Label { text: \"Appearance\" x: 58 y: 172 size: 12 color: \"#A7B0BA\" }\n"
                 "    Icon { x: 32 y: 210 size: 16 icon_size: 16 text: \"AROMA_ICON_NOTIFICATIONS\" color: \"#707B86\" }\n"
                 "    Label { text: \"Notifications\" x: 58 y: 208 size: 12 color: \"#A7B0BA\" }\n"
                 "    Icon { x: 32 y: 246 size: 16 icon_size: 16 text: \"AROMA_ICON_LOCK\" color: \"#707B86\" }\n"
                 "    Label { text: \"Privacy\" x: 58 y: 244 size: 12 color: \"#A7B0BA\" }\n"
                 "    Icon { x: 32 y: 282 size: 16 icon_size: 16 text: \"AROMA_ICON_STORAGE\" color: \"#707B86\" }\n"
                 "    Label { text: \"Storage\" x: 58 y: 280 size: 12 color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Label { text: \"STORAGE\" x: 24 y: 340 size: 10 color: \"#707B86\" }\n"
                 "    Label { text: \"64.2 GB of 128 GB\" x: 24 y: 360 size: 11 color: \"#A7B0BA\" }\n"
                 "    Card { x: 24 y: 384 width: 192 height: 8 type: filled color: \"#232C36\" corner_radius: 4 }\n"
                 "    Card { x: 24 y: 384 width: 96 height: 8 type: filled color: \"#64D2FF\" corner_radius: 4 }\n"
                 "    Label { text: \"50%% used\" x: 24 y: 400 size: 9 color: \"#707B86\" }\n"
                 "\n"
                 "    Label { text: \"General\" x: 272 y: 30 size: 28 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Manage how Aroma behaves on this device.\" x: 272 y: 68 size: 11 color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Card { x: 272 y: 104 width: 656 height: 76 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Icon { x: 292 y: 130 size: 18 icon_size: 18 text: \"AROMA_ICON_POWER_SETTINGS_NEW\" color: \"#64D2FF\" }\n"
                 "    Label { text: \"Launch at login\" x: 322 y: 118 size: 13 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Start Aroma when you sign in.\" x: 322 y: 140 size: 10 color: \"#707B86\" }\n"
                 "    Button { text: \"On\" x: 816 y: 126 width: 88 height: 34 type: filled size: 12 color: \"#64D2FF\" text_color: \"#0E1116\" }\n"
                 "\n"
                 "    Card { x: 272 y: 192 width: 656 height: 76 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Icon { x: 292 y: 218 size: 18 icon_size: 18 text: \"AROMA_ICON_UPDATE\" color: \"#C9A7FF\" }\n"
                 "    Label { text: \"Automatic updates\" x: 322 y: 206 size: 13 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"Install updates in the background.\" x: 322 y: 228 size: 10 color: \"#707B86\" }\n"
                 "    Button { text: \"Off\" x: 816 y: 214 width: 88 height: 34 type: filled size: 12 color: \"#1A222C\" text_color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Card { x: 272 y: 280 width: 656 height: 76 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Icon { x: 292 y: 306 size: 18 icon_size: 18 text: \"AROMA_ICON_LANGUAGE\" color: \"#7BE0B0\" }\n"
                 "    Label { text: \"Language\" x: 322 y: 294 size: 13 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"English (United States)\" x: 322 y: 316 size: 10 color: \"#707B86\" }\n"
                 "    Button { text: \"Change\" x: 796 y: 302 width: 108 height: 34 type: filled size: 12 color: \"#1A222C\" text_color: \"#A7B0BA\" }\n"
                 "\n"
                 "    Card { x: 272 y: 368 width: 656 height: 200 type: filled color: \"#151A21\" corner_radius: 16 }\n"
                 "    Label { text: \"Storage\" x: 292 y: 386 size: 16 color: \"#F2F5F8\" }\n"
                 "    Label { text: \"64.2 GB of 128 GB used\" x: 292 y: 410 size: 10 color: \"#707B86\" }\n"
                 "    Card { x: 292 y: 434 width: 616 height: 10 type: filled color: \"#232C36\" corner_radius: 5 }\n"
                 "    Card { x: 292 y: 434 width: 308 height: 10 type: filled color: \"#64D2FF\" corner_radius: 5 }\n"
                 "    Chart { x: 292 y: 460 width: 280 height: 92 type: \"bar\" series: \"42,28,18\" line_color: \"#64D2FF\" bar_gap: 12 x_labels: \"Apps,Media,Docs\" y_min: 0 y_max: 50 grid: 0 frame: 0 pad_left: 8 pad_top: 4 pad_right: 8 pad_bottom: 24 text_color: \"#707B86\" size: 9 }\n"
                 "    Card { x: 600 y: 468 width: 8 height: 8 type: filled color: \"#64D2FF\" corner_radius: 4 }\n"
                 "    Label { text: \"Apps 42 GB\" x: 614 y: 464 size: 10 color: \"#A7B0BA\" }\n"
                 "    Card { x: 600 y: 492 width: 8 height: 8 type: filled color: \"#64D2FF\" corner_radius: 4 }\n"
                 "    Label { text: \"Media 28 GB\" x: 614 y: 488 size: 10 color: \"#A7B0BA\" }\n"
                 "    Card { x: 600 y: 516 width: 8 height: 8 type: filled color: \"#64D2FF\" corner_radius: 4 }\n"
                 "    Label { text: \"Docs 18 GB\" x: 614 y: 512 size: 10 color: \"#A7B0BA\" }\n"
                 "    Label { text: \"Manage storage\" x: 760 y: 532 size: 10 color: \"#64D2FF\" }\n"
                 "\n"
                 "    Label { id: \"status\" text: \"Settings are saved automatically\" x: 272 y: 596 size: 10 color: \"#707B86\" }\n"
                 "}\n",
                 title);
        return;
    }
    snprintf(out, out_size,
             "Window {\n"
             "    width: 900\n"
             "    height: 620\n"
             "    title: \"%s\"\n"
             WIZARD_THEME_BLOCK
             "\n"
             "    Card { x: 0 y: 0 width: 900 height: 620 type: filled color: \"#0E1116\" corner_radius: 0 }\n"
             "    Card { x: 0 y: 0 width: 900 height: 64 type: filled color: \"#121820\" corner_radius: 0 }\n"
             "    Icon { x: 24 y: 22 size: 20 icon_size: 20 text: \"AROMA_ICON_WIDGETS\" color: \"#64D2FF\" }\n"
             "    Label { text: \"%s\" x: 54 y: 20 size: 20 color: \"#F2F5F8\" }\n"
             "    Label { text: \"AromaUI\" x: 800 y: 24 size: 11 color: \"#707B86\" }\n"
             "\n"
             "    Card { x: 40 y: 104 width: 820 height: 360 type: filled color: \"#151A21\" corner_radius: 20 }\n"
             "    Label { text: \"Build something great\" x: 72 y: 152 size: 32 color: \"#F2F5F8\" }\n"
             "    Label { text: \"A clean AromaUI starter with a hero, a call to action,\" x: 72 y: 204 size: 13 color: \"#A7B0BA\" }\n"
             "    Label { text: \"and a live status label.\" x: 72 y: 224 size: 13 color: \"#A7B0BA\" }\n"
             "    Button { text: \"Get started\" x: 72 y: 268 width: 160 height: 44 type: filled size: 14 color: \"#64D2FF\" text_color: \"#0E1116\" }\n"
             "    Card { x: 72 y: 336 width: 756 height: 100 type: filled color: \"#1A222C\" corner_radius: 12 }\n"
             "    Label { text: \"ui/app.aroma\" x: 92 y: 352 size: 12 color: \"#64D2FF\" }\n"
             "    Label { text: \"Window { Card { ... } }\" x: 92 y: 376 size: 11 color: \"#A7B0BA\" }\n"
             "    Label { id: \"status\" text: \"Ready\" x: 40 y: 520 size: 11 color: \"#707B86\" }\n"
             "    Label { text: \"Edit the markup, drop widgets from the palette, or wire a callback in main.c.\" x: 40 y: 548 size: 10 color: \"#707B86\" }\n"
             "}\n",
             title, title);
}

static void wizard_template_size(int template_id, int *width, int *height)
{
    if (template_id == 2)
    {
        *width = 1000;
        *height = 700;
    }
    else if (template_id == 1 || template_id == 3)
    {
        *width = 960;
        *height = 640;
    }
    else
    {
        *width = 900;
        *height = 620;
    }
}

static void wizard_default_main(char *out, size_t out_size)
{
    snprintf(out, out_size,
             "#define _DEFAULT_SOURCE\n"
             "#include <aroma.h>\n"
             "#include <aroma_incense_loader.h>\n"
             "#include <stdbool.h>\n"
             "#include <unistd.h>\n"
             "#include <stdio.h>\n"
             "\n"
             "static const int g_text_sizes[] = {9, 10, 11, 12, 13, 14, 16, 18, 20, 22, 24, 28, 32};\n"
             "static AromaFont *g_text_fonts[sizeof(g_text_sizes) / sizeof(g_text_sizes[0])];\n"
             "static const int g_icon_sizes[] = {12, 14, 16, 18, 20, 24, 28, 32};\n"
             "static AromaFont *g_icon_fonts[sizeof(g_icon_sizes) / sizeof(g_icon_sizes[0])];\n"
             "static AromaFont *g_font;\n"
             "static AromaFont *g_icon_font;\n"
             "static IncenseRegistry *g_registry;\n"
             "\n"
             "static void new_note(void *user_data)\n"
             "{\n"
             "    (void)user_data;\n"
             "    AromaNode *status = g_registry ? IncenseFindWidgetQuiet(g_registry, \"status\") : NULL;\n"
             "    if (status)\n"
             "        aroma_label_set_text(status, \"New note added\");\n"
             "}\n"
             "\n"
             "static bool create_fonts(void)\n"
             "{\n"
             "    for (size_t i = 0; i < sizeof(g_text_sizes) / sizeof(g_text_sizes[0]); i++)\n"
             "    {\n"
             "        g_text_fonts[i] = aroma_font_create_from_memory(aroma_ubuntu_ttf, aroma_ubuntu_ttf_len, g_text_sizes[i]);\n"
             "        if (!g_text_fonts[i])\n"
             "            return false;\n"
             "        IncenseRegisterFontSize(g_text_sizes[i], g_text_fonts[i]);\n"
             "    }\n"
             "    for (size_t i = 0; i < sizeof(g_icon_sizes) / sizeof(g_icon_sizes[0]); i++)\n"
             "    {\n"
             "        g_icon_fonts[i] = aroma_font_create_from_memory(icon_ttf, icon_ttf_len, g_icon_sizes[i]);\n"
             "        if (!g_icon_fonts[i])\n"
             "            return false;\n"
             "        IncenseRegisterIconFontSize(g_icon_sizes[i], g_icon_fonts[i]);\n"
             "    }\n"
             "    g_font = g_text_fonts[6];\n"
             "    g_icon_font = g_icon_fonts[5];\n"
             "    return true;\n"
             "}\n"
             "\n"
             "static void destroy_fonts(void)\n"
             "{\n"
             "    for (size_t i = 0; i < sizeof(g_text_fonts) / sizeof(g_text_fonts[0]); i++)\n"
             "        aroma_font_destroy(g_text_fonts[i]);\n"
             "    for (size_t i = 0; i < sizeof(g_icon_fonts) / sizeof(g_icon_fonts[0]); i++)\n"
             "        aroma_font_destroy(g_icon_fonts[i]);\n"
             "}\n"
             "\n"
             "int main(void)\n"
             "{\n"
             "    aroma_ui_init();\n"
             "\n"
             "    if (!create_fonts())\n"
             "    {\n"
             "        destroy_fonts();\n"
             "        return 1;\n"
             "    }\n"
             "\n"
             "    IncenseRegisterCallback(\"new_note\", INCENSE_CALLBACK_VOID_PTR, new_note, NULL);\n"
             "    AromaWindow *window = IncenseLoadFileEx(\"ui/app.aroma\", g_font, g_icon_font, &g_registry);\n"
             "    if (!window)\n"
             "    {\n"
             "        int count = 0;\n"
             "        const IncenseError *errors = IncenseGetErrors(&count);\n"
             "        for (int i = 0; i < count; i++)\n"
             "            fprintf(stderr, \"line %%d: %%s\\n\", errors[i].line, errors[i].message);\n"
             "        destroy_fonts();\n"
             "        return 1;\n"
             "    }\n"
             "\n"
             "    while (aroma_ui_is_running())\n"
             "    {\n"
             "        aroma_ui_process_events();\n"
             "        aroma_ui_render(window);\n"
             "        usleep(16000);\n"
             "    }\n"
             "\n"
             "    IncenseFreeRegistry(g_registry);\n"
             "    destroy_fonts();\n"
             "    aroma_ui_destroy_window(window);\n"
             "    aroma_ui_shutdown();\n"
             "    return 0;\n"
             "}\n");
}

static const char *const k_wizard_template_titles[WIZ_TEMPLATE_COUNT] = {
    "Empty canvas", "Notes app", "Dashboard", "Settings"};
static const char *const k_wizard_template_descriptions[WIZ_TEMPLATE_COUNT] = {
    "A clean starter with a hero, code hint and status label.",
    "Sidebar, note cards, tags and a weekly activity chart.",
    "Metric cards, revenue charts and a navigation sidebar.",
    "Preference rows, a navigation sidebar and a storage chart."};
typedef struct WizardExampleMeta
{
    const char *dir;
    const char *title;
    const char *description;
} WizardExampleMeta;

static const WizardExampleMeta k_wizard_example_meta[] = {
    {"01_hello_world", "Hello World",
     "A minimal window with a label, a button and a live counter."},
    {"02_buttons", "Buttons",
     "Filled, outlined, text and icon button variants."},
    {"03_form_inputs", "Form Inputs",
     "Text fields, checkboxes, dropdowns and sliders."},
    {"04_layout", "Layout",
     "Flex layouts, spacing and responsive containers."},
    {"05_navigation", "Navigation",
     "Sidebar, tabs and drawer navigation patterns."},
    {"06_feedback", "Feedback",
     "Dialogs, snackbars, progress and loading states."},
    {"07_lists_tables", "Lists & Tables",
     "Scrollable lists, tables and structured content."},
    {"08_theming", "Theming",
     "Light and dark themes with live color tokens."},
    {"09_animation", "Animation",
     "Animated transitions, easing curves and timers."},
    {"10_datetime", "Date & Time",
     "Calendars, date pickers and time pickers."},
    {"11_3d_viewer", "3D Viewer",
     "A 3D model viewer with orbit-style controls."},
    {"12_incense", "Incense",
     "Declarative markup with callbacks and state."},
    {"13_gestures", "Gestures",
     "Tap, drag, swipe and pinch gesture handling."},
    {"14_video", "Video",
     "Video playback with a custom transport bar."},
    {"15_webview", "WebView",
     "Embedded HTML and CSS rendered by the WebView."},
    {"16_loud_dashboard", "Loud Dashboard",
     "A full analytics dashboard with charts and tables."},
    {"17_travel_dashboard", "Travel Dashboard",
     "A travel dashboard with maps, media and cards."},
    {"18_fitness_dashboard", "Fitness Dashboard",
     "A fitness dashboard with gauges and daily stats."},
};

static const WizardExampleMeta *wizard_example_meta_for(const char *dir)
{
    if (!dir)
        return NULL;
    for (size_t i = 0; i < sizeof(k_wizard_example_meta) /
                               sizeof(k_wizard_example_meta[0]); i++)
    {
        if (strcmp(k_wizard_example_meta[i].dir, dir) == 0)
            return &k_wizard_example_meta[i];
    }
    return NULL;
}

static void wizard_example_derive_title(const char *dir, char *out,
                                        size_t out_size)
{
    if (!out || out_size == 0)
        return;
    out[0] = '\0';
    if (!dir)
        return;
    const char *p = dir;
    while (isdigit((unsigned char)*p))
        p++;
    if (*p == '_')
        p++;
    bool capitalize = true;
    size_t used = 0;
    while (*p && used + 1 < out_size)
    {
        if (*p == '_')
        {
            if (used > 0 && out[used - 1] != ' ')
                out[used++] = ' ';
            capitalize = true;
        }
        else
        {
            char c = *p;
            if (capitalize)
                c = (char)toupper((unsigned char)c);
            out[used++] = c;
            capitalize = false;
        }
        p++;
    }
    out[used] = '\0';
    if (out[0] == '3' && out[1] == 'd')
        out[1] = 'D';
}

static void wizard_scan_examples(void)
{
    s_wizard_example_count = 0;
    char root[PROJECT_PATH_MAX];
    if (snprintf(root, sizeof(root), "%s/examples", AROMA_IDE_SDK_ROOT) >=
        (int)sizeof(root))
        return;
    DIR *directory = opendir(root);
    if (!directory)
        return;

    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL &&
           s_wizard_example_count < WIZ_MAX_EXAMPLES)
    {
        if (!isdigit((unsigned char)entry->d_name[0]))
            continue;
        if (strncmp(entry->d_name, "19_ide", 6) == 0)
            continue;
        char main_path[PROJECT_PATH_MAX];
        if (snprintf(main_path, sizeof(main_path), "%s/%s/src/main.c", root,
                     entry->d_name) >= (int)sizeof(main_path))
            continue;
        if (access(main_path, R_OK) != 0)
            continue;
        char cmake_path[PROJECT_PATH_MAX];
        if (snprintf(cmake_path, sizeof(cmake_path), "%s/%s/CMakeLists.txt",
                     root, entry->d_name) >= (int)sizeof(cmake_path))
            continue;
        if (access(cmake_path, R_OK) != 0)
            continue;

        WizardExample *example = &s_wizard_examples[s_wizard_example_count++];
        snprintf(example->dir, sizeof(example->dir), "%s", entry->d_name);
        const WizardExampleMeta *meta = wizard_example_meta_for(entry->d_name);
        if (meta)
        {
            snprintf(example->title, sizeof(example->title), "%s", meta->title);
            snprintf(example->description, sizeof(example->description), "%s",
                     meta->description);
        }
        else
        {
            wizard_example_derive_title(entry->d_name, example->title,
                                        sizeof(example->title));
            snprintf(example->description, sizeof(example->description),
                     "A complete AromaUI example project.");
        }
    }
    closedir(directory);

    for (int i = 1; i < s_wizard_example_count; i++)
    {
        WizardExample value = s_wizard_examples[i];
        int j = i - 1;
        while (j >= 0 &&
               strcmp(s_wizard_examples[j].dir, value.dir) > 0)
        {
            s_wizard_examples[j + 1] = s_wizard_examples[j];
            j--;
        }
        s_wizard_examples[j + 1] = value;
    }
}

static void wizard_preview_path_for(const char *name, char *out,
                                    size_t out_size)
{
    if (!out || out_size == 0)
        return;
    out[0] = '\0';
    if (!name || !name[0])
        return;
    char relative[PATH_MAX];
    if (snprintf(relative, sizeof(relative), "previews/%s.png", name) >=
        (int)sizeof(relative))
        return;
    ide_asset_path(relative, out, out_size);
}

static void wizard_example_preview_path(const WizardExample *example, char *out,
                                        size_t out_size)
{
    wizard_preview_path_for(example ? example->dir : "", out, out_size);
}

static void wizard_template_preview_path(int index, char *out, size_t out_size)
{
    char name[32];
    snprintf(name, sizeof(name), "template_%d", index);
    wizard_preview_path_for(name, out, out_size);
}

static float wizard_preview_aspect(const char *path)
{
    if (!path || !path[0])
        return 1.6f;
    FILE *file = fopen(path, "rb");
    if (!file)
        return 1.6f;
    unsigned char header[24];
    size_t got = fread(header, 1, sizeof(header), file);
    fclose(file);
    if (got != sizeof(header) || header[0] != 0x89 || header[1] != 'P' ||
        header[2] != 'N' || header[3] != 'G')
        return 1.6f;
    unsigned int w = ((unsigned int)header[16] << 24) |
                     ((unsigned int)header[17] << 16) |
                     ((unsigned int)header[18] << 8) | header[19];
    unsigned int h = ((unsigned int)header[20] << 24) |
                     ((unsigned int)header[21] << 16) |
                     ((unsigned int)header[22] << 8) | header[23];
    if (w == 0 || h == 0)
        return 1.6f;
    return (float)w / (float)h;
}

static void wizard_reset_images(void)
{
    s_wizard_preview_image = NULL;
    s_wizard_images_parent = NULL;
    s_wizard_preview_source[0] = '\0';
    for (int i = 0; i < WIZ_MAX_EXAMPLES; i++)
        s_wizard_card_images[i] = NULL;
    for (int i = 0; i < WIZ_TEMPLATE_COUNT; i++)
        s_wizard_template_images[i] = NULL;
}

static void wizard_hide_images(void)
{
    if (s_wizard_images_parent != s_dialog_canvas)
    {
        wizard_reset_images();
        return;
    }
    if (s_wizard_preview_image)
        aroma_node_set_hidden(s_wizard_preview_image, true);
    for (int i = 0; i < WIZ_MAX_EXAMPLES; i++)
        if (s_wizard_card_images[i])
            aroma_node_set_hidden(s_wizard_card_images[i], true);
    for (int i = 0; i < WIZ_TEMPLATE_COUNT; i++)
        if (s_wizard_template_images[i])
            aroma_node_set_hidden(s_wizard_template_images[i], true);
}

static AromaNode *wizard_create_preview_node(const char *path)
{
    if (!s_dialog_canvas || !path || !path[0])
        return NULL;
    AromaNode *node = aroma_image_create(s_dialog_canvas, path, 0, 0, 120, 88);
    if (!node)
        return NULL;
    aroma_node_set_z_index(node, 181);
    aroma_image_set_scale_mode(node, AROMA_IMAGE_SCALE_FIT);
    aroma_image_set_corner_radius(node, 8.0f);
    aroma_node_set_hidden(node, true);
    return node;
}

static void wizard_ensure_images(void)
{
    if (!s_dialog_canvas)
        return;
    if (s_wizard_images_parent != s_dialog_canvas)
    {
        wizard_reset_images();
        s_wizard_images_parent = s_dialog_canvas;
    }

    for (int i = 0; i < s_wizard_example_count; i++)
    {
        if (s_wizard_card_images[i])
            continue;
        char path[PATH_MAX];
        wizard_example_preview_path(&s_wizard_examples[i], path, sizeof(path));
        if (path[0])
            s_wizard_card_images[i] = wizard_create_preview_node(path);
    }
    for (int i = 0; i < WIZ_TEMPLATE_COUNT; i++)
    {
        if (s_wizard_template_images[i])
            continue;
        char path[PATH_MAX];
        wizard_template_preview_path(i, path, sizeof(path));
        if (path[0])
            s_wizard_template_images[i] = wizard_create_preview_node(path);
    }
    if (!s_wizard_preview_image)
    {
        char path[PATH_MAX];
        if (s_wizard_tab == 0)
            wizard_template_preview_path(s_wizard_template, path, sizeof(path));
        else if (s_wizard_example >= 0 &&
                 s_wizard_example < s_wizard_example_count)
            wizard_example_preview_path(&s_wizard_examples[s_wizard_example],
                                        path, sizeof(path));
        else
            path[0] = '\0';
        if (path[0])
        {
            s_wizard_preview_image = wizard_create_preview_node(path);
            if (s_wizard_preview_image)
            {
                aroma_image_set_corner_radius(s_wizard_preview_image, 10.0f);
                snprintf(s_wizard_preview_source, sizeof(s_wizard_preview_source),
                         "%s", path);
            }
        }
    }
}

static void wizard_geometry(void)
{
    int w = win_w - 64;
    int h = win_h - 64;
    if (w > 1120)
        w = 1120;
    if (h > 780)
        h = 780;
    if (w < 900)
        w = win_w - 24;
    if (h < 620)
        h = win_h - 24;
    if (w < 760)
        w = win_w;
    if (h < 520)
        h = win_h;
    s_wiz_w = w;
    s_wiz_h = h;
    s_wiz_x = (win_w - w) / 2;
    s_wiz_y = (win_h - h) / 2;
}

typedef struct WizardLayout
{
    int x, y, w, h;
    int pad;
    int header_h;
    int footer_y;

    int body_x, body_y, body_w, body_h;

    int sidebar_x, sidebar_y, sidebar_w, sidebar_h;
    int sidebar_label_y, list_y, list_h;
    int card_h, gap, card_thumb_w, card_thumb_h;

    int details_x, details_y, details_w, details_h;
    int preview_x, preview_y, preview_w, preview_h;
    int form_y, form_h;

    int name_label_y, name_y, name_h, name_w;
    int path_label_y, path_y, path_h, path_w, browse_x, browse_w;

    int options_y, option_h, option_gap, option_w;
    int summary_y, summary_h;

    int create_x, create_y, create_w, create_h;
    int cancel_x, cancel_y, cancel_w, cancel_h;
    int close_x, close_y, close_w, close_h;

    int icon_x, icon_y, icon_s;
    int title_x, title_y, subtitle_y;
} WizardLayout;

static int wizard_preview_index(void)
{
    if (s_wizard_hover >= 100 &&
        s_wizard_hover < 100 + WIZ_TEMPLATE_COUNT)
        return s_wizard_hover - 100;
    return s_wizard_template;
}

static void wizard_layout(WizardLayout *layout)
{
    if (!layout)
        return;
    memset(layout, 0, sizeof(*layout));
    wizard_geometry();
    layout->x = s_wiz_x;
    layout->y = s_wiz_y;
    layout->w = s_wiz_w;
    layout->h = s_wiz_h;
    layout->pad = 32;
    layout->header_h = 84;
    layout->footer_y = layout->y + layout->h - 72;

    layout->body_x = layout->x + layout->pad;
    layout->body_y = layout->y + layout->header_h;
    layout->body_w = layout->w - layout->pad * 2;
    layout->body_h = layout->footer_y - layout->body_y;
    if (layout->body_h < 300)
        layout->body_h = 300;

    layout->icon_s = 34;
    layout->icon_x = layout->x + layout->pad;
    layout->icon_y = layout->y + 22;
    layout->title_x = layout->icon_x + layout->icon_s + 14;
    layout->title_y = layout->y + 18;
    layout->subtitle_y = layout->y + 45;
    layout->close_w = 30;
    layout->close_h = 30;
    layout->close_x = layout->x + layout->w - layout->pad - layout->close_w;
    layout->close_y = layout->y + 22;

    layout->sidebar_x = layout->body_x;
    layout->sidebar_y = layout->body_y;
    layout->sidebar_w = (int)((float)layout->body_w * 0.36f + 0.5f);
    if (layout->sidebar_w < 280)
        layout->sidebar_w = 280;
    if (layout->sidebar_w > 380)
        layout->sidebar_w = 380;
    if (layout->sidebar_w > layout->body_w - 280)
        layout->sidebar_w = layout->body_w - 280;
    if (layout->sidebar_w < 220)
        layout->sidebar_w = 220;
    layout->sidebar_h = layout->body_h;

    layout->sidebar_label_y = layout->body_y + 1;
    layout->list_y = layout->body_y + 26;
    layout->list_h = layout->body_y + layout->body_h - layout->list_y - 8;
    if (layout->list_h < 80)
        layout->list_h = 80;
    layout->gap = 10;
    int available = layout->list_h - layout->gap * 3;
    layout->card_h = available / 4;
    if (layout->card_h > 132)
        layout->card_h = 132;
    if (layout->card_h < 68)
        layout->card_h = 68;
    int total_h = layout->card_h * 4 + layout->gap * 3;
    if (total_h < layout->list_h)
        layout->list_y += (layout->list_h - total_h) / 2;
    layout->card_thumb_w = 92;
    layout->card_thumb_h = layout->card_h - 20;
    if (layout->card_thumb_h < 48)
        layout->card_thumb_h = 48;

    int details_gap = 28;
    layout->details_x = layout->sidebar_x + layout->sidebar_w + details_gap;
    layout->details_y = layout->body_y;
    layout->details_w = layout->body_x + layout->body_w - layout->details_x;
    if (layout->details_w < 300)
        layout->details_w = 300;
    layout->details_h = layout->body_h;

    layout->form_h = 136;
    int preview_h = layout->details_h - 12 - layout->form_h - 8;
    if (preview_h < 100)
        preview_h = 100;

    char preview_path[PATH_MAX];
    preview_path[0] = '\0';
    int preview_index = wizard_preview_index();
    if (preview_index >= 0 && preview_index < WIZ_TEMPLATE_COUNT)
        wizard_template_preview_path(preview_index, preview_path,
                                     sizeof(preview_path));
    float aspect = wizard_preview_aspect(preview_path);
    int pw = (int)((float)preview_h * aspect + 0.5f);
    int ph = preview_h;
    if (pw > layout->details_w)
    {
        pw = layout->details_w;
        ph = (int)((float)layout->details_w / aspect + 0.5f);
    }
    if (pw < 80)
        pw = 80;
    if (ph < 80)
        ph = 80;
    layout->preview_w = pw;
    layout->preview_h = ph;

    int content_h = ph + 12 + layout->form_h;
    int content_y = layout->body_y + (layout->details_h - content_h) / 2;
    int content_max_y = layout->body_y + layout->details_h - 8 - content_h;
    if (content_y > content_max_y)
        content_y = content_max_y;
    if (content_y < layout->body_y)
        content_y = layout->body_y;
    layout->preview_x = layout->details_x + (layout->details_w - pw) / 2;
    layout->preview_y = content_y;
    layout->form_y = layout->preview_y + ph + 12;

    layout->name_label_y = layout->form_y;
    layout->name_y = layout->form_y + 17;
    layout->name_h = 38;
    layout->name_w = (layout->details_w - 16) / 2;
    layout->path_label_y = layout->name_label_y;
    layout->path_y = layout->name_y;
    layout->path_h = layout->name_h;
    layout->path_w = layout->details_w - layout->name_w - 16;
    layout->browse_w = 38;
    layout->browse_x = layout->details_x + layout->details_w - layout->browse_w;

    layout->options_y = layout->name_y + layout->name_h + 14;
    layout->option_h = 34;
    layout->option_gap = 0;
    layout->option_w = layout->details_w / 3;
    layout->summary_y = layout->options_y + layout->option_h + 8;
    layout->summary_h = 24;

    layout->create_w = 164;
    layout->create_h = 38;
    layout->create_x = layout->x + layout->w - layout->pad - layout->create_w;
    layout->create_y = layout->footer_y + (72 - layout->create_h) / 2;
    layout->cancel_w = 92;
    layout->cancel_h = layout->create_h;
    layout->cancel_x = layout->create_x - 8 - layout->cancel_w;
    layout->cancel_y = layout->create_y;
}

static int wizard_source_count(void);

static void wizard_card_preview_rect(const WizardLayout *layout, int card_x,
                                     int card_y, int *x, int *y, int *w,
                                     int *h)
{
    *x = card_x + 10;
    *y = card_y + 10;
    *w = layout->card_thumb_w;
    *h = layout->card_thumb_h;
}

static void wizard_sync_images(void)
{
    if (!s_dialog_canvas)
        return;
    wizard_ensure_images();
    if (s_wizard_images_parent != s_dialog_canvas)
        return;

    for (int i = 0; i < WIZ_MAX_EXAMPLES; i++)
        if (s_wizard_card_images[i])
            aroma_node_set_hidden(s_wizard_card_images[i], true);
    for (int i = 0; i < WIZ_TEMPLATE_COUNT; i++)
        if (s_wizard_template_images[i])
            aroma_node_set_hidden(s_wizard_template_images[i], true);
    if (s_wizard_preview_image)
        aroma_node_set_hidden(s_wizard_preview_image, true);

    WizardLayout layout;
    wizard_layout(&layout);
    int count = wizard_source_count();
    for (int index = 0; index < count && index < WIZ_TEMPLATE_COUNT; index++)
    {
        int card_y = layout.list_y +
                     (index - s_wizard_scroll) * (layout.card_h + layout.gap);
        if (card_y < layout.list_y ||
            card_y + layout.card_h > layout.list_y + layout.list_h)
            continue;
        AromaNode *image = s_wizard_template_images[index];
        if (!image)
            continue;
        int x, y, w, h;
        wizard_card_preview_rect(&layout, layout.sidebar_x, card_y, &x, &y, &w,
                                 &h);
        aroma_image_set_position(image, x, y);
        aroma_image_set_size(image, w, h);
        aroma_image_set_scale_mode(image, AROMA_IMAGE_SCALE_COVER);
        aroma_image_set_corner_radius(image, 10.0f);
        aroma_node_set_hidden(image, false);
        aroma_layout_note_placed(image);
        aroma_node_invalidate(image);
    }

    if (layout.preview_h > 0)
    {
        char path[PATH_MAX];
        path[0] = '\0';
        int preview_index = wizard_preview_index();
        if (preview_index >= 0 && preview_index < WIZ_TEMPLATE_COUNT)
            wizard_template_preview_path(preview_index, path, sizeof(path));
        if (path[0] && s_wizard_preview_image)
        {
            if (strcmp(path, s_wizard_preview_source) != 0)
            {
                aroma_image_set_source(s_wizard_preview_image, path);
                snprintf(s_wizard_preview_source,
                         sizeof(s_wizard_preview_source), "%s", path);
            }
            aroma_image_set_position(s_wizard_preview_image, layout.preview_x,
                                     layout.preview_y);
            aroma_image_set_size(s_wizard_preview_image, layout.preview_w,
                                 layout.preview_h);
            aroma_image_set_scale_mode(s_wizard_preview_image,
                                       AROMA_IMAGE_SCALE_FIT);
            aroma_image_set_corner_radius(s_wizard_preview_image, 14.0f);
            aroma_node_set_hidden(s_wizard_preview_image, false);
            aroma_layout_note_placed(s_wizard_preview_image);
            aroma_node_invalidate(s_wizard_preview_image);
        }
    }
}

static void wizard_text_wrapped(AromaNode *canvas, const char *value, int x,
                                int y, int max_w, int line_h, int max_lines,
                                uint32_t color, AromaFont *font)
{
    if (!canvas || !value || !value[0] || max_lines <= 0)
        return;
    char line[256];
    line[0] = '\0';
    int line_no = 0;
    const char *p = value;
    while (*p && line_no < max_lines)
    {
        while (*p == ' ' || *p == '\t')
            p++;
        if (!*p)
            break;
        const char *word = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        size_t word_len = (size_t)(p - word);
        if (word_len > sizeof(line) - 1)
            word_len = sizeof(line) - 1;
        char candidate[256];
        if (line[0])
            snprintf(candidate, sizeof(candidate), "%s %.*s", line,
                     (int)word_len, word);
        else
            snprintf(candidate, sizeof(candidate), "%.*s", (int)word_len, word);
        if (!line[0] || text_width(font, candidate) <= max_w)
        {
            snprintf(line, sizeof(line), "%s", candidate);
        }
        else
        {
            text_fit(canvas, line, x, y + line_no * line_h, max_w, color, font);
            line_no++;
            snprintf(line, sizeof(line), "%.*s", (int)word_len, word);
        }
    }
    if (line[0] && line_no < max_lines)
        text_fit(canvas, line, x, y + line_no * line_h, max_w, color, font);
}

static void wizard_close_widgets(void)
{
    wizard_hide_images();
}

static void wizard_trim(char *value)
{
    if (!value)
        return;
    char *start = value;
    while (*start == ' ' || *start == '\t')
        start++;
    if (start != value)
        memmove(value, start, strlen(start) + 1);
    size_t length = strlen(value);
    while (length > 0 &&
           (value[length - 1] == ' ' || value[length - 1] == '\t' ||
            value[length - 1] == '\r' || value[length - 1] == '\n'))
        value[--length] = '\0';
}

static bool wizard_validate_current(void)
{
    s_wizard_error[0] = '\0';
    wizard_trim(s_wizard_name);
    wizard_trim(s_wizard_path);
    if (!s_wizard_name[0])
    {
        snprintf(s_wizard_error, sizeof(s_wizard_error),
                 "Enter a project name");
        return false;
    }
    if (strchr(s_wizard_name, '/') || strchr(s_wizard_name, '\\') ||
        strcmp(s_wizard_name, ".") == 0 ||
        strcmp(s_wizard_name, "..") == 0)
    {
        snprintf(s_wizard_error, sizeof(s_wizard_error),
                 "The project name cannot contain path separators");
        return false;
    }
    if (!s_wizard_path[0])
    {
        const char *fallback = ide_workspace_root[0] ? ide_workspace_root
                                                     : getenv("HOME");
        snprintf(s_wizard_path, sizeof(s_wizard_path), "%s",
                 fallback && fallback[0] ? fallback : ".");
    }
    if (access(s_wizard_path, W_OK) != 0)
    {
        snprintf(s_wizard_error, sizeof(s_wizard_error),
                 "The parent folder is not writable");
        return false;
    }
    char target[PROJECT_PATH_MAX];
    if (snprintf(target, sizeof(target), "%s/%s", s_wizard_path,
                 s_wizard_name) >= (int)sizeof(target))
    {
        snprintf(s_wizard_error, sizeof(s_wizard_error),
                 "The project path is too long");
        return false;
    }
    if (access(target, F_OK) == 0)
    {
        snprintf(s_wizard_error, sizeof(s_wizard_error),
                 "That folder already exists: %s", target);
        return false;
    }
    if (s_wizard_template < 0 || s_wizard_template >= WIZ_TEMPLATE_COUNT)
    {
        snprintf(s_wizard_error, sizeof(s_wizard_error),
                 "Choose a template first");
        return false;
    }
    return true;
}

static void wizard_ensure_visible(void);

static void wizard_open(void)
{
    wizard_geometry();
    s_wizard_step = 0;
    s_wizard_focus = 0;
    s_wizard_template = 0;
    s_wizard_example = 0;
    s_wizard_tab = 0;
    s_wizard_scroll = 0;
    s_wizard_hover = -1;
    s_wizard_with_cmake = true;
    s_wizard_with_readme = true;
    s_wizard_open_after = true;
    s_wizard_name[0] = '\0';
    s_wizard_error[0] = '\0';
    s_wizard_preview_source[0] = '\0';
    const char *start = ide_workspace_root[0] ? ide_workspace_root
                                              : getenv("HOME");
    snprintf(s_wizard_path, sizeof(s_wizard_path), "%s",
             start && start[0] ? start : ".");
    s_wizard_pending_example[0] = '\0';
    s_wizard_pending_tab = -1;
    wizard_ensure_visible();
    wizard_close_widgets();
}

static void open_new_project_dialog(const char *example_dir, int tab)
{
    (void)example_dir;
    (void)tab;
    s_wizard_pending_example[0] = '\0';
    s_wizard_pending_tab = 0;
    open_dialog(IDE_DIALOG_NEW_PROJECT, "");
}

static void wizard_browse_folder(void)
{
    char *selected = NULL;
    AromaFileDialogResult result = aroma_file_dialog_pick_folder(
        "Choose the parent folder", s_wizard_path[0] ? s_wizard_path
                                                     : ide_workspace_root,
        &selected);
    if (result == AROMA_FILE_DIALOG_OK && selected && selected[0])
    {
        snprintf(s_wizard_path, sizeof(s_wizard_path), "%s", selected);
        s_wizard_error[0] = '\0';
    }
    else if (result == AROMA_FILE_DIALOG_ERROR)
    {
        snprintf(s_wizard_error, sizeof(s_wizard_error), "%s",
                 aroma_file_dialog_last_error());
    }
    aroma_file_dialog_free(selected);
    s_wizard_focus = 1;
    draw_dialog();
}

static void wizard_append_char(char *buffer, size_t size, char c)
{
    size_t length = strlen(buffer);
    if (length + 1 >= size)
        return;
    if (c < 32 || c > 126)
        return;
    buffer[length] = c;
    buffer[length + 1] = '\0';
}

static int wizard_source_count(void)
{
    return WIZ_TEMPLATE_COUNT;
}

static int *wizard_selection_slot(void)
{
    return &s_wizard_template;
}

static int wizard_visible_rows(const WizardLayout *layout)
{
    int visible = (layout->list_h + layout->gap) /
                  (layout->card_h + layout->gap);
    if (visible < 1)
        visible = 1;
    return visible;
}

static void wizard_clamp_scroll(void)
{
    WizardLayout layout;
    wizard_layout(&layout);
    int count = wizard_source_count();
    int visible = wizard_visible_rows(&layout);
    int max_scroll = count - visible;
    if (max_scroll < 0)
        max_scroll = 0;
    if (s_wizard_scroll > max_scroll)
        s_wizard_scroll = max_scroll;
    if (s_wizard_scroll < 0)
        s_wizard_scroll = 0;
}

static void wizard_ensure_visible(void)
{
    WizardLayout layout;
    wizard_layout(&layout);
    int count = wizard_source_count();
    if (count <= 0)
        return;
    int selection = *wizard_selection_slot();
    int visible = wizard_visible_rows(&layout);
    if (selection < s_wizard_scroll)
        s_wizard_scroll = selection;
    if (selection >= s_wizard_scroll + visible)
        s_wizard_scroll = selection - visible + 1;
    wizard_clamp_scroll();
}

static void wizard_move_selection(int delta)
{
    int count = wizard_source_count();
    if (count <= 0 || delta == 0)
        return;
    int *selection = wizard_selection_slot();
    *selection = (*selection + delta) % count;
    if (*selection < 0)
        *selection += count;
    s_wizard_focus = 2;
    s_wizard_hover = -1;
    wizard_ensure_visible();
}

static bool wizard_on_key(AromaEvent *event)
{
    if (!event || event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;
    uint32_t key = event->data.key.key_code;
    uint16_t modifiers = event->data.key.modifiers;
    bool shift = (modifiers & AROMA_KEY_MOD_SHIFT) != 0;

    if (key == 27 || key == 0xFF1B)
    {
        close_dialog();
        return true;
    }
    if (key == 9)
    {
        s_wizard_focus = (s_wizard_focus + (shift ? 2 : 1)) % 3;
        draw_dialog();
        return true;
    }
    if (key == 0xFF52 || key == 0xFF54 || key == 0xFF51 || key == 0xFF53)
    {
        int delta = (key == 0xFF52 || key == 0xFF51) ? -1 : 1;
        wizard_move_selection(delta);
        draw_dialog();
        return true;
    }
    if (key == 13 || key == 10 || key == 0xFF0D)
    {
        wizard_create_project();
        return true;
    }
    if (s_wizard_focus != 0 && s_wizard_focus != 1)
        return true;

    char *field = s_wizard_focus == 0 ? s_wizard_name : s_wizard_path;
    size_t field_size = s_wizard_focus == 0 ? sizeof(s_wizard_name)
                                            : sizeof(s_wizard_path);
    if (key == 8 || key == 0xFF08 || key == 0x007F)
    {
        size_t length = strlen(field);
        if (length > 0)
            field[length - 1] = '\0';
        s_wizard_error[0] = '\0';
        draw_dialog();
        return true;
    }
    if (key >= 32 && key <= 126)
    {
        wizard_append_char(field, field_size, (char)key);
        s_wizard_error[0] = '\0';
        draw_dialog();
    }
    return true;
}

static void wizard_draw_button(AromaNode *canvas, int x, int y, int w, int h,
                               const char *label, bool primary, int hover_id,
                               bool enabled)
{
    bool hovered = enabled && s_wizard_hover == hover_id;
    if (primary)
    {
        if (enabled)
            fill(canvas, x, y + 2, w, h, 12, 0x22000000u);
        fill(canvas, x, y, w, h, 12,
             enabled ? (hovered ? M3_PRIMARY : C_PRIMARY)
                     : M3_SURFACE_CONTAINER);
    }
    else if (hovered)
    {
        fill(canvas, x, y, w, h, 12, M3_SURFACE_HIGH);
    }

    uint32_t fg = primary ? (enabled ? M3_ON_PRIMARY : C_TEXT_FAINT)
                          : (enabled ? C_TEXT_SOFT : C_TEXT_FAINT);
    AromaFont *font = font_ui(11);
    int tw = text_width(font, label);
    int content_w = tw + (primary && enabled ? 22 : 0);
    int cx = x + (w - content_w) / 2;
    if (primary && enabled)
    {
        icon_center(canvas, AROMA_ICON_ADD, cx + 7, y + h / 2, 14, fg);
        cx += 22;
    }
    text(canvas, label, cx, y + (h - 14) / 2, fg, font);
}

static void wizard_draw_icon_button(AromaNode *canvas, int x, int y, int w,
                                    int h, const char *icon, int hover_id)
{
    bool hovered = s_wizard_hover == hover_id;
    fill(canvas, x, y, w, h, 10,
         hovered ? M3_SURFACE_HIGHEST : M3_SURFACE_CONTAINER);
    icon_center(canvas, icon, x + w / 2, y + h / 2, 17, C_TEXT_SOFT);
}

static void wizard_draw_switch(AromaNode *canvas, int x, int y, bool on,
                               bool hovered)
{
    const int w = 36, h = 20, pad = 2;
    uint32_t track = on ? C_PRIMARY
                        : (hovered ? M3_OUTLINE : M3_OUTLINE_VARIANT);
    fill(canvas, x, y, w, h, h / 2, track);
    int knob = 16;
    int knob_x = on ? x + w - knob - pad : x + pad;
    fill(canvas, knob_x, y + pad + 1, knob, knob, knob / 2, 0x22000000u);
    fill(canvas, knob_x, y + pad, knob, knob, knob / 2, 0xFFFFFFFFu);
}

static void wizard_draw_option_cell(AromaNode *canvas, int x, int y, int w,
                                    int h, bool checked, const char *label,
                                    int hover_id)
{
    bool hovered = s_wizard_hover == hover_id;
    if (hovered)
        fill(canvas, x + 1, y + 1, w - 2, h - 2, 9, M3_SURFACE_HIGH);
    int label_w = w - 12 - 12 - 36 - 10;
    if (label_w < 20)
        label_w = 20;
    text_fit(canvas, label, x + 12, y + (h - 14) / 2, label_w, C_TEXT,
             font_ui(11));
    wizard_draw_switch(canvas, x + w - 12 - 36, y + (h - 20) / 2, checked,
                       hovered);
}

static uint32_t wizard_mix(uint32_t base, uint32_t accent, int pct)
{
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift <= 16; shift += 8)
    {
        uint32_t b = (base >> shift) & 0xFFu;
        uint32_t a = (accent >> shift) & 0xFFu;
        out |= ((b * (uint32_t)(100 - pct) + a * (uint32_t)pct) / 100u)
               << shift;
    }
    return out;
}

static void wizard_draw_input(AromaNode *canvas, int x, int y, int w, int h,
                              const char *value, const char *placeholder,
                              bool focused)
{
    if (focused)
    {
        uint32_t halo = (C_PRIMARY & 0x00FFFFFFu) | 0x33000000u;
        fill(canvas, x - 3, y - 3, w + 6, h + 6, 13, halo);
        fill(canvas, x - 1, y - 1, w + 2, h + 2, 11, C_PRIMARY);
        fill(canvas, x, y, w, h, 10, M3_SURFACE_LOWEST);
    }
    else
    {
        fill(canvas, x, y, w, h, 10, C_BORDER_SOFT);
        fill(canvas, x + 1, y + 1, w - 2, h - 2, 9, M3_SURFACE_CONTAINER);
    }
    AromaFont *body = font_ui(12);
    const char *shown = value && value[0] ? value : placeholder;
    text_fit(canvas, shown, x + 14, y + (h - 16) / 2, w - 28,
             value && value[0] ? C_TEXT : C_TEXT_FAINT, body);
    if (focused)
    {
        int caret = x + 14 + (value ? text_width(body, value) : 0);
        if (caret > x + w - 16)
            caret = x + w - 16;
        fill(canvas, caret, y + 10, 1, h - 20, 0, C_PRIMARY);
    }
}

static void wizard_draw_template_card(AromaNode *canvas,
                                      const WizardLayout *layout, int index)
{
    int card_x = layout->sidebar_x;
    int card_y = layout->list_y +
                 (index - s_wizard_scroll) * (layout->card_h + layout->gap);
    if (card_y < layout->list_y ||
        card_y + layout->card_h > layout->list_y + layout->list_h)
        return;

    bool selected = s_wizard_template == index;
    bool hovered = s_wizard_hover == 100 + index;
    uint32_t border = selected ? C_PRIMARY
                               : (hovered ? M3_OUTLINE : C_BORDER_SOFT);
    uint32_t body = selected ? wizard_mix(M3_SURFACE, C_PRIMARY, 8)
                             : (hovered ? M3_SURFACE_HIGH : M3_SURFACE_LOW);
    if (selected || hovered)
        fill(canvas, card_x + 2, card_y + 4, layout->sidebar_w - 4,
             layout->card_h, 14,
             selected ? 0x26000000u : 0x14000000u);
    fill(canvas, card_x, card_y, layout->sidebar_w, layout->card_h, 14,
         border);
    fill(canvas, card_x + 1, card_y + 1, layout->sidebar_w - 2,
         layout->card_h - 2, 13, body);

    int thumb_x, thumb_y, thumb_w, thumb_h;
    wizard_card_preview_rect(layout, card_x, card_y, &thumb_x, &thumb_y,
                             &thumb_w, &thumb_h);
    fill(canvas, thumb_x, thumb_y, thumb_w, thumb_h, 10,
         M3_SURFACE_LOWEST);
    AromaNode *thumb = index < WIZ_TEMPLATE_COUNT
                           ? s_wizard_template_images[index]
                           : NULL;
    if (!thumb || aroma_image_get_texture_id(thumb) == 0)
    {
        const char *icon = index == 0 ? AROMA_ICON_CROP_SQUARE
                          : index == 1 ? AROMA_ICON_DESCRIPTION
                          : index == 2 ? AROMA_ICON_DASHBOARD
                                       : AROMA_ICON_SETTINGS;
        icon_center(canvas, icon, thumb_x + thumb_w / 2,
                    thumb_y + thumb_h / 2, 22, C_TEXT_DIM);
    }

    int text_x = thumb_x + thumb_w + 14;
    int text_w = card_x + layout->sidebar_w - text_x - 30;
    if (text_w < 40)
        text_w = 40;
    int title_y = card_y + (layout->card_h >= 90 ? 22 : 16);
    int desc_y = title_y + 22;
    int desc_lines = layout->card_h >= 100 ? 3 : 2;
    text_fit(canvas, k_wizard_template_titles[index], text_x, title_y,
             text_w, C_TEXT, font_ui(13));
    wizard_text_wrapped(canvas, k_wizard_template_descriptions[index], text_x,
                        desc_y, text_w, 13, desc_lines, C_TEXT_DIM,
                        font_ui(10));
    if (selected)
        icon_center(canvas, AROMA_ICON_CHECK_CIRCLE,
                    card_x + layout->sidebar_w - 20, card_y + 20, 18,
                    C_PRIMARY);
}

static void wizard_draw(void)
{
    if (!s_dialog_canvas)
        return;
    WizardLayout layout;
    wizard_layout(&layout);
    wizard_clamp_scroll();
    wizard_ensure_images();

    AromaFont *ui9 = font_ui(9);
    AromaFont *ui10 = font_ui(10);
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui12 = font_ui(12);
    AromaFont *ui13 = font_ui(13);
    AromaFont *ui20 = font_ui(20);
    AromaFont *mono = font_mono(10);

    int preview_index = wizard_preview_index();
    const char *preview_title =
        (preview_index >= 0 && preview_index < WIZ_TEMPLATE_COUNT)
            ? k_wizard_template_titles[preview_index]
            : "";

    fill(s_dialog_canvas, 0, 0, win_w, win_h, 0, 0x70000000u);
    fill(s_dialog_canvas, layout.x + 4, layout.y + 12, layout.w, layout.h, 28,
         0x33000000u);
    fill(s_dialog_canvas, layout.x, layout.y, layout.w, layout.h, 26,
         M3_SURFACE);

    fill(s_dialog_canvas, layout.icon_x, layout.icon_y, layout.icon_s,
         layout.icon_s, 10, C_PRIMARY);
    icon_center(s_dialog_canvas, AROMA_ICON_ADD,
                layout.icon_x + layout.icon_s / 2,
                layout.icon_y + layout.icon_s / 2, 18, M3_ON_PRIMARY);
    text(s_dialog_canvas, "New Project", layout.title_x, layout.title_y,
         C_TEXT, ui20);
    char subtitle[256];
    if (s_wizard_hover >= 100 && preview_title[0] &&
        s_wizard_hover - 100 != s_wizard_template)
        snprintf(subtitle, sizeof(subtitle), "Previewing %s", preview_title);
    else
        snprintf(subtitle, sizeof(subtitle),
                 "Choose a starting point and name your project.");
    text_fit(s_dialog_canvas, subtitle, layout.title_x,
             layout.subtitle_y,
             layout.w - layout.pad * 2 - (layout.title_x - layout.x) - 56,
             C_TEXT_DIM, ui11);

    fill(s_dialog_canvas, layout.close_x, layout.close_y, layout.close_w,
         layout.close_h, layout.close_h / 2,
         s_wizard_hover == 9 ? M3_SURFACE_HIGH : M3_SURFACE_CONTAINER);
    icon_center(s_dialog_canvas, AROMA_ICON_CLOSE,
                layout.close_x + layout.close_w / 2,
                layout.close_y + layout.close_h / 2, 14, C_TEXT_SOFT);
    fill(s_dialog_canvas, layout.x + layout.pad,
         layout.y + layout.header_h - 1, layout.w - layout.pad * 2, 1, 0,
         C_BORDER);

    text(s_dialog_canvas, "Templates", layout.sidebar_x,
         layout.sidebar_label_y, C_TEXT_SOFT, ui11);
    int count = wizard_source_count();
    for (int index = 0; index < count && index < WIZ_TEMPLATE_COUNT; index++)
        wizard_draw_template_card(s_dialog_canvas, &layout, index);

    int visible = wizard_visible_rows(&layout);
    if (count > visible)
    {
        int track_x = layout.sidebar_x + layout.sidebar_w + 8;
        int track_y = layout.list_y;
        int track_h = layout.list_h;
        fill(s_dialog_canvas, track_x, track_y, 3, track_h, 2,
             C_BORDER_SOFT);
        int thumb_h = track_h * visible / count;
        if (thumb_h < 24)
            thumb_h = 24;
        int max_scroll = count - visible;
        int thumb_y = track_y;
        if (max_scroll > 0)
            thumb_y += (track_h - thumb_h) * s_wizard_scroll / max_scroll;
        fill(s_dialog_canvas, track_x, thumb_y, 3, thumb_h, 2, C_TEXT_DIM);
    }

    if (layout.preview_h > 0)
    {
        fill(s_dialog_canvas, layout.preview_x + 2, layout.preview_y + 8,
             layout.preview_w, layout.preview_h, 18, 0x22000000u);
        fill(s_dialog_canvas, layout.preview_x - 1, layout.preview_y - 1,
             layout.preview_w + 2, layout.preview_h + 2, 15, C_BORDER);
        fill(s_dialog_canvas, layout.preview_x, layout.preview_y,
             layout.preview_w, layout.preview_h, 14, M3_SURFACE_LOWEST);
    }

    text(s_dialog_canvas, "Name", layout.details_x, layout.name_label_y,
         C_TEXT_SOFT, ui11);
    wizard_draw_input(s_dialog_canvas, layout.details_x, layout.name_y,
                      layout.name_w, layout.name_h, s_wizard_name,
                      "Project name", s_wizard_focus == 0);

    text(s_dialog_canvas, "Parent folder", layout.details_x + layout.name_w +
             16, layout.path_label_y, C_TEXT_SOFT, ui11);
    int path_input_w = layout.path_w - layout.browse_w - 8;
    wizard_draw_input(s_dialog_canvas,
                      layout.details_x + layout.name_w + 16, layout.path_y,
                      path_input_w, layout.path_h, s_wizard_path,
                      "/home/you/projects", s_wizard_focus == 1);
    wizard_draw_icon_button(s_dialog_canvas, layout.browse_x, layout.path_y,
                            layout.browse_w, layout.path_h,
                            AROMA_ICON_FOLDER_OPEN, 3);

    fill(s_dialog_canvas, layout.details_x, layout.options_y,
         layout.details_w, layout.option_h, 10, C_BORDER_SOFT);
    fill(s_dialog_canvas, layout.details_x + 1, layout.options_y + 1,
         layout.details_w - 2, layout.option_h - 2, 9, M3_SURFACE_LOW);
    for (int i = 0; i < 3; i++)
    {
        int cell_x = layout.details_x + i * layout.option_w;
        if (i > 0)
            fill(s_dialog_canvas, cell_x, layout.options_y + 8, 1,
                 layout.option_h - 16, 0, C_BORDER_SOFT);
        bool checked = i == 0 ? s_wizard_with_cmake
                        : i == 1 ? s_wizard_with_readme
                                 : s_wizard_open_after;
        const char *label = i == 0 ? "CMake"
                            : i == 1 ? "README"
                                     : "Open after";
        wizard_draw_option_cell(s_dialog_canvas, cell_x, layout.options_y,
                                layout.option_w, layout.option_h, checked,
                                label, 6 + i);
    }

    fill(s_dialog_canvas, layout.details_x, layout.summary_y,
         layout.details_w, layout.summary_h, 8, M3_SURFACE_LOW);
    icon_center(s_dialog_canvas, AROMA_ICON_FOLDER, layout.details_x + 12,
                layout.summary_y + layout.summary_h / 2, 14, C_TEXT_DIM);
    char preview_path_text[PROJECT_PATH_MAX];
    snprintf(preview_path_text, sizeof(preview_path_text), "%.*s/%.*s",
             (int)(sizeof(preview_path_text) / 2 - 1),
             s_wizard_path[0] ? s_wizard_path : ".",
             (int)(sizeof(preview_path_text) / 2 - 1),
             s_wizard_name[0] ? s_wizard_name : "my_aroma_app");
    text_fit(s_dialog_canvas, preview_path_text, layout.details_x + 28,
             layout.summary_y + (layout.summary_h - 12) / 2,
             layout.details_w - 40, C_TEXT_DIM, mono);

    fill(s_dialog_canvas, layout.x + 1, layout.footer_y, layout.w - 2, 1, 0,
         C_BORDER);
    if (s_wizard_error[0])
        text_fit(s_dialog_canvas, s_wizard_error, layout.x + layout.pad,
                 layout.footer_y + 27,
                 layout.cancel_x - layout.x - layout.pad - 16, C_RED, ui10);
    else
        text_fit(s_dialog_canvas,
                 "Enter to create  \xE2\x80\xA2  Tab to switch fields  "
                 "\xE2\x80\xA2  Esc to cancel",
                 layout.x + layout.pad, layout.footer_y + 27,
                 layout.cancel_x - layout.x - layout.pad - 16, C_TEXT_FAINT,
                 ui10);
    wizard_draw_button(s_dialog_canvas, layout.cancel_x, layout.cancel_y,
                       layout.cancel_w, layout.cancel_h, "Cancel", false, 2,
                       true);
    wizard_draw_button(s_dialog_canvas, layout.create_x, layout.create_y,
                       layout.create_w, layout.create_h, "Create project", true,
                       1, true);

    wizard_sync_images();
}

static bool wizard_on_click(int x, int y)
{
    WizardLayout layout;
    wizard_layout(&layout);
    if (x < layout.x || x >= layout.x + layout.w || y < layout.y ||
        y >= layout.y + layout.h)
        return false;

    if (x >= layout.close_x && x < layout.close_x + layout.close_w &&
        y >= layout.close_y && y < layout.close_y + layout.close_h)
    {
        close_dialog();
        return true;
    }
    if (x >= layout.create_x && x < layout.create_x + layout.create_w &&
        y >= layout.create_y && y < layout.create_y + layout.create_h)
    {
        wizard_create_project();
        return true;
    }
    if (x >= layout.cancel_x && x < layout.cancel_x + layout.cancel_w &&
        y >= layout.cancel_y && y < layout.cancel_y + layout.cancel_h)
    {
        close_dialog();
        return true;
    }

    int count = wizard_source_count();
    for (int index = 0; index < count && index < WIZ_TEMPLATE_COUNT; index++)
    {
        int card_y = layout.list_y +
                     (index - s_wizard_scroll) * (layout.card_h + layout.gap);
        if (card_y < layout.list_y ||
            card_y + layout.card_h > layout.list_y + layout.list_h)
            continue;
        if (x >= layout.sidebar_x &&
            x < layout.sidebar_x + layout.sidebar_w && y >= card_y &&
            y < card_y + layout.card_h)
        {
            *wizard_selection_slot() = index;
            s_wizard_focus = 2;
            s_wizard_error[0] = '\0';
            draw_dialog();
            return true;
        }
    }

    if (x >= layout.details_x && x < layout.details_x + layout.name_w &&
        y >= layout.name_y && y < layout.name_y + layout.name_h)
    {
        s_wizard_focus = 0;
        draw_dialog();
        return true;
    }
    int path_x = layout.details_x + layout.name_w + 16;
    int path_input_w = layout.path_w - layout.browse_w - 8;
    if (x >= path_x && x < path_x + path_input_w && y >= layout.path_y &&
        y < layout.path_y + layout.path_h)
    {
        s_wizard_focus = 1;
        draw_dialog();
        return true;
    }
    if (x >= layout.browse_x && x < layout.browse_x + layout.browse_w &&
        y >= layout.path_y && y < layout.path_y + layout.path_h)
    {
        wizard_browse_folder();
        return true;
    }

    if (y >= layout.options_y && y < layout.options_y + layout.option_h)
    {
        for (int i = 0; i < 3; i++)
        {
            int option_x = layout.details_x + i * layout.option_w;
            if (x < option_x || x >= option_x + layout.option_w)
                continue;
            if (i == 0)
                s_wizard_with_cmake = !s_wizard_with_cmake;
            else if (i == 1)
                s_wizard_with_readme = !s_wizard_with_readme;
            else
                s_wizard_open_after = !s_wizard_open_after;
            draw_dialog();
            return true;
        }
    }
    return true;
}

static void wizard_create_project(void)
{
    if (!wizard_validate_current())
    {
        s_wizard_focus = strstr(s_wizard_error, "parent folder") ? 1 : 0;
        draw_dialog();
        return;
    }
    bool ok = project_create_extended(s_wizard_name, s_wizard_path,
                                      s_wizard_template, s_wizard_with_cmake,
                                      s_wizard_with_readme);
    if (!ok)
    {
        if (!s_wizard_error[0])
            snprintf(s_wizard_error, sizeof(s_wizard_error),
                     "Could not create the project files");
        draw_dialog();
        return;
    }
    char root[PROJECT_PATH_MAX];
    size_t path_len = strlen(s_wizard_path);
    if (path_len > 0 && s_wizard_path[path_len - 1] == '/')
        snprintf(root, sizeof(root), "%s%s", s_wizard_path, s_wizard_name);
    else
        snprintf(root, sizeof(root), "%s/%s", s_wizard_path, s_wizard_name);
    if (s_home_mode)
    {
        snprintf(s_home_project_path, sizeof(s_home_project_path), "%s", root);
        s_home_mode = false;
        close_dialog();
        return;
    }
    close_dialog();
    if (s_wizard_open_after)
        project_open(root);
    log_add("workspace/createProject", "Created %s at %s", s_wizard_name, root);
}

static void wizard_on_move(int x, int y)
{
    WizardLayout layout;
    wizard_layout(&layout);
    int hover = -1;
    if (x >= layout.x && x < layout.x + layout.w && y >= layout.y &&
        y < layout.y + layout.h)
    {
        if (x >= layout.close_x && x < layout.close_x + layout.close_w &&
            y >= layout.close_y && y < layout.close_y + layout.close_h)
            hover = 9;
        else if (x >= layout.create_x &&
                 x < layout.create_x + layout.create_w &&
                 y >= layout.create_y &&
                 y < layout.create_y + layout.create_h)
            hover = 1;
        else if (x >= layout.cancel_x &&
                 x < layout.cancel_x + layout.cancel_w &&
                 y >= layout.cancel_y &&
                 y < layout.cancel_y + layout.cancel_h)
            hover = 2;
        else if (x >= layout.browse_x &&
                 x < layout.browse_x + layout.browse_w &&
                 y >= layout.path_y && y < layout.path_y + layout.path_h)
            hover = 3;
        else
        {
            int count = wizard_source_count();
            for (int index = 0;
                 index < count && index < WIZ_TEMPLATE_COUNT; index++)
            {
                int card_y = layout.list_y +
                             (index - s_wizard_scroll) *
                                 (layout.card_h + layout.gap);
                if (card_y < layout.list_y ||
                    card_y + layout.card_h >
                        layout.list_y + layout.list_h)
                    continue;
                if (x >= layout.sidebar_x &&
                    x < layout.sidebar_x + layout.sidebar_w && y >= card_y &&
                    y < card_y + layout.card_h)
                {
                    hover = 100 + index;
                    break;
                }
            }
            if (hover < 0 && y >= layout.options_y &&
                y < layout.options_y + layout.option_h)
            {
                for (int i = 0; i < 3; i++)
                {
                    int option_x = layout.details_x + i * layout.option_w;
                    if (x >= option_x && x < option_x + layout.option_w)
                    {
                        hover = 6 + i;
                        break;
                    }
                }
            }
        }
    }
    if (hover != s_wizard_hover)
    {
        s_wizard_hover = hover;
        draw_dialog();
    }
}

static void wizard_on_scroll(AromaEvent *event)
{
    if (!event || event->event_type != EVENT_TYPE_MOUSE_SCROLL)
        return;
    WizardLayout layout;
    wizard_layout(&layout);
    int x = event->data.mouse.x;
    int y = event->data.mouse.y;
    if (x < layout.sidebar_x || x >= layout.sidebar_x + layout.sidebar_w ||
        y < layout.list_y || y >= layout.list_y + layout.list_h)
        return;
    float steps = event->data.mouse.scroll_y;
    if (steps > -1.0f && steps < 1.0f)
        steps = steps < 0.0f ? -1.0f : (steps > 0.0f ? 1.0f : 0.0f);
    int previous = s_wizard_scroll;
    s_wizard_scroll -= (int)steps;
    wizard_clamp_scroll();
    if (previous != s_wizard_scroll)
        draw_dialog();
}

static void draw_cmd_palette(void)
{
    AromaFont *ui11 = font_ui(11);
    AromaFont *ui10 = font_ui(10);
    AromaFont *mono13 = font_mono(13);

    int bar_w = 560;
    int bar_h = 48;
    int bar_x = (win_w - bar_w) / 2;
    int bar_y = 80;
    int list_w = bar_w;
    int list_x = bar_x;
    int list_y = bar_y + bar_h;
    int max_items = CMD_LIST_MAX;
    int list_h = max_items * CMD_ITEM_H + 8;
    int panel_h = bar_h + list_h;

    fill(s_dialog_canvas, 0, 0, win_w, win_h, 0, M3_SCRIM);
    fill(s_dialog_canvas, bar_x, bar_y, bar_w, panel_h, 28,
         M3_SURFACE_CONTAINER_HIGH);
    line(s_dialog_canvas, bar_x + 16, list_y, bar_x + bar_w - 16, list_y,
         C_BORDER, 1);

    icon_center(s_dialog_canvas, AROMA_ICON_SEARCH, bar_x + 22,
                bar_y + bar_h / 2, 18, C_TEXT_DIM);
    text(s_dialog_canvas, ">", bar_x + 48, bar_y + 15, C_PRIMARY, mono13);

    if (s_cmd_filter_len > 0)
        text_fit(s_dialog_canvas, s_cmd_filter, bar_x + 66, bar_y + 15,
                 bar_w - 130, C_TEXT, mono13);
    else
        text(s_dialog_canvas, "Type a command name or shortcut",
             bar_x + 66, bar_y + 15, C_TEXT_FAINT, mono13);
    int caret_x = bar_x + 66 + text_width(mono13, s_cmd_filter);
    if (caret_x > bar_x + bar_w - 48)
        caret_x = bar_x + bar_w - 48;
    fill(s_dialog_canvas, caret_x, bar_y + 12, 1, 24, 0, C_PRIMARY);

    int visible = max_items;
    int yy = list_y + 4;
    int shown = 0;
    for (int i = s_cmd_scroll; i < s_cmd_filtered_count && shown < visible;
         i++, shown++)
    {
        int idx = s_cmd_filtered[i];
        const CommandItem *cmd = cmd_item(idx);
        if (!cmd)
            continue;
        bool sel = (i == s_cmd_selected);
        int item_y = yy;
        if (sel)
            fill(s_dialog_canvas, list_x + 8, item_y, list_w - 16,
                 CMD_ITEM_H - 4, 8, C_SELECT);
        int icx = list_x + 28;
        int icsy = item_y + CMD_ITEM_H / 2;
        icon_center(s_dialog_canvas, cmd->icon, icx, icsy, 16,
                    sel ? C_ON_SELECT : C_TEXT_DIM);
        text(s_dialog_canvas, cmd->label, icx + 20, item_y + 4,
             sel ? C_ON_SELECT : C_TEXT_SOFT, ui11);
        int scw = text_width(ui10, cmd->shortcut);
        if (scw > 0)
            text(s_dialog_canvas, cmd->shortcut,
                 list_x + list_w - 28 - scw, item_y + 10,
                 sel ? C_ON_SELECT : C_TEXT_FAINT, ui10);
        int dcx = icx + 20;
        int dw = list_x + list_w - 44 - scw - dcx;
        if (dw > 0)
            text_fit(s_dialog_canvas, cmd->desc, dcx, item_y + 19, dw,
                     sel ? C_TEXT_SOFT : C_TEXT_DIM, ui10);
        yy += CMD_ITEM_H;
    }

    if (s_cmd_filtered_count == 0)
        text(s_dialog_canvas, "No commands match", list_x + 28, list_y + 18,
             C_TEXT_DIM, ui11);
}

#define ANDROID_DEV_ROW_H 52
#define ANDROID_DEV_ROW_GAP 6
#define ANDROID_DEV_FOOTER_H 60

static int android_dev_list_top(void)
{
    return s_dialog_y + 116;
}

static int android_dev_list_bottom(void)
{
    return s_dialog_y + s_dialog_h - ANDROID_DEV_FOOTER_H - 10;
}

static int android_dev_visible_rows(void)
{
    int height = android_dev_list_bottom() - android_dev_list_top();
    int rows = (height + ANDROID_DEV_ROW_GAP) /
               (ANDROID_DEV_ROW_H + ANDROID_DEV_ROW_GAP);
    return rows < 1 ? 1 : rows;
}

static void android_dev_clamp_scroll(void)
{
    int maximum = s_android_device_count - android_dev_visible_rows();
    if (maximum < 0)
        maximum = 0;
    if (s_android_device_scroll > maximum)
        s_android_device_scroll = maximum;
    if (s_android_device_scroll < 0)
        s_android_device_scroll = 0;
}

static void android_dev_ensure_visible(int index)
{
    if (index < 0)
        return;
    int visible = android_dev_visible_rows();
    if (index < s_android_device_scroll)
        s_android_device_scroll = index;
    else if (index >= s_android_device_scroll + visible)
        s_android_device_scroll = index - visible + 1;
    android_dev_clamp_scroll();
}

typedef struct
{
    bool detail;
    int list_w;
    int pane_x, pane_w;
    int prev_col_w;
    int frame_x, frame_y, frame_w, frame_h;
    int scr_x, scr_y, scr_w, scr_h;
    int info_x, info_w;
} AndroidDevGeo;

#define ANDROID_DEV_BEZEL 7

/* Aspect ratio (height / width) of the device screen: taken from the real
 * screenshot when there is one, then from `wm size`, else a typical phone. */
static double android_dev_aspect(int index)
{
    double aspect = 2.1;
    if (index >= 0 && index < s_android_device_count)
    {
        const AndroidDevInfo *info = &s_android_info[index];
        if (info->has_shot && info->shot_w > 0 && info->shot_h > 0)
            aspect = (double)info->shot_h / (double)info->shot_w;
        else if (info->width > 0 && info->height > 0)
            aspect = (double)info->height / (double)info->width;
    }
    if (aspect < 0.2)
        aspect = 0.2;
    if (aspect > 5.0)
        aspect = 5.0;
    return aspect;
}

static void android_dev_geo(AndroidDevGeo *g)
{
    int content_x = s_dialog_x + 24;
    int content_w = s_dialog_w - 48;
    g->detail = s_dialog_w >= 820;
    g->list_w = g->detail ? 320 : content_w;
    g->pane_x = content_x + g->list_w + 20;
    g->pane_w = content_w - g->list_w - 20;
    g->prev_col_w = g->pane_w * 45 / 100;
    if (g->prev_col_w > 250)
        g->prev_col_w = 250;
    if (g->prev_col_w < 120)
        g->prev_col_w = 120;
    int top = android_dev_list_top();
    int bottom = android_dev_list_bottom();
    int avail_h = bottom - top;
    if (avail_h < 120)
        avail_h = 120;

    /* Fit the screen rectangle (exact aspect ratio) inside the column. */
    double aspect = android_dev_aspect(s_android_device_selected);
    int max_w = g->prev_col_w - ANDROID_DEV_BEZEL * 2;
    int max_h = avail_h - ANDROID_DEV_BEZEL * 2;
    int sh = max_h;
    int sw = (int)(sh / aspect);
    if (sw > max_w)
    {
        sw = max_w;
        sh = (int)(sw * aspect);
    }
    if (sw < 16)
        sw = 16;
    if (sh < 16)
        sh = 16;
    g->scr_w = sw;
    g->scr_h = sh;
    g->frame_w = sw + ANDROID_DEV_BEZEL * 2;
    g->frame_h = sh + ANDROID_DEV_BEZEL * 2;
    g->frame_x = g->pane_x + (g->prev_col_w - g->frame_w) / 2;
    g->frame_y = top + (avail_h - g->frame_h) / 2;
    g->scr_x = g->frame_x + ANDROID_DEV_BEZEL;
    g->scr_y = g->frame_y + ANDROID_DEV_BEZEL;
    g->info_x = g->pane_x + g->prev_col_w + 20;
    g->info_w = g->pane_w - g->prev_col_w - 20;
}

static AromaNode *s_android_preview_image;
static AromaNode *s_android_preview_parent;
static char s_android_preview_source[PROJECT_PATH_MAX];

static void android_dev_hide_preview(void)
{
    if (s_android_preview_parent != s_dialog_canvas)
    {
        s_android_preview_image = NULL;
        s_android_preview_parent = NULL;
        s_android_preview_source[0] = '\0';
        return;
    }
    if (s_android_preview_image)
        aroma_node_set_hidden(s_android_preview_image, true);
}

static void android_dev_show_preview(const char *path, int x, int y, int w,
                                     int h, int radius)
{
    if (!s_dialog_canvas || !path || !path[0])
        return;
    if (s_android_preview_parent != s_dialog_canvas)
    {
        s_android_preview_image = NULL;
        s_android_preview_source[0] = '\0';
        s_android_preview_parent = s_dialog_canvas;
    }
    if (!s_android_preview_image)
    {
        s_android_preview_image =
            aroma_image_create(s_dialog_canvas, path, x, y, w, h);
        if (!s_android_preview_image)
            return;
        aroma_node_set_z_index(s_android_preview_image, 181);
        snprintf(s_android_preview_source, sizeof(s_android_preview_source),
                 "%s", path);
    }
    else if (strcmp(path, s_android_preview_source) != 0)
    {
        aroma_image_set_source(s_android_preview_image, path);
        snprintf(s_android_preview_source, sizeof(s_android_preview_source),
                 "%s", path);
    }
    aroma_image_set_position(s_android_preview_image, x, y);
    aroma_image_set_size(s_android_preview_image, w, h);
    aroma_image_set_scale_mode(s_android_preview_image, AROMA_IMAGE_SCALE_FIT);
    aroma_image_set_corner_radius(s_android_preview_image, (float)radius);
    aroma_node_set_hidden(s_android_preview_image, false);
    aroma_layout_note_placed(s_android_preview_image);
    aroma_node_invalidate(s_android_preview_image);
}

static int android_dev_row_at(int x, int y)
{
    AndroidDevGeo geo_;
    android_dev_geo(&geo_);
    if (x < s_dialog_x + 24 || x >= s_dialog_x + 24 + geo_.list_w)
        return -1;
    int top = android_dev_list_top();
    int bottom = android_dev_list_bottom();
    if (y < top || y >= bottom)
        return -1;
    int slot = (y - top) / (ANDROID_DEV_ROW_H + ANDROID_DEV_ROW_GAP);
    int offset = (y - top) % (ANDROID_DEV_ROW_H + ANDROID_DEV_ROW_GAP);
    if (offset >= ANDROID_DEV_ROW_H)
        return -1;
    int index = slot + s_android_device_scroll;
    return index >= 0 && index < s_android_device_count ? index : -1;
}

static bool android_dev_detail_value(const char *details, const char *key,
                                     char *out, size_t out_size)
{
    if (!details || !key || !out || out_size == 0)
        return false;
    out[0] = '\0';
    size_t key_length = strlen(key);
    const char *p = details;
    while ((p = strstr(p, key)) != NULL)
    {
        if ((p == details || isspace((unsigned char)p[-1])) &&
            p[key_length] == ':')
        {
            p += key_length + 1;
            const char *end = p;
            while (*end && !isspace((unsigned char)*end))
                end++;
            size_t size = (size_t)(end - p);
            if (size >= out_size)
                size = out_size - 1;
            memcpy(out, p, size);
            out[size] = '\0';
            return out[0] != '\0';
        }
        p += key_length;
    }
    return false;
}

static void android_dev_label(int index, char *name, size_t name_size,
                              char *kind, size_t kind_size)
{
    name[0] = '\0';
    kind[0] = '\0';
    if (index < 0 || index >= s_android_device_count)
        return;
    char model[128];
    if (android_dev_detail_value(s_android_device_details[index], "model",
                                 model, sizeof(model)))
    {
        for (char *p = model; *p; p++)
        {
            if (*p == '_')
                *p = ' ';
        }
        snprintf(name, name_size, "%s", model);
    }
    else if (strncmp(s_android_devices[index], "emulator-", 9) == 0)
    {
        snprintf(name, name_size, "Android Emulator");
    }
    else
    {
        snprintf(name, name_size, "Android device");
    }

    if (strncmp(s_android_devices[index], "emulator-", 9) == 0)
        snprintf(kind, kind_size, "Emulator");
    else if (strstr(s_android_device_details[index], "transport_id:"))
        snprintf(kind, kind_size, "USB device");
    else
        snprintf(kind, kind_size, "Connected");
}

static bool android_dev_refresh_hit(int x, int y)
{
    int footer_top = s_dialog_y + s_dialog_h - ANDROID_DEV_FOOTER_H;
    int setup_x = s_dialog_x + s_dialog_w - 24 - 150;
    int refresh_x = setup_x - 10 - 100;
    return x >= refresh_x && x < refresh_x + 100 && y >= footer_top + 15 &&
           y < footer_top + 45;
}

static bool android_dev_setup_hit(int x, int y)
{
    int footer_top = s_dialog_y + s_dialog_h - ANDROID_DEV_FOOTER_H;
    int setup_x = s_dialog_x + s_dialog_w - 24 - 150;
    return x >= setup_x && x < setup_x + 150 && y >= footer_top + 15 &&
           y < footer_top + 45;
}

static bool android_dev_close_hit(int x, int y)
{
    return x >= s_dialog_x + s_dialog_w - 48 && x < s_dialog_x + s_dialog_w - 12 &&
           y >= s_dialog_y + 14 && y < s_dialog_y + 50;
}

static void android_dev_info_row(int x, int y, int w, const char *label,
                                 const char *value)
{
    if (!value || !value[0])
        return;
    text(s_dialog_canvas, label, x, y + 2, C_TEXT_FAINT, font_ui(10));
    text_fit(s_dialog_canvas, value, x + 96, y, w - 96, C_TEXT, font_ui(12));
}

static void android_dev_draw_detail(const AndroidDevGeo *g)
{
    AromaFont *ui16 = font_ui(16);
    AromaFont *ui12 = font_ui(12);
    AromaFont *ui10 = font_ui(10);
    int top = android_dev_list_top();
    int sel = s_android_device_selected;

    if (sel < 0 || sel >= s_android_device_count)
    {
        android_dev_hide_preview();
        text(s_dialog_canvas, "Select a device to see its details", g->pane_x,
             top + 8, C_TEXT_DIM, ui12);
        return;
    }
    const AndroidDevInfo *info = &s_android_info[sel];

    /* device frame + screen (any aspect ratio) */
    int radius = (g->scr_w < g->scr_h ? g->scr_w : g->scr_h) / 8;
    if (radius < 6)
        radius = 6;
    if (radius > 22)
        radius = 22;
    fill(s_dialog_canvas, g->frame_x, g->frame_y, g->frame_w, g->frame_h,
         radius + ANDROID_DEV_BEZEL, 0xFF1B1B1Fu);
    fill(s_dialog_canvas, g->scr_x, g->scr_y, g->scr_w, g->scr_h, radius,
         M3_SURFACE_LOWEST);
    if (info->has_shot)
    {
        android_dev_show_preview(info->shot_path, g->scr_x, g->scr_y,
                                 g->scr_w, g->scr_h, radius);
    }
    else
    {
        android_dev_hide_preview();
        icon_center(s_dialog_canvas, AROMA_ICON_PHONE_ANDROID,
                    g->scr_x + g->scr_w / 2, g->scr_y + g->scr_h / 2 - 8, 28,
                    C_TEXT_FAINT);
        const char *msg = info->ok ? "No preview" : "Unavailable";
        text(s_dialog_canvas, msg,
             g->scr_x + g->scr_w / 2 - text_width(ui10, msg) / 2,
             g->scr_y + g->scr_h / 2 + 18, C_TEXT_FAINT, ui10);
    }

    if (g->info_w < 120)
        return;

    /* info column */
    char name[128], kind[32];
    android_dev_label(sel, name, sizeof(name), kind, sizeof(kind));
    char title[160];
    if (info->manufacturer[0] && info->model[0])
        snprintf(title, sizeof(title), "%s %s", info->manufacturer,
                 info->model);
    else
        snprintf(title, sizeof(title), "%s", name);
    text_fit(s_dialog_canvas, title, g->info_x, top - 2, g->info_w, C_TEXT,
             ui16);
    text(s_dialog_canvas, kind, g->info_x, top + 22, C_PRIMARY, ui10);

    int y = top + 50;
    const int row_h = 24;
    char buf[160];

    android_dev_info_row(g->info_x, y, g->info_w, "Serial",
                         s_android_devices[sel]);
    y += row_h;
    if (info->android[0])
    {
        if (info->sdk[0])
            snprintf(buf, sizeof(buf), "%s  (API %s)", info->android,
                     info->sdk);
        else
            snprintf(buf, sizeof(buf), "%s", info->android);
        android_dev_info_row(g->info_x, y, g->info_w, "Android", buf);
        y += row_h;
    }
    if (info->abi[0])
    {
        android_dev_info_row(g->info_x, y, g->info_w, "CPU ABI", info->abi);
        y += row_h;
    }
    if (info->width > 0 && info->height > 0)
    {
        if (info->density > 0)
            snprintf(buf, sizeof(buf), "%d x %d  ·  %d dpi", info->width,
                     info->height, info->density);
        else
            snprintf(buf, sizeof(buf), "%d x %d", info->width, info->height);
        android_dev_info_row(g->info_x, y, g->info_w, "Screen", buf);
        y += row_h;
    }
    if (info->battery >= 0)
    {
        text(s_dialog_canvas, "Battery", g->info_x, y + 2, C_TEXT_FAINT, ui10);
        int bx = g->info_x + 96;
        fill(s_dialog_canvas, bx, y + 5, 90, 8, 4, C_BORDER);
        int fillw = 90 * (info->battery > 100 ? 100 : info->battery) / 100;
        if (fillw > 0)
            fill(s_dialog_canvas, bx, y + 5, fillw, 8, 4,
                 info->battery <= 15 ? M3_ERROR : C_PRIMARY);
        snprintf(buf, sizeof(buf), "%d%%", info->battery);
        text(s_dialog_canvas, buf, bx + 100, y, C_TEXT, ui12);
        y += row_h;
    }
    if (info->patch[0])
    {
        android_dev_info_row(g->info_x, y, g->info_w, "Security patch",
                             info->patch);
        y += row_h;
    }

    const char *details = s_android_device_details[sel];
    char product[64], device[64], usb[64], transport[32];
    if (android_dev_detail_value(details, "product", product, sizeof(product)))
    {
        if (android_dev_detail_value(details, "device", device, sizeof(device)))
            snprintf(buf, sizeof(buf), "%s / %s", product, device);
        else
            snprintf(buf, sizeof(buf), "%s", product);
        android_dev_info_row(g->info_x, y, g->info_w, "Codename", buf);
        y += row_h;
    }
    if (android_dev_detail_value(details, "usb", usb, sizeof(usb)))
    {
        android_dev_info_row(g->info_x, y, g->info_w, "USB port", usb);
        y += row_h;
    }
    if (android_dev_detail_value(details, "transport_id", transport,
                                 sizeof(transport)))
    {
        android_dev_info_row(g->info_x, y, g->info_w, "Transport", transport);
        y += row_h;
    }
    if (!info->loaded)
    {
        text_fit(s_dialog_canvas, "Press Refresh to load device details.",
                 g->info_x, y + 6, g->info_w, C_TEXT_DIM, ui10);
    }
    else if (!info->ok)
    {
        text_fit(s_dialog_canvas,
                 "Could not read device properties (offline or unauthorized).",
                 g->info_x, y + 6, g->info_w, C_TEXT_DIM, ui10);
    }
}

static void draw_android_device_manager(void)
{
    AromaFont *ui16 = font_ui(16);
    AromaFont *ui12 = font_ui(12);
    AromaFont *ui10 = font_ui(10);
    int x = s_dialog_x;
    int y = s_dialog_y;
    int w = s_dialog_w;
    int h = s_dialog_h;
    int content_x = x + 24;
    AndroidDevGeo geo_;
    android_dev_geo(&geo_);
    int content_w = geo_.list_w;
    int list_top = android_dev_list_top();
    int list_bottom = android_dev_list_bottom();
    int footer_top = y + h - ANDROID_DEV_FOOTER_H;

    fill(s_dialog_canvas, 0, 0, win_w, win_h, 0, 0x66000000u);
    fill(s_dialog_canvas, x, y + 8, w, h, 28, 0x55000000u);
    fill(s_dialog_canvas, x, y, w, h, 28, M3_SURFACE_HIGH);
    line(s_dialog_canvas, x, y + 72, x + w, y + 72, C_BORDER, 1);
    line(s_dialog_canvas, x, footer_top, x + w, footer_top, C_BORDER, 1);

    fill(s_dialog_canvas, x + 22, y + 18, 40, 40, 20, M3_PRIMARY_CONTAINER);
    icon_center(s_dialog_canvas, AROMA_ICON_PHONE_ANDROID, x + 42, y + 38, 20,
                C_PRIMARY);
    text(s_dialog_canvas, "Android Device Manager", x + 74, y + 20, C_TEXT,
         ui16);
    text(s_dialog_canvas, "Select the device used for Build & Run", x + 74,
         y + 42, C_TEXT_DIM, ui10);

    if (s_android_device_hover == -2)
        fill(s_dialog_canvas, x + w - 46, y + 14, 28, 28, 8, C_HOVER);
    icon_center(s_dialog_canvas, AROMA_ICON_CLOSE, x + w - 32, y + 30, 15,
                C_TEXT_SOFT);


    android_dev_clamp_scroll();
    if (s_android_device_count == 0)
    {
        android_dev_hide_preview();
        int center_x = x + w / 2;
        int center_y = list_top + (list_bottom - list_top) / 2;
        fill(s_dialog_canvas, center_x - 24, center_y - 24, 48, 48, 24,
             M3_PRIMARY_CONTAINER);
        icon_center(s_dialog_canvas, AROMA_ICON_PHONE_ANDROID, center_x,
                    center_y, 24, C_PRIMARY);
        text(s_dialog_canvas, "No devices found", center_x -
             text_width(ui12, "No devices found") / 2, center_y + 42,
             C_TEXT, ui12);
    }
    else
    {
        int visible = android_dev_visible_rows();
        for (int slot = 0; slot < visible; slot++)
        {
            int index = s_android_device_scroll + slot;
            if (index >= s_android_device_count)
                break;
            int row_y = list_top + slot * (ANDROID_DEV_ROW_H +
                                           ANDROID_DEV_ROW_GAP);
            bool selected = index == s_android_device_selected;
            bool hover = index == s_android_device_hover;
            uint32_t row_bg = selected ? M3_PRIMARY_CONTAINER
                                       : (hover ? M3_SURFACE_HIGHEST
                                                : M3_SURFACE_CONTAINER);
            fill(s_dialog_canvas, content_x, row_y, content_w,
                 ANDROID_DEV_ROW_H, 10, row_bg);
            if (selected)
                line(s_dialog_canvas, content_x, row_y, content_x + content_w,
                     row_y, C_PRIMARY, 1);

            fill(s_dialog_canvas, content_x + 12, row_y + 10, 32, 32, 16,
                 selected ? M3_PRIMARY : C_SELECT);
            icon_center(s_dialog_canvas, AROMA_ICON_PHONE_ANDROID,
                        content_x + 28, row_y + 26, 18,
                        selected ? M3_ON_PRIMARY : C_TEXT_DIM);

            char label[128];
            char kind[32];
            android_dev_label(index, label, sizeof(label), kind, sizeof(kind));
            int text_w = content_w - 56 - 40;
            int tw = text_width(ui12, label);
            if (tw > text_w - 70)
                tw = text_w - 70;
            text_fit(s_dialog_canvas, label, content_x + 56, row_y + 8,
                     text_w - 70, selected ? C_TEXT : C_TEXT_SOFT, ui12);
            text(s_dialog_canvas, kind, content_x + 56 + tw + 8, row_y + 10,
                 C_TEXT_DIM, ui10);

            char sub[160];
            const AndroidDevInfo *inf = &s_android_info[index];
            if (inf->loaded && inf->ok && inf->android[0])
                snprintf(sub, sizeof(sub), "%s  ·  Android %s",
                         s_android_devices[index], inf->android);
            else
                snprintf(sub, sizeof(sub), "%s", s_android_devices[index]);
            text_fit(s_dialog_canvas, sub, content_x + 56, row_y + 29,
                     text_w, C_TEXT_DIM, ui10);

            if (selected)
            {
                icon_center(s_dialog_canvas, AROMA_ICON_CHECK,
                            content_x + content_w - 22, row_y + 26, 14,
                            M3_ON_PRIMARY);
            }
        }

        int visible_rows = android_dev_visible_rows();
        if (s_android_device_count > visible_rows)
        {
            int track_x = content_x + content_w + 6;
            int track_y = list_top + 2;
            int track_h = list_bottom - list_top - 4;
            int thumb_h = track_h * visible_rows / s_android_device_count;
            if (thumb_h < 28)
                thumb_h = 28;
            int maximum = s_android_device_count - visible_rows;
            int thumb_y = track_y;
            if (maximum > 0)
                thumb_y += (track_h - thumb_h) * s_android_device_scroll /
                           maximum;
            fill(s_dialog_canvas, track_x, track_y, 3, track_h, 2,
                 C_BORDER_SOFT);
            fill(s_dialog_canvas, track_x, thumb_y, 3, thumb_h, 2,
                 C_TEXT_DIM);
        }

        if (geo_.detail)
        {
            line(s_dialog_canvas, geo_.pane_x - 10, list_top - 16,
                 geo_.pane_x - 10, list_bottom, C_BORDER, 1);
            android_dev_draw_detail(&geo_);
        }
        else
            android_dev_hide_preview();
    }

    int button_y = footer_top + 15;
    int setup_x = x + w - 24 - 150;
    int refresh_x = setup_x - 10 - 100;
    fill(s_dialog_canvas, refresh_x, button_y, 100, 30, 8,
         M3_SURFACE_CONTAINER);
    icon_center(s_dialog_canvas, AROMA_ICON_REFRESH, refresh_x + 22,
                button_y + 15, 14, C_TEXT_SOFT);
    text(s_dialog_canvas, s_android_scan_running ? "Loading..." : "Refresh",
         refresh_x + 34, button_y + 8, C_TEXT_SOFT, ui10);

    fill(s_dialog_canvas, setup_x, button_y, 150, 30, 8, M3_PRIMARY);
    icon_center(s_dialog_canvas, AROMA_ICON_BUILD, setup_x + 24,
                button_y + 15, 14, M3_ON_PRIMARY);
    text(s_dialog_canvas, "Setup Android", setup_x + 38, button_y + 8,
         M3_ON_PRIMARY, ui10);
}

static bool plugin_hit(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void plugin_draw_button(const char *icon, const char *label, int bx,
                               int by, int bw, int bh, bool primary,
                               AromaFont *font)
{
    fill(s_dialog_canvas, bx, by, bw, bh, 8,
         primary ? M3_PRIMARY : M3_SURFACE_CONTAINER);
    icon_center(s_dialog_canvas, icon, bx + 20, by + bh / 2, 14,
                primary ? M3_ON_PRIMARY : C_TEXT_SOFT);
    text(s_dialog_canvas, label, bx + 34, by + 8,
         primary ? M3_ON_PRIMARY : C_TEXT_SOFT, font);
}

static void draw_plugins_dialog(void)
{
    AromaFont *ui16 = font_ui(16);
    AromaFont *ui12 = font_ui(12);
    AromaFont *ui10 = font_ui(10);
    PluginGeo g;
    plugin_dlg_geo(&g);
    plugin_clamp_scroll();
    int x = s_dialog_x, y = s_dialog_y, w = s_dialog_w, h = s_dialog_h;

    fill(s_dialog_canvas, 0, 0, win_w, win_h, 0, 0x66000000u);
    fill(s_dialog_canvas, x, y + 8, w, h, 28, 0x55000000u);
    fill(s_dialog_canvas, x, y, w, h, 28, M3_SURFACE_HIGH);
    line(s_dialog_canvas, x, y + 72, x + w, y + 72, C_BORDER, 1);
    line(s_dialog_canvas, x, g.footer_top, x + w, g.footer_top, C_BORDER, 1);

    int loaded = 0;
    for (int i = 0; i < s_plugin_count; i++)
        if (s_plugins[i].loaded)
            loaded++;
    char sub[96];
    snprintf(sub, sizeof(sub), "%d installed  ·  %d loaded  ·  %d commands",
             s_plugin_count, loaded, s_plugin_cmd_count);
    fill(s_dialog_canvas, x + 22, y + 18, 40, 40, 20, M3_PRIMARY_CONTAINER);
    icon_center(s_dialog_canvas, AROMA_ICON_SETTINGS, x + 42, y + 38, 20,
                C_PRIMARY);
    text(s_dialog_canvas, "Plugins", x + 74, y + 20, C_TEXT, ui16);
    text(s_dialog_canvas, sub, x + 74, y + 42, C_TEXT_DIM, ui10);
    icon_center(s_dialog_canvas, AROMA_ICON_CLOSE, g.close_x + 14,
                g.close_y + 14, 15, C_TEXT_SOFT);

    if (s_plugin_count == 0)
    {
        int cx = x + w / 2, cy = g.list_top + (g.list_bottom - g.list_top) / 2;
        const char *a = "No plugins installed";
        const char *b = "Drop .so / .dylib files into ~/.config/aromaui/plugins";
        text(s_dialog_canvas, a, cx - text_width(ui12, a) / 2, cy - 14, C_TEXT,
             ui12);
        text(s_dialog_canvas, b, cx - text_width(ui10, b) / 2, cy + 8,
             C_TEXT_DIM, ui10);
    }

    for (int slot = 0; slot < g.rows_visible; slot++)
    {
        int index = s_plugin_scroll + slot;
        if (index >= s_plugin_count)
            break;
        const PluginEntry *p = &s_plugins[index];
        int ry = g.list_top + slot * (PLUGIN_ROW_H + PLUGIN_ROW_GAP);
        bool sel = index == s_plugin_sel;
        fill(s_dialog_canvas, g.list_x, ry, g.list_w, PLUGIN_ROW_H, 10,
             sel ? M3_PRIMARY_CONTAINER : M3_SURFACE_CONTAINER);
        fill(s_dialog_canvas, g.list_x + 12, ry + 12, 32, 32, 16,
             sel ? M3_PRIMARY : C_SELECT);
        icon_center(s_dialog_canvas,
                    p->loaded ? AROMA_ICON_CHECK : AROMA_ICON_BUILD,
                    g.list_x + 28, ry + 28, 18,
                    sel ? M3_ON_PRIMARY : C_TEXT_DIM);

        int text_w = g.list_w - 56 - 80;
        text_fit(s_dialog_canvas, p->name, g.list_x + 56, ry + 9, text_w - 70,
                 sel ? C_TEXT : C_TEXT_SOFT, ui12);
        if (p->project)
            text(s_dialog_canvas, "project",
                 g.list_x + 56 + (text_w - 60), ry + 11, C_TEXT_DIM, ui10);

        char detail[200];
        uint32_t detail_color = C_TEXT_DIM;
        if (p->error[0])
        {
            snprintf(detail, sizeof(detail), "%s", p->error);
            detail_color = 0xFFE5484Du;
        }
        else if (!p->enabled)
            snprintf(detail, sizeof(detail), "Disabled");
        else
            snprintf(detail, sizeof(detail), "Loaded  ·  %d command%s",
                     p->commands, p->commands == 1 ? "" : "s");
        text_fit(s_dialog_canvas, detail, g.list_x + 56, ry + 31, text_w,
                 detail_color, ui10);

        int tx = g.list_x + g.list_w - 56, ty = ry + 18;
        fill(s_dialog_canvas, tx, ty, 40, 20, 10,
             p->enabled ? M3_PRIMARY : C_BORDER);
        fill(s_dialog_canvas, tx + (p->enabled ? 22 : 2), ty + 2, 16, 16, 8,
             p->enabled ? M3_ON_PRIMARY : C_TEXT_DIM);
    }

    if (s_plugin_count > g.rows_visible)
    {
        int track_x = g.list_x + g.list_w + 6;
        int track_h = g.list_bottom - g.list_top - 4;
        int thumb_h = track_h * g.rows_visible / s_plugin_count;
        if (thumb_h < 28)
            thumb_h = 28;
        int maximum = s_plugin_count - g.rows_visible;
        int thumb_y = g.list_top + 2 +
                      (track_h - thumb_h) * s_plugin_scroll / maximum;
        fill(s_dialog_canvas, track_x, g.list_top + 2, 3, track_h, 2,
             C_BORDER_SOFT);
        fill(s_dialog_canvas, track_x, thumb_y, 3, thumb_h, 2, C_TEXT_DIM);
    }

    plugin_draw_button(AROMA_ICON_CHECK,
                       s_plugin_allow_project ? "Project plugins: allowed"
                                              : "Project plugins: blocked",
                       g.project_x, g.btn_y, g.project_w, g.btn_h, false,
                       ui10);
    plugin_draw_button(AROMA_ICON_REFRESH, "Reload", g.reload_x, g.btn_y,
                       g.reload_w, g.btn_h, false, ui10);
    plugin_draw_button(AROMA_ICON_FOLDER_OPEN, "Open Folder", g.folder_x,
                       g.btn_y, g.folder_w, g.btn_h, true, ui10);
}

static bool plugins_dialog_on_click(int x, int y)
{
    PluginGeo g;
    plugin_dlg_geo(&g);
    if (plugin_hit(x, y, g.close_x, g.close_y, g.close_s, g.close_s) ||
        !plugin_hit(x, y, s_dialog_x, s_dialog_y, s_dialog_w, s_dialog_h))
    {
        close_dialog();
        return true;
    }
    if (plugin_hit(x, y, g.reload_x, g.btn_y, g.reload_w, g.btn_h))
    {
        ide_plugins_load();
        toast("Plugins reloaded");
    }
    else if (plugin_hit(x, y, g.folder_x, g.btn_y, g.folder_w, g.btn_h))
        plugin_open_folder();
    else if (plugin_hit(x, y, g.project_x, g.btn_y, g.project_w, g.btn_h))
        plugin_toggle_project();
    else if (x >= g.list_x && x < g.list_x + g.list_w && y >= g.list_top &&
             y < g.list_bottom)
    {
        int slot = (y - g.list_top) / (PLUGIN_ROW_H + PLUGIN_ROW_GAP);
        int index = s_plugin_scroll + slot;
        if (index >= 0 && index < s_plugin_count)
        {
            s_plugin_sel = index;
            if (x >= g.list_x + g.list_w - 70)
                plugin_toggle(index);
        }
    }
    draw_dialog();
    return true;
}

static bool plugins_dialog_on_key(uint32_t key)
{
    if (key == 27 || key == 0xFF1B)
    {
        close_dialog();
        return true;
    }
    if (s_plugin_count > 0 && (key == 0xFF52 || key == 0xFF54))
    {
        s_plugin_sel += key == 0xFF52 ? -1 : 1;
        if (s_plugin_sel < 0)
            s_plugin_sel = s_plugin_count - 1;
        if (s_plugin_sel >= s_plugin_count)
            s_plugin_sel = 0;
    }
    else if (key == 0x20 || key == 13 || key == 10 || key == 0xFF0D)
        plugin_toggle(s_plugin_sel);
    else if (key == 'r' || key == 'R')
    {
        ide_plugins_load();
        toast("Plugins reloaded");
    }
    else if (key == 'f' || key == 'F')
        plugin_open_folder();
    draw_dialog();
    return true;
}

static void draw_dialog(void)
{
    if (!s_dialog_canvas)
        return;
    aroma_canvas_reset(s_dialog_canvas);
    if (!s_dialog_open)
    {
        wizard_hide_images();
        android_dev_hide_preview();
        return;
    }
    if (s_dialog_mode != IDE_DIALOG_NEW_PROJECT)
        wizard_hide_images();
    if (s_dialog_mode != IDE_DIALOG_ANDROID_DEVICES)
        android_dev_hide_preview();
    if (s_dialog_mode == IDE_DIALOG_PROPERTIES)
    {
        draw_properties_dialog();
        return;
    }
    if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
    {
        wizard_draw();
        return;
    }
    if (s_dialog_mode == IDE_DIALOG_COMMAND_PALETTE)
    {
        draw_cmd_palette();
        return;
    }
    if (s_dialog_mode == IDE_DIALOG_ANDROID_DEVICES)
    {
        draw_android_device_manager();
        return;
    }
    if (s_dialog_mode == IDE_DIALOG_PLUGINS)
    {
        draw_plugins_dialog();
        return;
    }

    AromaFont *ui12 = font_ui(12);
    AromaFont *ui10 = font_ui(10);
    AromaFont *mono13 = font_mono(13);
    AromaFont *mono11 = font_mono(11);

    fill(s_dialog_canvas, 0, 0, win_w, win_h, 0, 0x66000000u);
    fill(s_dialog_canvas, s_dialog_x, s_dialog_y + 6, s_dialog_w, s_dialog_h, 28,
         0x44000000u);
    fill(s_dialog_canvas, s_dialog_x, s_dialog_y, s_dialog_w, s_dialog_h, 28,
         M3_SURFACE_HIGH);

    const char *title = "NEW FILE";
    const char *hint = "Create a file inside the open project";
    const char *placeholder = "src/new_file.c";
    if (s_dialog_mode == IDE_DIALOG_OPEN_FILE)
    {
        title = "OPEN FILE";
        hint = "Enter a project-relative path or a file name";
        placeholder = "src/main.c";
    }
    else if (s_dialog_mode == IDE_DIALOG_SEARCH)
    {
        title = "SEARCH WORKSPACE";
        hint = "Find text in every file of the project";
        placeholder = "language server";
    }
    else if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
    {
        title = "NEW PROJECT";
        hint = "Enter project name and optional path (name|path)";
        placeholder = "my_app|/home/user/projects";
    }
    else if (s_dialog_mode == IDE_DIALOG_OPEN_PROJECT)
    {
        title = "OPEN PROJECT";
        hint = "Enter path to a folder containing aroma.json";
        placeholder = "/home/user/projects/my_app";
    }
    else if (s_dialog_mode == IDE_DIALOG_COMMAND_PALETTE)
    {
        title = "COMMAND PALETTE";
        hint = "Type a command name to execute";
        placeholder = "> build";
    }
    else if (s_dialog_mode == IDE_DIALOG_BUG_REPORT)
    {
        title = "REPORT A BUG";
        hint = "Describe what went wrong and what you expected";
        placeholder = "e.g. Chip does not resize when zooming";
    }

    text(s_dialog_canvas, title, s_dialog_x + 28, s_dialog_y + 22, C_TEXT, ui12);
    text(s_dialog_canvas, hint, s_dialog_x + 28, s_dialog_y + 44, C_TEXT_DIM, ui10);

    fill(s_dialog_canvas, s_dialog_x + 28, s_dialog_y + 76, s_dialog_w - 56, 42, 5,
         M3_SURFACE_CONTAINER);
    fill(s_dialog_canvas, s_dialog_x + 28, s_dialog_y + 76, s_dialog_w - 56, 1, 0,
         M3_OUTLINE_VAR);
    if (s_dialog_mode == IDE_DIALOG_SEARCH)
        icon_center(s_dialog_canvas, AROMA_ICON_SEARCH, s_dialog_x + 48,
                    s_dialog_y + 97, 15, C_TEXT_DIM);
    else if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
        icon_center(s_dialog_canvas, AROMA_ICON_ADD, s_dialog_x + 48,
                    s_dialog_y + 97, 15, C_TEXT_DIM);
    else if (s_dialog_mode == IDE_DIALOG_OPEN_PROJECT)
        icon_center(s_dialog_canvas, AROMA_ICON_FOLDER_OPEN, s_dialog_x + 48,
                    s_dialog_y + 97, 15, C_TEXT_DIM);
    else if (s_dialog_mode == IDE_DIALOG_COMMAND_PALETTE)
        icon_center(s_dialog_canvas, AROMA_ICON_KEYBOARD, s_dialog_x + 48,
                    s_dialog_y + 97, 15, C_TEXT_DIM);
    else if (s_dialog_mode == IDE_DIALOG_BUG_REPORT)
        icon_center(s_dialog_canvas, AROMA_ICON_BUG_REPORT, s_dialog_x + 48,
                    s_dialog_y + 97, 15, C_TEXT_DIM);
    else
        icon_center(s_dialog_canvas, AROMA_ICON_DESCRIPTION, s_dialog_x + 48,
                    s_dialog_y + 97, 15, C_TEXT_DIM);
    if (s_dialog_text[0])
        text_fit(s_dialog_canvas, s_dialog_text, s_dialog_x + 66, s_dialog_y + 89,
                 s_dialog_w - 112, C_TEXT, mono13);
    else
        text(s_dialog_canvas, placeholder, s_dialog_x + 66, s_dialog_y + 89,
             C_TEXT_FAINT, mono13);
    int caret_x = s_dialog_x + 66 +
                  text_width(mono13, s_dialog_text[0] ? s_dialog_text : "");
    if (caret_x > s_dialog_x + s_dialog_w - 52)
        caret_x = s_dialog_x + s_dialog_w - 52;
    fill(s_dialog_canvas, caret_x, s_dialog_y + 88, 1, 21, 0, C_PRIMARY);

    if (s_dialog_error[0])
        text_fit(s_dialog_canvas, s_dialog_error, s_dialog_x + 28, s_dialog_y + 128,
                 s_dialog_w - 56, C_RED, ui10);
    else if (s_dialog_mode == IDE_DIALOG_BUG_REPORT)
        text(s_dialog_canvas,
             "Saved to .studio/bug-reports/ with project and designer details",
             s_dialog_x + 28, s_dialog_y + 128, C_TEXT_FAINT, ui10);
    else
        text(s_dialog_canvas, "Project-relative paths keep the workspace tidy",
             s_dialog_x + 28, s_dialog_y + 128, C_TEXT_FAINT, ui10);

    fill(s_dialog_canvas, s_dialog_x + 1, s_dialog_y + s_dialog_h - 37,
         s_dialog_w - 2, 1, 0, C_BORDER);
    text(s_dialog_canvas, "Enter", s_dialog_x + 28, s_dialog_y + s_dialog_h - 24,
         C_TEXT_SOFT, mono11);
    text(s_dialog_canvas, "confirm", s_dialog_x + 64, s_dialog_y + s_dialog_h - 24,
         C_TEXT_FAINT, ui10);
    text(s_dialog_canvas, "Esc", s_dialog_x + 124, s_dialog_y + s_dialog_h - 24,
         C_TEXT_SOFT, mono11);
    text(s_dialog_canvas, "cancel", s_dialog_x + 148, s_dialog_y + s_dialog_h - 24,
         C_TEXT_FAINT, ui10);
    text(s_dialog_canvas, "Ctrl+S saves the active file", s_dialog_x + 312,
         s_dialog_y + s_dialog_h - 24, C_TEXT_FAINT, ui10);
}

static bool cmd_palette_on_key(uint32_t key)
{
    bool esc = (key == 27 || key == 0xFF1B);
    bool enter = (key == 13 || key == 10 || key == 0xFF0D || key == 0xFF8D);
    bool up = (key == 0xFF52);
    bool down = (key == 0xFF54);
    bool page_up = (key == 0xFF55);
    bool page_down = (key == 0xFF56);
    bool home = (key == 0xFF50);
    bool end = (key == 0xFF57);
    bool bs = (key == 8 || key == 0xFF08 || key == 0x7F);

    if (esc)
    {
        close_dialog();
        return true;
    }
    if (enter)
    {
        cmd_palette_execute_selected();
        return true;
    }
    if (up)
    {
        if (s_cmd_selected > 0)
            s_cmd_selected--;
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    if (down)
    {
        if (s_cmd_selected < s_cmd_filtered_count - 1)
            s_cmd_selected++;
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    if (page_up)
    {
        int visible = CMD_LIST_MAX;
        if (visible < 1)
            visible = 1;
        s_cmd_selected -= visible;
        if (s_cmd_selected < 0)
            s_cmd_selected = 0;
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    if (page_down)
    {
        int visible = CMD_LIST_MAX;
        if (visible < 1)
            visible = 1;
        s_cmd_selected += visible;
        if (s_cmd_selected >= s_cmd_filtered_count)
            s_cmd_selected = s_cmd_filtered_count > 0 ? s_cmd_filtered_count - 1 : 0;
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    if (home)
    {
        s_cmd_selected = 0;
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    if (end)
    {
        s_cmd_selected = s_cmd_filtered_count > 0 ? s_cmd_filtered_count - 1 : 0;
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    if (bs)
    {
        if (s_cmd_filter_len > 0)
            s_cmd_filter[--s_cmd_filter_len] = '\0';
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    if (key >= 32 && key <= 126 && s_cmd_filter_len + 1 < sizeof(s_cmd_filter))
    {
        s_cmd_filter[s_cmd_filter_len++] = (char)key;
        s_cmd_filter[s_cmd_filter_len] = '\0';
        cmd_palette_filter();
        draw_dialog();
        return true;
    }
    return true;
}

static bool dialog_on_move(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_dialog_open || !event || event->event_type != EVENT_TYPE_MOUSE_MOVE)
        return true;
    int x = event->data.mouse.x;
    int y = event->data.mouse.y;
    if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
    {
        wizard_on_move(x, y);
        return true;
    }
    if (s_dialog_mode != IDE_DIALOG_ANDROID_DEVICES)
        return true;
    int hover = android_dev_row_at(x, y);
    if (android_dev_close_hit(x, y))
        hover = -2;
    if (hover != s_android_device_hover)
    {
        s_android_device_hover = hover;
        draw_dialog();
    }
    return true;
}

static bool dialog_on_exit(AromaEvent *event, void *user_data)
{
    (void)event;
    (void)user_data;
    if (!s_dialog_open)
        return true;
    if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT && s_wizard_hover != -1)
    {
        s_wizard_hover = -1;
        draw_dialog();
        return true;
    }
    if (s_dialog_mode == IDE_DIALOG_ANDROID_DEVICES &&
        s_android_device_hover != -1)
    {
        s_android_device_hover = -1;
        draw_dialog();
    }
    return true;
}

static bool dialog_on_key(AromaEvent *event, void *user_data)
{    (void)user_data;
    if (!s_dialog_open || !event || event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;
    if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
        return wizard_on_key(event);

    if (s_dialog_mode == IDE_DIALOG_PROPERTIES)
        return props_on_key(event->data.key.key_code);

    if (s_dialog_mode == IDE_DIALOG_COMMAND_PALETTE)
        return cmd_palette_on_key(event->data.key.key_code);
    if (s_dialog_mode == IDE_DIALOG_PLUGINS)
        return plugins_dialog_on_key(event->data.key.key_code);
    if (s_dialog_mode == IDE_DIALOG_ANDROID_DEVICES)
    {
        uint32_t key = event->data.key.key_code;
        if (key == 27 || key == 0xFF1B)
        {
            close_dialog();
            return true;
        }
        if (s_android_device_count > 0 &&
            (key == 0xFF52 || key == 0xFF54))
        {
            int next = s_android_device_selected;
            if (next < 0)
                next = 0;
            else
                next += key == 0xFF52 ? -1 : 1;
            if (next < 0)
                next = s_android_device_count - 1;
            if (next >= s_android_device_count)
                next = 0;
            project_android_select_device(next);
            android_dev_ensure_visible(next);
            draw_dialog();
            return true;
        }
        if (key == 13 || key == 10 || key == 0xFF0D)
        {
            if (s_android_device_selected >= 0)
                project_android_select_device(s_android_device_selected);
            draw_dialog();
            return true;
        }
        if (key == 0x20)
        {
            android_scan_start(false, true);
            return true;
        }
        return true;
    }

    uint32_t key = event->data.key.key_code;
    if (key == 27 || key == 0xFF1B)
    {
        close_dialog();
        return true;
    }
    if (key == 13 || key == 10 || key == 0xFF0D)
    {
        dialog_submit();
        return true;
    }
    if (key == 8 || key == 0xFF08 || key == 0x007F)
    {
        if (s_dialog_length > 0)
            s_dialog_text[--s_dialog_length] = '\0';
        s_dialog_error[0] = '\0';
        draw_dialog();
        return true;
    }
    if (key >= 32 && key <= 126 && s_dialog_length + 1 < sizeof(s_dialog_text))
    {
        s_dialog_text[s_dialog_length++] = (char)key;
        s_dialog_text[s_dialog_length] = '\0';
        s_dialog_error[0] = '\0';
        draw_dialog();
        return true;
    }
    return true;
}

static bool dialog_on_click(AromaEvent *event, void *user_data)
{
    (void)user_data;
    if (!s_dialog_open)
        return false;
    int x = event->data.mouse.x;
    int y = event->data.mouse.y;
    if (s_dialog_mode == IDE_DIALOG_NEW_PROJECT)
    {
        wizard_geometry();
        if (x < s_wiz_x || x >= s_wiz_x + s_wiz_w || y < s_wiz_y ||
            y >= s_wiz_y + s_wiz_h)
            close_dialog();
        else
            wizard_on_click(x, y);
        return true;
    }
    if (s_dialog_mode == IDE_DIALOG_PROPERTIES)
        return props_on_click(x, y);
    if (s_dialog_mode == IDE_DIALOG_PLUGINS)
        return plugins_dialog_on_click(x, y);
    if (s_dialog_mode == IDE_DIALOG_ANDROID_DEVICES)
    {
        if (android_dev_close_hit(x, y))
        {
            close_dialog();
            return true;
        }
        if (x < s_dialog_x || x >= s_dialog_x + s_dialog_w ||
            y < s_dialog_y || y >= s_dialog_y + s_dialog_h)
        {
            close_dialog();
            return true;
        }
        int device_index = android_dev_row_at(x, y);
        if (device_index >= 0)
        {
            project_android_select_device(device_index);
            draw_dialog();
            return true;
        }
        if (android_dev_refresh_hit(x, y))
        {
            android_scan_start(false, true);
            return true;
        }
        if (android_dev_setup_hit(x, y))
        {
            close_dialog();
            project_android_setup();
            return true;
        }
        return true;
    }
    if (x < s_dialog_x || x >= s_dialog_x + s_dialog_w || y < s_dialog_y ||
        y >= s_dialog_y + s_dialog_h)
        close_dialog();
    else
    {
        int btn_w2 = 100, btn_h2 = 28, btn_x2 = s_dialog_x + s_dialog_w - 136,
            btn_y2 = s_dialog_y + s_dialog_h - 36;
        if (x >= btn_x2 && x < btn_x2 + btn_w2 && y >= btn_y2 &&
            y < btn_y2 + btn_h2)
            dialog_submit();
        else if (x >= btn_x2 + btn_w2 + 8 && x < btn_x2 + 2 * btn_w2 + 8 &&
                 y >= btn_y2 && y < btn_y2 + btn_h2)
            close_dialog();
    }
    return true;
}

static void draw_menu(void)
{
    if (!s_menu_canvas)
        return;
    aroma_canvas_reset(s_menu_canvas);

    bool hiding = s_menu_hiding;
    if (!s_menu_open && !s_window_menu_open && !hiding)
        return;

    float reveal = s_menu_reveal;
    if (reveal < 0.0f)
        reveal = 0.0f;
    if (reveal > 1.0f)
        reveal = 1.0f;

    bool window_mode = s_window_menu_open ||
                       (hiding && s_menu_last_window_menu);
    if (window_mode)
    {
        int x = s_window_menu_x;
        int y = TITLE_H;
        int w = 170;
        int full_h = 4 * MENU_ITEM_H + 12;
        int h = (int)((float)full_h * reveal + 0.5f);
        if (h <= 0)
            return;
        fill(s_menu_canvas, x + 4, y + 6, w, h, 8, 0x33000000u);
        fill(s_menu_canvas, x, y, w, h, 8, M3_SURFACE_CONTAINER_HIGH);
        for (int i = 0; i < 3; i++)
        {
            int item_y = y + 6 + i * MENU_ITEM_H;
            if (item_y + MENU_ITEM_H > y + h)
                break;
            text(s_menu_canvas,
                 i == 0 ? "Minimize"
                        : (i == 1 ? "Maximize / Restore" : "Close"),
                 x + 14, item_y, C_TEXT_SOFT, font_ui(11));
        }
        return;
    }

    AromaFont *ui13 = font_ui(13);
    AromaFont *ui12 = font_ui(12);
    const MenuItem *items = k_menu_items[s_menu_index];
    int count = k_menu_item_counts[s_menu_index];
    int panel_x = menu_panel_x();
    int full_height = menu_item_y(count - 1) + MENU_DROPDOWN_ITEM_H + 10;
    int panel_height = (int)((float)full_height * reveal + 0.5f);
    s_menu_panel_x = panel_x;
    if (panel_height <= 0)
        return;

    fill(s_menu_canvas, panel_x + 4, MENU_panel_y + 6, MENU_panel_w,
         panel_height, 8, 0x33000000u);
    fill(s_menu_canvas, panel_x, MENU_panel_y, MENU_panel_w, panel_height, 8,
         C_BORDER_SOFT);
    if (panel_height > 2)
        fill(s_menu_canvas, panel_x + 1, MENU_panel_y + 1, MENU_panel_w - 2,
             panel_height - 2, 7, M3_SURFACE_CONTAINER_HIGH);

    int panel_bottom = MENU_panel_y + panel_height;
    for (int i = 0; i < count; i++)
    {
        int y = menu_item_y(i);
        if (y + MENU_DROPDOWN_ITEM_H > panel_bottom)
            break;
        if (s_menu_hover == i)
            fill(s_menu_canvas, panel_x + 6, y, MENU_panel_w - 12,
                 MENU_DROPDOWN_ITEM_H, 10, C_SELECT);
        text(s_menu_canvas, items[i].label, panel_x + 18, y + 9,
             s_menu_hover == i ? C_ON_SELECT : C_TEXT, ui13);
        int shortcut_width = text_width(ui12, items[i].shortcut);
        text(s_menu_canvas, items[i].shortcut,
             panel_x + MENU_panel_w - 18 - shortcut_width, y + 10,
             s_menu_hover == i ? C_ON_SELECT : C_TEXT_FAINT, ui12);
    }
    if (k_menu_separator_before[s_menu_index] < count)
    {
        int sep_y = menu_item_y(k_menu_separator_before[s_menu_index]) - 4;
        if (sep_y < panel_bottom)
            line(s_menu_canvas, panel_x + 10, sep_y,
                 panel_x + MENU_panel_w - 10, sep_y, C_BORDER, 1);
    }
}

static void menu_finish_hide(void)
{
    if (s_menu_open || s_window_menu_open)
        return;
    s_menu_hiding = false;
    s_menu_reveal = 0.0f;
    if (s_menu_canvas)
    {
        aroma_node_set_hidden(s_menu_canvas, true);
        aroma_canvas_reset(s_menu_canvas);
        aroma_node_invalidate(s_menu_canvas);
    }
    draw_title();
}

/* The menu opens and closes instantly: no reveal or fade animation. */
static void menu_animate_show(void)
{
    if (!s_menu_canvas)
        return;
    s_menu_hiding = false;
    s_menu_last_window_menu = s_window_menu_open;
    aroma_node_set_hidden(s_menu_canvas, false);
    s_menu_reveal = 1.0f;
    draw_menu();
    aroma_ui_request_redraw(aroma_ui_get_window_at(0));
}

static void menu_animate_hide(void)
{
    s_menu_hiding = true;
    s_menu_reveal = 0.0f;
    menu_finish_hide();
}

static uint32_t ide_scale_alpha(uint32_t color, float alpha)
{
    if (alpha < 0.0f)
        alpha = 0.0f;
    if (alpha > 1.0f)
        alpha = 1.0f;
    uint32_t base = (color >> 24) & 0xFFu;
    uint32_t scaled = (uint32_t)((float)base * alpha + 0.5f);
    if (scaled == 0)
        scaled = 1;
    return (color & 0x00FFFFFFu) | (scaled << 24);
}

static uint32_t ide_mix_rgb(uint32_t from, uint32_t to, float t)
{
    if (t <= 0.0f)
        return from | 0xFF000000u;
    if (t >= 1.0f)
        return to | 0xFF000000u;
    uint8_t r1, g1, b1, r2, g2, b2;
    aroma_color_extract_rgb(from, &r1, &g1, &b1);
    aroma_color_extract_rgb(to, &r2, &g2, &b2);
    uint8_t r = (uint8_t)((float)r1 + ((float)r2 - (float)r1) * t);
    uint8_t g = (uint8_t)((float)g1 + ((float)g2 - (float)g1) * t);
    uint8_t b = (uint8_t)((float)b1 + ((float)b2 - (float)b1) * t);
    return aroma_color_rgba(r, g, b, 0xFF);
}