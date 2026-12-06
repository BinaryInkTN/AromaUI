
#define ONBOARDING_STEP_COUNT 3
#define ONBOARDING_EDITOR_SIZE_COUNT 5
#define ONBOARDING_SUMMARY_ROWS 6

enum
{
    ONBOARDING_HIT_NONE = -1,
    ONBOARDING_HIT_PRESET = 100,
    ONBOARDING_HIT_ACCENT = 200,
    ONBOARDING_HIT_FONT = 300,
    ONBOARDING_HIT_LINE_NUMBERS = 400,
    ONBOARDING_HIT_WORD_WRAP,
    ONBOARDING_HIT_AUTO_SAVE,
    ONBOARDING_HIT_BACK = 500,
    ONBOARDING_HIT_NEXT,
    ONBOARDING_HIT_SKIP,
    ONBOARDING_HIT_STEP = 600,
    ONBOARDING_HIT_FLOW_PREV = 700,
    ONBOARDING_HIT_FLOW_NEXT,
    ONBOARDING_HIT_FILTER = 720
};

typedef struct OnboardingLayout
{
    bool compact;

    int col_x, col_w;
    int icon_x, icon_y, icon_s;
    int title_y, title_h, title_size;
    int sub_y;
    int body_y;

    int next_x, next_y, next_w, next_h;
    int back_x, back_y, back_w, back_h;
    int skip_x, skip_y, skip_w, skip_h;
    int dots_y;

    int flow_cx, flow_y, flow_w, flow_h, flow_label_y;
    int flow_arrow_s, flow_arrow_y, flow_arrow_l_x, flow_arrow_r_x;
    int filter_x, filter_y, filter_w, filter_h, filter_cell;
    bool accent_visible;
    int accent_x, accent_y, accent_gap;

    int group_x, group_w;
    int fontrow_y, fontrow_h;
    int seg_x, seg_y, seg_w, seg_h, seg_cell;
    int toggles_y, toggle_row_h;
    bool preview_visible;
    int preview_y, preview_h;

    int summary_y, summary_row_h, summary_rows;
    bool shortcuts_visible;
    int shortcuts_y;
} OnboardingLayout;

static bool s_onboarding_active;
static bool s_onboarding_requested;
static int s_onboarding_step;
static int s_onboarding_hover = ONBOARDING_HIT_NONE;
static bool s_settings_loaded;
static bool s_setup_complete;

static float s_onboarding_flow_pos;
static uint64_t s_onboarding_flow_ms;
static float s_onboarding_scroll_acc;
static int s_onboarding_filter;

static void onboarding_redraw(void);

static const int k_onboarding_editor_sizes[ONBOARDING_EDITOR_SIZE_COUNT] = {
    10, 11, 12, 14, 16};
static const char *const k_onboarding_accent_names[5] = {
    "Blue", "Purple", "Green", "Orange", "Red"};
static const char *const k_onboarding_step_titles[ONBOARDING_STEP_COUNT] = {
    "Welcome to AromaUI Studio", "Set up your editor", "You're all set"};
static const char *const k_onboarding_step_subtitles[ONBOARDING_STEP_COUNT] = {
    "Flip through the themes with the arrow keys, the scroll wheel or a click. "
    "You can change this at any time in Settings.",
    "Pick comfortable defaults for writing code. Everything here is also "
    "available in Settings.",
    "Studio is ready with the setup below. You can run this assistant again "
    "from the home screen whenever you like."};
static const char *const k_onboarding_step_icons[ONBOARDING_STEP_COUNT] = {
    AROMA_ICON_PALETTE, AROMA_ICON_CODE, AROMA_ICON_CHECK_CIRCLE};

static bool onboarding_point_in(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static int onboarding_min(int a, int b) { return a < b ? a : b; }
static int onboarding_max(int a, int b) { return a > b ? a : b; }

static void onboarding_dot_rect(const OnboardingLayout *l, int index, int *x,
                                int *w)
{
    const int dot = 8, active = 22, gap = 10;
    int total = active + (ONBOARDING_STEP_COUNT - 1) * dot +
                (ONBOARDING_STEP_COUNT - 1) * gap;
    int cx = (win_w - total) / 2;
    for (int i = 0; i < index; i++)
        cx += (i == s_onboarding_step ? active : dot) + gap;
    *x = cx;
    *w = index == s_onboarding_step ? active : dot;
    (void)l;
}

static void onboarding_layout(OnboardingLayout *l)
{
    memset(l, 0, sizeof(*l));

    l->compact = win_h < 700;

    l->col_w = onboarding_min(640, win_w - 48);
    if (l->col_w < 320)
        l->col_w = win_w - 16;
    l->col_x = (win_w - l->col_w) / 2;

    int y = TITLE_H + (win_h < 800 ? 24 : 52);
    if (!l->compact)
    {
        l->icon_s = 48;
        l->icon_x = (win_w - l->icon_s) / 2;
        l->icon_y = y;
        y += l->icon_s + 12;
    }
    l->title_size = l->compact ? 28 : 34;
    l->title_h = l->compact ? 34 : 42;
    l->title_y = y;
    l->sub_y = l->title_y + l->title_h + 8;
    l->body_y = l->sub_y + 2 * 21 + (l->compact ? 18 : 30);

    l->next_h = 44;
    l->next_w = s_onboarding_step == ONBOARDING_STEP_COUNT - 1 ? 300 : 260;
    if (l->next_w > l->col_w)
        l->next_w = l->col_w;
    l->next_x = (win_w - l->next_w) / 2;
    l->next_y = win_h - (l->compact ? 84 : 104);
    l->dots_y = l->next_y + l->next_h + (l->compact ? 16 : 24);

    l->back_w = 72;
    l->back_h = 32;
    l->back_x = l->col_x;
    l->back_y = l->next_y + (l->next_h - l->back_h) / 2;
    l->skip_w = 72;
    l->skip_h = 32;
    l->skip_x = l->col_x + l->col_w - l->skip_w;
    l->skip_y = l->back_y;

    int avail = l->next_y - 16 - l->body_y;

    {
        const int label_h = 52;
        bool reserve_accent = true;
        const int filter_block = 44;
        int room = avail - label_h - 64 - filter_block;
        if (room < 120)
        {
            reserve_accent = false;
            room = avail - label_h - filter_block;
        }
        int fh = onboarding_min(room - 20, 230);
        if (fh < 80)
            fh = 80;
        int fw = fh * 16 / 10;
        int max_fw = win_w - 240;
        if (fw > max_fw)
        {
            fw = onboarding_max(160, max_fw);
            fh = fw * 10 / 16;
        }
        l->flow_cx = win_w / 2;
        l->flow_w = fw;
        l->flow_h = fh;
        l->filter_h = 30;
        l->filter_cell = 78;
        l->filter_w = 3 * l->filter_cell + 4;
        l->filter_x = (win_w - l->filter_w) / 2;
        l->filter_y = l->body_y;
        l->flow_y = l->body_y + filter_block + 4;
        l->flow_label_y = l->flow_y + fh + 18;
        l->flow_arrow_s = 40;
        l->flow_arrow_y = l->flow_y + fh / 2 - l->flow_arrow_s / 2;
        l->flow_arrow_l_x = onboarding_max(12, l->flow_cx - fw / 2 - 150);
        l->flow_arrow_r_x = win_w - l->flow_arrow_l_x - l->flow_arrow_s;
        l->accent_gap = 46;
        l->accent_x = (win_w - (4 * l->accent_gap + 32)) / 2;
        l->accent_y = l->flow_label_y + label_h + 6;
        l->accent_visible = reserve_accent && s_preset->classic &&
                            l->accent_y + 60 <= l->next_y - 8;
    }

    l->group_w = onboarding_min(540, l->col_w);
    l->group_x = (win_w - l->group_w) / 2;
    l->fontrow_y = l->body_y;
    l->fontrow_h = 56;
    l->seg_cell = 44;
    l->seg_w = ONBOARDING_EDITOR_SIZE_COUNT * l->seg_cell + 4;
    l->seg_h = 32;
    l->seg_x = l->group_x + l->group_w - 16 - l->seg_w;
    l->seg_y = l->fontrow_y + (l->fontrow_h - l->seg_h) / 2;
    l->toggles_y = l->fontrow_y + l->fontrow_h + 16;
    l->toggle_row_h = 58;
    l->preview_y = l->toggles_y + 3 * l->toggle_row_h + 16;
    int preview_space = l->next_y - 12 - l->preview_y;
    if (preview_space < 120)
    {

        l->toggle_row_h = 52;
        l->preview_y = l->toggles_y + 3 * l->toggle_row_h + 14;
        preview_space = l->next_y - 12 - l->preview_y;
    }
    l->preview_visible = preview_space >= 120;
    l->preview_h = onboarding_min(preview_space, 208);

    l->summary_y = l->body_y;
    l->summary_row_h = 40;
    l->summary_rows = onboarding_min(
        ONBOARDING_SUMMARY_ROWS,
        onboarding_max(2, (l->next_y - 12 - l->body_y) / l->summary_row_h));
    l->shortcuts_y = l->summary_y + l->summary_rows * l->summary_row_h + 20;
    l->shortcuts_visible = l->summary_rows == ONBOARDING_SUMMARY_ROWS &&
                           l->shortcuts_y + 58 <= l->next_y - 8;
}

static void onboarding_config_dir(char *out, size_t out_size)
{
    const char *home = getenv("HOME");
    if (!home || !home[0])
    {
        out[0] = '\0';
        return;
    }
    snprintf(out, out_size, "%s/.config/aromaui", home);
}

static void onboarding_config_path(char *out, size_t out_size)
{
    char dir[PATH_MAX];
    onboarding_config_dir(dir, sizeof(dir));
    if (!dir[0])
    {
        out[0] = '\0';
        return;
    }
    snprintf(out, out_size, "%s/studio.conf", dir);
}

static void onboarding_config_ensure_dir(void)
{
    const char *home = getenv("HOME");
    if (!home || !home[0])
        return;

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/.config", home);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/.config/aromaui", home);
    mkdir(path, 0755);
}

