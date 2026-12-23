/* ======================================================================
 * Plugin host + manager (part of the ide.c unity build; it uses the IDE's
 * static state directly). Native plugins load with dlopen on desktop; on
 * Emscripten/Android this compiles to a no-op loader.
 * ====================================================================== */

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
#define IDE_PLUGINS_ENABLED 1
#include <dlfcn.h>
#endif

#define PLUGIN_MAX 32
#define PLUGIN_CMD_MAX 32
#define PLUGIN_DISABLED_MAX 64
#define PLUGIN_LABEL_MAX 48
#define PLUGIN_DESC_MAX 96
#define PLUGIN_SHORTCUT_MAX 24
#define PLUGIN_ROW_H 56
#define PLUGIN_ROW_GAP 6
#define PLUGIN_FOOTER_H 60

static void editor_on_change(AromaNode *node, const char *text_value,
                             void *user_data);
static void cmd_run_index(int idx);

struct IdePluginHandle
{
    IdePluginHooks hooks;
    void *hooks_user;
};

typedef struct PluginEntry
{
    char path[IDE_PATH_MAX];
    char name[IDE_NAME_MAX];
    char key[IDE_NAME_MAX + 16]; /* persisted id: [project:]file name */
    bool project;
    bool enabled;
    bool loaded;
    char error[160];
    int commands;
    void *lib;
    IdePluginShutdownFn shutdown;
    IdePluginHandle handle;
} PluginEntry;

typedef struct PluginCommand
{
    char label[PLUGIN_LABEL_MAX];
    char desc[PLUGIN_DESC_MAX];
    char shortcut[PLUGIN_SHORTCUT_MAX];
    CommandItem item; /* points into the buffers above */
    IdePluginCommandFn fn;
    void *user;
} PluginCommand;

static PluginEntry s_plugins[PLUGIN_MAX];
static int s_plugin_count;
static PluginCommand s_plugin_cmds[PLUGIN_CMD_MAX];
static int s_plugin_cmd_count;

static char s_plugin_disabled[PLUGIN_DISABLED_MAX][IDE_NAME_MAX + 16];
static int s_plugin_disabled_count;
static bool s_plugin_allow_project;

static int s_plugin_sel;
static int s_plugin_scroll;

_Static_assert(((int)(sizeof(k_commands) / sizeof(k_commands[0]))) +
                       PLUGIN_CMD_MAX <=
                   CMD_MAX,
               "CMD_MAX too small for built-in + plugin commands");

/* ---- command table access used by the palette -------------------------- */

static int plugin_command_count(void) { return s_plugin_cmd_count; }

static const CommandItem *cmd_item(int idx)
{
    if (idx >= 0 && idx < CMD_COUNT)
        return &k_commands[idx];
    int p = idx - CMD_COUNT;
    if (p >= 0 && p < s_plugin_cmd_count)
        return &s_plugin_cmds[p].item;
    return NULL;
}

static void plugin_command_run(int plugin_index)
{
    if (plugin_index < 0 || plugin_index >= s_plugin_cmd_count)
        return;
    PluginCommand *c = &s_plugin_cmds[plugin_index];
    if (c->fn)
        c->fn(c->user);
}

/* ---- config / paths ----------------------------------------------------- */

static bool plugin_user_dir(char *out, size_t size)
{
    const char *home = getenv("HOME");
    if (!home || !home[0])
        return false;
    snprintf(out, size, "%s/.config/aromaui/plugins", home);
    return true;
}

static bool plugin_conf_path(char *out, size_t size)
{
    const char *home = getenv("HOME");
    if (!home || !home[0])
        return false;
    snprintf(out, size, "%s/.config/aromaui/plugins.conf", home);
    return true;
}

static bool plugin_is_disabled(const char *key)
{
    for (int i = 0; i < s_plugin_disabled_count; i++)
        if (strcmp(s_plugin_disabled[i], key) == 0)
            return true;
    return false;
}

static void plugin_set_disabled(const char *key, bool disabled)
{
    for (int i = 0; i < s_plugin_disabled_count; i++)
        if (strcmp(s_plugin_disabled[i], key) == 0)
        {
            if (!disabled)
            {
                memmove(&s_plugin_disabled[i], &s_plugin_disabled[i + 1],
                        (size_t)(s_plugin_disabled_count - i - 1) *
                            sizeof(s_plugin_disabled[0]));
                s_plugin_disabled_count--;
            }
            return;
        }
    if (disabled && s_plugin_disabled_count < PLUGIN_DISABLED_MAX)
        snprintf(s_plugin_disabled[s_plugin_disabled_count++],
                 sizeof(s_plugin_disabled[0]), "%s", key);
}

static void plugin_load_conf(void)
{
    s_plugin_disabled_count = 0;
    s_plugin_allow_project = false;
    char path[IDE_PATH_MAX];
    if (!plugin_conf_path(path, sizeof(path)))
        return;
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char line[IDE_NAME_MAX + 64];
    while (fgets(line, sizeof(line), f))
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "disabled=", 9) == 0)
            plugin_set_disabled(line + 9, true);
        else if (strcmp(line, "allow_project=1") == 0)
            s_plugin_allow_project = true;
    }
    fclose(f);
}

