#ifndef IDE_H
#define IDE_H

#include <stdbool.h>
#include <stddef.h>

#include "aroma_event.h"
#include "aroma_font.h"
#include "aroma_incense_loader.h"

#define IDE_UI_FONT_COUNT 13
#define IDE_ICON_FONT_COUNT 10
#define IDE_MONO_FONT_COUNT 7

#define IDE_WINDOW_OPACITY 1.0f

typedef struct IdeAssets
{
    AromaFont *ui[IDE_UI_FONT_COUNT];
    AromaFont *ui_mono[IDE_UI_FONT_COUNT];
    AromaFont *ui_serif[IDE_UI_FONT_COUNT];
    AromaFont *icons[IDE_ICON_FONT_COUNT];
    AromaFont *mono[IDE_MONO_FONT_COUNT];
    AromaFont *editor;
} IdeAssets;

extern const int ide_ui_font_sizes[IDE_UI_FONT_COUNT];
extern const int ide_icon_font_sizes[IDE_ICON_FONT_COUNT];
extern const int ide_mono_font_sizes[IDE_MONO_FONT_COUNT];

void ide_after_mount(IncenseRegistry *registry, IdeAssets *assets);
void ide_tick(void);
void ide_shutdown(void);
bool ide_home_return_requested(void);

void ide_home_init(IncenseRegistry *registry, IdeAssets *assets);
void ide_home_draw(void);
bool ide_home_on_click(AromaEvent *event, void *user_data);
bool ide_home_active(void);
const char *ide_home_project_path(void);
void ide_home_fail(const char *message);
void ide_home_set_recent_project(const char *path);
int ide_home_pending_dialog(void);
void ide_home_pending_dialog_clear(void);
void ide_home_open_pending_dialog(void);

/* ======================================================================
 * AromaUI Studio plugin API (ABI v2)
 * ----------------------------------------------------------------------
 * A plugin is a shared library (.so / .dylib) placed in
 *     ~/.config/aromaui/plugins/          (always scanned)
 *     <project>/.aroma/plugins/           (only when project plugins are
 *                                          allowed, see Plugins dialog)
 * It must export:
 *     const int ide_plugin_abi_version = IDE_PLUGIN_ABI_VERSION;
 *     int ide_plugin_init(const IdePluginHost *host, IdePluginHandle *self);
 * and may export:
 *     void ide_plugin_shutdown(void);
 *
 * Everything runs on the UI thread; do not block in callbacks.
 * Strings returned by the host are valid until the next host call or tick.
 * Manage plugins from the command palette: "Manage Plugins".
 * ====================================================================== */

#define IDE_PLUGIN_ABI_VERSION 2

typedef struct IdePluginHandle IdePluginHandle;
typedef void (*IdePluginCommandFn)(void *user);

typedef struct IdePluginHooks
{
    void (*on_workspace_open)(void *user);
    void (*on_file_open)(void *user, const char *path);
    void (*on_file_save)(void *user, const char *path);
    /* Active file text changed (fires on every edit; keep it cheap). */
    void (*on_text_change)(void *user, const char *path);
    /* Global key press (not while a dialog is open). key_code/modifiers are
     * the Aroma values. Return true to consume the key. */
    bool (*on_key)(void *user, unsigned key_code, unsigned modifiers);
    /* Once per UI frame (~60 Hz). */
    void (*on_tick)(void *user);
    /* IDE shutting down, returning home, or plugin being reloaded. */
    void (*on_shutdown)(void *user);
} IdePluginHooks;

typedef struct IdePluginHost
{
    int abi_version;
    size_t struct_size;

    /* --- output / notifications ------------------------------------- */
    void (*log)(IdePluginHandle *self, const char *message);
    void (*toast)(IdePluginHandle *self, const char *message);

    /* --- registration ------------------------------------------------ */
    bool (*register_command)(IdePluginHandle *self, const char *label,
                             const char *description,
                             const char *shortcut_text,
                             IdePluginCommandFn fn, void *user);
    void (*set_hooks)(IdePluginHandle *self, const IdePluginHooks *hooks,
                      void *user);

    /* --- workspace & files ------------------------------------------- */
    const char *(*workspace_root)(IdePluginHandle *self);
    const char *(*project_name)(IdePluginHandle *self);
    int (*file_count)(IdePluginHandle *self);
    const char *(*file_path)(IdePluginHandle *self, int index);
    const char *(*file_text)(IdePluginHandle *self, int index);
    int (*find_file)(IdePluginHandle *self, const char *path); /* -1 if none */
    int (*active_file)(IdePluginHandle *self);                 /* -1 if none */
    bool (*open_file)(IdePluginHandle *self, const char *path);
    int (*create_file)(IdePluginHandle *self, const char *relative_path);
    bool (*delete_file)(IdePluginHandle *self, int index);
    bool (*save_file)(IdePluginHandle *self, int index);
    int (*save_all)(IdePluginHandle *self);
    bool (*reload_workspace)(IdePluginHandle *self);

    /* --- editor (active file) ---------------------------------------- */
    const char *(*active_file_path)(IdePluginHandle *self);
    const char *(*active_file_text)(IdePluginHandle *self);
    size_t (*editor_cursor)(IdePluginHandle *self);
    bool (*editor_set_cursor)(IdePluginHandle *self, size_t offset);
    bool (*editor_selection)(IdePluginHandle *self, size_t *start,
                             size_t *end);
    bool (*editor_select)(IdePluginHandle *self, size_t start, size_t end);
    bool (*editor_goto)(IdePluginHandle *self, int line, int column);
    /* Replace [start,end) with text (byte offsets). */
    bool (*editor_replace)(IdePluginHandle *self, size_t start, size_t end,
                           const char *text);
    /* Replace the selection (or insert at the cursor). */
    bool (*editor_insert)(IdePluginHandle *self, const char *text);
    bool (*editor_set_text)(IdePluginHandle *self, const char *text);

    /* --- whole-IDE control ------------------------------------------- */
    /* Run any built-in or plugin command by its palette label, e.g.
     * "Build Project", "Toggle Panel", "Search Workspace". */
    bool (*run_command)(IdePluginHandle *self, const char *label);
    void (*show_panel)(IdePluginHandle *self, bool visible);
    void (*redraw)(IdePluginHandle *self);

    /* Raw access to IDE internals for anything not covered above.
     * Names (return type): "editor", "root", "title_canvas", "tabs_canvas",
     * "sidebar_canvas", "outline_canvas", "panel_canvas", "status_canvas",
     * "dialog_canvas" (AromaNode*); "ide_files" (IdeFile*, workspace.h),
     * "ide_file_count", "active_file" (int*); "panel_visible",
     * "designer_visible" (bool*); "design_doc" (IdeDesignDocument*,
     * designer.h); "assets" (IdeAssets*). NULL if unknown. Link against the
     * Aroma library to use the node pointers directly. */
    void *(*internal)(IdePluginHandle *self, const char *name);
} IdePluginHost;

typedef int (*IdePluginInitFn)(const IdePluginHost *host,
                               IdePluginHandle *self);
typedef void (*IdePluginShutdownFn)(void);

#endif