static char *onboarding_trim(char *text)
{
    if (!text)
        return text;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')
        text++;
    char *end = text + strlen(text);
    while (end > text &&
           (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' ||
            end[-1] == '\n'))
        end--;
    *end = '\0';
    return text;
}

static bool onboarding_parse_bool(const char *value)
{
    if (!value)
        return false;
    return strcmp(value, "1") == 0 || strcmp(value, "true") == 0 ||
           strcmp(value, "on") == 0 || strcmp(value, "yes") == 0;
}

static int onboarding_clamp_int(const char *value, int min, int max, int fallback)
{
    if (!value || !value[0])
        return fallback;
    int parsed = atoi(value);
    if (parsed < min)
        return min;
    if (parsed > max)
        return max;
    return parsed;
}

static void ide_settings_load(void)
{
    s_settings_loaded = true;
    s_setup_complete = false;

    char path[PATH_MAX];
    onboarding_config_path(path, sizeof(path));
    if (!path[0])
        return;

    FILE *file = fopen(path, "r");
    if (!file)
        return;

    char line[512];
    while (fgets(line, sizeof(line), file))
    {
        char *key = onboarding_trim(line);
        if (!key[0] || key[0] == '#')
            continue;
        char *equals = strchr(key, '=');
        if (!equals)
            continue;
        *equals = '\0';
        char *value = onboarding_trim(equals + 1);
        key = onboarding_trim(key);
        if (!key[0])
            continue;

        if (strcmp(key, "setup_complete") == 0)
            s_setup_complete = onboarding_parse_bool(value);
        else if (strcmp(key, "theme_dark") == 0)
            s_setting_theme_dark = onboarding_parse_bool(value);
        else if (strcmp(key, "preset") == 0)
            s_setting_preset = onboarding_clamp_int(value, 0, IDE_THEME_PRESET_COUNT - 1, 0);
        else if (strcmp(key, "accent") == 0)
            s_setting_accent = onboarding_clamp_int(value, 0, 4, 0);
        else if (strcmp(key, "font_family") == 0)
            s_setting_font_family = onboarding_clamp_int(value, 0, 2, 1);
        else if (strcmp(key, "font_size") == 0)
        {
            int size = onboarding_clamp_int(value, 8, 32, 12);
            int best = 12;
            int best_delta = 1000;
            for (int i = 0; i < ONBOARDING_EDITOR_SIZE_COUNT; i++)
            {
                int delta = k_onboarding_editor_sizes[i] - size;
                if (delta < 0)
                    delta = -delta;
                if (delta < best_delta)
                {
                    best = k_onboarding_editor_sizes[i];
                    best_delta = delta;
                }
            }
            s_setting_font_size = best;
        }
        else if (strcmp(key, "tab_width") == 0)
            s_setting_tab_width = onboarding_clamp_int(value, 2, 8, 2);
        else if (strcmp(key, "line_numbers") == 0)
            s_setting_line_numbers = onboarding_parse_bool(value);
        else if (strcmp(key, "minimap") == 0)
            s_setting_minimap = onboarding_parse_bool(value);
        else if (strcmp(key, "word_wrap") == 0)
            s_setting_word_wrap = onboarding_parse_bool(value);
        else if (strcmp(key, "auto_indent") == 0)
            s_setting_auto_indent = onboarding_parse_bool(value);
        else if (strcmp(key, "bracket_match") == 0)
            s_setting_bracket_match = onboarding_parse_bool(value);
        else if (strcmp(key, "transparency") == 0)
            s_setting_transparency = onboarding_parse_bool(value);
        else if (strcmp(key, "opacity_index") == 0)
            s_setting_opacity_index = onboarding_clamp_int(value, 0, 4, 3);
        else if (strcmp(key, "experimental") == 0)
            s_setting_experimental = onboarding_parse_bool(value);
        else if (strcmp(key, "show_build_output") == 0)
            s_setting_show_build_output = onboarding_parse_bool(value);
        else if (strcmp(key, "show_run_output") == 0)
            s_setting_show_run_output = onboarding_parse_bool(value);
        else if (strcmp(key, "auto_scroll_output") == 0)
            s_setting_auto_scroll_output = onboarding_parse_bool(value);
        else if (strcmp(key, "auto_save") == 0)
            s_setting_auto_save = onboarding_parse_bool(value);
        else if (strcmp(key, "save_on_focus") == 0)
            s_setting_save_on_focus = onboarding_parse_bool(value);
        else if (strcmp(key, "trim_trailing") == 0)
            s_setting_trim_trailing = onboarding_parse_bool(value);
        else if (strcmp(key, "final_newline") == 0)
            s_setting_final_newline = onboarding_parse_bool(value);
    }
    fclose(file);

    if (s_setting_tab_width != 2 && s_setting_tab_width != 4 &&
        s_setting_tab_width != 8)
        s_setting_tab_width = 2;
}