static void plugin_save_conf(void)
{
    char path[IDE_PATH_MAX];
    if (!plugin_conf_path(path, sizeof(path)))
        return;
    const char *home = getenv("HOME");
    char dir[IDE_PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/.config", home);
    mkdir(dir, 0755);
    snprintf(dir, sizeof(dir), "%s/.config/aromaui", home);
    mkdir(dir, 0755);
    FILE *f = fopen(path, "w");
    if (!f)
        return;
    if (s_plugin_allow_project)
        fputs("allow_project=1\n", f);
    for (int i = 0; i < s_plugin_disabled_count; i++)
        fprintf(f, "disabled=%s\n", s_plugin_disabled[i]);
    fclose(f);
}

/* ---- host API ----------------------------------------------------------- */

static void host_log(IdePluginHandle *self, const char *message)
{
    (void)self;
    if (message)
        log_add("plugin", "%s", message);
}

static void host_toast(IdePluginHandle *self, const char *message)
{
    (void)self;
    if (message)
        toast("%s", message);
}

static bool host_register_command(IdePluginHandle *self, const char *label,
                                  const char *desc, const char *shortcut,
                                  IdePluginCommandFn fn, void *user)
{
    if (!self || !label || !label[0] || !fn)
        return false;
    if (s_plugin_cmd_count >= PLUGIN_CMD_MAX)
        return false;
    PluginCommand *c = &s_plugin_cmds[s_plugin_cmd_count++];
    memset(c, 0, sizeof(*c));
    snprintf(c->label, sizeof(c->label), "%s", label);
    snprintf(c->desc, sizeof(c->desc), "%s", desc ? desc : "");
    snprintf(c->shortcut, sizeof(c->shortcut), "%s", shortcut ? shortcut : "");
    c->item.label = c->label;
    c->item.desc = c->desc;
    c->item.shortcut = c->shortcut;
    c->item.icon = AROMA_ICON_BUILD;
    c->fn = fn;
    c->user = user;
    return true;
}

static void host_set_hooks(IdePluginHandle *self, const IdePluginHooks *hooks,
                           void *user)
{
    if (!self)
        return;
    if (hooks)
        self->hooks = *hooks;
    else
        memset(&self->hooks, 0, sizeof(self->hooks));
    self->hooks_user = user;
}

static const char *host_workspace_root(IdePluginHandle *self)
{
    (void)self;
    return ide_workspace_root_path();
}

static const char *host_project_name(IdePluginHandle *self)
{
    (void)self;
    return ide_workspace_project_name();
}

static int host_file_count(IdePluginHandle *self)
{
    (void)self;
    return ide_file_count;
}

static const char *host_file_path(IdePluginHandle *self, int index)
{
    (void)self;
    if (index < 0 || index >= ide_file_count)
        return NULL;
    return ide_files[index].path;
}

static const char *host_file_text(IdePluginHandle *self, int index)
{
    (void)self;
    if (index < 0 || index >= ide_file_count)
        return NULL;
    if (index == s_active_file)
        editor_flush_pending(true);
    return ide_files[index].text;
}

static int host_find_file(IdePluginHandle *self, const char *path)
{
    (void)self;
    return path ? ide_workspace_file_by_path(path) : -1;
}

static int host_active_file(IdePluginHandle *self)
{
    (void)self;
    return (s_active_file >= 0 && s_active_file < ide_file_count)
               ? s_active_file
               : -1;
}

static bool host_open_file(IdePluginHandle *self, const char *path)
{
    (void)self;
    if (!path || !path[0])
        return false;
    int index = ide_workspace_file_by_path(path);
    if (index < 0)
        return false;
    ide_open_file(index, false);
    return true;
}

static int host_create_file(IdePluginHandle *self, const char *relative_path)
{
    (void)self;
    if (!relative_path || !relative_path[0])
        return -1;
    int index = ide_workspace_create_file(relative_path);
    if (index >= 0)
    {
        draw_sidebar();
        ide_open_file(index, false);
    }
    return index;
}

static bool host_delete_file(IdePluginHandle *self, int index)
{
    (void)self;
    if (index < 0 || index >= ide_file_count)
        return false;
    if (!ide_workspace_delete_file(index))
        return false;
    refresh_workspace(); /* re-syncs tab indices */
    return true;
}

static bool host_save_file(IdePluginHandle *self, int index)
{
    (void)self;
    if (index < 0 || index >= ide_file_count)
        return false;
    save_file(index);
    return !ide_files[index].dirty;
}

static int host_save_all(IdePluginHandle *self)
{
    (void)self;
    return save_all_files_ex(true);
}

static bool host_reload_workspace(IdePluginHandle *self)
{
    (void)self;
    refresh_workspace();
    return true;
}

static const char *host_active_file_path(IdePluginHandle *self)
{
    return host_file_path(self, host_active_file(self));
}

static const char *host_active_file_text(IdePluginHandle *self)
{
    return host_file_text(self, host_active_file(self));
}

static size_t host_editor_cursor(IdePluginHandle *self)
{
    (void)self;
    return s_editor ? aroma_code_editor_get_cursor(s_editor) : 0;
}

static bool host_editor_set_cursor(IdePluginHandle *self, size_t offset)
{
    (void)self;
    if (!s_editor)
        return false;
    aroma_code_editor_set_cursor(s_editor, offset);
    return true;
}

static bool host_editor_selection(IdePluginHandle *self, size_t *start,
                                  size_t *end)
{
    (void)self;
    size_t s = 0, e = 0;
    if (!s_editor || !aroma_code_editor_get_selection(s_editor, &s, &e) ||
        s == e)
        return false;
    if (start)
        *start = s;
    if (end)
        *end = e;
    return true;
}

static bool host_editor_select(IdePluginHandle *self, size_t start, size_t end)
{
    (void)self;
    if (!s_editor)
        return false;
    aroma_code_editor_select(s_editor, start, end);
    return true;
}

static bool host_editor_goto(IdePluginHandle *self, int line, int column)
{
    (void)self;
    if (!s_editor)
        return false;
    aroma_code_editor_goto_line_col(s_editor, line, column > 0 ? column : 1);
    return true;
}

static bool host_editor_replace(IdePluginHandle *self, size_t start,
                                size_t end, const char *insert)
{
    (void)self;
    if (!s_editor || !insert)
        return false;
    const char *cur = aroma_code_editor_get_text(s_editor);
    if (!cur)
        cur = "";
    size_t len = strlen(cur);
    if (end > len)
        end = len;
    if (start > end)
        start = end;
    size_t ins = strlen(insert);
    char *buf = (char *)malloc(len - (end - start) + ins + 1);
    if (!buf)
        return false;
    memcpy(buf, cur, start);
    memcpy(buf + start, insert, ins);
    memcpy(buf + start + ins, cur + end, len - end + 1);
    aroma_code_editor_set_text(s_editor, buf);
    aroma_code_editor_set_cursor(s_editor, start + ins);
    editor_on_change(s_editor, buf, NULL); /* sync IdeFile + diagnostics */
    free(buf);
    return true;
}

static bool host_editor_insert(IdePluginHandle *self, const char *text_value)
{
    size_t s = 0, e = 0;
    if (!host_editor_selection(self, &s, &e))
        s = e = host_editor_cursor(self);
    return host_editor_replace(self, s, e, text_value);
}

static bool host_editor_set_text(IdePluginHandle *self, const char *text_value)
{
    if (!s_editor || !text_value)
        return false;
    const char *cur = aroma_code_editor_get_text(s_editor);
    return host_editor_replace(self, 0, cur ? strlen(cur) : 0, text_value);
}

static bool host_run_command(IdePluginHandle *self, const char *label)
{
    (void)self;
    if (!label)
        return false;
    int total = CMD_COUNT + s_plugin_cmd_count;
    for (int i = 0; i < total; i++)
    {
        const CommandItem *item = cmd_item(i);
        if (item && strcmp(item->label, label) == 0)
        {
            cmd_run_index(i);
            return true;
        }
    }
    return false;
}

static void host_show_panel(IdePluginHandle *self, bool visible)
{
    (void)self;
    set_panel_visible(visible);
}

static void host_redraw(IdePluginHandle *self)
{
    (void)self;
    draw_all();
}

static void *host_internal(IdePluginHandle *self, const char *name)
{
    (void)self;
    if (!name)
        return NULL;
    if (!strcmp(name, "editor"))
        return s_editor;
    if (!strcmp(name, "root"))
        return s_root;
    if (!strcmp(name, "title_canvas"))
        return s_title_canvas;
    if (!strcmp(name, "tabs_canvas"))
        return s_tabs_canvas;
    if (!strcmp(name, "sidebar_canvas"))
        return s_sidebar_canvas;
    if (!strcmp(name, "outline_canvas"))
        return s_outline_canvas;
    if (!strcmp(name, "panel_canvas"))
        return s_panel_canvas;
    if (!strcmp(name, "status_canvas"))
        return s_status_canvas;
    if (!strcmp(name, "dialog_canvas"))
        return s_dialog_canvas;
    if (!strcmp(name, "ide_files"))
        return ide_files;
    if (!strcmp(name, "ide_file_count"))
        return &ide_file_count;
    if (!strcmp(name, "active_file"))
        return &s_active_file;
    if (!strcmp(name, "panel_visible"))
        return &s_panel_visible;
    if (!strcmp(name, "designer_visible"))
        return &s_designer_visible;
    if (!strcmp(name, "design_doc"))
        return &s_design_doc;
    if (!strcmp(name, "assets"))
        return s_assets;
    return NULL;
}

static const IdePluginHost k_plugin_host = {
    IDE_PLUGIN_ABI_VERSION,
    sizeof(IdePluginHost),
    host_log,
    host_toast,
    host_register_command,
    host_set_hooks,
    host_workspace_root,
    host_project_name,
    host_file_count,
    host_file_path,
    host_file_text,
    host_find_file,
    host_active_file,
    host_open_file,
    host_create_file,
    host_delete_file,
    host_save_file,
    host_save_all,
    host_reload_workspace,
    host_active_file_path,
    host_active_file_text,
    host_editor_cursor,
    host_editor_set_cursor,
    host_editor_selection,
    host_editor_select,
    host_editor_goto,
    host_editor_replace,
    host_editor_insert,
    host_editor_set_text,
    host_run_command,
    host_show_panel,
    host_redraw,
    host_internal,
};

/* ---- hook dispatch ------------------------------------------------------ */

#define PLUGIN_FOR_EACH_HOOK(member, call)                                   \
    for (int _i = 0; _i < s_plugin_count; _i++)                              \
    {                                                                        \
        PluginEntry *_p = &s_plugins[_i];                                    \
        if (_p->loaded && _p->handle.hooks.member)                           \
        {                                                                    \
            void *_u = _p->handle.hooks_user;                                \
            (void)_u;                                                        \
            call;                                                            \
        }                                                                    \
    }

static void ide_plugins_fire_workspace_open(void)
{
    PLUGIN_FOR_EACH_HOOK(on_workspace_open, _p->handle.hooks.on_workspace_open(_u));
}

static void ide_plugins_fire_file_open(const char *path)
{
    PLUGIN_FOR_EACH_HOOK(on_file_open, _p->handle.hooks.on_file_open(_u, path));
}

static void ide_plugins_fire_file_save(const char *path)
{
    PLUGIN_FOR_EACH_HOOK(on_file_save, _p->handle.hooks.on_file_save(_u, path));
}

static void ide_plugins_fire_text_change(const char *path)
{
    PLUGIN_FOR_EACH_HOOK(on_text_change,
                         _p->handle.hooks.on_text_change(_u, path));
}

static void ide_plugins_fire_tick(void)
{
    PLUGIN_FOR_EACH_HOOK(on_tick, _p->handle.hooks.on_tick(_u));
}

static bool ide_plugins_fire_key(unsigned key, unsigned mods)
{
    for (int i = 0; i < s_plugin_count; i++)
    {
        PluginEntry *p = &s_plugins[i];
        if (p->loaded && p->handle.hooks.on_key &&
            p->handle.hooks.on_key(p->handle.hooks_user, key, mods))
            return true;
    }
    return false;
}

/* ---- loading ------------------------------------------------------------ */

static void ide_plugins_unload(void)
{
#ifdef IDE_PLUGINS_ENABLED
    for (int i = 0; i < s_plugin_count; i++)
    {
        PluginEntry *p = &s_plugins[i];
        if (!p->loaded)
            continue;
        if (p->handle.hooks.on_shutdown)
            p->handle.hooks.on_shutdown(p->handle.hooks_user);
        if (p->shutdown)
            p->shutdown();
        if (p->lib)
            dlclose(p->lib);
    }
#endif
    memset(s_plugins, 0, sizeof(s_plugins));
    s_plugin_count = 0;
    memset(s_plugin_cmds, 0, sizeof(s_plugin_cmds));
    s_plugin_cmd_count = 0;
    s_cmd_recent_count = 0;
}

#ifdef IDE_PLUGINS_ENABLED

static bool plugin_name_is_library(const char *name)
{
    size_t n = strlen(name);
    return (n > 3 && strcmp(name + n - 3, ".so") == 0) ||
           (n > 6 && strcmp(name + n - 6, ".dylib") == 0);
}

static int plugin_name_cmp(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

static void plugin_load_entry(PluginEntry *e)
{
    void *lib = dlopen(e->path, RTLD_NOW | RTLD_LOCAL);
    if (!lib)
    {
        snprintf(e->error, sizeof(e->error), "%s", dlerror());
        log_add("plugin", "Cannot load %s: %s", e->name, e->error);
        return;
    }
    const int *abi = (const int *)dlsym(lib, "ide_plugin_abi_version");
    IdePluginInitFn init = (IdePluginInitFn)dlsym(lib, "ide_plugin_init");
    if (!abi || !init || *abi != IDE_PLUGIN_ABI_VERSION)
    {
        snprintf(e->error, sizeof(e->error),
                 "Missing entry points or ABI mismatch (host %d, plugin %d)",
                 IDE_PLUGIN_ABI_VERSION, abi ? *abi : -1);
        log_add("plugin", "%s: %s", e->name, e->error);
        dlclose(lib);
        return;
    }
    e->lib = lib;
    e->shutdown = (IdePluginShutdownFn)dlsym(lib, "ide_plugin_shutdown");
    memset(&e->handle, 0, sizeof(e->handle));
    int before = s_plugin_cmd_count;
    if (init(&k_plugin_host, &e->handle) != 0)
    {
        snprintf(e->error, sizeof(e->error), "ide_plugin_init failed");
        log_add("plugin", "%s: %s", e->name, e->error);
        s_plugin_cmd_count = before; /* drop anything it registered */
        memset(&e->handle, 0, sizeof(e->handle));
        dlclose(lib);
        e->lib = NULL;
        e->shutdown = NULL;
        return;
    }
    e->loaded = true;
    e->commands = s_plugin_cmd_count - before;
    log_add("plugin", "Loaded %s (%d commands)", e->name, e->commands);
}

static void plugin_scan_dir(const char *dir, bool project)
{
    DIR *d = opendir(dir);
    if (!d)
        return;
    static char names[64][IDE_NAME_MAX];
    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) && count < 64)
        if (ent->d_name[0] != '.' && plugin_name_is_library(ent->d_name))
            snprintf(names[count++], IDE_NAME_MAX, "%s", ent->d_name);
    closedir(d);
    qsort(names, (size_t)count, IDE_NAME_MAX, plugin_name_cmp);
    for (int i = 0; i < count && s_plugin_count < PLUGIN_MAX; i++)
    {
        PluginEntry *e = &s_plugins[s_plugin_count++];
        memset(e, 0, sizeof(*e));
        e->project = project;
        snprintf(e->name, sizeof(e->name), "%s", names[i]);
        snprintf(e->path, sizeof(e->path), "%s/%s", dir, names[i]);
        snprintf(e->key, sizeof(e->key), "%s%s", project ? "project:" : "",
                 names[i]);
        e->enabled = !plugin_is_disabled(e->key);
        if (e->enabled)
            plugin_load_entry(e);
    }
}

#endif /* IDE_PLUGINS_ENABLED */

/* (Re)scan and load every enabled plugin. Safe to call at any time. */
static void ide_plugins_load(void)
{
    ide_plugins_unload();
    plugin_load_conf();
#ifdef IDE_PLUGINS_ENABLED
    char dir[IDE_PATH_MAX];
    if (plugin_user_dir(dir, sizeof(dir)))
        plugin_scan_dir(dir, false);
    const char *env = getenv("IDE_ALLOW_PROJECT_PLUGINS");
    bool allow = s_plugin_allow_project || (env && env[0] == '1');
    const char *root = ide_workspace_root_path();
    if (allow && root && root[0])
    {
        snprintf(dir, sizeof(dir), "%s/.aroma/plugins", root);
        plugin_scan_dir(dir, true);
    }
#endif
    if (s_plugin_sel >= s_plugin_count)
        s_plugin_sel = s_plugin_count - 1;
    if (s_plugin_sel < 0)
        s_plugin_sel = 0;
    ide_plugins_fire_workspace_open();
}

/* ---- management dialog model ------------------------------------------- */

typedef struct PluginGeo
{
    int close_x, close_y, close_s;
    int list_x, list_w, list_top, list_bottom, rows_visible, footer_top;
    int btn_y, btn_h;
    int reload_x, reload_w, folder_x, folder_w, project_x, project_w;
} PluginGeo;