static void ide_settings_save(void)
{
    if (!s_settings_loaded)
        return;

    char path[PATH_MAX];
    onboarding_config_path(path, sizeof(path));
    if (!path[0])
        return;

    onboarding_config_ensure_dir();

    char temporary[PATH_MAX];
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE *file = fopen(temporary, "w");
    if (!file)
        return;

    fprintf(file, "# AromaUI Studio preferences\n");
    fprintf(file, "setup_complete=%d\n", s_setup_complete ? 1 : 0);
    fprintf(file, "theme_dark=%d\n", s_setting_theme_dark ? 1 : 0);
    fprintf(file, "preset=%d\n", s_setting_preset);
    fprintf(file, "accent=%d\n", s_setting_accent);
    fprintf(file, "font_family=%d\n", s_setting_font_family);
    fprintf(file, "font_size=%d\n", s_setting_font_size);
    fprintf(file, "tab_width=%d\n", s_setting_tab_width);
    fprintf(file, "line_numbers=%d\n", s_setting_line_numbers ? 1 : 0);
    fprintf(file, "minimap=%d\n", s_setting_minimap ? 1 : 0);
    fprintf(file, "word_wrap=%d\n", s_setting_word_wrap ? 1 : 0);
    fprintf(file, "auto_indent=%d\n", s_setting_auto_indent ? 1 : 0);
    fprintf(file, "bracket_match=%d\n", s_setting_bracket_match ? 1 : 0);
    fprintf(file, "transparency=%d\n", s_setting_transparency ? 1 : 0);
    fprintf(file, "opacity_index=%d\n", s_setting_opacity_index);
    fprintf(file, "experimental=%d\n", s_setting_experimental ? 1 : 0);
    fprintf(file, "show_build_output=%d\n",
            s_setting_show_build_output ? 1 : 0);
    fprintf(file, "show_run_output=%d\n", s_setting_show_run_output ? 1 : 0);
    fprintf(file, "auto_scroll_output=%d\n",
            s_setting_auto_scroll_output ? 1 : 0);
    fprintf(file, "auto_save=%d\n", s_setting_auto_save ? 1 : 0);
    fprintf(file, "save_on_focus=%d\n", s_setting_save_on_focus ? 1 : 0);
    fprintf(file, "trim_trailing=%d\n", s_setting_trim_trailing ? 1 : 0);
    fprintf(file, "final_newline=%d\n", s_setting_final_newline ? 1 : 0);
    fclose(file);

    rename(temporary, path);
}

static void onboarding_line(AromaNode *canvas, const char *value, int x, int y,
                            int max_width, bool center, uint32_t color,
                            AromaFont *font)
{
    if (center)
        text_center(canvas, value, x, y, max_width, 20, color, font);
    else
        text(canvas, value, x, y, color, font);
}

static void onboarding_wrap(AromaNode *canvas, const char *value, int x, int y,
                            int max_width, int line_height, int max_lines,
                            bool center, uint32_t color, AromaFont *font)
{
    if (!canvas || !value || !value[0] || !font || max_width <= 0 ||
        max_lines <= 0)
        return;

    char line[512];
    line[0] = '\0';
    size_t line_len = 0;
    int drawn = 0;
    const char *p = value;

    while (*p && drawn < max_lines)
    {
        while (*p == ' ')
            p++;
        if (!*p)
            break;

        const char *end = p;
        while (*end && *end != ' ')
            end++;
        size_t word_len = (size_t)(end - p);

        char trial[512];
        size_t offset = 0;
        if (line_len)
        {
            memcpy(trial, line, line_len);
            offset = line_len;
            trial[offset++] = ' ';
        }
        size_t copy = word_len;
        if (offset + copy >= sizeof(trial))
            copy = sizeof(trial) - 1 - offset;
        memcpy(trial + offset, p, copy);
        trial[offset + copy] = '\0';

        if (!line_len || text_width(font, trial) <= max_width)
        {
            memcpy(line, trial, offset + copy + 1);
            line_len = offset + copy;
            p = end;
        }
        else
        {
            onboarding_line(canvas, line, x, y + drawn * line_height,
                            max_width, center, color, font);
            drawn++;
            line[0] = '\0';
            line_len = 0;
        }
    }

    if (line_len && drawn < max_lines)
        onboarding_line(canvas, line, x, y + drawn * line_height, max_width,
                        center, color, font);
}

static uint32_t onboarding_with_alpha(uint32_t color, int alpha)
{
    if (alpha < 0)
        alpha = 0;
    if (alpha > 255)
        alpha = 255;
    return (color & 0x00FFFFFFu) | ((uint32_t)alpha << 24);
}

static void onboarding_group(AromaNode *canvas, int x, int y, int w, int h)
{
    fill(canvas, x, y, w, h, 14, M3_OUTLINE_VARIANT);
    fill(canvas, x + 1, y + 1, w - 2, h - 2, 13, M3_SURFACE);
}

static void onboarding_separator(AromaNode *canvas, int x, int y, int w)
{
    fill(canvas, x + 18, y, w - 18, 1, 0, M3_OUTLINE_VARIANT);
}

static void onboarding_draw_switch(AromaNode *canvas, int x, int y, bool on,
                                   bool hover)
{
    const int w = 48, h = 28, pad = 2;
    uint32_t track = on ? M3_PRIMARY
                        : (hover ? M3_OUTLINE_VARIANT
                                 : M3_SURFACE_CONTAINER_HIGHEST);
    fill(canvas, x, y, w, h, h / 2, track);
    int knob = h - pad * 2;
    int knob_x = on ? x + w - knob - pad : x + pad;
    fill(canvas, knob_x, y + pad, knob, knob, knob / 2, 0xFFFFFFFFu);
}

static float onboarding_absf(float v) { return v < 0.0f ? -v : v; }

static int onboarding_accent_index(void)
{
    return s_setting_accent < 0 || s_setting_accent > 4 ? 0 : s_setting_accent;
}

static const char *const k_onboarding_filter_names[3] = {"All", "Light", "Dark"};

static bool onboarding_filter_has(int preset)
{
    if (s_onboarding_filter == 1)
        return !k_theme_presets[preset].dark;
    if (s_onboarding_filter == 2)
        return k_theme_presets[preset].dark;
    return true;
}

static int onboarding_flow_list(int *out)
{
    int n = 0;
    for (int i = 0; i < IDE_THEME_PRESET_COUNT; i++)
        if (onboarding_filter_has(i))
            out[n++] = i;
    return n;
}

static int onboarding_flow_slot(int preset)
{
    int list[IDE_THEME_PRESET_COUNT];
    int n = onboarding_flow_list(list);
    for (int k = 0; k < n; k++)
        if (list[k] == preset)
            return k;
    return 0;
}

static bool onboarding_flow_card(const OnboardingLayout *l, int index, int *x,
                                 int *y, int *w, int *h, int *dim)
{
    float d = (float)index - s_onboarding_flow_pos;
    float a = onboarding_absf(d);
    if (a > 3.4f)
        return false;
    float near_part = a < 1.0f ? a : 1.0f;
    float far_part = a > 1.0f ? a - 1.0f : 0.0f;
    float scale = 1.0f - 0.24f * near_part - 0.07f * far_part;
    if (scale < 0.45f)
        scale = 0.45f;
    float off = (0.60f * near_part + 0.24f * far_part) * (float)l->flow_w;
    if (d < 0.0f)
        off = -off;
    float dimf = 0.38f * near_part + 0.14f * far_part;
    if (dimf > 0.72f)
        dimf = 0.72f;
    *w = (int)((float)l->flow_w * scale);
    *h = (int)((float)l->flow_h * scale);
    *x = l->flow_cx + (int)off - *w / 2;
    *y = l->flow_y + (l->flow_h - *h) / 2;
    *dim = (int)(dimf * 255.0f);
    return *x + *w > 0 && *x < win_w;
}

static void onboarding_draw_theme_mock(AromaNode *canvas, int x, int y, int w,
                                       int h, const IdeThemePreset *t)
{
    int ai = onboarding_accent_index();
    uint32_t accent = t->primary;
    if (t->classic)
        accent = t->dark ? s_accents[ai].primary_dark : s_accents[ai].primary_light;
    uint32_t kw = t->classic ? accent : t->kw;
    uint32_t str = t->classic ? t->outline : t->str;
    uint32_t fn = t->classic ? t->on_variant : t->fn;
    uint32_t com = t->classic ? t->outline_var : t->com;
    uint32_t num = t->classic ? accent : t->num;
    uint32_t txt = t->classic ? t->on_variant : t->text;

    int bar_h = h * 14 / 100;
    int r = onboarding_min(onboarding_max(h / 14, 5), bar_h / 2);
    int rail_w = w / 4;

    fill(canvas, x, y, w, h, r, t->lowest);

    fill(canvas, x, y + bar_h / 2, rail_w, h - bar_h / 2, r, t->c);
    fill(canvas, x + rail_w / 2, y + bar_h / 2, rail_w - rail_w / 2,
         h - bar_h / 2, 0, t->c);

    fill(canvas, x, y, w, bar_h, r, t->c_low);
    fill(canvas, x, y + bar_h / 2, w, bar_h - bar_h / 2, 0, t->c_low);
    int dot = onboarding_max(3, bar_h / 4);
    for (int i = 0; i < 3; i++)
        fill(canvas, x + bar_h / 2 + i * (dot + dot / 2 + 1),
             y + (bar_h - dot) / 2, dot, dot, dot / 2,
             i == 0 ? accent : t->outline_var);

    int row_h = onboarding_max(3, h * 4 / 100);
    int step = onboarding_max(row_h + 3, h * 9 / 100);
    for (int i = 0; i < 6; i++)
    {
        int ry = y + bar_h + h * 7 / 100 + i * step;
        if (ry + row_h > y + h - r)
            break;
        fill(canvas, x + rail_w / 6, ry, rail_w - rail_w / 3, row_h,
             row_h / 2, i == 0 ? accent : t->outline_var);
    }

    int cx = x + rail_w + w * 5 / 100;
    int cw = w - rail_w - w * 10 / 100;
    struct
    {
        int indent, l1, l2;
        uint32_t c1, c2;
    } code[] = {
        {0, 22, 38, kw, fn},
        {8, 30, 24, fn, txt},
        {8, 18, 44, kw, str},
        {16, 40, 0, com, 0},
        {8, 26, 20, fn, num},
        {0, 14, 0, kw, 0},
        {0, 34, 18, kw, txt},
        {8, 28, 0, str, 0},
    };
    for (int i = 0; i < 8; i++)
    {
        int ry = y + bar_h + h * 7 / 100 + i * step;
        if (ry + row_h > y + h - r)
            break;
        if (i == 2)
            fill(canvas, cx - 4, ry - 2, cw + 8, row_h + 4, 3,
                 onboarding_with_alpha(accent, 0x30));
        int ix = cx + code[i].indent * cw / 100;
        int l1 = code[i].l1 * cw / 100;
        fill(canvas, ix, ry, l1, row_h, row_h / 2, code[i].c1);
        if (code[i].l2)
            fill(canvas, ix + l1 + 4, ry, code[i].l2 * cw / 100, row_h,
                 row_h / 2, code[i].c2);
    }
}

static void onboarding_draw_flow_arrow(AromaNode *canvas, int x, int y, int s,
                                       const char *glyph, bool enabled,
                                       bool hover)
{
    fill(canvas, x, y, s, s, s / 2,
         hover && enabled ? M3_SURFACE_CONTAINER_HIGH
                          : M3_SURFACE_CONTAINER_LOW);
    icon_center(canvas, glyph, x + s / 2, y + s / 2, 18,
                enabled ? (hover ? C_PRIMARY : C_TEXT) : M3_OUTLINE_VARIANT);
}

static void onboarding_draw_filter(const OnboardingLayout *l, AromaNode *canvas)
{
    fill(canvas, l->filter_x, l->filter_y, l->filter_w, l->filter_h,
         l->filter_h / 2, M3_OUTLINE_VARIANT);
    fill(canvas, l->filter_x + 1, l->filter_y + 1, l->filter_w - 2,
         l->filter_h - 2, l->filter_h / 2 - 1, M3_SURFACE_CONTAINER_LOW);
    for (int i = 0; i < 3; i++)
    {
        int cx = l->filter_x + 2 + i * l->filter_cell;
        bool sel = s_onboarding_filter == i;
        bool hover = s_onboarding_hover == ONBOARDING_HIT_FILTER + i;
        if (sel)
            fill(canvas, cx, l->filter_y + 2, l->filter_cell,
                 l->filter_h - 4, (l->filter_h - 4) / 2, M3_PRIMARY);
        else if (hover)
            fill(canvas, cx, l->filter_y + 2, l->filter_cell,
                 l->filter_h - 4, (l->filter_h - 4) / 2,
                 M3_SURFACE_CONTAINER_HIGH);
        text_center(canvas, k_onboarding_filter_names[i], cx, l->filter_y,
                    l->filter_cell, l->filter_h,
                    sel ? M3_ON_PRIMARY : (hover ? C_TEXT : C_TEXT_DIM),
                    font_ui(12));
    }
}