static void plugin_dialog_geometry(void)
{
    int w = win_w - 160;
    if (w > 720)
        w = 720;
    if (w < 420)
        w = win_w - 40;
    int h = win_h - 140;
    if (h > 520)
        h = 520;
    if (h < 360)
        h = win_h - 60;
    if (w < 200)
        w = 200;
    if (h < 200)
        h = 200;
    s_dialog_w = w;
    s_dialog_h = h;
    s_dialog_x = (win_w - w) / 2;
    s_dialog_y = (win_h - h) / 2;
}

static void plugin_dialog_reset(void)
{
    s_plugin_sel = 0;
    s_plugin_scroll = 0;
}

static void plugin_dlg_geo(PluginGeo *g)
{
    int x = s_dialog_x, y = s_dialog_y, w = s_dialog_w, h = s_dialog_h;
    g->close_x = x + w - 46;
    g->close_y = y + 14;
    g->close_s = 28;
    g->list_x = x + 24;
    g->list_w = w - 48 - 10;
    g->list_top = y + 72 + 12;
    g->footer_top = y + h - PLUGIN_FOOTER_H;
    g->list_bottom = g->footer_top - 8;
    g->rows_visible = (g->list_bottom - g->list_top) /
                      (PLUGIN_ROW_H + PLUGIN_ROW_GAP);
    if (g->rows_visible < 1)
        g->rows_visible = 1;
    g->btn_y = g->footer_top + 15;
    g->btn_h = 30;
    g->folder_w = 130;
    g->reload_w = 100;
    g->project_w = 210;
    g->folder_x = x + w - 24 - g->folder_w;
    g->reload_x = g->folder_x - 10 - g->reload_w;
    g->project_x = x + 24;
}

static void plugin_clamp_scroll(void)
{
    PluginGeo g;
    plugin_dlg_geo(&g);
    int max_scroll = s_plugin_count - g.rows_visible;
    if (max_scroll < 0)
        max_scroll = 0;
    if (s_plugin_scroll > max_scroll)
        s_plugin_scroll = max_scroll;
    if (s_plugin_scroll < 0)
        s_plugin_scroll = 0;
    if (s_plugin_sel < s_plugin_scroll)
        s_plugin_scroll = s_plugin_sel;
    if (s_plugin_sel >= s_plugin_scroll + g.rows_visible)
        s_plugin_scroll = s_plugin_sel - g.rows_visible + 1;
    if (s_plugin_scroll < 0)
        s_plugin_scroll = 0;
}

static void plugin_toggle(int index)
{
    if (index < 0 || index >= s_plugin_count)
        return;
    char key[sizeof(s_plugins[0].key)];
    snprintf(key, sizeof(key), "%s", s_plugins[index].key);
    bool now_enabled = !s_plugins[index].enabled;
    plugin_set_disabled(key, !now_enabled);
    plugin_save_conf();
    ide_plugins_load();
    for (int i = 0; i < s_plugin_count; i++)
        if (strcmp(s_plugins[i].key, key) == 0)
            s_plugin_sel = i;
    toast("%s %s", key, now_enabled ? "enabled" : "disabled");
}

static void plugin_toggle_project(void)
{
    s_plugin_allow_project = !s_plugin_allow_project;
    plugin_save_conf();
    ide_plugins_load();
    toast("Project plugins %s", s_plugin_allow_project ? "allowed" : "blocked");
}

static void plugin_open_folder(void)
{
#ifdef IDE_PLUGINS_ENABLED
    char dir[IDE_PATH_MAX];
    if (!plugin_user_dir(dir, sizeof(dir)))
        return;
    const char *home = getenv("HOME");
    char parent[IDE_PATH_MAX];
    snprintf(parent, sizeof(parent), "%s/.config", home);
    mkdir(parent, 0755);
    snprintf(parent, sizeof(parent), "%s/.config/aromaui", home);
    mkdir(parent, 0755);
    mkdir(dir, 0755);
    pid_t pid = fork();
    if (pid == 0)
    {
        if (fork() == 0)
        {
#ifdef __APPLE__
            execlp("open", "open", dir, (char *)NULL);
#else
            execlp("xdg-open", "xdg-open", dir, (char *)NULL);
#endif
            _exit(127);
        }
        _exit(0); /* double fork: no zombie */
    }
    if (pid > 0)
        waitpid(pid, NULL, 0);
    toast("Opened %s", dir);
#else
    toast("Plugins are not supported on this platform");
#endif
}

static void designer_zoom_in(void);
static void designer_zoom_out(void);
static void designer_zoom_fit(void);

static int cmd_match_score(const char *text, const char *filter)
{
    if (!filter[0])
        return 1;
    const char *t = text;
    const char *f = filter;
    int score = 0;
    int consecutive = 0;
    while (*t)
    {
        char tc = *t | 0x20;
        char fc = *f | 0x20;
        if (tc == fc)
        {
            f++;
            consecutive++;
            if (consecutive > 1)
                score += consecutive;
            else
                score += 10;
            if (!*f)
                return score + 100;
        }
        else
        {
            consecutive = 0;
        }
        t++;
    }
    return 0;
}

static void cmd_palette_init(void)
{
    s_cmd_filter[0] = '\0';
    s_cmd_filter_len = 0;
    s_cmd_selected = 0;
    s_cmd_scroll = 0;
    s_cmd_recent_count = 0;
    cmd_palette_filter();
}

static void cmd_palette_filter(void)
{
    s_cmd_filtered_count = 0;
    typedef struct
    {
        int idx;
        int score;
    } CmdScore;
    static CmdScore scores[CMD_MAX];
    int n = 0;
    const int total = CMD_COUNT + plugin_command_count();
    for (int i = 0; i < total; i++)
    {
        const CommandItem *item = cmd_item(i);
        int score = cmd_match_score(item->label, s_cmd_filter);
        if (score == 0 && s_cmd_filter[0])
            score = cmd_match_score(item->desc, s_cmd_filter);
        if (score > 0 || !s_cmd_filter[0])
        {
            scores[n].idx = i;
            scores[n].score = score;
            n++;
        }
    }
    for (int i = 1; i < n; i++)
    {
        CmdScore key = scores[i];
        int j = i - 1;
        while (j >= 0 && scores[j].score < key.score)
        {
            scores[j + 1] = scores[j];
            j--;
        }
        scores[j + 1] = key;
    }
    for (int i = 0; i < n; i++)
        s_cmd_filtered[i] = scores[i].idx;
    s_cmd_filtered_count = n;
    if (s_cmd_selected >= s_cmd_filtered_count)
        s_cmd_selected = s_cmd_filtered_count > 0 ? s_cmd_filtered_count - 1 : 0;
    if (s_cmd_selected < 0)
        s_cmd_selected = 0;
    int visible = CMD_LIST_MAX;
    if (visible < 1)
        visible = 1;
    if (s_cmd_selected < s_cmd_scroll)
        s_cmd_scroll = s_cmd_selected;
    if (s_cmd_selected >= s_cmd_scroll + visible)
        s_cmd_scroll = s_cmd_selected - visible + 1;
    if (s_cmd_scroll > s_cmd_filtered_count - visible)
        s_cmd_scroll = s_cmd_filtered_count - visible;
    if (s_cmd_scroll < 0)
        s_cmd_scroll = 0;
}