static void onboarding_draw_flow(OnboardingLayout *l, AromaNode *canvas)
{
    onboarding_draw_filter(l, canvas);

    int list[IDE_THEME_PRESET_COUNT];
    int count = onboarding_flow_list(list);

    int order[IDE_THEME_PRESET_COUNT];
    for (int i = 0; i < count; i++)
    {
        int j = i;
        while (j > 0 &&
               onboarding_absf((float)order[j - 1] - s_onboarding_flow_pos) <
                   onboarding_absf((float)i - s_onboarding_flow_pos))
        {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
    }

    for (int k = 0; k < count; k++)
    {
        int slot = order[k];
        int preset = list[slot];
        int x, y, w, h, dim;
        if (!onboarding_flow_card(l, slot, &x, &y, &w, &h, &dim))
            continue;
        const IdeThemePreset *t = &k_theme_presets[preset];
        float a = onboarding_absf((float)slot - s_onboarding_flow_pos);
        bool hover = s_onboarding_hover == ONBOARDING_HIT_PRESET + preset;
        int r = onboarding_min(onboarding_max(h / 14, 5), (h * 14 / 100) / 2);

        fill(canvas, x - 12, y + h / 12, w + 24, h + 6, r + 12, 0x0A000000u);
        fill(canvas, x - 5, y + h / 20, w + 10, h + 4, r + 5, 0x12000000u);

        if (a < 0.5f)
        {
            fill(canvas, x - 4, y - 4, w + 8, h + 8, r + 4, M3_PRIMARY);
            fill(canvas, x - 2, y - 2, w + 4, h + 4, r + 2, M3_SURFACE_DIM);
        }
        else
        {
            fill(canvas, x - 1, y - 1, w + 2, h + 2, r + 1,
                 hover ? M3_OUTLINE : M3_OUTLINE_VARIANT);
        }
        onboarding_draw_theme_mock(canvas, x, y, w, h, t);
        if (dim > 0)
            fill(canvas, x, y, w, h, r,
                 onboarding_with_alpha(M3_SURFACE_DIM, dim));
    }

    int slot = (int)(s_onboarding_flow_pos + 0.5f);
    if (slot < 0)
        slot = 0;
    if (slot >= count)
        slot = count - 1;
    int cur = list[slot];
    text_center(canvas, k_theme_presets[cur].name, 0, l->flow_label_y, win_w,
                26, C_TEXT, font_ui(20));
    char meta[64];
    snprintf(meta, sizeof(meta), "%s  \xC2\xB7  %d of %d",
             k_theme_presets[cur].dark ? "Dark" : "Light", slot + 1, count);
    text_center(canvas, meta, 0, l->flow_label_y + 28, win_w, 18, C_TEXT_DIM,
                font_ui(12));

    int cur_slot = onboarding_flow_slot(s_setting_preset);
    onboarding_draw_flow_arrow(
        canvas, l->flow_arrow_l_x, l->flow_arrow_y, l->flow_arrow_s,
        AROMA_ICON_ARROW_BACK, cur_slot > 0,
        s_onboarding_hover == ONBOARDING_HIT_FLOW_PREV);
    onboarding_draw_flow_arrow(
        canvas, l->flow_arrow_r_x, l->flow_arrow_y, l->flow_arrow_s,
        AROMA_ICON_ARROW_FORWARD, cur_slot < count - 1,
        s_onboarding_hover == ONBOARDING_HIT_FLOW_NEXT);
}

static void onboarding_flow_select(int index)
{
    if (index < 0)
        index = 0;
    if (index >= IDE_THEME_PRESET_COUNT)
        index = IDE_THEME_PRESET_COUNT - 1;
    if (index == s_setting_preset)
        return;
    s_setting_preset = index;
    s_setting_theme_dark = k_theme_presets[index].dark;
    settings_apply_theme();
    ide_settings_save();
    s_onboarding_flow_ms = now_ms();
    onboarding_redraw();
}

static void onboarding_flow_step(int delta)
{
    int list[IDE_THEME_PRESET_COUNT];
    int count = onboarding_flow_list(list);
    int slot = onboarding_flow_slot(s_setting_preset) + delta;
    if (slot < 0)
        slot = 0;
    if (slot >= count)
        slot = count - 1;
    onboarding_flow_select(list[slot]);
}

static void onboarding_set_filter(int filter)
{
    if (filter < 0 || filter > 2 || filter == s_onboarding_filter)
        return;
    s_onboarding_filter = filter;
    int list[IDE_THEME_PRESET_COUNT];
    onboarding_flow_list(list);

    if (!onboarding_filter_has(s_setting_preset))
        onboarding_flow_select(list[0]);
    s_onboarding_flow_pos = (float)onboarding_flow_slot(s_setting_preset);
    onboarding_redraw();
}

static void ide_onboarding_tick(void)
{
    if (!s_onboarding_active)
        return;
    float target = (float)onboarding_flow_slot(s_setting_preset);
    if (s_onboarding_step != 0)
    {
        s_onboarding_flow_pos = target;
        return;
    }
    float diff = target - s_onboarding_flow_pos;
    if (diff == 0.0f)
        return;
    uint64_t now = now_ms();
    float dt = s_onboarding_flow_ms ? (float)(now - s_onboarding_flow_ms) : 16.0f;
    s_onboarding_flow_ms = now;
    if (dt < 1.0f)
        dt = 1.0f;
    if (dt > 64.0f)
        dt = 64.0f;
    float k = dt * 0.0145f;
    if (k < 0.04f)
        k = 0.04f;
    if (k > 0.5f)
        k = 0.5f;
    if (onboarding_absf(diff) < 0.004f)
        s_onboarding_flow_pos = target;
    else
        s_onboarding_flow_pos += diff * k;
    onboarding_redraw();
}

static void onboarding_draw_header(OnboardingLayout *l, AromaNode *canvas)
{
    if (l->icon_s)
        icon_center(canvas, k_onboarding_step_icons[s_onboarding_step],
                    l->icon_x + l->icon_s / 2, l->icon_y + l->icon_s / 2, 40,
                    M3_PRIMARY);

    text_center(canvas, k_onboarding_step_titles[s_onboarding_step], 0,
                l->title_y, win_w, l->title_h, C_TEXT,
                font_ui(l->title_size));
    onboarding_wrap(canvas, k_onboarding_step_subtitles[s_onboarding_step],
                    l->col_x + 24, l->sub_y, l->col_w - 48, 21, 2, true,
                    C_TEXT_DIM, font_ui(14));
}

static void onboarding_draw_footer(OnboardingLayout *l, AromaNode *canvas)
{

    if (s_onboarding_step > 0)
    {
        bool hover = s_onboarding_hover == ONBOARDING_HIT_BACK;
        if (hover)
            fill(canvas, l->back_x, l->back_y, l->back_w, l->back_h, 16,
                 M3_SURFACE_CONTAINER_HIGH);
        text_center(canvas, "Back", l->back_x, l->back_y, l->back_w,
                    l->back_h, hover ? C_PRIMARY : C_TEXT_SOFT, font_ui(13));
    }

    if (s_onboarding_step < ONBOARDING_STEP_COUNT - 1)
    {
        bool hover = s_onboarding_hover == ONBOARDING_HIT_SKIP;
        if (hover)
            fill(canvas, l->skip_x, l->skip_y, l->skip_w, l->skip_h, 16,
                 M3_SURFACE_CONTAINER_HIGH);
        text_center(canvas, "Skip", l->skip_x, l->skip_y, l->skip_w,
                    l->skip_h, hover ? C_TEXT : C_TEXT_DIM, font_ui(13));
    }

    bool next_hover = s_onboarding_hover == ONBOARDING_HIT_NEXT;
    fill(canvas, l->next_x, l->next_y, l->next_w, l->next_h, l->next_h / 2,
         M3_PRIMARY);
    if (next_hover)
        fill(canvas, l->next_x, l->next_y, l->next_w, l->next_h,
             l->next_h / 2, s_theme_is_dark ? 0x1AFFFFFFu : 0x1A000000u);
    text_center(canvas,
                s_onboarding_step == ONBOARDING_STEP_COUNT - 1
                    ? "Start using AromaUI Studio"
                    : "Continue",
                l->next_x, l->next_y, l->next_w, l->next_h, M3_ON_PRIMARY,
                font_ui(14));

    for (int i = 0; i < ONBOARDING_STEP_COUNT; i++)
    {
        int dx, dw;
        onboarding_dot_rect(l, i, &dx, &dw);
        bool active = i == s_onboarding_step;
        bool hover = s_onboarding_hover == ONBOARDING_HIT_STEP + i;
        fill(canvas, dx, l->dots_y - 4, dw, 8, 4,
             active ? M3_PRIMARY
                    : (hover ? M3_OUTLINE : M3_OUTLINE_VARIANT));
    }
}

static void onboarding_draw_appearance(OnboardingLayout *l, AromaNode *canvas)
{
    onboarding_draw_flow(l, canvas);

    if (!l->accent_visible)
        return;

    int accent = s_setting_accent;
    if (accent < 0)
        accent = 0;
    if (accent > 4)
        accent = 4;

    int cy = l->accent_y;
    for (int i = 0; i < 5; i++)
    {
        int x = l->accent_x + i * l->accent_gap;
        bool selected = i == accent;
        bool hover = s_onboarding_hover == ONBOARDING_HIT_ACCENT + i;
        if (selected)
        {
            fill(canvas, x - 5, cy - 5, 42, 42, 21,
                 s_accents[i].primary_light);
            fill(canvas, x - 3, cy - 3, 38, 38, 19, M3_SURFACE_DIM);
        }
        else if (hover)
        {
            fill(canvas, x - 2, cy - 2, 36, 36, 18, M3_OUTLINE_VARIANT);
            fill(canvas, x - 1, cy - 1, 34, 34, 17, M3_SURFACE_DIM);
        }
        fill(canvas, x, cy, 32, 32, 16, s_accents[i].primary_light);
        if (selected)
            icon_center(canvas, AROMA_ICON_CHECK, x + 16, cy + 16, 15,
                        0xFFFFFFFFu);
    }
    text_center(canvas, k_onboarding_accent_names[accent], 0, cy + 46, win_w,
                16, C_TEXT_DIM, font_ui(12));
}

#define ONBOARDING_PREVIEW_BAR_H 30

static AromaNode *s_onboarding_editor;
static int s_onboarding_ed_font = -1;
static int s_onboarding_ed_lines = -1;
static int s_onboarding_ed_wrap = -1;
static int s_onboarding_ed_theme = -1;
static uint32_t s_onboarding_ed_accent = 0;

static const char k_onboarding_sample[] =
    "#include <aroma.h>\n"
    "\n"
    "int main(void) {\n"
    "    aroma_ui_init();\n"
    "    
    "    
    "    return 0;\n"
    "}\n";

static void onboarding_editor_palette(AromaNode *editor)
{
    AromaCodeEditorPalette palette;
    theme_fill_editor_palette(&palette);
    aroma_code_editor_set_palette(editor, &palette);
}

static void onboarding_editor_hide(void)
{
    if (s_onboarding_editor)
        aroma_node_set_hidden(s_onboarding_editor, true);
}

static void onboarding_editor_sync(const OnboardingLayout *l)
{
    bool want = s_onboarding_active && s_onboarding_step == 1 &&
                l->preview_visible && s_home_host && s_assets;
    if (!want)
    {
        onboarding_editor_hide();
        return;
    }

    int ex = l->group_x + 1;
    int ey = l->preview_y + ONBOARDING_PREVIEW_BAR_H + 1;
    int ew = l->group_w - 2;
    int eh = l->preview_h - ONBOARDING_PREVIEW_BAR_H - 2;
    if (ew < 80 || eh < 40)
    {
        onboarding_editor_hide();
        return;
    }

    if (!s_onboarding_editor)
    {
        s_onboarding_editor =
            aroma_code_editor_create(s_home_host, ex, ey, ew, eh);
        if (!s_onboarding_editor)
            return;
        aroma_code_editor_set_language(
            s_onboarding_editor,
            aroma_code_editor_language_from_path("main.c"));
        aroma_code_editor_set_file_name(s_onboarding_editor, "main.c");
        aroma_code_editor_set_text(s_onboarding_editor, k_onboarding_sample);
        aroma_code_editor_set_minimap(s_onboarding_editor, false);
        aroma_code_editor_set_tab_width(s_onboarding_editor,
                                        s_setting_tab_width);
        aroma_code_editor_set_auto_indent(s_onboarding_editor,
                                          s_setting_auto_indent);
        aroma_code_editor_set_bracket_match(s_onboarding_editor,
                                            s_setting_bracket_match);
        aroma_code_editor_setup_events(s_onboarding_editor);
        aroma_node_set_z_index(s_onboarding_editor, 20);
        s_onboarding_ed_font = s_onboarding_ed_lines = s_onboarding_ed_wrap =
            s_onboarding_ed_theme = -1;
    }

    aroma_node_set_hidden(s_onboarding_editor, false);
    aroma_code_editor_set_bounds(s_onboarding_editor, ex, ey, ew, eh);

    if (s_onboarding_ed_font != s_setting_font_size)
    {
        AromaFont *f = font_mono(s_setting_font_size);
        aroma_code_editor_set_font(s_onboarding_editor,
                                   f ? f : s_assets->editor);
        s_onboarding_ed_font = s_setting_font_size;
    }
    if (s_onboarding_ed_lines != (int)s_setting_line_numbers)
    {
        aroma_code_editor_set_line_numbers(s_onboarding_editor,
                                           s_setting_line_numbers);
        s_onboarding_ed_lines = s_setting_line_numbers;
    }
    if (s_onboarding_ed_wrap != (int)s_setting_word_wrap)
    {
        aroma_code_editor_set_word_wrap(s_onboarding_editor,
                                        s_setting_word_wrap);
        s_onboarding_ed_wrap = s_setting_word_wrap;
    }
    if (s_onboarding_ed_theme != s_setting_preset ||
        s_onboarding_ed_accent != C_PRIMARY)
    {
        onboarding_editor_palette(s_onboarding_editor);
        s_onboarding_ed_theme = s_setting_preset;
        s_onboarding_ed_accent = C_PRIMARY;
    }
}

static void onboarding_draw_preview(OnboardingLayout *l, AromaNode *canvas)
{
    const int px = l->group_x, pw = l->group_w, py = l->preview_y,
              ph = l->preview_h, bar_h = ONBOARDING_PREVIEW_BAR_H;

    fill(canvas, px, py, pw, ph, 12, M3_OUTLINE_VARIANT);
    fill(canvas, px + 1, py + 1, pw - 2, ph - 2, 11, C_EDITOR);
    fill(canvas, px + 1, py + 1, pw - 2, bar_h, 11, C_TAB_BG);
    fill(canvas, px + 1, py + 14, pw - 2, bar_h - 13, 0, C_TAB_BG);
    line(canvas, px + 1, py + bar_h, px + pw - 1, py + bar_h, C_BORDER, 1);
    AromaFont *ui11 = font_ui(11);
    const char *file = "main.c";
    text(canvas, file, px + (pw - text_width(ui11, file)) / 2, py + 8,
         C_TEXT_SOFT, ui11);
}

static void onboarding_draw_editor(OnboardingLayout *l, AromaNode *canvas)
{

    onboarding_group(canvas, l->group_x, l->fontrow_y, l->group_w,
                     l->fontrow_h);
    text(canvas, "Font size", l->group_x + 18,
         l->fontrow_y + (l->fontrow_h - 18) / 2, C_TEXT, font_ui(14));

    fill(canvas, l->seg_x, l->seg_y, l->seg_w, l->seg_h, 9,
         M3_SURFACE_CONTAINER_HIGH);
    for (int i = 0; i < ONBOARDING_EDITOR_SIZE_COUNT; i++)
    {
        int cx = l->seg_x + 2 + i * l->seg_cell;
        int cy = l->seg_y + 2;
        int cw = l->seg_cell;
        int ch = l->seg_h - 4;
        bool selected = s_setting_font_size == k_onboarding_editor_sizes[i];
        bool hover = s_onboarding_hover == ONBOARDING_HIT_FONT + i;
        if (selected)
        {
            fill(canvas, cx, cy, cw, ch, 7,
                 s_theme_is_dark ? 0xFF636366u : 0xFFFFFFFFu);
        }
        else if (hover)
        {
            fill(canvas, cx, cy, cw, ch, 7, M3_STATE_HOVER);
        }
        char label[8];
        snprintf(label, sizeof(label), "%d", k_onboarding_editor_sizes[i]);
        text_center(canvas, label, cx, cy, cw, ch,
                    selected ? C_TEXT : C_TEXT_SOFT, font_ui(13));
    }

    struct
    {
        const char *title;
        const char *desc;
        bool *value;
        int hit;
    } rows[3] = {
        {"Line numbers", "Show line numbers in the gutter",
         &s_setting_line_numbers, ONBOARDING_HIT_LINE_NUMBERS},
        {"Word wrap", "Wrap long lines to fit the editor width",
         &s_setting_word_wrap, ONBOARDING_HIT_WORD_WRAP},
        {"Auto save", "Save files automatically as you work",
         &s_setting_auto_save, ONBOARDING_HIT_AUTO_SAVE},
    };

    onboarding_group(canvas, l->group_x, l->toggles_y, l->group_w,
                     3 * l->toggle_row_h);
    for (int i = 0; i < 3; i++)
    {
        int y = l->toggles_y + i * l->toggle_row_h;
        bool hover = s_onboarding_hover == rows[i].hit;
        if (hover)
            fill(canvas, l->group_x + 4, y + 3, l->group_w - 8,
                 l->toggle_row_h - 6, 10, M3_STATE_HOVER);
        text(canvas, rows[i].title, l->group_x + 18, y + 10, C_TEXT,
             font_ui(14));
        text(canvas, rows[i].desc, l->group_x + 18, y + 32, C_TEXT_DIM,
             font_ui(11));
        onboarding_draw_switch(canvas, l->group_x + l->group_w - 18 - 48,
                               y + (l->toggle_row_h - 28) / 2,
                               *rows[i].value, hover);
        if (i < 2)
            onboarding_separator(canvas, l->group_x,
                                 y + l->toggle_row_h - 1, l->group_w);
    }

    if (!l->preview_visible)
        return;
    onboarding_draw_preview(l, canvas);
}

static void onboarding_summary_row(AromaNode *canvas, int x, int y, int w,
                                   int h, const char *label,
                                   const char *value, int swatch_index)
{
    int ty = y + (h - 18) / 2;
    text(canvas, label, x + 18, ty, C_TEXT, font_ui(13));
    int value_w = text_width(font_ui(13), value);
    int vx = x + w - 18 - value_w;
    text(canvas, value, vx, ty, C_TEXT_DIM, font_ui(13));
    if (swatch_index >= 0 && swatch_index < 5)
        fill(canvas, vx - 20, y + (h - 12) / 2, 12, 12, 6,
             s_accents[swatch_index].primary_light);
}

static void onboarding_keycap(AromaNode *canvas, int x, int y, const char *label,
                              int w)
{
    text_center(canvas, label, x, y, w, 22, C_TEXT, font_ui(12));
}

static void onboarding_draw_ready(OnboardingLayout *l, AromaNode *canvas)
{
    int gx = l->group_x;
    int gw = l->group_w;
    int rows_total = l->summary_rows;

    onboarding_group(canvas, gx, l->summary_y, gw,
                     rows_total * l->summary_row_h);

    const char *accent_name = "Blue";
    int accent_index = s_setting_accent;
    if (accent_index >= 0 && accent_index < 5)
        accent_name = k_onboarding_accent_names[accent_index];
    else
        accent_index = 0;
    char font_size[32];
    snprintf(font_size, sizeof(font_size), "%d px", s_setting_font_size);

    struct
    {
        const char *label;
        const char *value;
        int swatch;
    } rows[ONBOARDING_SUMMARY_ROWS] = {
        {"Theme", k_theme_presets[s_setting_preset].name, -1},
        {"Accent color", s_preset->classic ? accent_name : "From theme",
         s_preset->classic ? accent_index : -1},
        {"Editor font size", font_size, -1},
        {"Line numbers", s_setting_line_numbers ? "On" : "Off", -1},
        {"Word wrap", s_setting_word_wrap ? "On" : "Off", -1},
        {"Auto save", s_setting_auto_save ? "On" : "Off", -1},
    };

    for (int i = 0; i < rows_total; i++)
    {
        int y = l->summary_y + i * l->summary_row_h;
        onboarding_summary_row(canvas, gx, y, gw, l->summary_row_h,
                               rows[i].label, rows[i].value, rows[i].swatch);
        if (i < rows_total - 1)
            onboarding_separator(canvas, gx, y + l->summary_row_h - 1, gw);
    }

    if (!l->shortcuts_visible)
        return;

    struct
    {
        const char *keys;
        const char *desc;
    } tips[2] = {
        {"Ctrl+Shift+P", "Command palette"},
        {"Ctrl+,", "Settings"},
    };
    AromaFont *f11 = font_ui(11);
    AromaFont *f12 = font_ui(12);
    for (int i = 0; i < 2; i++)
    {
        int kw = text_width(f11, tips[i].keys) + 20;
        int dw = text_width(f12, tips[i].desc);
        int total = kw + 10 + dw;
        int x = (win_w - total) / 2;
        int y = l->shortcuts_y + i * 30;
        onboarding_keycap(canvas, x, y, tips[i].keys, kw);
        text(canvas, tips[i].desc, x + kw + 10, y + 2, C_TEXT_DIM, f12);
    }
}

static void ide_onboarding_draw(AromaNode *canvas)
{
    if (!canvas || !s_onboarding_active)
        return;

    OnboardingLayout l;
    onboarding_layout(&l);

    fill(canvas, 0, TITLE_H, win_w, win_h - TITLE_H, 0, M3_SURFACE_DIM);
    uint32_t glow = (M3_PRIMARY & 0x00FFFFFFu) | 0x0A000000u;
    uint32_t glow_soft = (M3_PRIMARY & 0x00FFFFFFu) | 0x06000000u;
    fill(canvas, win_w / 2 - 320, TITLE_H - 260, 640, 640, 320, glow_soft);
    fill(canvas, win_w / 2 - 200, TITLE_H - 150, 400, 400, 200, glow);

    onboarding_draw_header(&l, canvas);

    if (s_onboarding_step == 0)
        onboarding_draw_appearance(&l, canvas);
    else if (s_onboarding_step == 1)
        onboarding_draw_editor(&l, canvas);
    else
        onboarding_draw_ready(&l, canvas);

    onboarding_draw_footer(&l, canvas);
    onboarding_editor_sync(&l);
}

static void onboarding_redraw(void)
{
    s_home_dirty = true;
    aroma_ui_request_frame();
}

static void onboarding_set_step(int step)
{
    if (step < 0)
        step = 0;
    if (step > ONBOARDING_STEP_COUNT - 1)
        step = ONBOARDING_STEP_COUNT - 1;
    if (step == s_onboarding_step)
        return;
    s_onboarding_step = step;
    s_onboarding_hover = ONBOARDING_HIT_NONE;
    onboarding_redraw();
}

static void ide_onboarding_show(void)
{
    s_onboarding_active = true;
    s_onboarding_step = 0;
    s_onboarding_filter = 0;
    s_onboarding_flow_pos = (float)s_setting_preset;
    s_onboarding_flow_ms = 0;
    s_onboarding_scroll_acc = 0.0f;
    s_onboarding_hover = ONBOARDING_HIT_NONE;
    s_home_hover = -1;
    s_home_dirty = true;
    if (s_home_logo_image)
        aroma_node_set_hidden(s_home_logo_image, true);
    if (s_home_canvas)
        aroma_ui_set_focused_node(s_home_canvas);
    onboarding_redraw();
}

static void ide_onboarding_finish(void)
{
    onboarding_editor_hide();
    s_onboarding_active = false;
    s_onboarding_step = 0;
    s_onboarding_hover = ONBOARDING_HIT_NONE;
    s_onboarding_requested = false;
    s_setup_complete = true;
    ide_settings_save();
    if (s_home_logo_image)
        aroma_node_set_hidden(s_home_logo_image, false);
    s_home_hover = -1;
    s_home_dirty = true;
    if (s_home_canvas)
        aroma_ui_set_focused_node(s_home_canvas);
    aroma_ui_request_frame();
}

static void ide_onboarding_init(void)
{

    s_onboarding_editor = NULL;
    s_onboarding_active = false;
    s_onboarding_step = 0;
    s_onboarding_hover = ONBOARDING_HIT_NONE;

    if (s_onboarding_requested)
    {
        s_onboarding_requested = false;
        ide_onboarding_show();
        return;
    }
    if (!s_setup_complete)
        ide_onboarding_show();
    else if (s_home_logo_image)
        aroma_node_set_hidden(s_home_logo_image, false);
}

static bool ide_onboarding_active(void)
{
    return s_onboarding_active;
}

static void ide_onboarding_request_from_workspace(void)
{
    s_onboarding_requested = true;
    ide_request_home();
    if (!ide_home_return_requested())
        s_onboarding_requested = false;
}

static void ide_onboarding_clear_hover(void)
{
    if (s_onboarding_hover != ONBOARDING_HIT_NONE)
    {
        s_onboarding_hover = ONBOARDING_HIT_NONE;
        s_home_dirty = true;
    }
}

static int onboarding_hit_test(int x, int y)
{
    OnboardingLayout l;
    onboarding_layout(&l);

    if (x < 0 || y < TITLE_H)
        return ONBOARDING_HIT_NONE;

    if (onboarding_point_in(x, y, l.next_x, l.next_y, l.next_w, l.next_h))
        return ONBOARDING_HIT_NEXT;
    if (s_onboarding_step > 0 &&
        onboarding_point_in(x, y, l.back_x, l.back_y, l.back_w, l.back_h))
        return ONBOARDING_HIT_BACK;
    if (s_onboarding_step < ONBOARDING_STEP_COUNT - 1 &&
        onboarding_point_in(x, y, l.skip_x, l.skip_y, l.skip_w, l.skip_h))
        return ONBOARDING_HIT_SKIP;
    for (int i = 0; i < ONBOARDING_STEP_COUNT; i++)
    {
        int dx, dw;
        onboarding_dot_rect(&l, i, &dx, &dw);
        if (onboarding_point_in(x, y, dx - 6, l.dots_y - 12, dw + 12, 24))
            return ONBOARDING_HIT_STEP + i;
    }

    if (s_onboarding_step == 0)
    {
        if (onboarding_point_in(x, y, l.flow_arrow_l_x, l.flow_arrow_y,
                                l.flow_arrow_s, l.flow_arrow_s))
            return ONBOARDING_HIT_FLOW_PREV;
        if (onboarding_point_in(x, y, l.flow_arrow_r_x, l.flow_arrow_y,
                                l.flow_arrow_s, l.flow_arrow_s))
            return ONBOARDING_HIT_FLOW_NEXT;
        for (int i = 0; i < 3; i++)
            if (onboarding_point_in(x, y, l.filter_x + 2 + i * l.filter_cell,
                                    l.filter_y, l.filter_cell, l.filter_h))
                return ONBOARDING_HIT_FILTER + i;

        int list[IDE_THEME_PRESET_COUNT];
        int count = onboarding_flow_list(list);
        int best = -1;
        float best_d = 1000.0f;
        for (int k = 0; k < count; k++)
        {
            int cx, cy, cw, ch, dim;
            if (!onboarding_flow_card(&l, k, &cx, &cy, &cw, &ch, &dim))
                continue;
            float d = onboarding_absf((float)k - s_onboarding_flow_pos);
            if (d < best_d && onboarding_point_in(x, y, cx, cy, cw, ch))
            {
                best = list[k];
                best_d = d;
            }
        }
        if (best >= 0)
            return ONBOARDING_HIT_PRESET + best;
        if (l.accent_visible)
        {
            for (int i = 0; i < 5; i++)
            {
                int ax = l.accent_x + i * l.accent_gap - 5;
                int ay = l.accent_y - 5;
                if (onboarding_point_in(x, y, ax, ay, 42, 42))
                    return ONBOARDING_HIT_ACCENT + i;
            }
        }
    }
    else if (s_onboarding_step == 1)
    {
        for (int i = 0; i < ONBOARDING_EDITOR_SIZE_COUNT; i++)
        {
            int cx = l.seg_x + 2 + i * l.seg_cell;
            if (onboarding_point_in(x, y, cx, l.seg_y, l.seg_cell, l.seg_h))
                return ONBOARDING_HIT_FONT + i;
        }
        for (int i = 0; i < 3; i++)
        {
            int ty = l.toggles_y + i * l.toggle_row_h;
            if (onboarding_point_in(x, y, l.group_x, ty, l.group_w,
                                    l.toggle_row_h))
                return ONBOARDING_HIT_LINE_NUMBERS + i;
        }
    }

    return ONBOARDING_HIT_NONE;
}

static bool ide_onboarding_on_click(AromaEvent *event)
{
    if (!s_onboarding_active || !event ||
        event->event_type != EVENT_TYPE_MOUSE_CLICK)
        return false;

    if (s_home_canvas)
        aroma_ui_set_focused_node(s_home_canvas);
    int hit = onboarding_hit_test(event->data.mouse.x, event->data.mouse.y);
    if (hit == ONBOARDING_HIT_NONE)
        return true;

    if (hit >= ONBOARDING_HIT_STEP &&
        hit < ONBOARDING_HIT_STEP + ONBOARDING_STEP_COUNT)
    {
        onboarding_set_step(hit - ONBOARDING_HIT_STEP);
        s_home_dirty = true;
        aroma_ui_request_frame();
        return true;
    }

    switch (hit)
    {
    case ONBOARDING_HIT_BACK:
        onboarding_set_step(s_onboarding_step - 1);
        break;
    case ONBOARDING_HIT_NEXT:
        if (s_onboarding_step < ONBOARDING_STEP_COUNT - 1)
            onboarding_set_step(s_onboarding_step + 1);
        else
            ide_onboarding_finish();
        break;
    case ONBOARDING_HIT_SKIP:
        ide_onboarding_finish();
        break;
    case ONBOARDING_HIT_FLOW_PREV:
        onboarding_flow_step(-1);
        break;
    case ONBOARDING_HIT_FLOW_NEXT:
        onboarding_flow_step(1);
        break;
    default:
        if (hit >= ONBOARDING_HIT_FILTER && hit < ONBOARDING_HIT_FILTER + 3)
            onboarding_set_filter(hit - ONBOARDING_HIT_FILTER);
        else if (hit >= ONBOARDING_HIT_PRESET &&
                 hit < ONBOARDING_HIT_PRESET + IDE_THEME_PRESET_COUNT)
        {
            onboarding_flow_select(hit - ONBOARDING_HIT_PRESET);
        }
        else if (hit >= ONBOARDING_HIT_ACCENT && hit < ONBOARDING_HIT_ACCENT + 5)
        {
            s_setting_accent = hit - ONBOARDING_HIT_ACCENT;
            settings_apply_theme();
            ide_settings_save();
        }
        else if (hit >= ONBOARDING_HIT_FONT &&
                 hit < ONBOARDING_HIT_FONT + ONBOARDING_EDITOR_SIZE_COUNT)
        {
            s_setting_font_size =
                k_onboarding_editor_sizes[hit - ONBOARDING_HIT_FONT];
            settings_apply_editor();
            ide_settings_save();
        }
        else if (hit == ONBOARDING_HIT_LINE_NUMBERS)
        {
            s_setting_line_numbers = !s_setting_line_numbers;
            settings_apply_editor();
            ide_settings_save();
        }
        else if (hit == ONBOARDING_HIT_WORD_WRAP)
        {
            s_setting_word_wrap = !s_setting_word_wrap;
            settings_apply_editor();
            ide_settings_save();
        }
        else if (hit == ONBOARDING_HIT_AUTO_SAVE)
        {
            s_setting_auto_save = !s_setting_auto_save;
            settings_apply_editor();
            ide_settings_save();
        }
        break;
    }

    s_home_dirty = true;
    aroma_ui_request_frame();
    return true;
}

static bool ide_onboarding_on_move(AromaEvent *event)
{
    if (!s_onboarding_active || !event)
        return false;
    int hit = onboarding_hit_test(event->data.mouse.x, event->data.mouse.y);
    if (hit != s_onboarding_hover)
    {
        s_onboarding_hover = hit;
        s_home_dirty = true;
    }
    return true;
}

static bool ide_onboarding_on_scroll(AromaEvent *event)
{
    if (!s_onboarding_active || s_onboarding_step != 0 || !event ||
        event->event_type != EVENT_TYPE_MOUSE_SCROLL)
        return false;
    float dy = event->data.mouse.scroll_y;
    if (dy != dy)
        return true;
    s_onboarding_scroll_acc += dy;

    if (s_onboarding_scroll_acc <= -1.0f)
    {
        s_onboarding_scroll_acc = 0.0f;
        onboarding_flow_step(1);
    }
    else if (s_onboarding_scroll_acc >= 1.0f)
    {
        s_onboarding_scroll_acc = 0.0f;
        onboarding_flow_step(-1);
    }
    return true;
}

static bool ide_onboarding_on_key(AromaEvent *event)
{
    if (!s_onboarding_active || !event ||
        event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;

    uint32_t key = event->data.key.key_code;
    if (key == 0xFF1B || key == 27)
    {
        ide_onboarding_finish();
        return true;
    }
    if (s_onboarding_step == 0 && (key == 0xFF51 || key == 0xFF53))
    {

        onboarding_flow_step(key == 0xFF53 ? 1 : -1);
        s_home_dirty = true;
        return true;
    }
    if (key == 0xFF51 || key == 0xFF52 || key == 0xFF08 || key == 8)
    {
        onboarding_set_step(s_onboarding_step - 1);
        s_home_dirty = true;
        return true;
    }
    if (key == 0xFF53 || key == 0xFF54)
    {
        onboarding_set_step(s_onboarding_step + 1);
        s_home_dirty = true;
        return true;
    }
    if (key == 13 || key == 10 || key == 0xFF0D)
    {
        if (s_onboarding_step < ONBOARDING_STEP_COUNT - 1)
            onboarding_set_step(s_onboarding_step + 1);
        else
            ide_onboarding_finish();
        s_home_dirty = true;
        return true;
    }
    return true;
}