static void cmd_run_index(int idx)
{
    const CommandItem *cmd = cmd_item(idx);
    if (!cmd)
        return;
    if (idx >= CMD_COUNT)
    {
        plugin_command_run(idx - CMD_COUNT);
        return;
    }
    const char *label = cmd->label;
    if (strcmp(label, "New File") == 0)
        open_dialog(IDE_DIALOG_NEW_FILE, "");
    else if (strcmp(label, "Open File...") == 0)
        ide_open_file_via_nfd();
    else if (strcmp(label, "Save") == 0)
    {
        if (s_active_file >= 0)
            save_file(s_active_file);
    }
    else if (strcmp(label, "Save All") == 0)
    {
        (void)save_all_files_ex(true);
    }
    else if (strcmp(label, "Close Editor") == 0)
    {
        if (s_active_file >= 0)
            close_tab(s_active_file);
    }
    else if (strcmp(label, "New Project...") == 0)
        open_dialog(IDE_DIALOG_NEW_PROJECT, "");
    else if (strcmp(label, "Open Project...") == 0)
        open_dialog(IDE_DIALOG_OPEN_PROJECT, "");
    else if (strcmp(label, "Back to Home") == 0)
        ide_request_home();
    else if (strcmp(label, "Build Project") == 0)
        project_build();
    else if (strcmp(label, "Run Project") == 0)
        project_run();
    else if (strcmp(label, "Clean Build") == 0)
    {
        project_build();
    }
    else if (strcmp(label, "Target: Linux") == 0)
        project_set_target(0);
    else if (strcmp(label, "Target: Android") == 0)
        project_set_target(1);
    else if (strcmp(label, "Next Android Device") == 0)
        project_android_next_device();
    else if (strcmp(label, "Android Device Manager") == 0)
        open_android_device_manager();
    else if (strcmp(label, "Refresh Android Devices") == 0)
        project_android_refresh_devices(true);
    else if (strcmp(label, "Setup Android Project") == 0)
        project_android_setup();
    else if (strcmp(label, "Manage Plugins") == 0)
        open_dialog(IDE_DIALOG_PLUGINS, "");
    else if (strcmp(label, "Reload Plugins") == 0)
    {
        ide_plugins_load();
        toast("Plugins reloaded");
    }
    else if (strcmp(label, "Open Plugins Folder") == 0)
        plugin_open_folder();
    else if (strcmp(label, "Exit") == 0)
    {
        aroma_ui_request_exit();
    }
    else if (strcmp(label, "Undo") == 0)
    {
        if (s_editor)
            aroma_code_editor_undo(s_editor);
    }
    else if (strcmp(label, "Redo") == 0)
    {
        if (s_editor)
            aroma_code_editor_redo(s_editor);
    }
    else if (strcmp(label, "Cut") == 0)
    {
        if (s_editor)
            aroma_code_editor_cut(s_editor);
    }
    else if (strcmp(label, "Copy") == 0)
    {
        if (s_editor)
            aroma_code_editor_copy(s_editor);
    }
    else if (strcmp(label, "Paste") == 0)
    {
        if (s_editor)
            aroma_code_editor_paste(s_editor);
    }
    else if (strcmp(label, "Select All") == 0)
    {
        if (s_editor)
            aroma_code_editor_select_all(s_editor);
    }
    else if (strcmp(label, "Find") == 0)
    {
        if (s_editor)
            aroma_code_editor_show_find(s_editor);
    }
    else if (strcmp(label, "Replace") == 0)
    {
        if (s_editor)
            aroma_code_editor_show_find(s_editor);
    }
    else if (strcmp(label, "Explorer") == 0)
    {
        s_sidebar_mode = 0;
        draw_sidebar();
    }
    else if (strcmp(label, "Toggle Panel") == 0)
    {
        bool show = !s_panel_visible || s_panel_tab != 1;
        s_panel_tab = 1;
        if (show)
        {
            if (!s_panel_visible)
                set_panel_visible(true);
            if (s_editor)
                aroma_ui_set_focused_node(s_panel_canvas);
        }
        else
        {
            set_panel_visible(false);
            if (s_editor)
                aroma_code_editor_focus(s_editor);
        }
        draw_panel();
    }
    else if (strcmp(label, "Detach Panel") == 0)
        panel_toggle_detach();
    else if (strcmp(label, "Detach Sidebar") == 0)
        sidebar_toggle_detach();
    else if (strcmp(label, "Problems") == 0)
    {
        s_panel_tab = 0;
        if (!s_panel_visible)
            set_panel_visible(true);
        draw_panel();
    }
    else if (strcmp(label, "Output") == 0)
    {
        s_panel_tab = 1;
        if (!s_panel_visible)
            set_panel_visible(true);
        draw_panel();
    }
    else if (strcmp(label, "Go to File...") == 0)
        open_dialog(IDE_DIALOG_OPEN_FILE, "");
    else if (strcmp(label, "Search Workspace") == 0)
        open_dialog(IDE_DIALOG_SEARCH, "");
    else if (strcmp(label, "Settings") == 0)
    {
        settings_window_open();
    }
    else if (strcmp(label, "Setup Wizard") == 0)
        ide_onboarding_request_from_workspace();
    else if (strcmp(label, "Command Palette") == 0)
    {
        cmd_palette_filter();
        draw_dialog();
    }
    else if (strcmp(label, "Changelog") == 0)
        changelog_show();
    else if (strcmp(label, "Report a Bug") == 0)
        open_dialog(IDE_DIALOG_BUG_REPORT, "");
    else if (strcmp(label, "Toggle Sidebar") == 0)
    {
    }
    else if (strcmp(label, "Zoom In") == 0 ||
             strcmp(label, "Zoom Out") == 0 ||
             strcmp(label, "Fit Page") == 0)
    {
        if (!s_designer_visible || s_designer_graph)
        {
        }
        else if (strcmp(label, "Zoom In") == 0)
            designer_zoom_in();
        else if (strcmp(label, "Zoom Out") == 0)
            designer_zoom_out();
        else
            designer_zoom_fit();
    }
    else if (strcmp(label, "Focus Editor") == 0)
    {
        if (s_editor)
            aroma_code_editor_focus(s_editor);
    }
}

static void cmd_palette_execute_selected(void)
{
    if (s_cmd_filtered_count <= 0)
        return;
    int idx = s_cmd_filtered[s_cmd_selected];
    const CommandItem *cmd = cmd_item(idx);
    if (!cmd)
        return;
    bool already_recent = false;
    for (int i = 0; i < s_cmd_recent_count; i++)
    {
        if (s_cmd_recent[i] == idx)
        {
            for (int j = i; j > 0; j--)
                s_cmd_recent[j] = s_cmd_recent[j - 1];
            s_cmd_recent[0] = idx;
            already_recent = true;
            break;
        }
    }
    if (!already_recent && s_cmd_recent_count < CMD_MAX)
    {
        for (int i = s_cmd_recent_count; i > 0; i--)
            s_cmd_recent[i] = s_cmd_recent[i - 1];
        s_cmd_recent[0] = idx;
        s_cmd_recent_count++;
    }
    close_dialog();
    cmd_run_index(idx);
}

static void draw_all(void);
static void open_dialog(IdeDialogMode mode, const char *initial);
static void draw_dialog(void);
static void close_dialog(void);
static void draw_cmd_palette(void);
static void draw_properties_dialog(void);
static void properties_dialog_submit(void);
static void refresh_workspace(void);
static void run_project_task(int index);
static void reset_workspace_ui(void);
static void open_initial_files(void);
static void designer_sync_for_file(void);
static void designer_set_visible(bool visible);
static void designer_set_graph(bool graph);
static void designer_zoom_in(void);
static void designer_zoom_out(void);
static void designer_zoom_fit(void);
static void markdown_switch_mode(void);
static void save_active_state(void);
static void refresh_outline(void);
static bool markdown_is_active_file(void);
static void designer_apply_to_file(void);
static void designer_draw_all(void);
static int designer_history_push(void);
static bool designer_history_undo(void);
static bool designer_history_redo(void);
static void designer_history_clear(void);
static void wizard_open(void);
static void wizard_close_widgets(void);
static bool wizard_validate_current(void);
static void wizard_create_project(void);
static void wizard_draw(void);
static bool wizard_on_click(int x, int y);
static void editor_on_definition(AromaNode *node, int line, int column,
                                 void *user_data);
static void draw_title(void);
static void draw_rail(void);
static void draw_sidebar(void);
static void draw_tabs(void);
static void draw_breadcrumb(void);
static void draw_outline(void);
static void draw_panel(void);
static void draw_status(void);
static void draw_menu(void);
static void markdown_preview_destroy(void);
static void ide_claim_node(AromaNode *node);
static int s_md_x = -1, s_md_y = -1, s_md_w = -1, s_md_h = -1;

static bool markdown_preview_fit(void)
{
    if (!s_markdown_webview)
        return false;

    int wx = EDITOR_X;
    int ww = editor_w;
    bool changed = s_md_x != wx || s_md_y != EDITOR_Y ||
                   s_md_w != ww || s_md_h != editor_h;
    AromaRect *wr = aroma_node_get_rect(s_markdown_webview);
    bool rect_stale = wr && (wr->x != wx || wr->y != EDITOR_Y ||
                             wr->width != ww || wr->height != editor_h);
    if (!changed && !rect_stale)
        return false;
    aroma_webview_set_position(s_markdown_webview, wx, EDITOR_Y);
    aroma_webview_set_size(s_markdown_webview, ww, editor_h);
    ide_claim_node(s_markdown_webview);
    s_md_x = wx;
    s_md_y = EDITOR_Y;
    s_md_w = ww;
    s_md_h = editor_h;
    if (s_editor_bg)
        aroma_node_invalidate(s_editor_bg);
    return changed;
}
typedef struct
{
    char *d;
    size_t len;
    size_t cap;
    bool oom;
} MdBuf;

typedef struct
{
    const char *p;
    size_t n;
} MdLine;

static void md_put(MdBuf *b, const char *s, size_t n)
{
    if (b->oom)
        return;
    if (b->len + n + 1 > b->cap)
    {
        size_t nc = b->cap ? b->cap : 4096;
        while (nc < b->len + n + 1)
            nc *= 2;
        char *nd = (char *)realloc(b->d, nc);
        if (!nd)
        {
            b->oom = true;
            return;
        }
        b->d = nd;
        b->cap = nc;
    }
    if (n)
        memcpy(b->d + b->len, s, n);
    b->len += n;
    b->d[b->len] = '\0';
}

static void md_puts(MdBuf *b, const char *s) { md_put(b, s, strlen(s)); }
static void md_putc(MdBuf *b, char c) { md_put(b, &c, 1); }

static void md_esc(MdBuf *b, const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        switch (s[i])
        {
        case '&': md_puts(b, "&amp;"); break;
        case '<': md_puts(b, "&lt;"); break;
        case '>': md_puts(b, "&gt;"); break;
        case '"': md_puts(b, "&quot;"); break;
        default: md_putc(b, s[i]); break;
        }
    }
}

static size_t md_skip_code(const char *s, size_t n, size_t j)
{
    size_t r = 0;
    while (j + r < n && s[j + r] == '`')
        r++;
    size_t k = j + r;
    while (k < n)
    {
        if (s[k] == '`')
        {
            size_t m = 0;
            while (k + m < n && s[k + m] == '`')
                m++;
            if (m == r)
                return k + m;
            k += m;
        }
        else
            k++;
    }
    return j + r;
}

static bool md_parse_link(const char *s, size_t n, size_t i, size_t *ts,
                          size_t *te, size_t *us, size_t *ue, size_t *end)
{
    int depth = 0;
    size_t j = i;
    for (; j < n; j++)
    {
        if (s[j] == '\\')
        {
            j++;
            continue;
        }
        if (s[j] == '`')
        {
            size_t e = md_skip_code(s, n, j);
            j = e - 1;
            continue;
        }
        if (s[j] == '[')
            depth++;
        else if (s[j] == ']')
        {
            depth--;
            if (depth == 0)
                break;
        }
    }
    if (j + 1 >= n || s[j] != ']' || s[j + 1] != '(')
        return false;
    *ts = i + 1;
    *te = j;
    size_t k = j + 2;
    while (k < n && s[k] == ' ')
        k++;
    if (k < n && s[k] == '<')
    {
        size_t u0 = ++k;
        while (k < n && s[k] != '>' && s[k] != '\n')
            k++;
        if (k >= n || s[k] != '>')
            return false;
        *us = u0;
        *ue = k;
        k++;
    }
    else
    {
        size_t u0 = k;
        int pd = 0;
        while (k < n)
        {
            if (s[k] == '\\' && k + 1 < n)
            {
                k += 2;
                continue;
            }
            if (s[k] == '(')
                pd++;
            else if (s[k] == ')')
            {
                if (pd == 0)
                    break;
                pd--;
            }
            else if (s[k] == ' ' || s[k] == '\n')
                break;
            k++;
        }
        *us = u0;
        *ue = k;
    }
    while (k < n && s[k] == ' ')
        k++;
    if (k < n && (s[k] == '"' || s[k] == '\''))
    {
        char q = s[k++];
        while (k < n && s[k] != q)
            k++;
        if (k >= n)
            return false;
        k++;
        while (k < n && s[k] == ' ')
            k++;
    }
    if (k >= n || s[k] != ')')
        return false;
    *end = k + 1;
    return true;
}

static bool md_find_close(const char *s, size_t n, size_t from, char c,
                          size_t r, size_t *cpos)
{
    for (int pass = 0; pass < 2; pass++)
    {
        if (pass == 1 && c == '~')
            break;
        size_t j = from;
        while (j < n)
        {
            if (s[j] == '\\')
            {
                j += 2;
                continue;
            }
            if (s[j] == '`')
            {
                j = md_skip_code(s, n, j);
                continue;
            }
            if (s[j] == c)
            {
                size_t k = 0;
                while (j + k < n && s[j + k] == c)
                    k++;
                bool prev_ok = j > from && !isspace((unsigned char)s[j - 1]);
                bool next_ok = (c != '_') || j + k >= n ||
                               !isalnum((unsigned char)s[j + k]);
                if (prev_ok && next_ok &&
                    ((pass == 0 && k == r) || (pass == 1 && k > r)))
                {
                    *cpos = j + (pass == 1 ? k - r : 0);
                    return true;
                }
                j += k;
                continue;
            }
            j++;
        }
    }
    return false;
}

static void md_put_url(MdBuf *b, const char *u, size_t n)
{
    if (n >= 11 && strncasecmp(u, "javascript:", 11) == 0)
    {
        md_puts(b, "#");
        return;
    }
    md_esc(b, u, n);
}

static void md_inline(MdBuf *b, const char *s, size_t n, int depth,
                      bool in_link)
{
    if (depth > 8)
    {
        md_esc(b, s, n);
        return;
    }
    size_t i = 0;
    while (i < n && !b->oom)
    {
        char c = s[i];

        if (c == '\\' && i + 1 < n)
        {
            if (s[i + 1] == '\n')
            {
                md_puts(b, "<br>\n");
                i += 2;
                continue;
            }
            if (ispunct((unsigned char)s[i + 1]))
            {
                md_esc(b, &s[i + 1], 1);
                i += 2;
                continue;
            }
        }

        if (c == '`')
        {
            size_t r = 0;
            while (i + r < n && s[i + r] == '`')
                r++;
            size_t e = md_skip_code(s, n, i);
            if (e != i + r)
            {
                const char *a = s + i + r;
                size_t alen = (e - r) - (i + r);
                while (alen && (*a == ' ' || *a == '\n'))
                {
                    a++;
                    alen--;
                }
                while (alen && (a[alen - 1] == ' ' || a[alen - 1] == '\n'))
                    alen--;
                md_puts(b, "<code>");
                md_esc(b, a, alen);
                md_puts(b, "</code>");
                i = e;
            }
            else
            {
                md_put(b, s + i, r);
                i += r;
            }
            continue;
        }

        if ((c == '[' || (c == '!' && i + 1 < n && s[i + 1] == '[')) &&
            !(c == '[' && in_link))
        {
            bool image = (c == '!');
            size_t ts, te, us, ue, end;
            if (md_parse_link(s, n, image ? i + 1 : i, &ts, &te, &us, &ue,
                              &end))
            {
                if (image)
                {
                    md_puts(b, "<img src=\"");
                    md_put_url(b, s + us, ue - us);
                    md_puts(b, "\" alt=\"");
                    md_esc(b, s + ts, te - ts);
                    md_puts(b, "\">");
                }
                else
                {
                    md_puts(b, "<a href=\"");
                    md_put_url(b, s + us, ue - us);
                    md_puts(b, "\">");
                    md_inline(b, s + ts, te - ts, depth + 1, true);
                    md_puts(b, "</a>");
                }
                i = end;
                continue;
            }
        }

        if (c == '<')
        {
            size_t j = i + 1;
            while (j < n && s[j] != '>' && s[j] != ' ' && s[j] != '\n')
                j++;
            if (j < n && s[j] == '>' && j > i + 1)
            {
                const char *u = s + i + 1;
                size_t L = j - i - 1;
                bool url = (L > 7 && strncmp(u, "http://", 7) == 0) ||
                           (L > 8 && strncmp(u, "https://", 8) == 0);
                bool mail = !url && memchr(u, '@', L) && memchr(u, '.', L) &&
                            !memchr(u, ':', L);
                if ((url || mail) && !in_link)
                {
                    md_puts(b, "<a href=\"");
                    if (mail)
                        md_puts(b, "mailto:");
                    md_esc(b, u, L);
                    md_puts(b, "\">");
                    md_esc(b, u, L);
                    md_puts(b, "</a>");
                    i = j + 1;
                    continue;
                }
            }
        }

        if (c == 'h' && !in_link && (i == 0 || !isalnum((unsigned char)s[i - 1])) &&
            ((i + 7 < n && strncmp(s + i, "http://", 7) == 0) ||
             (i + 8 < n && strncmp(s + i, "https://", 8) == 0)))
        {
            size_t j = i;
            while (j < n && !isspace((unsigned char)s[j]) && s[j] != '<')
                j++;
            while (j > i && strchr(".,;:!?\"'*_~", s[j - 1]))
                j--;
            while (j > i && s[j - 1] == ')' &&
                   memchr(s + i, '(', j - i) == NULL)
                j--;
            md_puts(b, "<a href=\"");
            md_esc(b, s + i, j - i);
            md_puts(b, "\">");
            md_esc(b, s + i, j - i);
            md_puts(b, "</a>");
            i = j;
            continue;
        }

        if (c == '*' || c == '_' || c == '~')
        {
            size_t r = 0;
            while (i + r < n && s[i + r] == c)
                r++;
            bool handled = false;
            if (c == '~')
            {
                if (r == 2 && i + 2 < n && !isspace((unsigned char)s[i + 2]))
                {
                    size_t cp;
                    if (md_find_close(s, n, i + 2, '~', 2, &cp))
                    {
                        md_puts(b, "<del>");
                        md_inline(b, s + i + 2, cp - (i + 2), depth + 1,
                                  in_link);
                        md_puts(b, "</del>");
                        i = cp + 2;
                        handled = true;
                    }
                }
            }
            else if (r <= 3 && i + r < n &&
                     !isspace((unsigned char)s[i + r]) &&
                     !(c == '_' && i > 0 &&
                       isalnum((unsigned char)s[i - 1])))
            {
                size_t cp;
                if (md_find_close(s, n, i + r, c, r, &cp))
                {
                    const char *open = r == 1   ? "<em>"
                                       : r == 2 ? "<strong>"
                                                : "<strong><em>";
                    const char *close = r == 1   ? "</em>"
                                        : r == 2 ? "</strong>"
                                                 : "</em></strong>";
                    md_puts(b, open);
                    md_inline(b, s + i + r, cp - (i + r), depth + 1, in_link);
                    md_puts(b, close);
                    i = cp + r;
                    handled = true;
                }
            }
            if (!handled)
            {
                md_put(b, s + i, r);
                i += r;
            }
            continue;
        }

        if (c == '\n')
        {
            if (i >= 2 && s[i - 1] == ' ' && s[i - 2] == ' ')
                md_puts(b, "<br>\n");
            else
                md_putc(b, '\n');
            i++;
            continue;
        }

        md_esc(b, &s[i], 1);
        i++;
    }
}