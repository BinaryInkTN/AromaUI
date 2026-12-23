#include "aroma_incense_loader.h"
#include "aroma_incense.h"
#include "backends/platforms/aroma_platform_interface.h"
#include "aroma_ui.h"
#include "aroma_animation.h"
#include "aroma_material_icons.h"
#include "aroma_lucide_icons.h"
#include "core/aroma_logger.h"
#include "widgets/aroma_canvas.h"
#include "widgets/aroma_calendar.h"
#include "widgets/aroma_carousel.h"
#include "widgets/aroma_chart.h"
#include "widgets/aroma_datepicker.h"
#include "widgets/aroma_debug_overlay.h"
#include "widgets/aroma_dropdown.h"
#include "widgets/aroma_gif.h"
#include "widgets/aroma_video.h"
#include "widgets/aroma_webview.h"
#include "widgets/aroma_icon.h"
#include "widgets/aroma_loading.h"
#include "widgets/aroma_map.h"
#include "widgets/aroma_menu.h"
#include "widgets/aroma_radiobutton.h"
#include "widgets/aroma_sidebar.h"
#include "widgets/aroma_stepper.h"
#include "widgets/aroma_table.h"
#include "widgets/aroma_tabs.h"
#include "widgets/aroma_timepicker.h"
#include "widgets/aroma_tooltip.h"
#include "widgets/aroma_container.h"
#include "widgets/aroma_listview.h"
#include "widgets/aroma_titlebar.h"
#include "aroma_dp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <stdarg.h>
#include <math.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#define stat _stat
#else
#include <unistd.h>
#include <ctype.h>
#endif

#define MAX_CALLBACKS 512
#define MAX_NAMED_WIDGETS 1024
#define MAX_PROPS 64
#define MAX_CHILDREN 64
#define MAX_ITEM_NODES 64
#define MAX_ERRORS 256
#define MAX_EMBED_DEPTH 64
#define MAX_EMBED_PATH_LEN 4096
#define MAX_EMBED_SIZE (10 * 1024 * 1024)
#define MAX_LOAD_FILE_SIZE (64 * 1024 * 1024)
#define MAX_FONTS 32
#define MAX_HOT_RELOAD_WATCHERS 8
#define CB_HASH_SIZE 1024
#define WR_HASH_SIZE 2048
#define ICON_HASH_SIZE 2048
#define FONT_HASH_SIZE 64
#define MAX_STATE_ENTRIES 256
#define STATE_HASH_SIZE 256
#define MAX_STATE_OBSERVERS 64
#define MAX_EMBED_PROPS 64

typedef struct
{
    char name[64];
    IncenseCallbackType type;
    void *fn;
    void *userdata;
    int next;
} CallbackEntry;
typedef struct
{
    char id[64];
    AromaNode *node;
    int next;
} NamedWidget;
typedef struct
{
    NamedWidget items[MAX_NAMED_WIDGETS];
    int count;
    int buckets[WR_HASH_SIZE];
} WidgetRegistry;
struct IncenseRegistry
{
    WidgetRegistry reg;
    AromaTheme theme;
    bool has_theme;
};
typedef struct
{
    const char *key;
    const char *value;
} Prop;
typedef struct
{
    Prop items[MAX_PROPS];
    int count;
    IncenseNode *node;
} PropBag;
typedef struct
{
    char name[32];
    AromaFont *font;
    int next;
} FontEntry;
typedef struct
{
    FontEntry items[MAX_FONTS];
    int count;
    int buckets[FONT_HASH_SIZE];
} FontRegistry;
typedef struct
{
    WidgetRegistry *registry;
    FontRegistry *font_registry;
    AromaFont *default_font;
    AromaFont *icon_font;
} BuildCtx;
typedef AromaNode *(*WidgetBuilder)(IncenseNode *, AromaNode *, BuildCtx *);
typedef struct
{
    const char *name;
    WidgetBuilder build;
} WidgetEntry;
static void build_children(IncenseNode *node, AromaNode *parent, BuildCtx *ctx);
typedef struct
{
    char file_path[512];
    time_t last_modified;
    bool active;
    bool reload_in_progress;
    AromaWindow *window;
    AromaFont *font;
    AromaFont *icon_font;
    IncenseRegistry **out_registry;
    void (*on_reload)(AromaWindow *);
    void (*on_error)(const char *);
} HotReloadWatcher;

typedef struct
{
    char paths[MAX_EMBED_DEPTH][MAX_EMBED_PATH_LEN];
    size_t depth;
} EmbedStack;

typedef struct
{
    IncenseStateEntry entries[MAX_STATE_ENTRIES];
    int count;
    int buckets[STATE_HASH_SIZE];
    int next_idx[MAX_STATE_ENTRIES];
} StateStore;

typedef struct
{
    IncenseStateObserverEntry observers[MAX_STATE_OBSERVERS];
    bool active[MAX_STATE_OBSERVERS];
    int count;
} ObserverStore;

typedef struct
{
    char key[64];
    char value[256];
} EmbedProp;

typedef struct
{
    EmbedProp props[MAX_EMBED_PROPS];
    int count;
} EmbedPropStore;

static struct
{
    IncenseError errors[MAX_ERRORS];
    int count;
    bool has_fatal_error;
    bool verbose;
} g_err;

static CallbackEntry s_callbacks[MAX_CALLBACKS];
static int s_callback_count = 0;
static int s_cb_buckets[CB_HASH_SIZE];
static bool s_cb_init = false;
static FontRegistry *s_global_font_registry = NULL;
static HotReloadWatcher s_hot_watchers[MAX_HOT_RELOAD_WATCHERS];
static int s_hot_watcher_count = 0;
static bool s_widget_table_disabled = false;
static EmbedPropStore s_embed_props;

static StateStore s_state;
static bool s_state_init = false;
static ObserverStore s_observers;
static bool s_observers_init = false;

static inline uint32_t fnv1a(const char *s)
{
    uint32_t h = 2166136261u;
    if (!s)
        return h;
    while (*s)
    {
        h ^= (uint8_t)*s++;
        h *= 16777619u;
    }
    return h;
}

static inline const char *safe_str(const char *s) { return s ? s : ""; }

#define COLOR_RED "\033[1;31m"
#define COLOR_YELLOW "\033[1;33m"
#define COLOR_CYAN "\033[1;36m"
#define COLOR_GREEN "\033[1;32m"
#define COLOR_RESET "\033[0m"

static void err_clear(void)
{
    g_err.count = 0;
    g_err.has_fatal_error = false;
}

static void err_log_one(const IncenseError *e)
{
    if (!e)
        return;
    switch (e->type)
    {
    case INCENSE_ERROR_SYNTAX:
        LOG_ERROR("%s[%d:%d] SYNTAX ERROR: %s %s", COLOR_RED, e->line, e->column, e->message, COLOR_RESET);
        break;
    case INCENSE_ERROR_SEMANTIC:
        LOG_ERROR("%s[%d:%d] SEMANTIC ERROR: %s %s", COLOR_RED, e->line, e->column, e->message, COLOR_RESET);
        break;
    case INCENSE_ERROR_WARNING:
        LOG_WARNING("%s[%d:%d] WARNING: %s %s", COLOR_YELLOW, e->line, e->column, e->message, COLOR_RESET);
        break;
    case INCENSE_ERROR_SUGGESTION:
        LOG_INFO("%s[%d:%d] SUGGESTION: %s %s", COLOR_CYAN, e->line, e->column, e->message, COLOR_RESET);
        break;
    default:
        LOG_ERROR("%s[%d:%d] UNKNOWN ERROR TYPE: %s %s", COLOR_RED, e->line, e->column, e->message, COLOR_RESET);
        break;
    }
}

static void err_add_ex(IncenseErrorType type, int line, int col, const char *context, const char *fmt, ...)
{
    if (g_err.count < 0)
        g_err.count = 0;
    if (g_err.count >= MAX_ERRORS)
    {
        if (type == INCENSE_ERROR_SYNTAX || type == INCENSE_ERROR_SEMANTIC)
            g_err.has_fatal_error = true;
        return;
    }
    if (!fmt)
        fmt = "(no message)";
    IncenseError *e = &g_err.errors[g_err.count];
    memset(e, 0, sizeof(*e));
    e->type = type;
    e->line = line;
    e->column = col;
    if (context)
    {
        strncpy(e->context, context, sizeof(e->context) - 1);
        e->context[sizeof(e->context) - 1] = '\0';
    }
    va_list args;
    va_start(args, fmt);
    vsnprintf(e->message, sizeof(e->message), fmt, args);
    va_end(args);
    e->message[sizeof(e->message) - 1] = '\0';
    if (type == INCENSE_ERROR_SYNTAX || type == INCENSE_ERROR_SEMANTIC)
        g_err.has_fatal_error = true;
    g_err.count++;
    err_log_one(e);
}

static void err_add(IncenseErrorType type, int line, int col, const char *fmt, ...)
{
    if (g_err.count < 0)
        g_err.count = 0;
    if (g_err.count >= MAX_ERRORS)
    {
        if (type == INCENSE_ERROR_SYNTAX || type == INCENSE_ERROR_SEMANTIC)
            g_err.has_fatal_error = true;
        return;
    }
    if (!fmt)
        fmt = "(no message)";
    IncenseError *e = &g_err.errors[g_err.count];
    memset(e, 0, sizeof(*e));
    e->type = type;
    e->line = line;
    e->column = col;
    va_list args;
    va_start(args, fmt);
    vsnprintf(e->message, sizeof(e->message), fmt, args);
    va_end(args);
    e->message[sizeof(e->message) - 1] = '\0';
    if (type == INCENSE_ERROR_SYNTAX || type == INCENSE_ERROR_SEMANTIC)
        g_err.has_fatal_error = true;
    g_err.count++;
    err_log_one(e);
}

static void err_add_suggestion(const char *s)
{
    if (!s)
        return;
    if (g_err.count <= 0)
    {
        err_add(INCENSE_ERROR_SUGGESTION, 0, 0, "%s", s);
        return;
    }
    if (g_err.count > MAX_ERRORS)
        return;
    IncenseError *e = &g_err.errors[g_err.count - 1];
    strncpy(e->suggestion, s, sizeof(e->suggestion) - 1);
    e->suggestion[sizeof(e->suggestion) - 1] = '\0';
    LOG_INFO("  %s-> Suggestion: %s%s", COLOR_GREEN, s, COLOR_RESET);
}

#define ND_LINE(n) ((n) ? (n)->line : 0)
#define ND_COL(n) ((n) ? (n)->column : 0)
#define ERR_SYNTAX_N(n, ...) err_add(INCENSE_ERROR_SYNTAX, ND_LINE(n), ND_COL(n), __VA_ARGS__)
#define ERR_SYNTAX_N_CTX(n, ctx, ...) err_add_ex(INCENSE_ERROR_SYNTAX, ND_LINE(n), ND_COL(n), ctx, __VA_ARGS__)
#define ERR_SEMANTIC_N(n, ...) err_add(INCENSE_ERROR_SEMANTIC, ND_LINE(n), ND_COL(n), __VA_ARGS__)
#define ERR_WARN_N(n, ...) err_add(INCENSE_ERROR_WARNING, ND_LINE(n), ND_COL(n), __VA_ARGS__)
#define ERR_WARN_N_CTX(n, ctx, ...) err_add_ex(INCENSE_ERROR_WARNING, ND_LINE(n), ND_COL(n), ctx, __VA_ARGS__)
#define ERR_SUGGEST(fmt, ...)                         \
    do                                                \
    {                                                 \
        char _s[256];                                 \
        snprintf(_s, sizeof(_s), fmt, ##__VA_ARGS__); \
        err_add_suggestion(_s);                       \
    } while (0)

static void embed_props_clear(void)
{
    memset(&s_embed_props, 0, sizeof(s_embed_props));
}

static void embed_props_add(const char *key, const char *value)
{
    if (!key || !value || s_embed_props.count >= MAX_EMBED_PROPS)
        return;
    for (int i = 0; i < s_embed_props.count; i++)
    {
        if (strcmp(s_embed_props.props[i].key, key) == 0)
        {
            strncpy(s_embed_props.props[i].value, value, sizeof(s_embed_props.props[i].value) - 1);
            return;
        }
    }
    strncpy(s_embed_props.props[s_embed_props.count].key, key, sizeof(s_embed_props.props[0].key) - 1);
    strncpy(s_embed_props.props[s_embed_props.count].value, value, sizeof(s_embed_props.props[0].value) - 1);
    s_embed_props.count++;
}

static const char *embed_props_get(const char *key)
{
    if (!key)
        return NULL;
    for (int i = 0; i < s_embed_props.count; i++)
    {
        if (strcmp(s_embed_props.props[i].key, key) == 0)
            return s_embed_props.props[i].value;
    }
    return NULL;
}

static void embed_props_parse_from_source(const char *source)
{
    if (!source)
        return;
    const char *p = source;
    while (*p)
    {
        while (*p == ' ' || *p == '\t' || *p == '\n')
            p++;


        if (!*p)
            break;
        if (strncmp(p, "const embed_", 12) == 0)
        {
            p += 12;
            const char *key_start = p;
            while (*p && *p != ' ' && *p != '=' && *p != '\n')
                p++;
            size_t key_len = p - key_start;
            while (*p && *p != '"' && *p != '\n')
                p++;
            if (*p == '"')
            {
                p++;
                const char *val_start = p;
                while (*p && *p != '"' && *p != '\n')
                    p++;
                if (*p == '"')
                {
                    size_t val_len = p - val_start;
                    if (key_len > 0 && val_len > 0)
                    {
                        char key[64], value[256];
                        memcpy(key, key_start, key_len);
                        key[key_len] = '\0';
                        memcpy(value, val_start, val_len);
                        value[val_len] = '\0';
                        embed_props_add(key, value);
                    }
                    p++;
                }
            }
        }
        else
        {
            p++;
        }
    }
}

static void state_init_once(void)
{
    if (s_state_init)
        return;
    memset(&s_state, 0, sizeof(s_state));
    memset(s_state.buckets, -1, sizeof(s_state.buckets));
    memset(s_state.next_idx, -1, sizeof(s_state.next_idx));
    s_state_init = true;
}

static void observers_init_once(void)
{
    if (s_observers_init)
        return;
    memset(&s_observers, 0, sizeof(s_observers));
    s_observers_init = true;
}

static IncenseStateEntry *state_find(const char *key)
{
    if (!key || !key[0])
        return NULL;
    state_init_once();
    uint32_t slot = fnv1a(key) & (STATE_HASH_SIZE - 1);
    int idx = s_state.buckets[slot];
    while (idx >= 0 && idx < s_state.count)
    {
        if (strcmp(s_state.entries[idx].key, key) == 0)
            return &s_state.entries[idx];
        idx = s_state.next_idx[idx];
    }
    return NULL;
}

static IncenseStateEntry *state_get_or_create(const char *key)
{
    if (!key || !key[0] || strlen(key) >= 64)
        return NULL;
    state_init_once();
    IncenseStateEntry *existing = state_find(key);
    if (existing)
        return existing;
    if (s_state.count >= MAX_STATE_ENTRIES)
    {
        LOG_ERROR("State store full, cannot add key '%s'", key);
        return NULL;
    }
    IncenseStateEntry *e = &s_state.entries[s_state.count];
    memset(e, 0, sizeof(*e));
    strncpy(e->key, key, sizeof(e->key) - 1);
    uint32_t slot = fnv1a(key) & (STATE_HASH_SIZE - 1);
    s_state.next_idx[s_state.count] = s_state.buckets[slot];
    s_state.buckets[slot] = s_state.count;
    s_state.count++;
    return e;
}

static void state_notify_observers(const char *key, const IncenseStateEntry *entry)
{
    observers_init_once();
    for (int i = 0; i < s_observers.count; i++)
    {
        if (!s_observers.active[i])
            continue;
        IncenseStateObserverEntry *obs = &s_observers.observers[i];
        if (obs->key[0] == '\0' || strcmp(obs->key, key) == 0)
        {
            if (obs->fn)
                obs->fn(key, entry, obs->userdata);
        }
    }
}

void IncenseStateSetInt(const char *key, int value)
{
    IncenseStateEntry *e = state_get_or_create(key);
    if (!e)
        return;
    e->type = INCENSE_STATE_INT;
    e->val.i = value;
    state_notify_observers(key, e);
}

void IncenseStateSetFloat(const char *key, float value)
{
    IncenseStateEntry *e = state_get_or_create(key);
    if (!e)
        return;
    e->type = INCENSE_STATE_FLOAT;
    e->val.f = value;
    state_notify_observers(key, e);
}

void IncenseStateSetBool(const char *key, bool value)
{
    IncenseStateEntry *e = state_get_or_create(key);
    if (!e)
        return;
    e->type = INCENSE_STATE_BOOL;
    e->val.b = value ? 1 : 0;
    state_notify_observers(key, e);
}

void IncenseStateSetString(const char *key, const char *value)
{
    IncenseStateEntry *e = state_get_or_create(key);
    if (!e)
        return;
    e->type = INCENSE_STATE_STRING;
    if (value)
    {
        strncpy(e->val.s, value, sizeof(e->val.s) - 1);
        e->val.s[sizeof(e->val.s) - 1] = '\0';
    }
    else
    {
        e->val.s[0] = '\0';
    }
    state_notify_observers(key, e);
}

bool IncenseStateGetInt(const char *key, int *out)
{
    IncenseStateEntry *e = state_find(key);
    if (!e || !out)
        return false;
    if (e->type == INCENSE_STATE_INT)
    {
        *out = e->val.i;
        return true;
    }
    if (e->type == INCENSE_STATE_BOOL)
    {
        *out = e->val.b;
        return true;
    }
    if (e->type == INCENSE_STATE_FLOAT)
    {
        *out = (int)e->val.f;
        return true;
    }
    return false;
}

bool IncenseStateGetFloat(const char *key, float *out)
{
    IncenseStateEntry *e = state_find(key);
    if (!e || !out)
        return false;
    if (e->type == INCENSE_STATE_FLOAT)
    {
        *out = e->val.f;
        return true;
    }
    if (e->type == INCENSE_STATE_INT)
    {
        *out = (float)e->val.i;
        return true;
    }
    if (e->type == INCENSE_STATE_BOOL)
    {
        *out = (float)e->val.b;
        return true;
    }
    return false;
}

bool IncenseStateGetBool(const char *key, bool *out)
{
    IncenseStateEntry *e = state_find(key);
    if (!e || !out)
        return false;
    if (e->type == INCENSE_STATE_BOOL)
    {
        *out = e->val.b != 0;
        return true;
    }
    if (e->type == INCENSE_STATE_INT)
    {
        *out = e->val.i != 0;
        return true;
    }
    if (e->type == INCENSE_STATE_FLOAT)
    {
        *out = e->val.f != 0.0f;
        return true;
    }
    if (e->type == INCENSE_STATE_STRING)
    {
        *out = e->val.s[0] != '\0';
        return true;
    }
    return false;
}

bool IncenseStateGetString(const char *key, char *out, size_t out_len)
{
    IncenseStateEntry *e = state_find(key);
    if (!e || !out || out_len == 0)
        return false;
    if (e->type == INCENSE_STATE_STRING)
    {
        strncpy(out, e->val.s, out_len - 1);
        out[out_len - 1] = '\0';
        return true;
    }
    if (e->type == INCENSE_STATE_INT)
    {
        snprintf(out, out_len, "%d", e->val.i);
        return true;
    }
    if (e->type == INCENSE_STATE_FLOAT)
    {
        snprintf(out, out_len, "%g", e->val.f);
        return true;
    }
    if (e->type == INCENSE_STATE_BOOL)
    {
        strncpy(out, e->val.b ? "true" : "false", out_len - 1);
        out[out_len - 1] = '\0';
        return true;
    }
    return false;
}

bool IncenseStateExists(const char *key)
{
    return state_find(key) != NULL;
}

void IncenseStateDelete(const char *key)
{
    if (!key || !key[0])
        return;
    state_init_once();
    uint32_t slot = fnv1a(key) & (STATE_HASH_SIZE - 1);
    int *prev_next = &s_state.buckets[slot];
    int idx = *prev_next;
    while (idx >= 0 && idx < s_state.count)
    {
        if (strcmp(s_state.entries[idx].key, key) == 0)
        {
            *prev_next = s_state.next_idx[idx];
            int last = s_state.count - 1;
            if (idx != last)
            {
                s_state.entries[idx] = s_state.entries[last];
                s_state.next_idx[idx] = s_state.next_idx[last];
                uint32_t moved_slot = fnv1a(s_state.entries[idx].key) & (STATE_HASH_SIZE - 1);
                int *mp = &s_state.buckets[moved_slot];
                while (*mp >= 0 && *mp != last)
                    mp = &s_state.next_idx[*mp];
                if (*mp == last)
                    *mp = idx;
            }
            s_state.count--;
            return;
        }
        prev_next = &s_state.next_idx[idx];
        idx = *prev_next;
    }
}

void IncenseStateClear(void)
{
    memset(&s_state, 0, sizeof(s_state));
    memset(s_state.buckets, -1, sizeof(s_state.buckets));
    memset(s_state.next_idx, -1, sizeof(s_state.next_idx));
    s_state_init = true;
}

int IncenseStateAddObserver(const char *key, IncenseStateObserver fn, void *userdata)
{
    if (!fn)
        return -1;
    observers_init_once();
    for (int i = 0; i < s_observers.count; i++)
    {
        if (!s_observers.active[i])
        {
            s_observers.observers[i].fn = fn;
            s_observers.observers[i].userdata = userdata;
            if (key)
            {
                strncpy(s_observers.observers[i].key, key, 63);
                s_observers.observers[i].key[63] = '\0';
            }
            else
                s_observers.observers[i].key[0] = '\0';
            s_observers.active[i] = true;
            return i;
        }
    }
    if (s_observers.count >= MAX_STATE_OBSERVERS)
    {
        LOG_ERROR("Observer store full");
        return -1;
    }
    int id = s_observers.count++;
    s_observers.observers[id].fn = fn;
    s_observers.observers[id].userdata = userdata;
    if (key)
    {
        strncpy(s_observers.observers[id].key, key, 63);
        s_observers.observers[id].key[63] = '\0';
    }
    else
        s_observers.observers[id].key[0] = '\0';
    s_observers.active[id] = true;
    return id;
}

void IncenseStateRemoveObserver(int observer_id)
{
    if (observer_id < 0 || observer_id >= s_observers.count)
        return;
    s_observers.active[observer_id] = false;
}

void IncenseStateClearObservers(void)
{
    memset(&s_observers, 0, sizeof(s_observers));
    s_observers_init = true;
}

static void font_registry_init(FontRegistry *reg)
{
    if (!reg)
        return;
    reg->count = 0;
    memset(reg->buckets, -1, sizeof(reg->buckets));
}

static void font_registry_register(FontRegistry *reg, const char *name, AromaFont *font)
{
    if (!reg || !name || !name[0] || !font)
        return;
    uint32_t slot = fnv1a(name) & (FONT_HASH_SIZE - 1);
    for (int i = reg->buckets[slot]; i >= 0 && i < reg->count; i = reg->items[i].next)
    {
        if (strcmp(reg->items[i].name, name) == 0)
        {
            reg->items[i].font = font;
            return;
        }
    }
    if (reg->count >= MAX_FONTS)
    {
        LOG_ERROR("Font registry full, cannot register '%s'", name);
        return;
    }
    FontEntry *e = &reg->items[reg->count];
    strncpy(e->name, name, sizeof(e->name) - 1);
    e->name[sizeof(e->name) - 1] = '\0';
    e->font = font;
    e->next = reg->buckets[slot];
    reg->buckets[slot] = reg->count++;
}

static AromaFont *font_registry_find(const FontRegistry *reg, const char *name)
{
    if (!reg || !name || !name[0])
        return NULL;
    uint32_t slot = fnv1a(name) & (FONT_HASH_SIZE - 1);
    for (int i = reg->buckets[slot]; i >= 0 && i < reg->count; i = reg->items[i].next)
        if (strcmp(reg->items[i].name, name) == 0)
            return reg->items[i].font;
    return NULL;
}

void IncenseRegisterFont(const char *name, AromaFont *font)
{
    if (!name || !name[0] || !font)
    {
        LOG_WARNING("IncenseRegisterFont called with invalid arguments");
        return;
    }
    if (!s_global_font_registry)
    {
        s_global_font_registry = calloc(1, sizeof(FontRegistry));
        if (!s_global_font_registry)
        {
            LOG_ERROR("Failed to allocate global font registry");
            return;
        }
        font_registry_init(s_global_font_registry);
    }
    font_registry_register(s_global_font_registry, name, font);
}

/* --- fonts rasterized per pixel size ------------------------------------- */
#define MAX_SIZED_FONTS 48
#define MAX_ICON_PACKS 4
#define ICON_PACK_NAME_MAX 24

typedef struct
{
    int size_px;
    AromaFont *text;
    AromaFont *icon;
    AromaFont *pack_icon[MAX_ICON_PACKS];
} SizedFontEntry;

static SizedFontEntry s_sized_fonts[MAX_SIZED_FONTS];
static int s_sized_font_count = 0;

/* Hosts can register additional icon packs without teaching the loader about
 * a specific font.  "material" stays the default; a markup node opts into
 * another pack with `pack: "lucide"`. */
static char s_icon_pack_names[MAX_ICON_PACKS][ICON_PACK_NAME_MAX];
static int s_icon_pack_count = 0;

static int icon_pack_slot(const char *name, bool create)
{
    if (!name || !name[0])
        return -1;
    for (int i = 0; i < s_icon_pack_count; ++i)
        if (strcasecmp(s_icon_pack_names[i], name) == 0)
            return i;
    if (!create)
        return -1;
    if (s_icon_pack_count >= MAX_ICON_PACKS)
    {
        LOG_ERROR("Icon pack registry full, cannot register '%s'", name);
        return -1;
    }
    int slot = s_icon_pack_count++;
    strncpy(s_icon_pack_names[slot], name, ICON_PACK_NAME_MAX - 1);
    s_icon_pack_names[slot][ICON_PACK_NAME_MAX - 1] = '\0';
    return slot;
}

static SizedFontEntry *sized_font_slot(int size_px, bool create)
{
    for (int i = 0; i < s_sized_font_count; ++i)
        if (s_sized_fonts[i].size_px == size_px)
            return &s_sized_fonts[i];
    if (!create)
        return NULL;
    if (s_sized_font_count >= MAX_SIZED_FONTS)
    {
        LOG_ERROR("Sized font cache full, cannot register %d px", size_px);
        return NULL;
    }
    SizedFontEntry *e = &s_sized_fonts[s_sized_font_count++];
    e->size_px = size_px;
    e->text = NULL;
    e->icon = NULL;
    for (int i = 0; i < MAX_ICON_PACKS; ++i)
        e->pack_icon[i] = NULL;
    return e;
}

void IncenseRegisterFontSize(int size_px, AromaFont *font)
{
    if (size_px <= 0 || !font)
    {
        LOG_WARNING("IncenseRegisterFontSize called with invalid arguments");
        return;
    }
    SizedFontEntry *e = sized_font_slot(size_px, true);
    if (e)
        e->text = font;
}

void IncenseRegisterIconFontSize(int size_px, AromaFont *font)
{
    if (size_px <= 0 || !font)
    {
        LOG_WARNING("IncenseRegisterIconFontSize called with invalid arguments");
        return;
    }
    SizedFontEntry *e = sized_font_slot(size_px, true);
    if (e)
        e->icon = font;
}

void IncenseRegisterIconPackFontSize(const char *pack, int size_px, AromaFont *font)
{
    if (!pack || !pack[0] || size_px <= 0 || !font)
    {
        LOG_WARNING("IncenseRegisterIconPackFontSize called with invalid arguments");
        return;
    }
    int slot = icon_pack_slot(pack, true);
    if (slot < 0)
        return;
    SizedFontEntry *e = sized_font_slot(size_px, true);
    if (e)
        e->pack_icon[slot] = font;
}

static AromaFont *resolve_size_font(int size_px)
{
    SizedFontEntry *e = sized_font_slot(size_px, false);
    if (e && e->text)
        return e->text;
    return NULL;
}

static AromaFont *resolve_icon_size_font(int size_px)
{
    SizedFontEntry *e = sized_font_slot(size_px, false);
    if (e && e->icon)
        return e->icon;
    return NULL;
}

static AromaFont *resolve_icon_size_font_for_pack(const char *pack, int size_px)
{
    if (!pack || !pack[0] || strcasecmp(pack, "material") == 0)
        return resolve_icon_size_font(size_px);
    int slot = icon_pack_slot(pack, false);
    SizedFontEntry *e = sized_font_slot(size_px, false);
    if (slot >= 0 && e && e->pack_icon[slot])
        return e->pack_icon[slot];
    return NULL;
}

/* Closest registered icon face to `size_px`, preferring the nearest face at or
 * above it. Widgets that size an icon relative to their own box (buttons) use
 * this so the glyph is rasterized near its display size; bitmap-scaling one
 * fixed face up is what makes icons fuzzy. */
static AromaFont *resolve_icon_size_font_nearest_for_pack(const char *pack,
                                                          int size_px,
                                                          int *chosen_px)
{
    bool material = !pack || !pack[0] || strcasecmp(pack, "material") == 0;
    int slot = material ? -1 : icon_pack_slot(pack, false);
    if (!material && slot < 0)
        return NULL;
    AromaFont *ge_font = NULL;
    AromaFont *lt_font = NULL;
    int ge_px = 0;
    int lt_px = 0;
    for (int i = 0; i < s_sized_font_count; ++i)
    {
        AromaFont *f = material ? s_sized_fonts[i].icon
                                : s_sized_fonts[i].pack_icon[slot];
        if (!f)
            continue;
        int sz = s_sized_fonts[i].size_px;
        if (sz >= size_px)
        {
            if (!ge_font || sz < ge_px)
            {
                ge_font = f;
                ge_px = sz;
            }
        }
        else if (!lt_font || sz > lt_px)
        {
            lt_font = f;
            lt_px = sz;
        }
    }
    AromaFont *best = ge_font ? ge_font : lt_font;
    if (chosen_px)
        *chosen_px = ge_font ? ge_px : lt_px;
    return best;
}

static AromaFont *resolve_icon_size_font_nearest(int size_px, int *chosen_px)
{
    return resolve_icon_size_font_nearest_for_pack("material", size_px, chosen_px);
}

/* The pixel size the label styles map to: the default face's size scaled by the
   same ratios the widget uses, so `size:`-less markup keeps its proportions. */
static int label_style_size_px(AromaLabelStyle style, const AromaFont *base)
{
    static const float ratios[] = {
        [LABEL_STYLE_LABEL_LARGE] = 1.0f,
        [LABEL_STYLE_LABEL_MEDIUM] = 0.9f,
        [LABEL_STYLE_LABEL_SMALL] = 0.8f
    };
    int base_px = base ? aroma_font_get_px_size((AromaFont *)base) : 20;
    if (base_px <= 0)
        base_px = 20;
    float ratio = 1.0f;
    if (style >= 0 && style < (int)(sizeof(ratios) / sizeof(ratios[0])))
        ratio = ratios[style];
    return (int)(base_px * ratio + 0.5f);
}

void IncenseSetVerboseErrors(bool verbose) { g_err.verbose = verbose; }
const IncenseError *IncenseGetErrors(int *count)
{
    if (count)
        *count = g_err.count;
    return g_err.errors;
}
int IncenseGetErrorCount(void) { return g_err.count; }
bool IncenseHasFatalError(void) { return g_err.has_fatal_error; }
void IncenseClearErrors(void) { err_clear(); }

static void cb_init_buckets(void)
{
    memset(s_cb_buckets, -1, sizeof(s_cb_buckets));
    s_cb_init = true;
}

void IncenseRegisterCallback(const char *name, IncenseCallbackType type, void *fn, void *userdata)
{
    if (!name || !name[0] || !fn)
    {
        LOG_WARNING("IncenseRegisterCallback called with invalid arguments");
        return;
    }
    if (strlen(name) >= sizeof(s_callbacks[0].name))
    {
        LOG_ERROR("Callback name '%s' too long, maximum %zu characters", name, sizeof(s_callbacks[0].name) - 1);
        return;
    }
    if (!s_cb_init)
        cb_init_buckets();
    uint32_t slot = fnv1a(name) & (CB_HASH_SIZE - 1);
    for (int i = s_cb_buckets[slot]; i >= 0 && i < s_callback_count; i = s_callbacks[i].next)
    {
        if (strcmp(s_callbacks[i].name, name) == 0)
        {
            s_callbacks[i].type = type;
            s_callbacks[i].fn = fn;
            s_callbacks[i].userdata = userdata;
            return;
        }
    }
    if (s_callback_count >= MAX_CALLBACKS)
    {
        LOG_ERROR("Callback registry full, cannot register '%s'", name);
        return;
    }
    CallbackEntry *e = &s_callbacks[s_callback_count];
    strncpy(e->name, name, sizeof(e->name) - 1);
    e->name[sizeof(e->name) - 1] = '\0';
    e->type = type;
    e->fn = fn;
    e->userdata = userdata;
    e->next = s_cb_buckets[slot];
    s_cb_buckets[slot] = s_callback_count++;
}

void IncenseClearCallbacks(void)
{
    s_callback_count = 0;
    if (s_cb_init)
        memset(s_cb_buckets, -1, sizeof(s_cb_buckets));
}

static inline CallbackEntry *callback_find(const char *name)
{
    if (!name || !name[0] || !s_cb_init)
        return NULL;
    uint32_t slot = fnv1a(name) & (CB_HASH_SIZE - 1);
    for (int i = s_cb_buckets[slot]; i >= 0 && i < s_callback_count; i = s_callbacks[i].next)
        if (strcmp(s_callbacks[i].name, name) == 0)
            return &s_callbacks[i];
    return NULL;
}

static inline void registry_init(WidgetRegistry *reg)
{
    if (!reg)
        return;
    reg->count = 0;
    memset(reg->buckets, -1, sizeof(reg->buckets));
}

static void registry_register(WidgetRegistry *reg, const char *id, AromaNode *node)
{
    if (!reg || !id || !id[0] || !node)
        return;
    if (strlen(id) >= sizeof(reg->items[0].id))
    {
        LOG_WARNING("Widget id '%s' too long, maximum %zu characters, truncating", id, sizeof(reg->items[0].id) - 1);
    }
    uint32_t slot = fnv1a(id) & (WR_HASH_SIZE - 1);
    for (int i = reg->buckets[slot]; i >= 0 && i < reg->count; i = reg->items[i].next)
    {
        if (strcmp(reg->items[i].id, id) == 0)
        {
            LOG_WARNING("Duplicate widget id '%s' - overwriting", id);
            reg->items[i].node = node;
            return;
        }
    }
    if (reg->count >= MAX_NAMED_WIDGETS)
    {
        LOG_ERROR("Widget registry full, cannot register id '%s'", id);
        return;
    }
    NamedWidget *w = &reg->items[reg->count];
    strncpy(w->id, id, sizeof(w->id) - 1);
    w->id[sizeof(w->id) - 1] = '\0';
    w->node = node;
    w->next = reg->buckets[slot];
    reg->buckets[slot] = reg->count++;
}

static inline AromaNode *registry_find(const WidgetRegistry *reg, const char *id)
{
    if (!reg || !id || !id[0])
        return NULL;
    uint32_t slot = fnv1a(id) & (WR_HASH_SIZE - 1);
    for (int i = reg->buckets[slot]; i >= 0 && i < reg->count; i = reg->items[i].next)
        if (strcmp(reg->items[i].id, id) == 0)
            return reg->items[i].node;
    return NULL;
}

AromaNode *IncenseFindWidgetQuiet(const IncenseRegistry *registry, const char *id)
{
    if (!registry || !id || !id[0])
        return NULL;
    return registry_find(&registry->reg, id);
}

AromaNode *IncenseFindWidget(const IncenseRegistry *registry, const char *id)
{
    if (!registry || !id || !id[0])
        return NULL;
    AromaNode *node = registry_find(&registry->reg, id);
    if (!node)
        LOG_WARNING("Widget with id '%s' not found in registry", id);
    return node;
}

void IncenseFreeRegistry(IncenseRegistry *registry)
{
    if (registry)
        free(registry);
}

typedef struct
{
    const char *name;
    const char *codepoint;
} IconMapping;

static const IconMapping ICON_MAP[] = {
    {"AROMA_ICON_3D_ROTATION", AROMA_ICON_3D_ROTATION},
    {"AROMA_ICON_AC_UNIT", AROMA_ICON_AC_UNIT},
    {"AROMA_ICON_ACCESS_ALARM", AROMA_ICON_ACCESS_ALARM},
    {"AROMA_ICON_ACCESS_ALARMS", AROMA_ICON_ACCESS_ALARMS},
    {"AROMA_ICON_ACCESS_TIME", AROMA_ICON_ACCESS_TIME},
    {"AROMA_ICON_ACCESSIBILITY", AROMA_ICON_ACCESSIBILITY},
    {"AROMA_ICON_ACCESSIBLE", AROMA_ICON_ACCESSIBLE},
    {"AROMA_ICON_ACCOUNT_BALANCE", AROMA_ICON_ACCOUNT_BALANCE},
    {"AROMA_ICON_ACCOUNT_BALANCE_WALLET", AROMA_ICON_ACCOUNT_BALANCE_WALLET},
    {"AROMA_ICON_ACCOUNT_BOX", AROMA_ICON_ACCOUNT_BOX},
    {"AROMA_ICON_ACCOUNT_CIRCLE", AROMA_ICON_ACCOUNT_CIRCLE},
    {"AROMA_ICON_ADB", AROMA_ICON_ADB},
    {"AROMA_ICON_ADD", AROMA_ICON_ADD},
    {"AROMA_ICON_ADD_A_PHOTO", AROMA_ICON_ADD_A_PHOTO},
    {"AROMA_ICON_ADD_ALARM", AROMA_ICON_ADD_ALARM},
    {"AROMA_ICON_ADD_ALERT", AROMA_ICON_ADD_ALERT},
    {"AROMA_ICON_ADD_BOX", AROMA_ICON_ADD_BOX},
    {"AROMA_ICON_ADD_CIRCLE", AROMA_ICON_ADD_CIRCLE},
    {"AROMA_ICON_ADD_CIRCLE_OUTLINE", AROMA_ICON_ADD_CIRCLE_OUTLINE},
    {"AROMA_ICON_ADD_LOCATION", AROMA_ICON_ADD_LOCATION},
    {"AROMA_ICON_ADD_SHOPPING_CART", AROMA_ICON_ADD_SHOPPING_CART},
    {"AROMA_ICON_ADD_TO_PHOTOS", AROMA_ICON_ADD_TO_PHOTOS},
    {"AROMA_ICON_ADD_TO_QUEUE", AROMA_ICON_ADD_TO_QUEUE},
    {"AROMA_ICON_ADJUST", AROMA_ICON_ADJUST},
    {"AROMA_ICON_AIRLINE_SEAT_FLAT", AROMA_ICON_AIRLINE_SEAT_FLAT},
    {"AROMA_ICON_AIRLINE_SEAT_FLAT_ANGLED", AROMA_ICON_AIRLINE_SEAT_FLAT_ANGLED},
    {"AROMA_ICON_AIRLINE_SEAT_INDIVIDUAL_SUITE", AROMA_ICON_AIRLINE_SEAT_INDIVIDUAL_SUITE},
    {"AROMA_ICON_AIRLINE_SEAT_LEGROOM_EXTRA", AROMA_ICON_AIRLINE_SEAT_LEGROOM_EXTRA},
    {"AROMA_ICON_AIRLINE_SEAT_LEGROOM_NORMAL", AROMA_ICON_AIRLINE_SEAT_LEGROOM_NORMAL},
    {"AROMA_ICON_AIRLINE_SEAT_LEGROOM_REDUCED", AROMA_ICON_AIRLINE_SEAT_LEGROOM_REDUCED},
    {"AROMA_ICON_AIRLINE_SEAT_RECLINE_EXTRA", AROMA_ICON_AIRLINE_SEAT_RECLINE_EXTRA},
    {"AROMA_ICON_AIRLINE_SEAT_RECLINE_NORMAL", AROMA_ICON_AIRLINE_SEAT_RECLINE_NORMAL},
    {"AROMA_ICON_AIRPLANEMODE_ACTIVE", AROMA_ICON_AIRPLANEMODE_ACTIVE},
    {"AROMA_ICON_AIRPLANEMODE_INACTIVE", AROMA_ICON_AIRPLANEMODE_INACTIVE},
    {"AROMA_ICON_AIRPLAY", AROMA_ICON_AIRPLAY},
    {"AROMA_ICON_AIRPORT_SHUTTLE", AROMA_ICON_AIRPORT_SHUTTLE},
    {"AROMA_ICON_ALARM", AROMA_ICON_ALARM},
    {"AROMA_ICON_ALARM_ADD", AROMA_ICON_ALARM_ADD},
    {"AROMA_ICON_ALARM_OFF", AROMA_ICON_ALARM_OFF},
    {"AROMA_ICON_ALARM_ON", AROMA_ICON_ALARM_ON},
    {"AROMA_ICON_ALBUM", AROMA_ICON_ALBUM},
    {"AROMA_ICON_ALL_INCLUSIVE", AROMA_ICON_ALL_INCLUSIVE},
    {"AROMA_ICON_ALL_OUT", AROMA_ICON_ALL_OUT},
    {"AROMA_ICON_ANDROID", AROMA_ICON_ANDROID},
    {"AROMA_ICON_ANNOUNCEMENT", AROMA_ICON_ANNOUNCEMENT},
    {"AROMA_ICON_APPS", AROMA_ICON_APPS},
    {"AROMA_ICON_ARCHIVE", AROMA_ICON_ARCHIVE},
    {"AROMA_ICON_ARROW_BACK", AROMA_ICON_ARROW_BACK},
    {"AROMA_ICON_ARROW_BACK_IOS", AROMA_ICON_ARROW_BACK_IOS},
    {"AROMA_ICON_ARROW_DOWNWARD", AROMA_ICON_ARROW_DOWNWARD},
    {"AROMA_ICON_ARROW_DROP_DOWN", AROMA_ICON_ARROW_DROP_DOWN},
    {"AROMA_ICON_ARROW_DROP_DOWN_CIRCLE", AROMA_ICON_ARROW_DROP_DOWN_CIRCLE},
    {"AROMA_ICON_ARROW_DROP_UP", AROMA_ICON_ARROW_DROP_UP},
    {"AROMA_ICON_ARROW_FORWARD", AROMA_ICON_ARROW_FORWARD},
    {"AROMA_ICON_ARROW_FORWARD_IOS", AROMA_ICON_ARROW_FORWARD_IOS},
    {"AROMA_ICON_ARROW_LEFT", AROMA_ICON_ARROW_LEFT},
    {"AROMA_ICON_ARROW_RIGHT", AROMA_ICON_ARROW_RIGHT},
    {"AROMA_ICON_ARROW_UPWARD", AROMA_ICON_ARROW_UPWARD},
    {"AROMA_ICON_ART_TRACK", AROMA_ICON_ART_TRACK},
    {"AROMA_ICON_ASPECT_RATIO", AROMA_ICON_ASPECT_RATIO},
    {"AROMA_ICON_ASSESSMENT", AROMA_ICON_ASSESSMENT},
    {"AROMA_ICON_ASSIGNMENT", AROMA_ICON_ASSIGNMENT},
    {"AROMA_ICON_ASSIGNMENT_IND", AROMA_ICON_ASSIGNMENT_IND},
    {"AROMA_ICON_ASSIGNMENT_LATE", AROMA_ICON_ASSIGNMENT_LATE},
    {"AROMA_ICON_ASSIGNMENT_RETURN", AROMA_ICON_ASSIGNMENT_RETURN},
    {"AROMA_ICON_ASSIGNMENT_RETURNED", AROMA_ICON_ASSIGNMENT_RETURNED},
    {"AROMA_ICON_ASSIGNMENT_TURNED_IN", AROMA_ICON_ASSIGNMENT_TURNED_IN},
    {"AROMA_ICON_ASSISTANT", AROMA_ICON_ASSISTANT},
    {"AROMA_ICON_ASSISTANT_PHOTO", AROMA_ICON_ASSISTANT_PHOTO},
    {"AROMA_ICON_ATTACH_FILE", AROMA_ICON_ATTACH_FILE},
    {"AROMA_ICON_ATTACH_MONEY", AROMA_ICON_ATTACH_MONEY},
    {"AROMA_ICON_ATTACHMENT", AROMA_ICON_ATTACHMENT},
    {"AROMA_ICON_AUDIOTRACK", AROMA_ICON_AUDIOTRACK},
    {"AROMA_ICON_AUTORENEW", AROMA_ICON_AUTORENEW},
    {"AROMA_ICON_AV_TIMER", AROMA_ICON_AV_TIMER},
    {"AROMA_ICON_BACKSPACE", AROMA_ICON_BACKSPACE},
    {"AROMA_ICON_BACKUP", AROMA_ICON_BACKUP},
    {"AROMA_ICON_BATTERY_ALERT", AROMA_ICON_BATTERY_ALERT},
    {"AROMA_ICON_BATTERY_CHARGING_FULL", AROMA_ICON_BATTERY_CHARGING_FULL},
    {"AROMA_ICON_BATTERY_FULL", AROMA_ICON_BATTERY_FULL},
    {"AROMA_ICON_BATTERY_STD", AROMA_ICON_BATTERY_STD},
    {"AROMA_ICON_BATTERY_UNKNOWN", AROMA_ICON_BATTERY_UNKNOWN},
    {"AROMA_ICON_BEACH_ACCESS", AROMA_ICON_BEACH_ACCESS},
    {"AROMA_ICON_BEENHERE", AROMA_ICON_BEENHERE},
    {"AROMA_ICON_BLOCK", AROMA_ICON_BLOCK},
    {"AROMA_ICON_BLUETOOTH", AROMA_ICON_BLUETOOTH},
    {"AROMA_ICON_BLUETOOTH_AUDIO", AROMA_ICON_BLUETOOTH_AUDIO},
    {"AROMA_ICON_BLUETOOTH_CONNECTED", AROMA_ICON_BLUETOOTH_CONNECTED},
    {"AROMA_ICON_BLUETOOTH_DISABLED", AROMA_ICON_BLUETOOTH_DISABLED},
    {"AROMA_ICON_BLUETOOTH_SEARCHING", AROMA_ICON_BLUETOOTH_SEARCHING},
    {"AROMA_ICON_BLUR_CIRCULAR", AROMA_ICON_BLUR_CIRCULAR},
    {"AROMA_ICON_BLUR_LINEAR", AROMA_ICON_BLUR_LINEAR},
    {"AROMA_ICON_BLUR_OFF", AROMA_ICON_BLUR_OFF},
    {"AROMA_ICON_BLUR_ON", AROMA_ICON_BLUR_ON},
    {"AROMA_ICON_BOOK", AROMA_ICON_BOOK},
    {"AROMA_ICON_BOOKMARK", AROMA_ICON_BOOKMARK},
    {"AROMA_ICON_BOOKMARK_BORDER", AROMA_ICON_BOOKMARK_BORDER},
    {"AROMA_ICON_BORDER_ALL", AROMA_ICON_BORDER_ALL},
    {"AROMA_ICON_BORDER_BOTTOM", AROMA_ICON_BORDER_BOTTOM},
    {"AROMA_ICON_BORDER_CLEAR", AROMA_ICON_BORDER_CLEAR},
    {"AROMA_ICON_BORDER_COLOR", AROMA_ICON_BORDER_COLOR},
    {"AROMA_ICON_BORDER_HORIZONTAL", AROMA_ICON_BORDER_HORIZONTAL},
    {"AROMA_ICON_BORDER_INNER", AROMA_ICON_BORDER_INNER},
    {"AROMA_ICON_BORDER_LEFT", AROMA_ICON_BORDER_LEFT},
    {"AROMA_ICON_BORDER_OUTER", AROMA_ICON_BORDER_OUTER},
    {"AROMA_ICON_BORDER_RIGHT", AROMA_ICON_BORDER_RIGHT},
    {"AROMA_ICON_BORDER_STYLE", AROMA_ICON_BORDER_STYLE},
    {"AROMA_ICON_BORDER_TOP", AROMA_ICON_BORDER_TOP},
    {"AROMA_ICON_BORDER_VERTICAL", AROMA_ICON_BORDER_VERTICAL},
    {"AROMA_ICON_BRANDING_WATERMARK", AROMA_ICON_BRANDING_WATERMARK},
    {"AROMA_ICON_BRIGHTNESS_1", AROMA_ICON_BRIGHTNESS_1},
    {"AROMA_ICON_BRIGHTNESS_2", AROMA_ICON_BRIGHTNESS_2},
    {"AROMA_ICON_BRIGHTNESS_3", AROMA_ICON_BRIGHTNESS_3},
    {"AROMA_ICON_BRIGHTNESS_4", AROMA_ICON_BRIGHTNESS_4},
    {"AROMA_ICON_BRIGHTNESS_5", AROMA_ICON_BRIGHTNESS_5},
    {"AROMA_ICON_BRIGHTNESS_6", AROMA_ICON_BRIGHTNESS_6},
    {"AROMA_ICON_BRIGHTNESS_7", AROMA_ICON_BRIGHTNESS_7},
    {"AROMA_ICON_BRIGHTNESS_AUTO", AROMA_ICON_BRIGHTNESS_AUTO},
    {"AROMA_ICON_BRIGHTNESS_HIGH", AROMA_ICON_BRIGHTNESS_HIGH},
    {"AROMA_ICON_BRIGHTNESS_LOW", AROMA_ICON_BRIGHTNESS_LOW},
    {"AROMA_ICON_BRIGHTNESS_MEDIUM", AROMA_ICON_BRIGHTNESS_MEDIUM},
    {"AROMA_ICON_BROKEN_IMAGE", AROMA_ICON_BROKEN_IMAGE},
    {"AROMA_ICON_BRUSH", AROMA_ICON_BRUSH},
    {"AROMA_ICON_BUBBLE_CHART", AROMA_ICON_BUBBLE_CHART},
    {"AROMA_ICON_BUG_REPORT", AROMA_ICON_BUG_REPORT},
    {"AROMA_ICON_BUILD", AROMA_ICON_BUILD},
    {"AROMA_ICON_BURST_MODE", AROMA_ICON_BURST_MODE},
    {"AROMA_ICON_BUSINESS", AROMA_ICON_BUSINESS},
    {"AROMA_ICON_BUSINESS_CENTER", AROMA_ICON_BUSINESS_CENTER},
    {"AROMA_ICON_CACHED", AROMA_ICON_CACHED},
    {"AROMA_ICON_CAKE", AROMA_ICON_CAKE},
    {"AROMA_ICON_CALL", AROMA_ICON_CALL},
    {"AROMA_ICON_CALL_END", AROMA_ICON_CALL_END},
    {"AROMA_ICON_CALL_MADE", AROMA_ICON_CALL_MADE},
    {"AROMA_ICON_CALL_MERGE", AROMA_ICON_CALL_MERGE},
    {"AROMA_ICON_CALL_MISSED", AROMA_ICON_CALL_MISSED},
    {"AROMA_ICON_CALL_MISSED_OUTGOING", AROMA_ICON_CALL_MISSED_OUTGOING},
    {"AROMA_ICON_CALL_RECEIVED", AROMA_ICON_CALL_RECEIVED},
    {"AROMA_ICON_CALL_SPLIT", AROMA_ICON_CALL_SPLIT},
    {"AROMA_ICON_CALL_TO_ACTION", AROMA_ICON_CALL_TO_ACTION},
    {"AROMA_ICON_CAMERA", AROMA_ICON_CAMERA},
    {"AROMA_ICON_CAMERA_ALT", AROMA_ICON_CAMERA_ALT},
    {"AROMA_ICON_CAMERA_ENHANCE", AROMA_ICON_CAMERA_ENHANCE},
    {"AROMA_ICON_CAMERA_FRONT", AROMA_ICON_CAMERA_FRONT},
    {"AROMA_ICON_CAMERA_REAR", AROMA_ICON_CAMERA_REAR},
    {"AROMA_ICON_CAMERA_ROLL", AROMA_ICON_CAMERA_ROLL},
    {"AROMA_ICON_CANCEL", AROMA_ICON_CANCEL},
    {"AROMA_ICON_CARD_GIFTCARD", AROMA_ICON_CARD_GIFTCARD},
    {"AROMA_ICON_CARD_MEMBERSHIP", AROMA_ICON_CARD_MEMBERSHIP},
    {"AROMA_ICON_CARD_TRAVEL", AROMA_ICON_CARD_TRAVEL},
    {"AROMA_ICON_CASINO", AROMA_ICON_CASINO},
    {"AROMA_ICON_CAST", AROMA_ICON_CAST},
    {"AROMA_ICON_CAST_CONNECTED", AROMA_ICON_CAST_CONNECTED},
    {"AROMA_ICON_CENTER_FOCUS_STRONG", AROMA_ICON_CENTER_FOCUS_STRONG},
    {"AROMA_ICON_CENTER_FOCUS_WEAK", AROMA_ICON_CENTER_FOCUS_WEAK},
    {"AROMA_ICON_CHANGE_HISTORY", AROMA_ICON_CHANGE_HISTORY},
    {"AROMA_ICON_CHAT", AROMA_ICON_CHAT},
    {"AROMA_ICON_CHAT_BUBBLE", AROMA_ICON_CHAT_BUBBLE},
    {"AROMA_ICON_CHAT_BUBBLE_OUTLINE", AROMA_ICON_CHAT_BUBBLE_OUTLINE},
    {"AROMA_ICON_CHECK", AROMA_ICON_CHECK},
    {"AROMA_ICON_CHECK_BOX", AROMA_ICON_CHECK_BOX},
    {"AROMA_ICON_CHECK_BOX_OUTLINE_BLANK", AROMA_ICON_CHECK_BOX_OUTLINE_BLANK},
    {"AROMA_ICON_CHECK_CIRCLE", AROMA_ICON_CHECK_CIRCLE},
    {"AROMA_ICON_CHEVRON_LEFT", AROMA_ICON_CHEVRON_LEFT},
    {"AROMA_ICON_CHEVRON_RIGHT", AROMA_ICON_CHEVRON_RIGHT},
    {"AROMA_ICON_CHILD_CARE", AROMA_ICON_CHILD_CARE},
    {"AROMA_ICON_CHILD_FRIENDLY", AROMA_ICON_CHILD_FRIENDLY},
    {"AROMA_ICON_CHROME_READER_MODE", AROMA_ICON_CHROME_READER_MODE},
    {"AROMA_ICON_CLASS", AROMA_ICON_CLASS},
    {"AROMA_ICON_CLEAR", AROMA_ICON_CLEAR},
    {"AROMA_ICON_CLEAR_ALL", AROMA_ICON_CLEAR_ALL},
    {"AROMA_ICON_CLOSE", AROMA_ICON_CLOSE},
    {"AROMA_ICON_CLOSED_CAPTION", AROMA_ICON_CLOSED_CAPTION},
    {"AROMA_ICON_CLOUD", AROMA_ICON_CLOUD},
    {"AROMA_ICON_CLOUD_CIRCLE", AROMA_ICON_CLOUD_CIRCLE},
    {"AROMA_ICON_CLOUD_DONE", AROMA_ICON_CLOUD_DONE},
    {"AROMA_ICON_CLOUD_DOWNLOAD", AROMA_ICON_CLOUD_DOWNLOAD},
    {"AROMA_ICON_CLOUD_OFF", AROMA_ICON_CLOUD_OFF},
    {"AROMA_ICON_CLOUD_QUEUE", AROMA_ICON_CLOUD_QUEUE},
    {"AROMA_ICON_CLOUD_UPLOAD", AROMA_ICON_CLOUD_UPLOAD},
    {"AROMA_ICON_CODE", AROMA_ICON_CODE},
    {"AROMA_ICON_COLLECTIONS", AROMA_ICON_COLLECTIONS},
    {"AROMA_ICON_COLLECTIONS_BOOKMARK", AROMA_ICON_COLLECTIONS_BOOKMARK},
    {"AROMA_ICON_COLOR_LENS", AROMA_ICON_COLOR_LENS},
    {"AROMA_ICON_COLORIZE", AROMA_ICON_COLORIZE},
    {"AROMA_ICON_COMMENT", AROMA_ICON_COMMENT},
    {"AROMA_ICON_COMPARE", AROMA_ICON_COMPARE},
    {"AROMA_ICON_COMPARE_ARROWS", AROMA_ICON_COMPARE_ARROWS},
    {"AROMA_ICON_COMPUTER", AROMA_ICON_COMPUTER},
    {"AROMA_ICON_CONFIRMATION_NUMBER", AROMA_ICON_CONFIRMATION_NUMBER},
    {"AROMA_ICON_CONTACT_MAIL", AROMA_ICON_CONTACT_MAIL},
    {"AROMA_ICON_CONTACT_PHONE", AROMA_ICON_CONTACT_PHONE},
    {"AROMA_ICON_CONTACTS", AROMA_ICON_CONTACTS},
    {"AROMA_ICON_CONTENT_COPY", AROMA_ICON_CONTENT_COPY},
    {"AROMA_ICON_CONTENT_CUT", AROMA_ICON_CONTENT_CUT},
    {"AROMA_ICON_CONTENT_PASTE", AROMA_ICON_CONTENT_PASTE},
    {"AROMA_ICON_CONTROL_POINT", AROMA_ICON_CONTROL_POINT},
    {"AROMA_ICON_CONTROL_POINT_DUPLICATE", AROMA_ICON_CONTROL_POINT_DUPLICATE},
    {"AROMA_ICON_COPYRIGHT", AROMA_ICON_COPYRIGHT},
    {"AROMA_ICON_CREATE", AROMA_ICON_CREATE},
    {"AROMA_ICON_CREATE_NEW_FOLDER", AROMA_ICON_CREATE_NEW_FOLDER},
    {"AROMA_ICON_CREDIT_CARD", AROMA_ICON_CREDIT_CARD},
    {"AROMA_ICON_CROP", AROMA_ICON_CROP},
    {"AROMA_ICON_CROP_16_9", AROMA_ICON_CROP_16_9},
    {"AROMA_ICON_CROP_3_2", AROMA_ICON_CROP_3_2},
    {"AROMA_ICON_CROP_5_4", AROMA_ICON_CROP_5_4},
    {"AROMA_ICON_CROP_7_5", AROMA_ICON_CROP_7_5},
    {"AROMA_ICON_CROP_DIN", AROMA_ICON_CROP_DIN},
    {"AROMA_ICON_CROP_FREE", AROMA_ICON_CROP_FREE},
    {"AROMA_ICON_CROP_LANDSCAPE", AROMA_ICON_CROP_LANDSCAPE},
    {"AROMA_ICON_CROP_ORIGINAL", AROMA_ICON_CROP_ORIGINAL},
    {"AROMA_ICON_CROP_PORTRAIT", AROMA_ICON_CROP_PORTRAIT},
    {"AROMA_ICON_CROP_ROTATE", AROMA_ICON_CROP_ROTATE},
    {"AROMA_ICON_CROP_SQUARE", AROMA_ICON_CROP_SQUARE},
    {"AROMA_ICON_DASHBOARD", AROMA_ICON_DASHBOARD},
    {"AROMA_ICON_DATA_USAGE", AROMA_ICON_DATA_USAGE},
    {"AROMA_ICON_DATE_RANGE", AROMA_ICON_DATE_RANGE},
    {"AROMA_ICON_DEHAZE", AROMA_ICON_DEHAZE},
    {"AROMA_ICON_DELETE", AROMA_ICON_DELETE},
    {"AROMA_ICON_DELETE_FOREVER", AROMA_ICON_DELETE_FOREVER},
    {"AROMA_ICON_DELETE_SWEEP", AROMA_ICON_DELETE_SWEEP},
    {"AROMA_ICON_DESCRIPTION", AROMA_ICON_DESCRIPTION},
    {"AROMA_ICON_DESKTOP_MAC", AROMA_ICON_DESKTOP_MAC},
    {"AROMA_ICON_DESKTOP_WINDOWS", AROMA_ICON_DESKTOP_WINDOWS},
    {"AROMA_ICON_DETAILS", AROMA_ICON_DETAILS},
    {"AROMA_ICON_DEVELOPER_BOARD", AROMA_ICON_DEVELOPER_BOARD},
    {"AROMA_ICON_DEVELOPER_MODE", AROMA_ICON_DEVELOPER_MODE},
    {"AROMA_ICON_DEVICE_HUB", AROMA_ICON_DEVICE_HUB},
    {"AROMA_ICON_DEVICES", AROMA_ICON_DEVICES},
    {"AROMA_ICON_DEVICES_OTHER", AROMA_ICON_DEVICES_OTHER},
    {"AROMA_ICON_DIALER_SIP", AROMA_ICON_DIALER_SIP},
    {"AROMA_ICON_DIALPAD", AROMA_ICON_DIALPAD},
    {"AROMA_ICON_DIRECTIONS", AROMA_ICON_DIRECTIONS},
    {"AROMA_ICON_DIRECTIONS_BIKE", AROMA_ICON_DIRECTIONS_BIKE},
    {"AROMA_ICON_DIRECTIONS_BOAT", AROMA_ICON_DIRECTIONS_BOAT},
    {"AROMA_ICON_DIRECTIONS_BUS", AROMA_ICON_DIRECTIONS_BUS},
    {"AROMA_ICON_DIRECTIONS_CAR", AROMA_ICON_DIRECTIONS_CAR},
    {"AROMA_ICON_DIRECTIONS_RAILWAY", AROMA_ICON_DIRECTIONS_RAILWAY},
    {"AROMA_ICON_DIRECTIONS_RUN", AROMA_ICON_DIRECTIONS_RUN},
    {"AROMA_ICON_DIRECTIONS_SUBWAY", AROMA_ICON_DIRECTIONS_SUBWAY},
    {"AROMA_ICON_DIRECTIONS_TRANSIT", AROMA_ICON_DIRECTIONS_TRANSIT},
    {"AROMA_ICON_DIRECTIONS_WALK", AROMA_ICON_DIRECTIONS_WALK},
    {"AROMA_ICON_DISC_FULL", AROMA_ICON_DISC_FULL},
    {"AROMA_ICON_DNS", AROMA_ICON_DNS},
    {"AROMA_ICON_DO_NOT_DISTURB", AROMA_ICON_DO_NOT_DISTURB},
    {"AROMA_ICON_DO_NOT_DISTURB_ALT", AROMA_ICON_DO_NOT_DISTURB_ALT},
    {"AROMA_ICON_DO_NOT_DISTURB_OFF", AROMA_ICON_DO_NOT_DISTURB_OFF},
    {"AROMA_ICON_DO_NOT_DISTURB_ON", AROMA_ICON_DO_NOT_DISTURB_ON},
    {"AROMA_ICON_DOCK", AROMA_ICON_DOCK},
    {"AROMA_ICON_DOMAIN", AROMA_ICON_DOMAIN},
    {"AROMA_ICON_DONE", AROMA_ICON_DONE},
    {"AROMA_ICON_DONE_ALL", AROMA_ICON_DONE_ALL},
    {"AROMA_ICON_DONUT_LARGE", AROMA_ICON_DONUT_LARGE},
    {"AROMA_ICON_DONUT_SMALL", AROMA_ICON_DONUT_SMALL},
    {"AROMA_ICON_DRAFTS", AROMA_ICON_DRAFTS},
    {"AROMA_ICON_DRAG_HANDLE", AROMA_ICON_DRAG_HANDLE},
    {"AROMA_ICON_DRIVE_ETA", AROMA_ICON_DRIVE_ETA},
    {"AROMA_ICON_DVR", AROMA_ICON_DVR},
    {"AROMA_ICON_EDIT", AROMA_ICON_EDIT},
    {"AROMA_ICON_EDIT_LOCATION", AROMA_ICON_EDIT_LOCATION},
    {"AROMA_ICON_EJECT", AROMA_ICON_EJECT},
    {"AROMA_ICON_EMAIL", AROMA_ICON_EMAIL},
    {"AROMA_ICON_ENHANCED_ENCRYPTION", AROMA_ICON_ENHANCED_ENCRYPTION},
    {"AROMA_ICON_EQUALIZER", AROMA_ICON_EQUALIZER},
    {"AROMA_ICON_ERROR", AROMA_ICON_ERROR},
    {"AROMA_ICON_ERROR_OUTLINE", AROMA_ICON_ERROR_OUTLINE},
    {"AROMA_ICON_EURO_SYMBOL", AROMA_ICON_EURO_SYMBOL},
    {"AROMA_ICON_EV_STATION", AROMA_ICON_EV_STATION},
    {"AROMA_ICON_EVENT", AROMA_ICON_EVENT},
    {"AROMA_ICON_EVENT_AVAILABLE", AROMA_ICON_EVENT_AVAILABLE},
    {"AROMA_ICON_EVENT_BUSY", AROMA_ICON_EVENT_BUSY},
    {"AROMA_ICON_EVENT_NOTE", AROMA_ICON_EVENT_NOTE},
    {"AROMA_ICON_EVENT_SEAT", AROMA_ICON_EVENT_SEAT},
    {"AROMA_ICON_EXIT_TO_APP", AROMA_ICON_EXIT_TO_APP},
    {"AROMA_ICON_EXPAND_LESS", AROMA_ICON_EXPAND_LESS},
    {"AROMA_ICON_EXPAND_MORE", AROMA_ICON_EXPAND_MORE},
    {"AROMA_ICON_EXPLICIT", AROMA_ICON_EXPLICIT},
    {"AROMA_ICON_EXPLORE", AROMA_ICON_EXPLORE},
    {"AROMA_ICON_EXPOSURE", AROMA_ICON_EXPOSURE},
    {"AROMA_ICON_EXPOSURE_NEG_1", AROMA_ICON_EXPOSURE_NEG_1},
    {"AROMA_ICON_EXPOSURE_NEG_2", AROMA_ICON_EXPOSURE_NEG_2},
    {"AROMA_ICON_EXPOSURE_PLUS_1", AROMA_ICON_EXPOSURE_PLUS_1},
    {"AROMA_ICON_EXPOSURE_PLUS_2", AROMA_ICON_EXPOSURE_PLUS_2},
    {"AROMA_ICON_EXPOSURE_ZERO", AROMA_ICON_EXPOSURE_ZERO},
    {"AROMA_ICON_EXTENSION", AROMA_ICON_EXTENSION},
    {"AROMA_ICON_FACE", AROMA_ICON_FACE},
    {"AROMA_ICON_FAST_FORWARD", AROMA_ICON_FAST_FORWARD},
    {"AROMA_ICON_FAST_REWIND", AROMA_ICON_FAST_REWIND},
    {"AROMA_ICON_FAVORITE", AROMA_ICON_FAVORITE},
    {"AROMA_ICON_FAVORITE_BORDER", AROMA_ICON_FAVORITE_BORDER},
    {"AROMA_ICON_FEATURED_PLAY_LIST", AROMA_ICON_FEATURED_PLAY_LIST},
    {"AROMA_ICON_FEATURED_VIDEO", AROMA_ICON_FEATURED_VIDEO},
    {"AROMA_ICON_FEEDBACK", AROMA_ICON_FEEDBACK},
    {"AROMA_ICON_FIBER_DVR", AROMA_ICON_FIBER_DVR},
    {"AROMA_ICON_FIBER_MANUAL_RECORD", AROMA_ICON_FIBER_MANUAL_RECORD},
    {"AROMA_ICON_FIBER_NEW", AROMA_ICON_FIBER_NEW},
    {"AROMA_ICON_FIBER_PIN", AROMA_ICON_FIBER_PIN},
    {"AROMA_ICON_FIBER_SMART_RECORD", AROMA_ICON_FIBER_SMART_RECORD},
    {"AROMA_ICON_FILE_DOWNLOAD", AROMA_ICON_FILE_DOWNLOAD},
    {"AROMA_ICON_FILE_UPLOAD", AROMA_ICON_FILE_UPLOAD},
    {"AROMA_ICON_FILTER", AROMA_ICON_FILTER},
    {"AROMA_ICON_FILTER_1", AROMA_ICON_FILTER_1},
    {"AROMA_ICON_FILTER_2", AROMA_ICON_FILTER_2},
    {"AROMA_ICON_FILTER_3", AROMA_ICON_FILTER_3},
    {"AROMA_ICON_FILTER_4", AROMA_ICON_FILTER_4},
    {"AROMA_ICON_FILTER_5", AROMA_ICON_FILTER_5},
    {"AROMA_ICON_FILTER_6", AROMA_ICON_FILTER_6},
    {"AROMA_ICON_FILTER_7", AROMA_ICON_FILTER_7},
    {"AROMA_ICON_FILTER_8", AROMA_ICON_FILTER_8},
    {"AROMA_ICON_FILTER_9", AROMA_ICON_FILTER_9},
    {"AROMA_ICON_FILTER_9_PLUS", AROMA_ICON_FILTER_9_PLUS},
    {"AROMA_ICON_FILTER_B_AND_W", AROMA_ICON_FILTER_B_AND_W},
    {"AROMA_ICON_FILTER_CENTER_FOCUS", AROMA_ICON_FILTER_CENTER_FOCUS},
    {"AROMA_ICON_FILTER_DRAMA", AROMA_ICON_FILTER_DRAMA},
    {"AROMA_ICON_FILTER_FRAMES", AROMA_ICON_FILTER_FRAMES},
    {"AROMA_ICON_FILTER_HDR", AROMA_ICON_FILTER_HDR},
    {"AROMA_ICON_FILTER_LIST", AROMA_ICON_FILTER_LIST},
    {"AROMA_ICON_FILTER_NONE", AROMA_ICON_FILTER_NONE},
    {"AROMA_ICON_FILTER_TILT_SHIFT", AROMA_ICON_FILTER_TILT_SHIFT},
    {"AROMA_ICON_FILTER_VINTAGE", AROMA_ICON_FILTER_VINTAGE},
    {"AROMA_ICON_FIND_IN_PAGE", AROMA_ICON_FIND_IN_PAGE},
    {"AROMA_ICON_FIND_REPLACE", AROMA_ICON_FIND_REPLACE},
    {"AROMA_ICON_FINGERPRINT", AROMA_ICON_FINGERPRINT},
    {"AROMA_ICON_FIRST_PAGE", AROMA_ICON_FIRST_PAGE},
    {"AROMA_ICON_FITNESS_CENTER", AROMA_ICON_FITNESS_CENTER},
    {"AROMA_ICON_FLAG", AROMA_ICON_FLAG},
    {"AROMA_ICON_FLARE", AROMA_ICON_FLARE},
    {"AROMA_ICON_FLASH_AUTO", AROMA_ICON_FLASH_AUTO},
    {"AROMA_ICON_FLASH_OFF", AROMA_ICON_FLASH_OFF},
    {"AROMA_ICON_FLASH_ON", AROMA_ICON_FLASH_ON},
    {"AROMA_ICON_FLIGHT", AROMA_ICON_FLIGHT},
    {"AROMA_ICON_FLIGHT_LAND", AROMA_ICON_FLIGHT_LAND},
    {"AROMA_ICON_FLIGHT_TAKEOFF", AROMA_ICON_FLIGHT_TAKEOFF},
    {"AROMA_ICON_FLIP", AROMA_ICON_FLIP},
    {"AROMA_ICON_FLIP_TO_BACK", AROMA_ICON_FLIP_TO_BACK},
    {"AROMA_ICON_FLIP_TO_FRONT", AROMA_ICON_FLIP_TO_FRONT},
    {"AROMA_ICON_FOLDER", AROMA_ICON_FOLDER},
    {"AROMA_ICON_FOLDER_OPEN", AROMA_ICON_FOLDER_OPEN},
    {"AROMA_ICON_FOLDER_SHARED", AROMA_ICON_FOLDER_SHARED},
    {"AROMA_ICON_FOLDER_SPECIAL", AROMA_ICON_FOLDER_SPECIAL},
    {"AROMA_ICON_FONT_DOWNLOAD", AROMA_ICON_FONT_DOWNLOAD},
    {"AROMA_ICON_FORMAT_ALIGN_CENTER", AROMA_ICON_FORMAT_ALIGN_CENTER},
    {"AROMA_ICON_FORMAT_ALIGN_JUSTIFY", AROMA_ICON_FORMAT_ALIGN_JUSTIFY},
    {"AROMA_ICON_FORMAT_ALIGN_LEFT", AROMA_ICON_FORMAT_ALIGN_LEFT},
    {"AROMA_ICON_FORMAT_ALIGN_RIGHT", AROMA_ICON_FORMAT_ALIGN_RIGHT},
    {"AROMA_ICON_FORMAT_BOLD", AROMA_ICON_FORMAT_BOLD},
    {"AROMA_ICON_FORMAT_CLEAR", AROMA_ICON_FORMAT_CLEAR},
    {"AROMA_ICON_FORMAT_COLOR_FILL", AROMA_ICON_FORMAT_COLOR_FILL},
    {"AROMA_ICON_FORMAT_COLOR_RESET", AROMA_ICON_FORMAT_COLOR_RESET},
    {"AROMA_ICON_FORMAT_COLOR_TEXT", AROMA_ICON_FORMAT_COLOR_TEXT},
    {"AROMA_ICON_FORMAT_INDENT_DECREASE", AROMA_ICON_FORMAT_INDENT_DECREASE},
    {"AROMA_ICON_FORMAT_INDENT_INCREASE", AROMA_ICON_FORMAT_INDENT_INCREASE},
    {"AROMA_ICON_FORMAT_ITALIC", AROMA_ICON_FORMAT_ITALIC},
    {"AROMA_ICON_FORMAT_LINE_SPACING", AROMA_ICON_FORMAT_LINE_SPACING},
    {"AROMA_ICON_FORMAT_LIST_BULLETED", AROMA_ICON_FORMAT_LIST_BULLETED},
    {"AROMA_ICON_FORMAT_LIST_NUMBERED", AROMA_ICON_FORMAT_LIST_NUMBERED},
    {"AROMA_ICON_FORMAT_PAINT", AROMA_ICON_FORMAT_PAINT},
    {"AROMA_ICON_FORMAT_QUOTE", AROMA_ICON_FORMAT_QUOTE},
    {"AROMA_ICON_FORMAT_SHAPES", AROMA_ICON_FORMAT_SHAPES},
    {"AROMA_ICON_FORMAT_SIZE", AROMA_ICON_FORMAT_SIZE},
    {"AROMA_ICON_FORMAT_STRIKETHROUGH", AROMA_ICON_FORMAT_STRIKETHROUGH},
    {"AROMA_ICON_FORMAT_TEXTDIRECTION_L_TO_R", AROMA_ICON_FORMAT_TEXTDIRECTION_L_TO_R},
    {"AROMA_ICON_FORMAT_TEXTDIRECTION_R_TO_L", AROMA_ICON_FORMAT_TEXTDIRECTION_R_TO_L},
    {"AROMA_ICON_FORMAT_UNDERLINED", AROMA_ICON_FORMAT_UNDERLINED},
    {"AROMA_ICON_FORUM", AROMA_ICON_FORUM},
    {"AROMA_ICON_FORWARD", AROMA_ICON_FORWARD},
    {"AROMA_ICON_FORWARD_10", AROMA_ICON_FORWARD_10},
    {"AROMA_ICON_FORWARD_30", AROMA_ICON_FORWARD_30},
    {"AROMA_ICON_FORWARD_5", AROMA_ICON_FORWARD_5},
    {"AROMA_ICON_FREE_BREAKFAST", AROMA_ICON_FREE_BREAKFAST},
    {"AROMA_ICON_FULLSCREEN", AROMA_ICON_FULLSCREEN},
    {"AROMA_ICON_FULLSCREEN_EXIT", AROMA_ICON_FULLSCREEN_EXIT},
    {"AROMA_ICON_FUNCTIONS", AROMA_ICON_FUNCTIONS},
    {"AROMA_ICON_G_TRANSLATE", AROMA_ICON_G_TRANSLATE},
    {"AROMA_ICON_GAMEPAD", AROMA_ICON_GAMEPAD},
    {"AROMA_ICON_GAMES", AROMA_ICON_GAMES},
    {"AROMA_ICON_GAVEL", AROMA_ICON_GAVEL},
    {"AROMA_ICON_GESTURE", AROMA_ICON_GESTURE},
    {"AROMA_ICON_GET_APP", AROMA_ICON_GET_APP},
    {"AROMA_ICON_GIF", AROMA_ICON_GIF},
    {"AROMA_ICON_GOLF_COURSE", AROMA_ICON_GOLF_COURSE},
    {"AROMA_ICON_GPS_FIXED", AROMA_ICON_GPS_FIXED},
    {"AROMA_ICON_GPS_NOT_FIXED", AROMA_ICON_GPS_NOT_FIXED},
    {"AROMA_ICON_GPS_OFF", AROMA_ICON_GPS_OFF},
    {"AROMA_ICON_GRADE", AROMA_ICON_GRADE},
    {"AROMA_ICON_GRADIENT", AROMA_ICON_GRADIENT},
    {"AROMA_ICON_GRAIN", AROMA_ICON_GRAIN},
    {"AROMA_ICON_GRAPHIC_EQ", AROMA_ICON_GRAPHIC_EQ},
    {"AROMA_ICON_GRID_OFF", AROMA_ICON_GRID_OFF},
    {"AROMA_ICON_GRID_ON", AROMA_ICON_GRID_ON},
    {"AROMA_ICON_GROUP", AROMA_ICON_GROUP},
    {"AROMA_ICON_GROUP_ADD", AROMA_ICON_GROUP_ADD},
    {"AROMA_ICON_GROUP_WORK", AROMA_ICON_GROUP_WORK},
    {"AROMA_ICON_HD", AROMA_ICON_HD},
    {"AROMA_ICON_HDR_OFF", AROMA_ICON_HDR_OFF},
    {"AROMA_ICON_HDR_ON", AROMA_ICON_HDR_ON},
    {"AROMA_ICON_HDR_STRONG", AROMA_ICON_HDR_STRONG},
    {"AROMA_ICON_HDR_WEAK", AROMA_ICON_HDR_WEAK},
    {"AROMA_ICON_HEADSET", AROMA_ICON_HEADSET},
    {"AROMA_ICON_HEADSET_MIC", AROMA_ICON_HEADSET_MIC},
    {"AROMA_ICON_HEALING", AROMA_ICON_HEALING},
    {"AROMA_ICON_HEARING", AROMA_ICON_HEARING},
    {"AROMA_ICON_HELP", AROMA_ICON_HELP},
    {"AROMA_ICON_HELP_OUTLINE", AROMA_ICON_HELP_OUTLINE},
    {"AROMA_ICON_HIGH_QUALITY", AROMA_ICON_HIGH_QUALITY},
    {"AROMA_ICON_HIGHLIGHT", AROMA_ICON_HIGHLIGHT},
    {"AROMA_ICON_HIGHLIGHT_OFF", AROMA_ICON_HIGHLIGHT_OFF},
    {"AROMA_ICON_HISTORY", AROMA_ICON_HISTORY},
    {"AROMA_ICON_HOME", AROMA_ICON_HOME},
    {"AROMA_ICON_HOTEL", AROMA_ICON_HOTEL},
    {"AROMA_ICON_HOT_TUB", AROMA_ICON_HOT_TUB},
    {"AROMA_ICON_HOURGLASS_EMPTY", AROMA_ICON_HOURGLASS_EMPTY},
    {"AROMA_ICON_HOURGLASS_FULL", AROMA_ICON_HOURGLASS_FULL},
    {"AROMA_ICON_HTTP", AROMA_ICON_HTTP},
    {"AROMA_ICON_HTTPS", AROMA_ICON_HTTPS},
    {"AROMA_ICON_IMAGE", AROMA_ICON_IMAGE},
    {"AROMA_ICON_IMAGE_ASPECT_RATIO", AROMA_ICON_IMAGE_ASPECT_RATIO},
    {"AROMA_ICON_IMPORT_CONTACTS", AROMA_ICON_IMPORT_CONTACTS},
    {"AROMA_ICON_IMPORT_EXPORT", AROMA_ICON_IMPORT_EXPORT},
    {"AROMA_ICON_IMPORTANT_DEVICES", AROMA_ICON_IMPORTANT_DEVICES},
    {"AROMA_ICON_INBOX", AROMA_ICON_INBOX},
    {"AROMA_ICON_INDETERMINATE_CHECK_BOX", AROMA_ICON_INDETERMINATE_CHECK_BOX},
    {"AROMA_ICON_INFO", AROMA_ICON_INFO},
    {"AROMA_ICON_INFO_OUTLINE", AROMA_ICON_INFO_OUTLINE},
    {"AROMA_ICON_INPUT", AROMA_ICON_INPUT},
    {"AROMA_ICON_INSERT_CHART", AROMA_ICON_INSERT_CHART},
    {"AROMA_ICON_INSERT_COMMENT", AROMA_ICON_INSERT_COMMENT},
    {"AROMA_ICON_INSERT_DRIVE_FILE", AROMA_ICON_INSERT_DRIVE_FILE},
    {"AROMA_ICON_INSERT_EMOTICON", AROMA_ICON_INSERT_EMOTICON},
    {"AROMA_ICON_INSERT_INVITATION", AROMA_ICON_INSERT_INVITATION},
    {"AROMA_ICON_INSERT_LINK", AROMA_ICON_INSERT_LINK},
    {"AROMA_ICON_INSERT_PHOTO", AROMA_ICON_INSERT_PHOTO},
    {"AROMA_ICON_INVERT_COLORS", AROMA_ICON_INVERT_COLORS},
    {"AROMA_ICON_INVERT_COLORS_OFF", AROMA_ICON_INVERT_COLORS_OFF},
    {"AROMA_ICON_ISO", AROMA_ICON_ISO},
    {"AROMA_ICON_KEYBOARD", AROMA_ICON_KEYBOARD},
    {"AROMA_ICON_KEYBOARD_ARROW_DOWN", AROMA_ICON_KEYBOARD_ARROW_DOWN},
    {"AROMA_ICON_KEYBOARD_ARROW_LEFT", AROMA_ICON_KEYBOARD_ARROW_LEFT},
    {"AROMA_ICON_KEYBOARD_ARROW_RIGHT", AROMA_ICON_KEYBOARD_ARROW_RIGHT},
    {"AROMA_ICON_KEYBOARD_ARROW_UP", AROMA_ICON_KEYBOARD_ARROW_UP},
    {"AROMA_ICON_KEYBOARD_BACKSPACE", AROMA_ICON_KEYBOARD_BACKSPACE},
    {"AROMA_ICON_KEYBOARD_CAPSLOCK", AROMA_ICON_KEYBOARD_CAPSLOCK},
    {"AROMA_ICON_KEYBOARD_HIDE", AROMA_ICON_KEYBOARD_HIDE},
    {"AROMA_ICON_KEYBOARD_RETURN", AROMA_ICON_KEYBOARD_RETURN},
    {"AROMA_ICON_KEYBOARD_TAB", AROMA_ICON_KEYBOARD_TAB},
    {"AROMA_ICON_KEYBOARD_VOICE", AROMA_ICON_KEYBOARD_VOICE},
    {"AROMA_ICON_KITCHEN", AROMA_ICON_KITCHEN},
    {"AROMA_ICON_LABEL", AROMA_ICON_LABEL},
    {"AROMA_ICON_LABEL_OUTLINE", AROMA_ICON_LABEL_OUTLINE},
    {"AROMA_ICON_LANDSCAPE", AROMA_ICON_LANDSCAPE},
    {"AROMA_ICON_LANGUAGE", AROMA_ICON_LANGUAGE},
    {"AROMA_ICON_LAPTOP", AROMA_ICON_LAPTOP},
    {"AROMA_ICON_LAPTOP_CHROMEBOOK", AROMA_ICON_LAPTOP_CHROMEBOOK},
    {"AROMA_ICON_LAPTOP_MAC", AROMA_ICON_LAPTOP_MAC},
    {"AROMA_ICON_LAPTOP_WINDOWS", AROMA_ICON_LAPTOP_WINDOWS},
    {"AROMA_ICON_LAST_PAGE", AROMA_ICON_LAST_PAGE},
    {"AROMA_ICON_LAUNCH", AROMA_ICON_LAUNCH},
    {"AROMA_ICON_LAYERS", AROMA_ICON_LAYERS},
    {"AROMA_ICON_LAYERS_CLEAR", AROMA_ICON_LAYERS_CLEAR},
    {"AROMA_ICON_LEAK_ADD", AROMA_ICON_LEAK_ADD},
    {"AROMA_ICON_LEAK_REMOVE", AROMA_ICON_LEAK_REMOVE},
    {"AROMA_ICON_LENS", AROMA_ICON_LENS},
    {"AROMA_ICON_LIBRARY_ADD", AROMA_ICON_LIBRARY_ADD},
    {"AROMA_ICON_LIBRARY_BOOKS", AROMA_ICON_LIBRARY_BOOKS},
    {"AROMA_ICON_LIBRARY_MUSIC", AROMA_ICON_LIBRARY_MUSIC},
    {"AROMA_ICON_LIGHTBULB_OUTLINE", AROMA_ICON_LIGHTBULB_OUTLINE},
    {"AROMA_ICON_LINE_STYLE", AROMA_ICON_LINE_STYLE},
    {"AROMA_ICON_LINE_WEIGHT", AROMA_ICON_LINE_WEIGHT},
    {"AROMA_ICON_LINEAR_SCALE", AROMA_ICON_LINEAR_SCALE},
    {"AROMA_ICON_LINK", AROMA_ICON_LINK},
    {"AROMA_ICON_LINKED_CAMERA", AROMA_ICON_LINKED_CAMERA},
    {"AROMA_ICON_LIST", AROMA_ICON_LIST},
    {"AROMA_ICON_LIVE_HELP", AROMA_ICON_LIVE_HELP},
    {"AROMA_ICON_LIVE_TV", AROMA_ICON_LIVE_TV},
    {"AROMA_ICON_LOCAL_ACTIVITY", AROMA_ICON_LOCAL_ACTIVITY},
    {"AROMA_ICON_LOCAL_AIRPORT", AROMA_ICON_LOCAL_AIRPORT},
    {"AROMA_ICON_LOCAL_ATM", AROMA_ICON_LOCAL_ATM},
    {"AROMA_ICON_LOCAL_BAR", AROMA_ICON_LOCAL_BAR},
    {"AROMA_ICON_LOCAL_CAFE", AROMA_ICON_LOCAL_CAFE},
    {"AROMA_ICON_LOCAL_CAR_WASH", AROMA_ICON_LOCAL_CAR_WASH},
    {"AROMA_ICON_LOCAL_CONVENIENCE_STORE", AROMA_ICON_LOCAL_CONVENIENCE_STORE},
    {"AROMA_ICON_LOCAL_DINING", AROMA_ICON_LOCAL_DINING},
    {"AROMA_ICON_LOCAL_DRINK", AROMA_ICON_LOCAL_DRINK},
    {"AROMA_ICON_LOCAL_FLORIST", AROMA_ICON_LOCAL_FLORIST},
    {"AROMA_ICON_LOCAL_GAS_STATION", AROMA_ICON_LOCAL_GAS_STATION},
    {"AROMA_ICON_LOCAL_GROCERY_STORE", AROMA_ICON_LOCAL_GROCERY_STORE},
    {"AROMA_ICON_LOCAL_HOSPITAL", AROMA_ICON_LOCAL_HOSPITAL},
    {"AROMA_ICON_LOCAL_HOTEL", AROMA_ICON_LOCAL_HOTEL},
    {"AROMA_ICON_LOCAL_LAUNDRY_SERVICE", AROMA_ICON_LOCAL_LAUNDRY_SERVICE},
    {"AROMA_ICON_LOCAL_LIBRARY", AROMA_ICON_LOCAL_LIBRARY},
    {"AROMA_ICON_LOCAL_MALL", AROMA_ICON_LOCAL_MALL},
    {"AROMA_ICON_LOCAL_MOVIES", AROMA_ICON_LOCAL_MOVIES},
    {"AROMA_ICON_LOCAL_OFFER", AROMA_ICON_LOCAL_OFFER},
    {"AROMA_ICON_LOCAL_PARKING", AROMA_ICON_LOCAL_PARKING},
    {"AROMA_ICON_LOCAL_PHARMACY", AROMA_ICON_LOCAL_PHARMACY},
    {"AROMA_ICON_LOCAL_PHONE", AROMA_ICON_LOCAL_PHONE},
    {"AROMA_ICON_LOCAL_PIZZA", AROMA_ICON_LOCAL_PIZZA},
    {"AROMA_ICON_LOCAL_PLAY", AROMA_ICON_LOCAL_PLAY},
    {"AROMA_ICON_LOCAL_POST_OFFICE", AROMA_ICON_LOCAL_POST_OFFICE},
    {"AROMA_ICON_LOCAL_PRINTSHOP", AROMA_ICON_LOCAL_PRINTSHOP},
    {"AROMA_ICON_LOCAL_SEE", AROMA_ICON_LOCAL_SEE},
    {"AROMA_ICON_LOCAL_SHIPPING", AROMA_ICON_LOCAL_SHIPPING},
    {"AROMA_ICON_LOCAL_TAXI", AROMA_ICON_LOCAL_TAXI},
    {"AROMA_ICON_LOCATION_CITY", AROMA_ICON_LOCATION_CITY},
    {"AROMA_ICON_LOCATION_DISABLED", AROMA_ICON_LOCATION_DISABLED},
    {"AROMA_ICON_LOCATION_OFF", AROMA_ICON_LOCATION_OFF},
    {"AROMA_ICON_LOCATION_ON", AROMA_ICON_LOCATION_ON},
    {"AROMA_ICON_LOCATION_SEARCHING", AROMA_ICON_LOCATION_SEARCHING},
    {"AROMA_ICON_LOCK", AROMA_ICON_LOCK},
    {"AROMA_ICON_LOCK_OPEN", AROMA_ICON_LOCK_OPEN},
    {"AROMA_ICON_LOCK_OUTLINE", AROMA_ICON_LOCK_OUTLINE},
    {"AROMA_ICON_LOOKS", AROMA_ICON_LOOKS},
    {"AROMA_ICON_LOOKS_3", AROMA_ICON_LOOKS_3},
    {"AROMA_ICON_LOOKS_4", AROMA_ICON_LOOKS_4},
    {"AROMA_ICON_LOOKS_5", AROMA_ICON_LOOKS_5},
    {"AROMA_ICON_LOOKS_6", AROMA_ICON_LOOKS_6},
    {"AROMA_ICON_LOOKS_ONE", AROMA_ICON_LOOKS_ONE},
    {"AROMA_ICON_LOOKS_TWO", AROMA_ICON_LOOKS_TWO},
    {"AROMA_ICON_LOOP", AROMA_ICON_LOOP},
    {"AROMA_ICON_LOUPE", AROMA_ICON_LOUPE},
    {"AROMA_ICON_LOW_PRIORITY", AROMA_ICON_LOW_PRIORITY},
    {"AROMA_ICON_LOYALTY", AROMA_ICON_LOYALTY},
    {"AROMA_ICON_MAIL", AROMA_ICON_MAIL},
    {"AROMA_ICON_MAIL_OUTLINE", AROMA_ICON_MAIL_OUTLINE},
    {"AROMA_ICON_MAP", AROMA_ICON_MAP},
    {"AROMA_ICON_MARKUNREAD", AROMA_ICON_MARKUNREAD},
    {"AROMA_ICON_MARKUNREAD_MAILBOX", AROMA_ICON_MARKUNREAD_MAILBOX},
    {"AROMA_ICON_MEMORY", AROMA_ICON_MEMORY},
    {"AROMA_ICON_MENU", AROMA_ICON_MENU},
    {"AROMA_ICON_MERGE_TYPE", AROMA_ICON_MERGE_TYPE},
    {"AROMA_ICON_MESSAGE", AROMA_ICON_MESSAGE},
    {"AROMA_ICON_MIC", AROMA_ICON_MIC},
    {"AROMA_ICON_MIC_NONE", AROMA_ICON_MIC_NONE},
    {"AROMA_ICON_MIC_OFF", AROMA_ICON_MIC_OFF},
    {"AROMA_ICON_MMS", AROMA_ICON_MMS},
    {"AROMA_ICON_MODE_COMMENT", AROMA_ICON_MODE_COMMENT},
    {"AROMA_ICON_MODE_EDIT", AROMA_ICON_MODE_EDIT},
    {"AROMA_ICON_MONETIZATION_ON", AROMA_ICON_MONETIZATION_ON},
    {"AROMA_ICON_MONEY_OFF", AROMA_ICON_MONEY_OFF},
    {"AROMA_ICON_MONOCHROME_PHOTOS", AROMA_ICON_MONOCHROME_PHOTOS},
    {"AROMA_ICON_MOOD", AROMA_ICON_MOOD},
    {"AROMA_ICON_MOOD_BAD", AROMA_ICON_MOOD_BAD},
    {"AROMA_ICON_MORE", AROMA_ICON_MORE},
    {"AROMA_ICON_MORE_HORIZ", AROMA_ICON_MORE_HORIZ},
    {"AROMA_ICON_MORE_VERT", AROMA_ICON_MORE_VERT},
    {"AROMA_ICON_MOTORCYCLE", AROMA_ICON_MOTORCYCLE},
    {"AROMA_ICON_MOUSE", AROMA_ICON_MOUSE},
    {"AROMA_ICON_MOVE_TO_INBOX", AROMA_ICON_MOVE_TO_INBOX},
    {"AROMA_ICON_MOVIE", AROMA_ICON_MOVIE},
    {"AROMA_ICON_MOVIE_CREATION", AROMA_ICON_MOVIE_CREATION},
    {"AROMA_ICON_MOVIE_FILTER", AROMA_ICON_MOVIE_FILTER},
    {"AROMA_ICON_MULTILINE_CHART", AROMA_ICON_MULTILINE_CHART},
    {"AROMA_ICON_MUSIC_NOTE", AROMA_ICON_MUSIC_NOTE},
    {"AROMA_ICON_MUSIC_VIDEO", AROMA_ICON_MUSIC_VIDEO},
    {"AROMA_ICON_MY_LOCATION", AROMA_ICON_MY_LOCATION},
    {"AROMA_ICON_NATURE", AROMA_ICON_NATURE},
    {"AROMA_ICON_NATURE_PEOPLE", AROMA_ICON_NATURE_PEOPLE},
    {"AROMA_ICON_NAVIGATE_BEFORE", AROMA_ICON_NAVIGATE_BEFORE},
    {"AROMA_ICON_NAVIGATE_NEXT", AROMA_ICON_NAVIGATE_NEXT},
    {"AROMA_ICON_NAVIGATION", AROMA_ICON_NAVIGATION},
    {"AROMA_ICON_NEAR_ME", AROMA_ICON_NEAR_ME},
    {"AROMA_ICON_NETWORK_CELL", AROMA_ICON_NETWORK_CELL},
    {"AROMA_ICON_NETWORK_CHECK", AROMA_ICON_NETWORK_CHECK},
    {"AROMA_ICON_NETWORK_LOCKED", AROMA_ICON_NETWORK_LOCKED},
    {"AROMA_ICON_NETWORK_WIFI", AROMA_ICON_NETWORK_WIFI},
    {"AROMA_ICON_NEW_RELEASES", AROMA_ICON_NEW_RELEASES},
    {"AROMA_ICON_NEXT_WEEK", AROMA_ICON_NEXT_WEEK},
    {"AROMA_ICON_NFC", AROMA_ICON_NFC},
    {"AROMA_ICON_NO_ENCRYPTION", AROMA_ICON_NO_ENCRYPTION},
    {"AROMA_ICON_NO_SIM", AROMA_ICON_NO_SIM},
    {"AROMA_ICON_NOT_INTERESTED", AROMA_ICON_NOT_INTERESTED},
    {"AROMA_ICON_NOTE", AROMA_ICON_NOTE},
    {"AROMA_ICON_NOTE_ADD", AROMA_ICON_NOTE_ADD},
    {"AROMA_ICON_NOTIFICATIONS", AROMA_ICON_NOTIFICATIONS},
    {"AROMA_ICON_NOTIFICATIONS_ACTIVE", AROMA_ICON_NOTIFICATIONS_ACTIVE},
    {"AROMA_ICON_NOTIFICATIONS_NONE", AROMA_ICON_NOTIFICATIONS_NONE},
    {"AROMA_ICON_NOTIFICATIONS_OFF", AROMA_ICON_NOTIFICATIONS_OFF},
    {"AROMA_ICON_NOTIFICATIONS_PAUSED", AROMA_ICON_NOTIFICATIONS_PAUSED},
    {"AROMA_ICON_OFFLINE_PIN", AROMA_ICON_OFFLINE_PIN},
    {"AROMA_ICON_ONDEMAND_VIDEO", AROMA_ICON_ONDEMAND_VIDEO},
    {"AROMA_ICON_OPACITY", AROMA_ICON_OPACITY},
    {"AROMA_ICON_OPEN_IN_BROWSER", AROMA_ICON_OPEN_IN_BROWSER},
    {"AROMA_ICON_OPEN_IN_NEW", AROMA_ICON_OPEN_IN_NEW},
    {"AROMA_ICON_OPEN_WITH", AROMA_ICON_OPEN_WITH},
    {"AROMA_ICON_PAGES", AROMA_ICON_PAGES},
    {"AROMA_ICON_PAGEVIEW", AROMA_ICON_PAGEVIEW},
    {"AROMA_ICON_PALETTE", AROMA_ICON_PALETTE},
    {"AROMA_ICON_PAN_TOOL", AROMA_ICON_PAN_TOOL},
    {"AROMA_ICON_PANORAMA", AROMA_ICON_PANORAMA},
    {"AROMA_ICON_PANORAMA_FISH_EYE", AROMA_ICON_PANORAMA_FISH_EYE},
    {"AROMA_ICON_PANORAMA_HORIZONTAL", AROMA_ICON_PANORAMA_HORIZONTAL},
    {"AROMA_ICON_PANORAMA_VERTICAL", AROMA_ICON_PANORAMA_VERTICAL},
    {"AROMA_ICON_PANORAMA_WIDE_ANGLE", AROMA_ICON_PANORAMA_WIDE_ANGLE},
    {"AROMA_ICON_PARTY_MODE", AROMA_ICON_PARTY_MODE},
    {"AROMA_ICON_PAUSE", AROMA_ICON_PAUSE},
    {"AROMA_ICON_PAUSE_CIRCLE_FILLED", AROMA_ICON_PAUSE_CIRCLE_FILLED},
    {"AROMA_ICON_PAUSE_CIRCLE_OUTLINE", AROMA_ICON_PAUSE_CIRCLE_OUTLINE},
    {"AROMA_ICON_PAYMENT", AROMA_ICON_PAYMENT},
    {"AROMA_ICON_PEOPLE", AROMA_ICON_PEOPLE},
    {"AROMA_ICON_PEOPLE_OUTLINE", AROMA_ICON_PEOPLE_OUTLINE},
    {"AROMA_ICON_PERM_CAMERA_MIC", AROMA_ICON_PERM_CAMERA_MIC},
    {"AROMA_ICON_PERM_CONTACT_CALENDAR", AROMA_ICON_PERM_CONTACT_CALENDAR},
    {"AROMA_ICON_PERM_DATA_SETTING", AROMA_ICON_PERM_DATA_SETTING},
    {"AROMA_ICON_PERM_DEVICE_INFORMATION", AROMA_ICON_PERM_DEVICE_INFORMATION},
    {"AROMA_ICON_PERM_IDENTITY", AROMA_ICON_PERM_IDENTITY},
    {"AROMA_ICON_PERM_MEDIA", AROMA_ICON_PERM_MEDIA},
    {"AROMA_ICON_PERM_PHONE_MSG", AROMA_ICON_PERM_PHONE_MSG},
    {"AROMA_ICON_PERM_SCAN_WIFI", AROMA_ICON_PERM_SCAN_WIFI},
    {"AROMA_ICON_PERSON", AROMA_ICON_PERSON},
    {"AROMA_ICON_PERSON_ADD", AROMA_ICON_PERSON_ADD},
    {"AROMA_ICON_PERSON_OUTLINE", AROMA_ICON_PERSON_OUTLINE},
    {"AROMA_ICON_PERSON_PIN", AROMA_ICON_PERSON_PIN},
    {"AROMA_ICON_PERSON_PIN_CIRCLE", AROMA_ICON_PERSON_PIN_CIRCLE},
    {"AROMA_ICON_PERSONAL_VIDEO", AROMA_ICON_PERSONAL_VIDEO},
    {"AROMA_ICON_PETS", AROMA_ICON_PETS},
    {"AROMA_ICON_PHONE", AROMA_ICON_PHONE},
    {"AROMA_ICON_PHONE_ANDROID", AROMA_ICON_PHONE_ANDROID},
    {"AROMA_ICON_PHONE_BLUETOOTH_SPEAKER", AROMA_ICON_PHONE_BLUETOOTH_SPEAKER},
    {"AROMA_ICON_PHONE_FORWARDED", AROMA_ICON_PHONE_FORWARDED},
    {"AROMA_ICON_PHONE_IN_TALK", AROMA_ICON_PHONE_IN_TALK},
    {"AROMA_ICON_PHONE_IPHONE", AROMA_ICON_PHONE_IPHONE},
    {"AROMA_ICON_PHONE_LOCKED", AROMA_ICON_PHONE_LOCKED},
    {"AROMA_ICON_PHONE_MISSED", AROMA_ICON_PHONE_MISSED},
    {"AROMA_ICON_PHONE_PAUSED", AROMA_ICON_PHONE_PAUSED},
    {"AROMA_ICON_PHONELINK", AROMA_ICON_PHONELINK},
    {"AROMA_ICON_PHONELINK_ERASE", AROMA_ICON_PHONELINK_ERASE},
    {"AROMA_ICON_PHONELINK_LOCK", AROMA_ICON_PHONELINK_LOCK},
    {"AROMA_ICON_PHONELINK_OFF", AROMA_ICON_PHONELINK_OFF},
    {"AROMA_ICON_PHONELINK_RING", AROMA_ICON_PHONELINK_RING},
    {"AROMA_ICON_PHONELINK_SETUP", AROMA_ICON_PHONELINK_SETUP},
    {"AROMA_ICON_PHOTO", AROMA_ICON_PHOTO},
    {"AROMA_ICON_PHOTO_ALBUM", AROMA_ICON_PHOTO_ALBUM},
    {"AROMA_ICON_PHOTO_CAMERA", AROMA_ICON_PHOTO_CAMERA},
    {"AROMA_ICON_PHOTO_FILTER", AROMA_ICON_PHOTO_FILTER},
    {"AROMA_ICON_PHOTO_LIBRARY", AROMA_ICON_PHOTO_LIBRARY},
    {"AROMA_ICON_PHOTO_SIZE_SELECT_ACTUAL", AROMA_ICON_PHOTO_SIZE_SELECT_ACTUAL},
    {"AROMA_ICON_PHOTO_SIZE_SELECT_LARGE", AROMA_ICON_PHOTO_SIZE_SELECT_LARGE},
    {"AROMA_ICON_PHOTO_SIZE_SELECT_SMALL", AROMA_ICON_PHOTO_SIZE_SELECT_SMALL},
    {"AROMA_ICON_PICTURE_AS_PDF", AROMA_ICON_PICTURE_AS_PDF},
    {"AROMA_ICON_PICTURE_IN_PICTURE", AROMA_ICON_PICTURE_IN_PICTURE},
    {"AROMA_ICON_PICTURE_IN_PICTURE_ALT", AROMA_ICON_PICTURE_IN_PICTURE_ALT},
    {"AROMA_ICON_PIE_CHART", AROMA_ICON_PIE_CHART},
    {"AROMA_ICON_PIE_CHART_OUTLINED", AROMA_ICON_PIE_CHART_OUTLINED},
    {"AROMA_ICON_PIN_DROP", AROMA_ICON_PIN_DROP},
    {"AROMA_ICON_PLACE", AROMA_ICON_PLACE},
    {"AROMA_ICON_PLAY_ARROW", AROMA_ICON_PLAY_ARROW},
    {"AROMA_ICON_PLAY_CIRCLE_FILLED", AROMA_ICON_PLAY_CIRCLE_FILLED},
    {"AROMA_ICON_PLAY_CIRCLE_OUTLINE", AROMA_ICON_PLAY_CIRCLE_OUTLINE},
    {"AROMA_ICON_PLAY_FOR_WORK", AROMA_ICON_PLAY_FOR_WORK},
    {"AROMA_ICON_PLAYLIST_ADD", AROMA_ICON_PLAYLIST_ADD},
    {"AROMA_ICON_PLAYLIST_ADD_CHECK", AROMA_ICON_PLAYLIST_ADD_CHECK},
    {"AROMA_ICON_PLAYLIST_PLAY", AROMA_ICON_PLAYLIST_PLAY},
    {"AROMA_ICON_PLUS_ONE", AROMA_ICON_PLUS_ONE},
    {"AROMA_ICON_POLL", AROMA_ICON_POLL},
    {"AROMA_ICON_POLYMER", AROMA_ICON_POLYMER},
    {"AROMA_ICON_POOL", AROMA_ICON_POOL},
    {"AROMA_ICON_PORTABLE_WIFI_OFF", AROMA_ICON_PORTABLE_WIFI_OFF},
    {"AROMA_ICON_PORTRAIT", AROMA_ICON_PORTRAIT},
    {"AROMA_ICON_POWER", AROMA_ICON_POWER},
    {"AROMA_ICON_POWER_INPUT", AROMA_ICON_POWER_INPUT},
    {"AROMA_ICON_POWER_SETTINGS_NEW", AROMA_ICON_POWER_SETTINGS_NEW},
    {"AROMA_ICON_PREGNANT_WOMAN", AROMA_ICON_PREGNANT_WOMAN},
    {"AROMA_ICON_PRESENT_TO_ALL", AROMA_ICON_PRESENT_TO_ALL},
    {"AROMA_ICON_PRINT", AROMA_ICON_PRINT},
    {"AROMA_ICON_PRIORITY_HIGH", AROMA_ICON_PRIORITY_HIGH},
    {"AROMA_ICON_PUBLIC", AROMA_ICON_PUBLIC},
    {"AROMA_ICON_PUBLISH", AROMA_ICON_PUBLISH},
    {"AROMA_ICON_QUERY_BUILDER", AROMA_ICON_QUERY_BUILDER},
    {"AROMA_ICON_QUESTION_ANSWER", AROMA_ICON_QUESTION_ANSWER},
    {"AROMA_ICON_QUEUE", AROMA_ICON_QUEUE},
    {"AROMA_ICON_QUEUE_MUSIC", AROMA_ICON_QUEUE_MUSIC},
    {"AROMA_ICON_QUEUE_PLAY_NEXT", AROMA_ICON_QUEUE_PLAY_NEXT},
    {"AROMA_ICON_RADIO", AROMA_ICON_RADIO},
    {"AROMA_ICON_RADIO_BUTTON_CHECKED", AROMA_ICON_RADIO_BUTTON_CHECKED},
    {"AROMA_ICON_RADIO_BUTTON_UNCHECKED", AROMA_ICON_RADIO_BUTTON_UNCHECKED},
    {"AROMA_ICON_RATE_REVIEW", AROMA_ICON_RATE_REVIEW},
    {"AROMA_ICON_RECEIPT", AROMA_ICON_RECEIPT},
    {"AROMA_ICON_RECENT_ACTORS", AROMA_ICON_RECENT_ACTORS},
    {"AROMA_ICON_RECORD_VOICE_OVER", AROMA_ICON_RECORD_VOICE_OVER},
    {"AROMA_ICON_REDEEM", AROMA_ICON_REDEEM},
    {"AROMA_ICON_REDO", AROMA_ICON_REDO},
    {"AROMA_ICON_REFRESH", AROMA_ICON_REFRESH},
    {"AROMA_ICON_REMOVE", AROMA_ICON_REMOVE},
    {"AROMA_ICON_REMOVE_CIRCLE", AROMA_ICON_REMOVE_CIRCLE},
    {"AROMA_ICON_REMOVE_CIRCLE_OUTLINE", AROMA_ICON_REMOVE_CIRCLE_OUTLINE},
    {"AROMA_ICON_REMOVE_FROM_QUEUE", AROMA_ICON_REMOVE_FROM_QUEUE},
    {"AROMA_ICON_REMOVE_RED_EYE", AROMA_ICON_REMOVE_RED_EYE},
    {"AROMA_ICON_REMOVE_SHOPPING_CART", AROMA_ICON_REMOVE_SHOPPING_CART},
    {"AROMA_ICON_REORDER", AROMA_ICON_REORDER},
    {"AROMA_ICON_REPEAT", AROMA_ICON_REPEAT},
    {"AROMA_ICON_REPEAT_ONE", AROMA_ICON_REPEAT_ONE},
    {"AROMA_ICON_REPLAY", AROMA_ICON_REPLAY},
    {"AROMA_ICON_REPLAY_10", AROMA_ICON_REPLAY_10},
    {"AROMA_ICON_REPLAY_30", AROMA_ICON_REPLAY_30},
    {"AROMA_ICON_REPLAY_5", AROMA_ICON_REPLAY_5},
    {"AROMA_ICON_REPLY", AROMA_ICON_REPLY},
    {"AROMA_ICON_REPLY_ALL", AROMA_ICON_REPLY_ALL},
    {"AROMA_ICON_REPORT", AROMA_ICON_REPORT},
    {"AROMA_ICON_REPORT_PROBLEM", AROMA_ICON_REPORT_PROBLEM},
    {"AROMA_ICON_RESTAURANT", AROMA_ICON_RESTAURANT},
    {"AROMA_ICON_RESTAURANT_MENU", AROMA_ICON_RESTAURANT_MENU},
    {"AROMA_ICON_RESTORE", AROMA_ICON_RESTORE},
    {"AROMA_ICON_RESTORE_PAGE", AROMA_ICON_RESTORE_PAGE},
    {"AROMA_ICON_RING_VOLUME", AROMA_ICON_RING_VOLUME},
    {"AROMA_ICON_ROOM", AROMA_ICON_ROOM},
    {"AROMA_ICON_ROOM_SERVICE", AROMA_ICON_ROOM_SERVICE},
    {"AROMA_ICON_ROTATE_90_DEGREES_CCW", AROMA_ICON_ROTATE_90_DEGREES_CCW},
    {"AROMA_ICON_ROTATE_LEFT", AROMA_ICON_ROTATE_LEFT},
    {"AROMA_ICON_ROTATE_RIGHT", AROMA_ICON_ROTATE_RIGHT},
    {"AROMA_ICON_ROUNDED_CORNER", AROMA_ICON_ROUNDED_CORNER},
    {"AROMA_ICON_ROUTER", AROMA_ICON_ROUTER},
    {"AROMA_ICON_ROWING", AROMA_ICON_ROWING},
    {"AROMA_ICON_RSS_FEED", AROMA_ICON_RSS_FEED},
    {"AROMA_ICON_RV_HOOKUP", AROMA_ICON_RV_HOOKUP},
    {"AROMA_ICON_SATELLITE", AROMA_ICON_SATELLITE},
    {"AROMA_ICON_SAVE", AROMA_ICON_SAVE},
    {"AROMA_ICON_SCANNER", AROMA_ICON_SCANNER},
    {"AROMA_ICON_SCHEDULE", AROMA_ICON_SCHEDULE},
    {"AROMA_ICON_SCHOOL", AROMA_ICON_SCHOOL},
    {"AROMA_ICON_SCREEN_LOCK_LANDSCAPE", AROMA_ICON_SCREEN_LOCK_LANDSCAPE},
    {"AROMA_ICON_SCREEN_LOCK_PORTRAIT", AROMA_ICON_SCREEN_LOCK_PORTRAIT},
    {"AROMA_ICON_SCREEN_LOCK_ROTATION", AROMA_ICON_SCREEN_LOCK_ROTATION},
    {"AROMA_ICON_SCREEN_ROTATION", AROMA_ICON_SCREEN_ROTATION},
    {"AROMA_ICON_SCREEN_SHARE", AROMA_ICON_SCREEN_SHARE},
    {"AROMA_ICON_SD_CARD", AROMA_ICON_SD_CARD},
    {"AROMA_ICON_SD_STORAGE", AROMA_ICON_SD_STORAGE},
    {"AROMA_ICON_SEARCH", AROMA_ICON_SEARCH},
    {"AROMA_ICON_SECURITY", AROMA_ICON_SECURITY},
    {"AROMA_ICON_SELECT_ALL", AROMA_ICON_SELECT_ALL},
    {"AROMA_ICON_SEND", AROMA_ICON_SEND},
    {"AROMA_ICON_SENTIMENT_DISSATISFIED", AROMA_ICON_SENTIMENT_DISSATISFIED},
    {"AROMA_ICON_SENTIMENT_NEUTRAL", AROMA_ICON_SENTIMENT_NEUTRAL},
    {"AROMA_ICON_SENTIMENT_SATISFIED", AROMA_ICON_SENTIMENT_SATISFIED},
    {"AROMA_ICON_SENTIMENT_VERY_DISSATISFIED", AROMA_ICON_SENTIMENT_VERY_DISSATISFIED},
    {"AROMA_ICON_SENTIMENT_VERY_SATISFIED", AROMA_ICON_SENTIMENT_VERY_SATISFIED},
    {"AROMA_ICON_SETTINGS", AROMA_ICON_SETTINGS},
    {"AROMA_ICON_SETTINGS_APPLICATIONS", AROMA_ICON_SETTINGS_APPLICATIONS},
    {"AROMA_ICON_SETTINGS_BACKUP_RESTORE", AROMA_ICON_SETTINGS_BACKUP_RESTORE},
    {"AROMA_ICON_SETTINGS_BLUETOOTH", AROMA_ICON_SETTINGS_BLUETOOTH},
    {"AROMA_ICON_SETTINGS_BRIGHTNESS", AROMA_ICON_SETTINGS_BRIGHTNESS},
    {"AROMA_ICON_SETTINGS_CELL", AROMA_ICON_SETTINGS_CELL},
    {"AROMA_ICON_SETTINGS_ETHERNET", AROMA_ICON_SETTINGS_ETHERNET},
    {"AROMA_ICON_SETTINGS_INPUT_ANTENNA", AROMA_ICON_SETTINGS_INPUT_ANTENNA},
    {"AROMA_ICON_SETTINGS_INPUT_COMPONENT", AROMA_ICON_SETTINGS_INPUT_COMPONENT},
    {"AROMA_ICON_SETTINGS_INPUT_COMPOSITE", AROMA_ICON_SETTINGS_INPUT_COMPOSITE},
    {"AROMA_ICON_SETTINGS_INPUT_HDMI", AROMA_ICON_SETTINGS_INPUT_HDMI},
    {"AROMA_ICON_SETTINGS_INPUT_SVIDEO", AROMA_ICON_SETTINGS_INPUT_SVIDEO},
    {"AROMA_ICON_SETTINGS_OVERSCAN", AROMA_ICON_SETTINGS_OVERSCAN},
    {"AROMA_ICON_SETTINGS_PHONE", AROMA_ICON_SETTINGS_PHONE},
    {"AROMA_ICON_SETTINGS_POWER", AROMA_ICON_SETTINGS_POWER},
    {"AROMA_ICON_SETTINGS_REMOTE", AROMA_ICON_SETTINGS_REMOTE},
    {"AROMA_ICON_SETTINGS_SYSTEM_DAYDREAM", AROMA_ICON_SETTINGS_SYSTEM_DAYDREAM},
    {"AROMA_ICON_SETTINGS_VOICE", AROMA_ICON_SETTINGS_VOICE},
    {"AROMA_ICON_SHARE", AROMA_ICON_SHARE},
    {"AROMA_ICON_SHOP", AROMA_ICON_SHOP},
    {"AROMA_ICON_SHOP_TWO", AROMA_ICON_SHOP_TWO},
    {"AROMA_ICON_SHOPPING_BASKET", AROMA_ICON_SHOPPING_BASKET},
    {"AROMA_ICON_SHOPPING_CART", AROMA_ICON_SHOPPING_CART},
    {"AROMA_ICON_SHORT_TEXT", AROMA_ICON_SHORT_TEXT},
    {"AROMA_ICON_SHOW_CHART", AROMA_ICON_SHOW_CHART},
    {"AROMA_ICON_SHUFFLE", AROMA_ICON_SHUFFLE},
    {"AROMA_ICON_SIGNAL_CELLULAR_4_BAR", AROMA_ICON_SIGNAL_CELLULAR_4_BAR},
    {"AROMA_ICON_SIGNAL_CELLULAR_CONNECTED_NO_INTERNET_4_BAR", AROMA_ICON_SIGNAL_CELLULAR_CONNECTED_NO_INTERNET_4_BAR},
    {"AROMA_ICON_SIGNAL_CELLULAR_NO_SIM", AROMA_ICON_SIGNAL_CELLULAR_NO_SIM},
    {"AROMA_ICON_SIGNAL_CELLULAR_NULL", AROMA_ICON_SIGNAL_CELLULAR_NULL},
    {"AROMA_ICON_SIGNAL_CELLULAR_OFF", AROMA_ICON_SIGNAL_CELLULAR_OFF},
    {"AROMA_ICON_SIGNAL_WIFI_4_BAR", AROMA_ICON_SIGNAL_WIFI_4_BAR},
    {"AROMA_ICON_SIGNAL_WIFI_4_BAR_LOCK", AROMA_ICON_SIGNAL_WIFI_4_BAR_LOCK},
    {"AROMA_ICON_SIGNAL_WIFI_OFF", AROMA_ICON_SIGNAL_WIFI_OFF},
    {"AROMA_ICON_SIM_CARD", AROMA_ICON_SIM_CARD},
    {"AROMA_ICON_SIM_CARD_ALERT", AROMA_ICON_SIM_CARD_ALERT},
    {"AROMA_ICON_SKIP_NEXT", AROMA_ICON_SKIP_NEXT},
    {"AROMA_ICON_SKIP_PREVIOUS", AROMA_ICON_SKIP_PREVIOUS},
    {"AROMA_ICON_SLIDESHOW", AROMA_ICON_SLIDESHOW},
    {"AROMA_ICON_SLOW_MOTION_VIDEO", AROMA_ICON_SLOW_MOTION_VIDEO},
    {"AROMA_ICON_SMARTPHONE", AROMA_ICON_SMARTPHONE},
    {"AROMA_ICON_SMOKE_FREE", AROMA_ICON_SMOKE_FREE},
    {"AROMA_ICON_SMOKING_ROOMS", AROMA_ICON_SMOKING_ROOMS},
    {"AROMA_ICON_SMS", AROMA_ICON_SMS},
    {"AROMA_ICON_SMS_FAILED", AROMA_ICON_SMS_FAILED},
    {"AROMA_ICON_SNOOZE", AROMA_ICON_SNOOZE},
    {"AROMA_ICON_SORT", AROMA_ICON_SORT},
    {"AROMA_ICON_SORT_BY_ALPHA", AROMA_ICON_SORT_BY_ALPHA},
    {"AROMA_ICON_SPA", AROMA_ICON_SPA},
    {"AROMA_ICON_SPACE_BAR", AROMA_ICON_SPACE_BAR},
    {"AROMA_ICON_SPEAKER", AROMA_ICON_SPEAKER},
    {"AROMA_ICON_SPEAKER_GROUP", AROMA_ICON_SPEAKER_GROUP},
    {"AROMA_ICON_SPEAKER_NOTES", AROMA_ICON_SPEAKER_NOTES},
    {"AROMA_ICON_SPEAKER_NOTES_OFF", AROMA_ICON_SPEAKER_NOTES_OFF},
    {"AROMA_ICON_SPEAKER_PHONE", AROMA_ICON_SPEAKER_PHONE},
    {"AROMA_ICON_SPELLCHECK", AROMA_ICON_SPELLCHECK},
    {"AROMA_ICON_STAR", AROMA_ICON_STAR},
    {"AROMA_ICON_STAR_BORDER", AROMA_ICON_STAR_BORDER},
    {"AROMA_ICON_STAR_HALF", AROMA_ICON_STAR_HALF},
    {"AROMA_ICON_STARS", AROMA_ICON_STARS},
    {"AROMA_ICON_STAY_CURRENT_LANDSCAPE", AROMA_ICON_STAY_CURRENT_LANDSCAPE},
    {"AROMA_ICON_STAY_CURRENT_PORTRAIT", AROMA_ICON_STAY_CURRENT_PORTRAIT},
    {"AROMA_ICON_STAY_PRIMARY_LANDSCAPE", AROMA_ICON_STAY_PRIMARY_LANDSCAPE},
    {"AROMA_ICON_STAY_PRIMARY_PORTRAIT", AROMA_ICON_STAY_PRIMARY_PORTRAIT},
    {"AROMA_ICON_STOP", AROMA_ICON_STOP},
    {"AROMA_ICON_STOP_SCREEN_SHARE", AROMA_ICON_STOP_SCREEN_SHARE},
    {"AROMA_ICON_STORAGE", AROMA_ICON_STORAGE},
    {"AROMA_ICON_STORE", AROMA_ICON_STORE},
    {"AROMA_ICON_STORE_MALL_DIRECTORY", AROMA_ICON_STORE_MALL_DIRECTORY},
    {"AROMA_ICON_STRAIGHTEN", AROMA_ICON_STRAIGHTEN},
    {"AROMA_ICON_STREETVIEW", AROMA_ICON_STREETVIEW},
    {"AROMA_ICON_STRIKETHROUGH_S", AROMA_ICON_STRIKETHROUGH_S},
    {"AROMA_ICON_STYLE", AROMA_ICON_STYLE},
    {"AROMA_ICON_SUBDIRECTORY_ARROW_LEFT", AROMA_ICON_SUBDIRECTORY_ARROW_LEFT},
    {"AROMA_ICON_SUBDIRECTORY_ARROW_RIGHT", AROMA_ICON_SUBDIRECTORY_ARROW_RIGHT},
    {"AROMA_ICON_SUBJECT", AROMA_ICON_SUBJECT},
    {"AROMA_ICON_SUBSCRIPTIONS", AROMA_ICON_SUBSCRIPTIONS},
    {"AROMA_ICON_SUBTITLES", AROMA_ICON_SUBTITLES},
    {"AROMA_ICON_SUBWAY", AROMA_ICON_SUBWAY},
    {"AROMA_ICON_SUPERVISOR_ACCOUNT", AROMA_ICON_SUPERVISOR_ACCOUNT},
    {"AROMA_ICON_SURROUND_SOUND", AROMA_ICON_SURROUND_SOUND},
    {"AROMA_ICON_SWAP_CALLS", AROMA_ICON_SWAP_CALLS},
    {"AROMA_ICON_SWAP_HORIZ", AROMA_ICON_SWAP_HORIZ},
    {"AROMA_ICON_SWAP_VERT", AROMA_ICON_SWAP_VERT},
    {"AROMA_ICON_SWAP_VERTICAL_CIRCLE", AROMA_ICON_SWAP_VERTICAL_CIRCLE},
    {"AROMA_ICON_SWITCH_CAMERA", AROMA_ICON_SWITCH_CAMERA},
    {"AROMA_ICON_SWITCH_VIDEO", AROMA_ICON_SWITCH_VIDEO},
    {"AROMA_ICON_SYNC", AROMA_ICON_SYNC},
    {"AROMA_ICON_SYNC_DISABLED", AROMA_ICON_SYNC_DISABLED},
    {"AROMA_ICON_SYNC_PROBLEM", AROMA_ICON_SYNC_PROBLEM},
    {"AROMA_ICON_SYSTEM_UPDATE", AROMA_ICON_SYSTEM_UPDATE},
    {"AROMA_ICON_SYSTEM_UPDATE_ALT", AROMA_ICON_SYSTEM_UPDATE_ALT},
    {"AROMA_ICON_TAB", AROMA_ICON_TAB},
    {"AROMA_ICON_TAB_UNSELECTED", AROMA_ICON_TAB_UNSELECTED},
    {"AROMA_ICON_TABLET", AROMA_ICON_TABLET},
    {"AROMA_ICON_TABLET_ANDROID", AROMA_ICON_TABLET_ANDROID},
    {"AROMA_ICON_TABLET_MAC", AROMA_ICON_TABLET_MAC},
    {"AROMA_ICON_TAG_FACES", AROMA_ICON_TAG_FACES},
    {"AROMA_ICON_TAP_AND_PLAY", AROMA_ICON_TAP_AND_PLAY},
    {"AROMA_ICON_TERRAIN", AROMA_ICON_TERRAIN},
    {"AROMA_ICON_TEXT_FIELDS", AROMA_ICON_TEXT_FIELDS},
    {"AROMA_ICON_TEXT_FORMAT", AROMA_ICON_TEXT_FORMAT},
    {"AROMA_ICON_TEXTSMS", AROMA_ICON_TEXTSMS},
    {"AROMA_ICON_TEXTURE", AROMA_ICON_TEXTURE},
    {"AROMA_ICON_THEATERS", AROMA_ICON_THEATERS},
    {"AROMA_ICON_THUMB_DOWN", AROMA_ICON_THUMB_DOWN},
    {"AROMA_ICON_THUMB_UP", AROMA_ICON_THUMB_UP},
    {"AROMA_ICON_THUMBS_UP_DOWN", AROMA_ICON_THUMBS_UP_DOWN},
    {"AROMA_ICON_TIME_TO_LEAVE", AROMA_ICON_TIME_TO_LEAVE},
    {"AROMA_ICON_TIMELAPSE", AROMA_ICON_TIMELAPSE},
    {"AROMA_ICON_TIMELINE", AROMA_ICON_TIMELINE},
    {"AROMA_ICON_TIMER", AROMA_ICON_TIMER},
    {"AROMA_ICON_TIMER_10", AROMA_ICON_TIMER_10},
    {"AROMA_ICON_TIMER_3", AROMA_ICON_TIMER_3},
    {"AROMA_ICON_TIMER_OFF", AROMA_ICON_TIMER_OFF},
    {"AROMA_ICON_TITLE", AROMA_ICON_TITLE},
    {"AROMA_ICON_TOC", AROMA_ICON_TOC},
    {"AROMA_ICON_TODAY", AROMA_ICON_TODAY},
    {"AROMA_ICON_TOLL", AROMA_ICON_TOLL},
    {"AROMA_ICON_TONALITY", AROMA_ICON_TONALITY},
    {"AROMA_ICON_TOUCH_APP", AROMA_ICON_TOUCH_APP},
    {"AROMA_ICON_TOYS", AROMA_ICON_TOYS},
    {"AROMA_ICON_TRACK_CHANGES", AROMA_ICON_TRACK_CHANGES},
    {"AROMA_ICON_TRAFFIC", AROMA_ICON_TRAFFIC},
    {"AROMA_ICON_TRAIN", AROMA_ICON_TRAIN},
    {"AROMA_ICON_TRAM", AROMA_ICON_TRAM},
    {"AROMA_ICON_TRANSFER_WITHIN_A_STATION", AROMA_ICON_TRANSFER_WITHIN_A_STATION},
    {"AROMA_ICON_TRANSFORM", AROMA_ICON_TRANSFORM},
    {"AROMA_ICON_TRANSLATE", AROMA_ICON_TRANSLATE},
    {"AROMA_ICON_TRENDING_DOWN", AROMA_ICON_TRENDING_DOWN},
    {"AROMA_ICON_TRENDING_FLAT", AROMA_ICON_TRENDING_FLAT},
    {"AROMA_ICON_TRENDING_UP", AROMA_ICON_TRENDING_UP},
    {"AROMA_ICON_TUNE", AROMA_ICON_TUNE},
    {"AROMA_ICON_TURNED_IN", AROMA_ICON_TURNED_IN},
    {"AROMA_ICON_TURNED_IN_NOT", AROMA_ICON_TURNED_IN_NOT},
    {"AROMA_ICON_TV", AROMA_ICON_TV},
    {"AROMA_ICON_UNARCHIVE", AROMA_ICON_UNARCHIVE},
    {"AROMA_ICON_UNDO", AROMA_ICON_UNDO},
    {"AROMA_ICON_UNFOLD_LESS", AROMA_ICON_UNFOLD_LESS},
    {"AROMA_ICON_UNFOLD_MORE", AROMA_ICON_UNFOLD_MORE},
    {"AROMA_ICON_UPDATE", AROMA_ICON_UPDATE},
    {"AROMA_ICON_USB", AROMA_ICON_USB},
    {"AROMA_ICON_VERIFIED_USER", AROMA_ICON_VERIFIED_USER},
    {"AROMA_ICON_VERTICAL_ALIGN_BOTTOM", AROMA_ICON_VERTICAL_ALIGN_BOTTOM},
    {"AROMA_ICON_VERTICAL_ALIGN_CENTER", AROMA_ICON_VERTICAL_ALIGN_CENTER},
    {"AROMA_ICON_VERTICAL_ALIGN_TOP", AROMA_ICON_VERTICAL_ALIGN_TOP},
    {"AROMA_ICON_VIBRATION", AROMA_ICON_VIBRATION},
    {"AROMA_ICON_VIDEO_CALL", AROMA_ICON_VIDEO_CALL},
    {"AROMA_ICON_VIDEO_LABEL", AROMA_ICON_VIDEO_LABEL},
    {"AROMA_ICON_VIDEO_LIBRARY", AROMA_ICON_VIDEO_LIBRARY},
    {"AROMA_ICON_VIDEOCAM", AROMA_ICON_VIDEOCAM},
    {"AROMA_ICON_VIDEOCAM_OFF", AROMA_ICON_VIDEOCAM_OFF},
    {"AROMA_ICON_VIDEOGAME_ASSET", AROMA_ICON_VIDEOGAME_ASSET},
    {"AROMA_ICON_VIEW_AGENDA", AROMA_ICON_VIEW_AGENDA},
    {"AROMA_ICON_VIEW_ARRAY", AROMA_ICON_VIEW_ARRAY},
    {"AROMA_ICON_VIEW_CAROUSEL", AROMA_ICON_VIEW_CAROUSEL},
    {"AROMA_ICON_VIEW_COLUMN", AROMA_ICON_VIEW_COLUMN},
    {"AROMA_ICON_VIEW_COMFY", AROMA_ICON_VIEW_COMFY},
    {"AROMA_ICON_VIEW_COMPACT", AROMA_ICON_VIEW_COMPACT},
    {"AROMA_ICON_VIEW_DAY", AROMA_ICON_VIEW_DAY},
    {"AROMA_ICON_VIEW_HEADLINE", AROMA_ICON_VIEW_HEADLINE},
    {"AROMA_ICON_VIEW_LIST", AROMA_ICON_VIEW_LIST},
    {"AROMA_ICON_VIEW_MODULE", AROMA_ICON_VIEW_MODULE},
    {"AROMA_ICON_VIEW_QUILT", AROMA_ICON_VIEW_QUILT},
    {"AROMA_ICON_VIEW_STREAM", AROMA_ICON_VIEW_STREAM},
    {"AROMA_ICON_VIEW_WEEK", AROMA_ICON_VIEW_WEEK},
    {"AROMA_ICON_VIGNETTE", AROMA_ICON_VIGNETTE},
    {"AROMA_ICON_VISIBILITY", AROMA_ICON_VISIBILITY},
    {"AROMA_ICON_VISIBILITY_OFF", AROMA_ICON_VISIBILITY_OFF},
    {"AROMA_ICON_VOICE_CHAT", AROMA_ICON_VOICE_CHAT},
    {"AROMA_ICON_VOICEMAIL", AROMA_ICON_VOICEMAIL},
    {"AROMA_ICON_VOLUME_DOWN", AROMA_ICON_VOLUME_DOWN},
    {"AROMA_ICON_VOLUME_MUTE", AROMA_ICON_VOLUME_MUTE},
    {"AROMA_ICON_VOLUME_OFF", AROMA_ICON_VOLUME_OFF},
    {"AROMA_ICON_VOLUME_UP", AROMA_ICON_VOLUME_UP},
    {"AROMA_ICON_VPN_KEY", AROMA_ICON_VPN_KEY},
    {"AROMA_ICON_VPN_LOCK", AROMA_ICON_VPN_LOCK},
    {"AROMA_ICON_WALLPAPER", AROMA_ICON_WALLPAPER},
    {"AROMA_ICON_WARNING", AROMA_ICON_WARNING},
    {"AROMA_ICON_WATCH", AROMA_ICON_WATCH},
    {"AROMA_ICON_WATCH_LATER", AROMA_ICON_WATCH_LATER},
    {"AROMA_ICON_WB_AUTO", AROMA_ICON_WB_AUTO},
    {"AROMA_ICON_WB_CLOUDY", AROMA_ICON_WB_CLOUDY},
    {"AROMA_ICON_WB_INCANDESCENT", AROMA_ICON_WB_INCANDESCENT},
    {"AROMA_ICON_WB_IRIDESCENT", AROMA_ICON_WB_IRIDESCENT},
    {"AROMA_ICON_WB_SUNNY", AROMA_ICON_WB_SUNNY},
    {"AROMA_ICON_WC", AROMA_ICON_WC},
    {"AROMA_ICON_WEB", AROMA_ICON_WEB},
    {"AROMA_ICON_WEB_ASSET", AROMA_ICON_WEB_ASSET},
    {"AROMA_ICON_WEEKEND", AROMA_ICON_WEEKEND},
    {"AROMA_ICON_WHATSHOT", AROMA_ICON_WHATSHOT},
    {"AROMA_ICON_WIDGETS", AROMA_ICON_WIDGETS},
    {"AROMA_ICON_WIFI", AROMA_ICON_WIFI},
    {"AROMA_ICON_WIFI_LOCK", AROMA_ICON_WIFI_LOCK},
    {"AROMA_ICON_WIFI_TETHERING", AROMA_ICON_WIFI_TETHERING},
    {"AROMA_ICON_WORK", AROMA_ICON_WORK},
    {"AROMA_ICON_WRAP_TEXT", AROMA_ICON_WRAP_TEXT},
    {"AROMA_ICON_YOUTUBE_SEARCHED_FOR", AROMA_ICON_YOUTUBE_SEARCHED_FOR},
    {"AROMA_ICON_ZOOM_IN", AROMA_ICON_ZOOM_IN},
    {"AROMA_ICON_ZOOM_OUT", AROMA_ICON_ZOOM_OUT},
    {"AROMA_ICON_ZOOM_OUT_MAP", AROMA_ICON_ZOOM_OUT_MAP},
    {NULL, NULL}};

#define ICON_MAP_COUNT (sizeof(ICON_MAP) / sizeof(ICON_MAP[0]) - 1)

#include "aroma_lucide_icon_map.h"

typedef struct
{
    int next;
    int idx;
} IconBucket;
static IconBucket s_icon_entries[ICON_MAP_COUNT > 0 ? ICON_MAP_COUNT : 1];
static int s_icon_chain[ICON_HASH_SIZE];
static bool s_icon_init = false;

static IconBucket s_lucide_entries[LUCIDE_ICON_MAP_COUNT > 0 ? LUCIDE_ICON_MAP_COUNT : 1];
static int s_lucide_chain[ICON_HASH_SIZE];
static bool s_lucide_init = false;

static void icon_build_table(void)
{
    memset(s_icon_chain, -1, sizeof(s_icon_chain));
    for (int i = 0; i < (int)ICON_MAP_COUNT; i++)
    {
        if (!ICON_MAP[i].name)
            continue;
        uint32_t slot = fnv1a(ICON_MAP[i].name) & (ICON_HASH_SIZE - 1);
        s_icon_entries[i].idx = i;
        s_icon_entries[i].next = s_icon_chain[slot];
        s_icon_chain[slot] = i;
    }
    s_icon_init = true;
}

static void lucide_build_table(void)
{
    memset(s_lucide_chain, -1, sizeof(s_lucide_chain));
    for (int i = 0; i < (int)LUCIDE_ICON_MAP_COUNT; i++)
    {
        if (!LUCIDE_ICON_MAP[i].name)
            continue;
        uint32_t slot = fnv1a(LUCIDE_ICON_MAP[i].name) & (ICON_HASH_SIZE - 1);
        s_lucide_entries[i].idx = i;
        s_lucide_entries[i].next = s_lucide_chain[slot];
        s_lucide_chain[slot] = i;
    }
    s_lucide_init = true;
}

static const char *clean_icon_name(const char *name, char *tmp, size_t tmp_size)
{
    if (!name)
        return NULL;
    size_t len = strlen(name);
    if (len >= 2 && name[0] == '"' && name[len - 1] == '"' && (len - 2) < tmp_size)
    {
        memcpy(tmp, name + 1, len - 2);
        tmp[len - 2] = '\0';
        return tmp;
    }
    return name;
}

static const char *resolve_icon(const char *name)
{
    if (!name)
        return NULL;
    if (!s_icon_init)
        icon_build_table();
    char tmp[128];
    const char *clean = clean_icon_name(name, tmp, sizeof(tmp));
    if (!clean || !clean[0])
        return name;
    uint32_t slot = fnv1a(clean) & (ICON_HASH_SIZE - 1);
    for (int i = s_icon_chain[slot]; i >= 0 && i < (int)ICON_MAP_COUNT; i = s_icon_entries[i].next)
    {
        int idx = s_icon_entries[i].idx;
        if (idx < 0 || idx >= (int)ICON_MAP_COUNT)
            break;
        if (ICON_MAP[idx].name && strcmp(ICON_MAP[idx].name, clean) == 0)
            return ICON_MAP[idx].codepoint;
    }
    LOG_WARNING("Unknown icon name '%s', using literal text as fallback", clean);
    return name;
}

static const char *resolve_lucide_icon(const char *name)
{
    if (!name)
        return NULL;
    if (!s_lucide_init)
        lucide_build_table();
    char tmp[128];
    const char *clean = clean_icon_name(name, tmp, sizeof(tmp));
    if (!clean || !clean[0])
        return name;
    /* A C callback may hand us the glyph bytes directly instead of a name. */
    if ((unsigned char)clean[0] >= 0x80)
        return name;
    uint32_t slot = fnv1a(clean) & (ICON_HASH_SIZE - 1);
    for (int i = s_lucide_chain[slot]; i >= 0 && i < (int)LUCIDE_ICON_MAP_COUNT; i = s_lucide_entries[i].next)
    {
        int idx = s_lucide_entries[i].idx;
        if (idx < 0 || idx >= (int)LUCIDE_ICON_MAP_COUNT)
            break;
        if (LUCIDE_ICON_MAP[idx].name && strcmp(LUCIDE_ICON_MAP[idx].name, clean) == 0)
            return LUCIDE_ICON_MAP[idx].codepoint;
    }
    LOG_WARNING("Unknown Lucide icon name '%s', using literal text as fallback", clean);
    return name;
}

static const char *resolve_icon_for_pack(const char *pack, const char *name)
{
    if (!pack || !pack[0] || strcasecmp(pack, "material") == 0)
        return resolve_icon(name);
    if (strcasecmp(pack, "lucide") == 0)
        return resolve_lucide_icon(name);
    LOG_WARNING("Unknown icon pack '%s', falling back to Material Icons", pack);
    return resolve_icon(name);
}

static const char *clean_pack_name(const char *pack, char *buf, size_t buf_size)
{
    if (!pack || !pack[0])
        return "material";
    size_t len = strlen(pack);
    if (len >= 2 && pack[0] == '"' && pack[len - 1] == '"' && (len - 2) < buf_size)
    {
        memcpy(buf, pack + 1, len - 2);
        buf[len - 2] = '\0';
        return buf;
    }
    return pack;
}

static bool eval_condition(const char *cond)
{
    if (!cond || !cond[0])
        return false;
    while (*cond == ' ' || *cond == '\t')
        cond++;

    if (strncmp(cond, "state.", 6) == 0)
    {
        const char *key_start = cond + 6;
        while (*key_start == ' ' || *key_start == '\t')
            key_start++;

        const char *eq = strstr(key_start, "==");
        const char *neq = strstr(key_start, "!=");
        const char *gte = strstr(key_start, ">=");
        const char *lte = strstr(key_start, "<=");
        const char *gt = strchr(key_start, '>');
        const char *lt = strchr(key_start, '<');

        char key[64];
        memset(key, 0, sizeof(key));

        const char *ops[] = {neq, gte, lte, eq, gt, lt};
        const char *op_names[] = {"!=", ">=", "<=", "==", ">", "<"};
        const char *selected_op = NULL;
        const char *selected_name = NULL;

        for (int i = 0; i < 6; i++)
        {
            if (ops[i])
            {
                bool is_first = true;
                for (int j = 0; j < i; j++)
                {
                    if (ops[j] && ops[j] < ops[i])
                    {
                        is_first = false;
                        break;
                    }
                }
                if (is_first)
                {
                    selected_op = ops[i];
                    selected_name = op_names[i];
                    break;
                }
            }
        }

        if (!selected_op)
        {
            size_t klen = strlen(key_start);
            if (klen >= sizeof(key))
                return false;
            memcpy(key, key_start, klen);
            key[klen] = '\0';
            char *end = key + strlen(key) - 1;
            while (end > key && (*end == ' ' || *end == '\t'))
                *end-- = '\0';
            bool bv = false;
            IncenseStateGetBool(key, &bv);
            return bv;
        }

        size_t klen = (size_t)(selected_op - key_start);
        while (klen > 0 && (key_start[klen - 1] == ' ' || key_start[klen - 1] == '\t'))
            klen--;
        if (klen >= sizeof(key))
            return false;
        memcpy(key, key_start, klen);
        key[klen] = '\0';

        const char *rhs = selected_op + strlen(selected_name);
        while (*rhs == ' ' || *rhs == '\t')
            rhs++;

        IncenseStateEntry *e = state_find(key);
        if (!e)
            return false;

        if (strcmp(selected_name, "!=") == 0)
        {
            if (e->type == INCENSE_STATE_INT)
            {
                int v;
                IncenseStateGetInt(key, &v);
                return v != atoi(rhs);
            }
            if (e->type == INCENSE_STATE_BOOL)
            {
                bool v;
                IncenseStateGetBool(key, &v);
                return v != (strcmp(rhs, "true") == 0 || strcmp(rhs, "1") == 0);
            }
            if (e->type == INCENSE_STATE_FLOAT)
            {
                float v;
                IncenseStateGetFloat(key, &v);
                return v != strtof(rhs, NULL);
            }
            if (e->type == INCENSE_STATE_STRING)
            {
                char sv[256];
                IncenseStateGetString(key, sv, sizeof(sv));
                return strcmp(sv, rhs) != 0;
            }
            return false;
        }
        if (strcmp(selected_name, ">=") == 0)
        {
            if (e->type == INCENSE_STATE_INT)
            {
                int v;
                IncenseStateGetInt(key, &v);
                return v >= atoi(rhs);
            }
            if (e->type == INCENSE_STATE_FLOAT)
            {
                float v;
                IncenseStateGetFloat(key, &v);
                return v >= strtof(rhs, NULL);
            }
            return false;
        }
        if (strcmp(selected_name, "<=") == 0)
        {
            if (e->type == INCENSE_STATE_INT)
            {
                int v;
                IncenseStateGetInt(key, &v);
                return v <= atoi(rhs);
            }
            if (e->type == INCENSE_STATE_FLOAT)
            {
                float v;
                IncenseStateGetFloat(key, &v);
                return v <= strtof(rhs, NULL);
            }
            return false;
        }
        if (strcmp(selected_name, "==") == 0)
        {
            if (e->type == INCENSE_STATE_INT)
            {
                int v;
                IncenseStateGetInt(key, &v);
                return v == atoi(rhs);
            }
            if (e->type == INCENSE_STATE_BOOL)
            {
                bool v;
                IncenseStateGetBool(key, &v);
                return v == (strcmp(rhs, "true") == 0 || strcmp(rhs, "1") == 0);
            }
            if (e->type == INCENSE_STATE_FLOAT)
            {
                float v;
                IncenseStateGetFloat(key, &v);
                return v == strtof(rhs, NULL);
            }
            if (e->type == INCENSE_STATE_STRING)
            {
                char sv[256];
                IncenseStateGetString(key, sv, sizeof(sv));
                return strcmp(sv, rhs) == 0;
            }
            return false;
        }
        if (strcmp(selected_name, ">") == 0)
        {
            if (e->type == INCENSE_STATE_INT)
            {
                int v;
                IncenseStateGetInt(key, &v);
                return v > atoi(rhs);
            }
            if (e->type == INCENSE_STATE_FLOAT)
            {
                float v;
                IncenseStateGetFloat(key, &v);
                return v > strtof(rhs, NULL);
            }
            return false;
        }
        if (strcmp(selected_name, "<") == 0)
        {
            if (e->type == INCENSE_STATE_INT)
            {
                int v;
                IncenseStateGetInt(key, &v);
                return v < atoi(rhs);
            }
            if (e->type == INCENSE_STATE_FLOAT)
            {
                float v;
                IncenseStateGetFloat(key, &v);
                return v < strtof(rhs, NULL);
            }
            return false;
        }
        return false;
    }

    if (strcmp(cond, "true") == 0)
        return true;
    if (strcmp(cond, "false") == 0)
        return false;
    return false;
}

static void props_collect(IncenseNode *node, PropBag *bag)
{
    if (!bag)
        return;
    bag->count = 0;
    bag->node = node;
    if (!node)
        return;
    for (IncenseNode *cur = node->first_child; cur && bag->count < MAX_PROPS; cur = cur->next_sibling)
    {
        if (!cur || cur->type != INCENSE_PROPERTY)
            continue;
        if (!cur->name)
            continue;
        const char *v = cur->value;
        char *owned = NULL;
        if (v)
        {
            const char *embed_val = NULL;
            if (strncmp(v, "embed_", 6) == 0)
            {
                embed_val = embed_props_get(v + 6);
            }
            const char *src = embed_val ? embed_val : v;
            size_t len = strlen(src);
            if (len >= 2 && src[0] == '"' && src[len - 1] == '"')
            {
                owned = malloc(len - 1);
                if (owned)
                {
                    memcpy(owned, src + 1, len - 2);
                    owned[len - 2] = '\0';
                }
                else
                {
                    LOG_ERROR("Out of memory while parsing property value");
                    continue;
                }
            }
            else
            {
                owned = strdup(src);
                if (!owned)
                {
                    LOG_ERROR("Out of memory while parsing property value");
                    continue;
                }
            }
        }
        bag->items[bag->count].key = cur->name;
        bag->items[bag->count].value = owned;
        bag->count++;
    }
}

static inline const char *props_get(const PropBag *bag, const char *key)
{
    if (!bag || !key)
        return NULL;
    for (int i = 0; i < bag->count; i++)
    {
        if (bag->items[i].key && strcmp(bag->items[i].key, key) == 0)
        {
            const char *val = bag->items[i].value;
            if (val && strncmp(val, "embed_", 6) == 0)
            {
                const char *resolved = embed_props_get(val + 6);
                return resolved ? resolved : val;
            }
            return val;
        }
    }
    return NULL;
}

static void props_free(PropBag *bag)
{
    if (!bag)
        return;
    for (int i = 0; i < bag->count; i++)
    {
        free((void *)bag->items[i].value);
        bag->items[i].value = NULL;
    }
    bag->count = 0;
}

static int props_int(const PropBag *bag, const char *key, int def)
{
    const char *v = props_get(bag, key);
    if (!v || !v[0])
        return def;
    const char *check = v;
    if (strncmp(check, "state.", 6) == 0)
    {
        int out = def;
        IncenseStateGetInt(check + 6, &out);
        return out;
    }
    if (strncmp(check, "embed_", 6) == 0)
    {
        const char *resolved = embed_props_get(check + 6);
        if (resolved)
            check = resolved;
    }
    errno = 0;
    char *end;
    long val = strtol(check, &end, 10);
    if (end == check || *end != '\0')
    {
        ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is not a valid integer", key, check);
        return def;
    }
    if (errno == ERANGE || val > INT_MAX || val < INT_MIN)
    {
        ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is out of integer range", key, check);
        return def;
    }
    return (int)val;
}

static float props_float(const PropBag *bag, const char *key, float def)
{
    const char *v = props_get(bag, key);
    if (!v || !v[0])
        return def;
    const char *check = v;
    if (strncmp(check, "state.", 6) == 0)
    {
        float out = def;
        IncenseStateGetFloat(check + 6, &out);
        return out;
    }
    if (strncmp(check, "embed_", 6) == 0)
    {
        const char *resolved = embed_props_get(check + 6);
        if (resolved)
            check = resolved;
    }
    errno = 0;
    char *end;
    float val = strtof(check, &end);
    if (end == check || *end != '\0')
    {
        ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is not a valid float", key, check);
        return def;
    }
    if (!isfinite(val))
    {
        ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is not finite", key, check);
        return def;
    }
    return val;
}

static bool props_bool(const PropBag *bag, const char *key, bool def)
{
    const char *v = props_get(bag, key);
    if (!v || !v[0])
        return def;
    const char *check = v;
    if (strncmp(check, "state.", 6) == 0)
    {
        bool out = def;
        IncenseStateGetBool(check + 6, &out);
        return out;
    }
    if (strncmp(check, "embed_", 6) == 0)
    {
        const char *resolved = embed_props_get(check + 6);
        if (resolved)
            check = resolved;
    }
    if (check[0] == 't' || check[0] == 'T' || check[0] == '1')
        return true;
    if (check[0] == 'f' || check[0] == 'F' || check[0] == '0')
        return false;
    ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is not a valid boolean", key, check);
    return def;
}

static uint32_t props_color(const PropBag *bag, const char *key, uint32_t def)
{
    const char *v = props_get(bag, key);
    if (!v || !v[0])
        return def;
    const char *check = v;
    if (strncmp(check, "embed_", 6) == 0)
    {
        const char *resolved = embed_props_get(check + 6);
        if (resolved)
            check = resolved;
    }
    if (check[0] != '#')
    {
        ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is not a valid color", key, check);
        ERR_SUGGEST("Use #RRGGBB or #AARRGGBB format");
        return def;
    }
    errno = 0;
    char *end;
    unsigned long val = strtoul(check + 1, &end, 16);
    if (end == check + 1 || *end != '\0')
    {
        ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is not a valid hex color", key, check);
        return def;
    }
    if (errno == ERANGE)
    {
        ERR_SYNTAX_N_CTX(bag ? bag->node : NULL, key, "Property '%s' value '%s' is out of range for a color", key, check);
        return def;
    }
    return (uint32_t)val;
}

static char *props_str_dup(const PropBag *bag, const char *key, const char *def)
{
    const char *v = props_get(bag, key);
    if (v && strncmp(v, "state.", 6) == 0)
    {
        char sbuf[256];
        if (IncenseStateGetString(v + 6, sbuf, sizeof(sbuf)))
        {
            char *out = strdup(sbuf);
            if (!out)
                LOG_ERROR("Out of memory duplicating state property '%s'", safe_str(key));
            return out;
        }
    }
    if (v && strncmp(v, "embed_", 6) == 0)
    {
        const char *resolved = embed_props_get(v + 6);
        if (resolved)
        {
            char *out = strdup(resolved);
            if (!out)
                LOG_ERROR("Out of memory duplicating embed property '%s'", safe_str(key));
            return out;
        }
    }
    const char *src = v ? v : (def ? def : "");
    char *out = strdup(src);
    if (!out)
    {
        LOG_ERROR("Out of memory duplicating property '%s'", safe_str(key));
    }
    return out;
}

static int match_enum(IncenseNode *node, const PropBag *bag, const char *key, int def,
                      const char *const *names, const int *values, int count,
                      const char *what, const char *valid_list)
{
    if (!names || !values || count <= 0)
        return def;
    const char *v = props_get(bag, key);
    if (!v || !v[0])
        return def;
    for (int i = 0; i < count; i++)
    {
        if (names[i] && strcmp(v, names[i]) == 0)
            return values[i];
    }
    ERR_WARN_N_CTX(node, key, "Unknown %s '%s'", safe_str(what), v);
    ERR_SUGGEST("Valid values: %s", safe_str(valid_list));
    return def;
}
static int valid_prop_cmp(const void *a, const void *b)
{
    const char *const *pa = (const char *const *)a;
    const char *const *pb = (const char *const *)b;
    return strcmp(*pa, *pb);
}

static void validate_properties(IncenseNode *node, const PropBag *bag)
{
    if (!bag)
        return;
  /* bsearch below relies on this staying in strcmp order. */
  static const char *const valid[] = {
    "action", "anchor_height", "anchor_width", "anchor_x", "anchor_y", "animation",
    "animation_duration", "animation_easing", "animation_end_val", "animation_loop",
    "animation_start_val", "attribution", "auto_rotate", "autoplay", "badge", "bar_gap",
    "blur_radius", "border_color", "cam_far", "cam_far_plane", "cam_fov", "cam_near",
    "cam_near_plane", "cam_phi", "cam_radius", "cam_target_x", "cam_target_y",
    "cam_target_z", "cam_theta", "checked", "click_to_toggle", "color", "colors", "cols",
    "columns", "condition", "content_height", "content_width", "controls", "corner_radius",
    "count", "data", "day", "direction", "disabled", "dismiss_on_outside",
    "dismiss_on_scrim", "dot", "draggable", "duration", "end_angle", "error", "error_text",
    "expanded", "fab_icon", "fab_visible", "far", "far_plane", "fill_color",
    "fill_thickness", "font", "fov", "frame", "frame_color", "gap", "grid", "grid_color",
    "group", "header", "height", "hidden", "hour", "hover_lift", "hub", "hub_color",
    "hub_radius", "hub_thickness", "icon", "icon_color", "icon_size", "id",
    "indicator_color", "interactive", "label", "lat", "layout", "length", "light_x",
    "light_y", "light_z", "line", "line_color", "line_thickness", "lines", "lon", "loop",
    "major_length", "major_ticks", "max", "max_count", "max_length", "max_visible",
    "menu_icon", "message", "min", "minor_length", "minor_ticks", "minute", "mode", "model",
    "month", "multi_select", "muted", "near", "near_plane", "needle", "needle_color",
    "needle_thickness", "on_back", "on_change", "on_click", "on_dismiss", "on_refresh",
    "on_select", "on_submit", "on_swipe_left", "on_swipe_right", "open", "orientation",
    "pack", "pad_bottom", "pad_left", "pad_right", "pad_top", "parent", "password", "phi",
    "placeholder", "point_type", "points", "popup", "position", "prefix", "press_lift",
    "progress", "radius", "refreshing", "ring_inset", "route_width", "rows", "scale",
    "secondary", "selected", "series", "series_colors", "series_lines", "series_points",
    "series_thickness", "show", "show_back", "show_close", "size", "src", "start",
    "start_angle", "step", "style", "subtitle", "suffix", "supporting_text", "target_x",
    "target_y", "target_z", "text", "text_color", "theta", "thickness", "thicknesses",
    "threshold", "tick_color", "tick_thickness", "ticks", "tint", "title", "titlebar",
    "track_color", "track_thickness", "trailing_icon", "type", "value", "variant", "visible",
    "width", "wrap", "x", "x_data", "x_labels", "x_max", "x_min", "x_series", "y",
    "y_labels", "y_max", "y_min", "year", "z_index", "zoom",
    NULL};


    size_t valid_count = sizeof(valid) / sizeof(valid[0]);
    if (valid_count > 0)
        valid_count--;
    for (int i = 0; i < bag->count; i++)
    {
        if (!bag->items[i].key)
            continue;
        const char *key = bag->items[i].key;
        bool found = bsearch(&key, valid, valid_count, sizeof(valid[0]),
                             valid_prop_cmp) != NULL;
        if (!found)
        {
            ERR_WARN_N_CTX(node, bag->items[i].key, "Unknown property '%s' in widget '%s'", bag->items[i].key, node ? safe_str(node->name) : "?");
            ERR_SUGGEST("Check spelling or refer to documentation for valid properties");
        }
    }
}

static inline CallbackEntry *resolve_callback(IncenseNode *node, const PropBag *bag, const char *prop)
{
    const char *name = props_get(bag, prop);
    if (!name || !name[0])
        return NULL;
    CallbackEntry *entry = callback_find(name);
    if (!entry)
    {
        ERR_SEMANTIC_N(node, "Callback '%s' referenced by '%s' is not registered", name, safe_str(prop));
        ERR_SUGGEST("Call IncenseRegisterCallback() before loading UI");
    }
    return entry;
}

static inline AromaNode *resolve_parent(IncenseNode *node, AromaNode *sp, const BuildCtx *ctx)
{
    if (!node || !ctx)
        return sp;
    for (IncenseNode *cur = node->first_child; cur; cur = cur->next_sibling)
    {
        if (!cur || cur->type != INCENSE_PROPERTY || !cur->name || strcmp(cur->name, "parent") != 0)
            continue;
        if (!cur->value || !cur->value[0])
            return sp;
        AromaNode *override = registry_find(ctx->registry, cur->value);
        if (override)
            return override;
        ERR_SEMANTIC_N(node, "Parent '%s' not found in registry", cur->value);
        return sp;
    }
    return sp;
}

static AromaFont *resolve_font(const BuildCtx *ctx, const char *font_name)
{
    if (!ctx)
        return NULL;
    if (!font_name || !font_name[0])
        return ctx->default_font;
    AromaFont *f;
    if (ctx->font_registry && (f = font_registry_find(ctx->font_registry, font_name)))
        return f;
    if (s_global_font_registry && (f = font_registry_find(s_global_font_registry, font_name)))
        return f;
    LOG_WARNING("Font '%s' not found in registry, using default", font_name);
    return ctx->default_font;
}

static void apply_widget_animations(AromaNode *built, const PropBag *bag, IncenseNode *node)
{
    if (!built || !bag)
        return;
    const char *anim = props_get(bag, "animation");
    if (!anim || !anim[0])
    {
        if (props_bool(bag, "hidden", false))
            aroma_animation_start(built, AROMA_ANIM_FADE, 1.0f, 0.0f, 0);
        return;
    }
    static const char *const anim_names[] = {"fade", "slide_x", "slide_y", "scale_x", "scale_y"};
    static const int anim_values[] = {AROMA_ANIM_FADE, AROMA_ANIM_SLIDE_X, AROMA_ANIM_SLIDE_Y, AROMA_ANIM_SCALE_X, AROMA_ANIM_SCALE_Y};
    int type = match_enum(node, bag, "animation", -1, anim_names, anim_values, 5, "animation type", "fade, slide_x, slide_y, scale_x, scale_y");
    if (type == -1)
    {
        if (props_bool(bag, "hidden", false))
            aroma_animation_start(built, AROMA_ANIM_FADE, 1.0f, 0.0f, 0);
        return;
    }
    float duration = props_float(bag, "animation_duration", 300);
    if (duration < 0)
        duration = 0;
    float start_val = props_float(bag, "animation_start_val", 0);
    float end_val = props_float(bag, "animation_end_val", 0);
    if (type == AROMA_ANIM_SLIDE_X || type == AROMA_ANIM_SLIDE_Y ||
        type == AROMA_ANIM_SCALE_X || type == AROMA_ANIM_SCALE_Y)
    {
        AromaPlatformInterface *plat = aroma_get_platform_interface();
        if (plat && plat->android_get_density)
        {
            float dens = plat->android_get_density();
            if (dens > 0.0f)
            {


                start_val = roundf(start_val * dens);
                end_val = roundf(end_val * dens);
            }
        }
    }
    AromaAnimation *anim_obj = aroma_animation_start(built, (AromaAnimationType)type,
                                                     start_val, end_val, duration);
    if (anim_obj)
    {


        if (type == AROMA_ANIM_SLIDE_X || type == AROMA_ANIM_SLIDE_Y)
            anim_obj->parent_relative = true;
        const char *ease = props_get(bag, "animation_easing");
        if (ease && ease[0])
        {
            static const struct
            {
                const char *name;
                AromaEasingType e;
            } ease_map[] = {
                {"linear", AROMA_EASE_LINEAR}, {"ease_in", AROMA_EASE_IN_QUAD}, {"ease_out", AROMA_EASE_OUT_QUAD}, {"ease_in_out", AROMA_EASE_IN_OUT_QUAD}, {"ease_out_cubic", AROMA_EASE_OUT_CUBIC}, {"ease_out_back", AROMA_EASE_OUT_BACK}, {"ease_out_elastic", AROMA_EASE_OUT_ELASTIC}, {NULL, 0}};
            for (int i = 0; ease_map[i].name; i++)
            {
                if (strcmp(ease, ease_map[i].name) == 0)
                {
                    aroma_animation_set_easing(anim_obj, ease_map[i].e);
                    break;
                }
            }
        }
        {
            const char *loop_mode = props_get(bag, "animation_loop");
            if (loop_mode && (strcmp(loop_mode, "pingpong") == 0 ||
                              strcmp(loop_mode, "alternate") == 0))
                aroma_animation_set_loop_mode(anim_obj, AROMA_LOOP_PINGPONG);
            else if (props_bool(bag, "animation_loop", false))
                aroma_animation_set_loop(anim_obj, true);
        }
    }
    if (props_bool(bag, "hidden", false))
        aroma_animation_start(built, AROMA_ANIM_FADE, 1.0f, 0.0f, 0);
}

static inline void maybe_register(const PropBag *bag, AromaNode *built, BuildCtx *ctx)
{
    if (!built || !ctx || !ctx->registry || !bag)
        return;
    const char *id = props_get(bag, "id");
    if (id && id[0])
    {
        uint32_t slot = fnv1a(id) & (WR_HASH_SIZE - 1);
        int *prev_next = &ctx->registry->buckets[slot];
        int idx = *prev_next;
        while (idx >= 0 && idx < ctx->registry->count)
        {
            if (strcmp(ctx->registry->items[idx].id, id) == 0)
            {
                *prev_next = ctx->registry->items[idx].next;
                break;
            }
            prev_next = &ctx->registry->items[idx].next;
            idx = *prev_next;
        }
        registry_register(ctx->registry, id, built);
    }
}

static int collect_item_nodes(IncenseNode *node, const char *item_name, IncenseNode *out[], int max_out)
{
    int count = 0;
    if (!node || !item_name || !out || max_out <= 0)
        return 0;
    for (IncenseNode *cur = node->first_child; cur && count < max_out; cur = cur->next_sibling)
    {
        if (cur && cur->type == INCENSE_OBJECT && cur->name && strcmp(cur->name, item_name) == 0)
            out[count++] = cur;
    }
    if (!count)
        ERR_WARN_N(node, "No '%s' items found in widget '%s'", item_name, safe_str(node->name));
    return count;
}

static AromaNode *build_widget(IncenseNode *node, AromaNode *sp, BuildCtx *ctx);
typedef struct
{
    IncenseNode *node;
    AromaNode *parent;
    BuildCtx ctx;
    char condition[256];
    bool last_result;
} ConditionalState;

#define MAX_CONDITIONAL_STATES 64
static ConditionalState s_conditional_states[MAX_CONDITIONAL_STATES];
static int s_conditional_count = 0;

static void rebuild_conditional(ConditionalState *cs)
{
    if (!cs || !cs->parent || !cs->node)
        return;

    bool passes = eval_condition(cs->condition);
    if (passes == cs->last_result)
        return;
    cs->last_result = passes;

    AromaNode *parent = cs->parent;
    IncenseNode *node = cs->node;
    BuildCtx *ctx = &cs->ctx;

    for (IncenseNode *child = node->first_child; child; child = child->next_sibling)
    {
        if (!child || child->type != INCENSE_OBJECT || !child->name)
            continue;
        if (strcmp(child->name, "Then") == 0 && passes)
        {
            build_children(child, parent, ctx);
            aroma_node_invalidate_tree(parent);
            return;
        }
        if (strcmp(child->name, "Else") == 0 && !passes)
        {
            build_children(child, parent, ctx);
            aroma_node_invalidate_tree(parent);
            return;
        }
    }
}

static void on_conditional_state_change(const char *key, const IncenseStateEntry *entry, void *userdata)
{
    (void)key;
    (void)entry;
    ConditionalState *cs = (ConditionalState *)userdata;
    if (cs)
        rebuild_conditional(cs);
}

static void build_children(IncenseNode *node, AromaNode *parent, BuildCtx *ctx)
{
    if (!node || !ctx)
        return;
    for (IncenseNode *c = node->first_child; c; c = c->next_sibling)
    {
        if (!c)
            continue;
        if (c->type == INCENSE_OBJECT)
        {
            if (c->name && strcmp(c->name, "If") == 0)
            {
                PropBag cb;
                props_collect(c, &cb);
                const char *cond_str = props_get(&cb, "condition");
                bool passes = cond_str ? eval_condition(cond_str) : false;

                if (cond_str && s_conditional_count < MAX_CONDITIONAL_STATES)
                {
                    ConditionalState *cs = &s_conditional_states[s_conditional_count++];
                    memset(cs, 0, sizeof(*cs));
                    cs->node = c;
                    cs->parent = parent;
                    cs->ctx = *ctx;
                    strncpy(cs->condition, cond_str, sizeof(cs->condition) - 1);
                    cs->last_result = passes;

                    if (strncmp(cond_str, "state.", 6) == 0)
                    {
                        char key_copy[256];
                        strncpy(key_copy, cond_str, sizeof(key_copy) - 1);
                        key_copy[sizeof(key_copy) - 1] = '\0';
                        char *key_start = key_copy + 6;
                        char *op = strpbrk(key_start, "=!><");
                        if (op)
                            *op = '\0';
                        char *end = key_start + strlen(key_start) - 1;
                        while (end > key_start && (*end == ' ' || *end == '\t'))
                            *end-- = '\0';
                        IncenseStateAddObserver(key_start, on_conditional_state_change, cs);
                    }
                }

                props_free(&cb);
                if (passes)
                {
                    for (IncenseNode *child = c->first_child; child; child = child->next_sibling)
                        if (child && child->type == INCENSE_OBJECT && child->name && strcmp(child->name, "Then") == 0)
                            build_children(child, parent, ctx);
                }
                else
                {
                    for (IncenseNode *child = c->first_child; child; child = child->next_sibling)
                        if (child && child->type == INCENSE_OBJECT && child->name && strcmp(child->name, "Else") == 0)
                            build_children(child, parent, ctx);
                }
            }
            else
            {
                build_widget(c, parent, ctx);
            }
        }
    }
}

static bool bridge_bool_ptr(AromaNode *node, void *ud)
{
    CallbackEntry *e = ud;
    if (!e || !e->fn)
        return false;
    if (e->type == INCENSE_CALLBACK_BOOL_PTR)
        return ((bool (*)(AromaNode *, void *))e->fn)(node, e->userdata);
    if (e->type == INCENSE_CALLBACK_VOID_PTR) {
        ((void (*)(void *))e->fn)(e->userdata);
        return true;
    }
    return false;
}

static void bridge_void_ptr(void *ud)
{
    CallbackEntry *e = ud;
    if (e && e->fn && e->type == INCENSE_CALLBACK_VOID_PTR)
        ((void (*)(void *))e->fn)(e->userdata);
}

static void bridge_dropdown_change(int index, const char *option, void *ud)
{
    CallbackEntry *e = ud;
    if (e && e->fn && e->type == INCENSE_CALLBACK_INT_STRING_PTR)
        ((void (*)(int, const char *, void *))e->fn)(index, option, e->userdata);
}

static void bridge_checkbox_change(bool checked, void *ud)
{
    CallbackEntry *e = ud;
    if (e && e->fn && e->type == INCENSE_CALLBACK_BOOL_BOOL_PTR)
        ((void (*)(bool, void *))e->fn)(checked, e->userdata);
}

static bool bridge_textbox_change(AromaNode *node, const char *text, void *ud)
{
    CallbackEntry *e = ud;
    return (e && e->fn && e->type == INCENSE_CALLBACK_NODE_STRING_PTR) ? ((bool (*)(AromaNode *, const char *, void *))e->fn)(node, text, e->userdata) : false;
}

static void bridge_listview_select(int index, void *ud)
{
    CallbackEntry *e = ud;
    if (e && e->fn && e->type == INCENSE_CALLBACK_INT_PTR)
        ((void (*)(int, void *))e->fn)(index, e->userdata);
}

static void bridge_node_int(AromaNode *node, int index, void *ud)
{
    CallbackEntry *e = ud;
    if (e && e->fn && e->type == INCENSE_CALLBACK_NODE_INT_PTR)
        ((void (*)(AromaNode *, int, void *))e->fn)(node, index, e->userdata);
}

static void bridge_search_select(AromaNode *node, int index, const char *text,
                                 void *ud)
{
    CallbackEntry *e = ud;
    if (!e || !e->fn)
        return;
    if (e->type == INCENSE_CALLBACK_NODE_INT_STRING_PTR)
        ((void (*)(AromaNode *, int, const char *, void *))e->fn)(
            node, index, text, e->userdata);
    else if (e->type == INCENSE_CALLBACK_NODE_INT_PTR)
        ((void (*)(AromaNode *, int, void *))e->fn)(node, index, e->userdata);
    else if (e->type == INCENSE_CALLBACK_INT_STRING_PTR)
        ((void (*)(int, const char *, void *))e->fn)(index, text, e->userdata);
    else if (e->type == INCENSE_CALLBACK_VOID_PTR)
        ((void (*)(void *))e->fn)(e->userdata);
}

static void bridge_date_change(AromaNode *node, int year, int month, int day,
                               void *ud)
{
    CallbackEntry *e = ud;
    if (!e || !e->fn)
        return;
    if (e->type == INCENSE_CALLBACK_DATE_PTR)
        ((void (*)(int, int, int, void *))e->fn)(year, month, day,
                                                 e->userdata);
    else if (e->type == INCENSE_CALLBACK_VOID_PTR)
        ((void (*)(void *))e->fn)(e->userdata);
    else if (e->type == INCENSE_CALLBACK_NODE_INT_PTR)
        ((void (*)(AromaNode *, int, void *))e->fn)(node, day, e->userdata);
}

static void bridge_time_change(AromaNode *node, int hour, int minute,
                               void *ud)
{
    CallbackEntry *e = ud;
    if (!e || !e->fn)
        return;
    if (e->type == INCENSE_CALLBACK_TIME_PTR)
        ((void (*)(int, int, void *))e->fn)(hour, minute, e->userdata);
    else if (e->type == INCENSE_CALLBACK_VOID_PTR)
        ((void (*)(void *))e->fn)(e->userdata);
    else if (e->type == INCENSE_CALLBACK_NODE_INT_PTR)
        ((void (*)(AromaNode *, int, void *))e->fn)(node, hour * 60 + minute,
                                                    e->userdata);
}

static void bridge_stepper_change(AromaNode *node, int value, void *ud)
{
    CallbackEntry *e = ud;
    if (!e || !e->fn)
        return;
    if (e->type == INCENSE_CALLBACK_NODE_INT_PTR)
        ((void (*)(AromaNode *, int, void *))e->fn)(node, value, e->userdata);
    else if (e->type == INCENSE_CALLBACK_INT_PTR)
        ((void (*)(int, void *))e->fn)(value, e->userdata);
    else if (e->type == INCENSE_CALLBACK_VOID_PTR)
        ((void (*)(void *))e->fn)(e->userdata);
}

#define WIDGET_PREAMBLE(node, sp, ctx)                       \
    PropBag bag;                                             \
    props_collect((node), &bag);                             \
    validate_properties((node), &bag);                       \
    AromaNode *parent = resolve_parent((node), (sp), (ctx)); \
    const char *_font_name = props_get(&bag, "font");        \
    AromaFont *_widget_font = _font_name ? resolve_font((ctx), _font_name) : ((ctx) ? (ctx)->default_font : NULL)

#define WIDGET_POSTAMBLE(built, bag, node, ctx)              \
    do                                                       \
    {                                                        \
        if (built)                                           \
        {                                                    \
            if (node)                                        \
                (node)->id = (built)->node_id;               \
            int _zi = props_int(&(bag), "z_index", 0);       \
            if (_zi)                                         \
                aroma_node_set_z_index((built), _zi);        \
            int _vis = props_int(&(bag), "visible", -1);     \
            if (_vis >= 0)                                   \
                aroma_node_set_hidden((built), (_vis) == 0); \
        }                                                    \
        else                                                 \
            ERR_SYNTAX_N((node), "Failed to create widget"); \
        apply_widget_animations((built), &(bag), (node));    \
        maybe_register(&(bag), (built), (ctx));              \
        build_children((node), (built), (ctx));              \
        props_free(&(bag));                                  \
    } while (0);                                             \
    return (built)

static AromaNode *build_button(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
    char pack_buf[ICON_PACK_NAME_MAX];
    const char *pack = clean_pack_name(props_get(&bag, "pack"), pack_buf, sizeof(pack_buf));
    char *text = props_str_dup(&bag, "text", "Button");
    static const char *const type_names[] = {"filled", "tonal", "outlined", "text", "elevated"};
    static const int type_values[] = {BUTTON_TYPE_FILLED, BUTTON_TYPE_TONAL, BUTTON_TYPE_OUTLINED, BUTTON_TYPE_TEXT, BUTTON_TYPE_ELEVATED};
    AromaButtonType btn_type = (AromaButtonType)match_enum(node, &bag, "type", BUTTON_TYPE_FILLED, type_names, type_values, 5, "button type", "filled, tonal, outlined, text, elevated");
    AromaNode *built = NULL;
    if (text)
    {
        built = aroma_ui_button(parent, text, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                props_int(&bag, "width", 120), props_int(&bag, "height", 40), on_click ? bridge_bool_ptr : NULL, on_click, _widget_font);
        if (built)
        {
            aroma_button_set_type(built, btn_type);
            const char *size_prop = props_get(&bag, "size");
            if (size_prop)
            {
                AromaFont *sized = resolve_size_font(props_int(&bag, "size", 0));
                if (sized)
                    aroma_button_set_font(built, sized);
                else
                    LOG_WARNING("No font registered for size %d (Button '%s'); register it with IncenseRegisterFontSize",
                                props_int(&bag, "size", 0), text);
            }
            const char *ir = props_get(&bag, "icon");
            if (ir && ir[0])
            {
                const char *resolved = resolve_icon_for_pack(pack, ir);
                AromaFont *icon_font = ctx->icon_font ? ctx->icon_font : _widget_font;
                /* The button draws its icon at 0.6 * height. Bind a face
                   rasterized near that size so the glyph renders at ~1x; the
                   old path always scaled one fixed face, which blurs the icon
                   for any taller button. An explicit icon_size: still wins. */
                const char *icon_size_prop = props_get(&bag, "icon_size");
                int want_icon_px = 0;
                if (icon_size_prop)
                    want_icon_px = props_int(&bag, "icon_size", 0);
                else if (props_get(&bag, "height"))
                    want_icon_px = (int)((float)props_int(&bag, "height", 0) * 0.6f + 0.5f);
                if (want_icon_px > 0)
                {
                    AromaFont *sized_icon = resolve_icon_size_font_nearest_for_pack(pack, want_icon_px, NULL);
                    if (sized_icon)
                        icon_font = sized_icon;
                    else if (icon_size_prop)
                        LOG_WARNING("No icon font registered near size %d for pack '%s' (Button '%s'); register it with IncenseRegisterIconPackFontSize",
                                    want_icon_px, pack, text);
                }
                aroma_button_set_icon(built, resolved ? resolved : ir, icon_font);
            }

            /* Explicit colours override the theme, matching Card and
             * IconButton.  Derived hover/pressed shades keep the button's
             * own state feedback. */
            if (props_get(&bag, "color"))
            {
                uint32_t idle = props_color(&bag, "color", 0x00000000);
                uint32_t text_col = props_color(&bag, "text_color", 0xFFFFFFFF);
                uint32_t hover = aroma_color_adjust(idle, 0.08f);
                uint32_t pressed = aroma_color_adjust(idle, -0.12f);
                aroma_button_set_colors(built, idle, hover, pressed, text_col);
            }


            if (props_get(&bag, "width") || props_get(&bag, "height"))
            {
                AromaRect *br = aroma_node_get_rect(built);
                if (br)
                {
                    if (props_get(&bag, "width"))
                        br->width = AROMA_DP_I(props_int(&bag, "width", 120));
                    if (props_get(&bag, "height"))
                        br->height = AROMA_DP_I(props_int(&bag, "height", 40));
                    if (br->width < 1)
                        br->width = 1;
                    if (br->height < 1)
                        br->height = 1;
                }
            }
        }
    }
    free(text);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_label(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *text = props_str_dup(&bag, "text", "");
    static const char *const style_names[] = {"large", "medium", "small"};
    static const int style_values[] = {LABEL_STYLE_LABEL_LARGE, LABEL_STYLE_LABEL_MEDIUM, LABEL_STYLE_LABEL_SMALL};
    AromaLabelStyle style = (AromaLabelStyle)match_enum(node, &bag, "style", LABEL_STYLE_LABEL_LARGE, style_names, style_values, 3, "label style", "large, medium, small");

    AromaNode *built = NULL;
    if (text)
        built = aroma_ui_label(parent, text, props_int(&bag, "x", 0), props_int(&bag, "y", 0), style, _widget_font);
    if (built)
    {
        const char *cs = props_get(&bag, "color");
        if (cs)
            aroma_label_set_color(built, props_color(&bag, "color", 0x000000FF));

        /* Prefer a face rasterized at the requested pixel size over scaling one
           face: `size:` wins, otherwise the style ladder (small/medium/large)
           resolves to the registered 16/18/20 px faces when available. */
        const char *size_prop = props_get(&bag, "size");
        int want_px = size_prop ? props_int(&bag, "size", 0)
                                : label_style_size_px(style, _widget_font);
        AromaFont *sized = resolve_size_font(want_px);
        if (sized)
        {
            aroma_label_set_style(built, LABEL_STYLE_LABEL_LARGE);
            aroma_label_set_font(built, sized);
        }
        else if (size_prop)
            LOG_WARNING("No font registered for size %d (Label \"%s\"); register it with IncenseRegisterFontSize",
                        want_px, text);
    }
    free(text);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_container(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const layout_names[] = {"flex", "grid"};
    static const int layout_values[] = {AROMA_LAYOUT_MODE_FLEX, AROMA_LAYOUT_MODE_GRID};
    AromaLayoutMode layout = (AromaLayoutMode)match_enum(node, &bag, "layout", AROMA_LAYOUT_MODE_NONE, layout_names, layout_values, 2, "layout", "flex, grid");
    static const char *const dir_names[] = {"row", "column"};
    static const int dir_values[] = {AROMA_FLEX_ROW, AROMA_FLEX_COLUMN};
    AromaFlexDirection dir = (AromaFlexDirection)match_enum(node, &bag, "direction", AROMA_FLEX_COLUMN, dir_names, dir_values, 2, "direction", "row, column");
    AromaNode *built = aroma_ui_container(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                          props_int(&bag, "width", 200), props_int(&bag, "height", 200), layout, dir, AROMA_JUSTIFY_START, AROMA_ALIGN_START);
    if (built) {
        if (props_get(&bag, "gap"))
            aroma_node_set_gap(built, props_int(&bag, "gap", 0));
        if (layout == AROMA_LAYOUT_MODE_GRID) {
            if (props_get(&bag, "cols"))
                aroma_node_set_grid_cols(built, props_int(&bag, "cols", 1));
            if (props_get(&bag, "rows"))
                aroma_node_set_grid_rows(built, props_int(&bag, "rows", 1));
        }
        CallbackEntry *swl = resolve_callback(node, &bag, "on_swipe_left");
        if (swl)
            aroma_container_set_on_swipe_left(built, bridge_void_ptr, swl);
        CallbackEntry *swr = resolve_callback(node, &bag, "on_swipe_right");
        if (swr)
            aroma_container_set_on_swipe_right(built, bridge_void_ptr, swr);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_scrollview(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const dir_names[] = {"vertical", "horizontal", "both"};
    static const int dir_values[] = {AROMA_SCROLL_VERTICAL, AROMA_SCROLL_HORIZONTAL, AROMA_SCROLL_BOTH};
    AromaScrollDirection dir = (AromaScrollDirection)match_enum(node, &bag, "direction", AROMA_SCROLL_VERTICAL, dir_names, dir_values, 3, "scroll direction", "vertical, horizontal, both");
    AromaNode *built = aroma_container_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                              props_int(&bag, "width", 200), props_int(&bag, "height", 200));
    if (!built)
    {
        ERR_SYNTAX_N(node, "Failed to create ScrollView");
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    aroma_container_set_scrollable(built, true);
    aroma_container_set_scroll_direction(built, dir);
    {
        CallbackEntry *swl = resolve_callback(node, &bag, "on_swipe_left");
        if (swl)
            aroma_container_set_on_swipe_left(built, bridge_void_ptr, swl);
        CallbackEntry *swr = resolve_callback(node, &bag, "on_swipe_right");
        if (swr)
            aroma_container_set_on_swipe_right(built, bridge_void_ptr, swr);
    }
    int vis = props_int(&bag, "visible", -1);
    if (vis == 0)
        aroma_node_set_hidden(built, true);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    int explicit_content_width = props_int(&bag, "content_width", 0);
    int explicit_content_height = props_int(&bag, "content_height", 0);
    if (explicit_content_width > 0 || explicit_content_height > 0)
    {
        AromaRect *viewport = aroma_node_get_rect(built);
        if (viewport)
        {
            if (explicit_content_width <= 0)
                explicit_content_width = viewport->width;
            if (explicit_content_height <= 0)
                explicit_content_height = viewport->height;
            aroma_container_set_content_size(built,
                                              AROMA_DP_I(explicit_content_width),
                                              AROMA_DP_I(explicit_content_height));
        }
    }
    props_free(&bag);
    return built;
}

static AromaNode *build_checkbox(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    char *label = props_str_dup(&bag, "label", "");
    AromaNode *built = NULL;
    if (label)
    {
        built = aroma_ui_checkbox(parent, label, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                  props_int(&bag, "width", 160), props_int(&bag, "height", 32), on_change ? bridge_checkbox_change : NULL, on_change, _widget_font);
        if (built && props_bool(&bag, "checked", false))
            aroma_checkbox_set_checked(built, true);
    }
    free(label);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_switch(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    AromaNode *built = aroma_ui_switch(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                       props_int(&bag, "width", 56), props_int(&bag, "height", 28), props_bool(&bag, "value", false),
                                       on_change ? bridge_bool_ptr : NULL, on_change);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_slider(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    int mn = props_int(&bag, "min", 0), mx = props_int(&bag, "max", 100), val = props_int(&bag, "value", 0);
    if (mn >= mx)
    {
        ERR_SYNTAX_N(node, "Slider min (%d) >= max (%d)", mn, mx);
        mn = 0;
        mx = 100;
    }
    if (val < mn)
        val = mn;
    else if (val > mx)
        val = mx;
    AromaNode *built = aroma_ui_slider(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                       props_int(&bag, "width", 200), props_int(&bag, "height", 24), mn, mx, val, on_change ? bridge_bool_ptr : NULL, on_change);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_textbox(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *cb = resolve_callback(node, &bag, "on_change");
    if (!cb)
        cb = resolve_callback(node, &bag, "on_submit");
    char *ph = props_str_dup(&bag, "placeholder", "");
    AromaNode *built = NULL;
    if (ph)
    {
        built = aroma_ui_textbox(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                 props_int(&bag, "width", 200), props_int(&bag, "height", 36), ph, cb ? bridge_textbox_change : NULL, cb, _widget_font);
        if (built)
            aroma_textbox_set_icon_font(built, ctx->icon_font ? ctx->icon_font : _widget_font);
    }
    free(ph);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_progressbar(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    float prog = props_float(&bag, "value", 0.0f);
    if (prog < 0.0f)
        prog = 0.0f;
    else if (prog > 1.0f)
        prog = 1.0f;
    static const char *const type_names[] = {"determinate", "indeterminate"};
    static const int type_values[] = {PROGRESS_TYPE_DETERMINATE, PROGRESS_TYPE_INDETERMINATE};
    AromaProgressType type = (AromaProgressType)match_enum(node, &bag, "type", PROGRESS_TYPE_DETERMINATE, type_names, type_values, 2, "progress type", "determinate, indeterminate");
    AromaNode *built = aroma_ui_progressbar(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                            props_int(&bag, "width", 200), props_int(&bag, "height", 8), type, prog);
    if (built && (props_get(&bag, "track_color") || props_get(&bag, "indicator_color"))) {
        AromaTheme theme = aroma_theme_get_global();
        uint32_t track = props_color(&bag, "track_color",
                                     aroma_color_blend(theme.colors.surface, theme.colors.border, 0.5f));
        uint32_t indicator = props_color(&bag, "indicator_color", theme.colors.primary);
        aroma_progressbar_set_colors(built, track, indicator);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_divider(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    int length = props_int(&bag, "length", 100);
    if (length <= 0)
        length = 100;
    static const char *const orient_names[] = {"horizontal", "vertical"};
    static const int orient_values[] = {DIVIDER_ORIENTATION_HORIZONTAL, DIVIDER_ORIENTATION_VERTICAL};
    AromaDividerOrientation orient = (AromaDividerOrientation)match_enum(node, &bag, "orientation", DIVIDER_ORIENTATION_HORIZONTAL, orient_names, orient_values, 2, "divider orientation", "horizontal, vertical");
    AromaNode *built = aroma_ui_divider(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0), length, orient);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_card(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const type_names[] = {"elevated", "outlined", "filled", "glass"};
    static const int type_values[] = {CARD_TYPE_ELEVATED, CARD_TYPE_OUTLINED, CARD_TYPE_FILLED, CARD_TYPE_GLASS};
    AromaCardType type = (AromaCardType)match_enum(node, &bag, "type", CARD_TYPE_ELEVATED, type_names, type_values, 4, "card type", "elevated, outlined, filled, glass");
    AromaNode *built = aroma_ui_card(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                     props_int(&bag, "width", 200), props_int(&bag, "height", 120), type);
    if (built) {
        /* Explicit fill/border opt out of the theme palette. A lone `color`
           also paints the border (flat chip/dot), while `border_color` can
           outline the theme surface. */
        const char *cs = props_get(&bag, "color");
        const char *bs = props_get(&bag, "border_color");
        if (cs || bs) {
            AromaTheme theme = aroma_theme_get_global();
            uint32_t bg = cs ? props_color(&bag, "color", theme.colors.surface)
                             : theme.colors.surface;
            uint32_t border = bs ? props_color(&bag, "border_color", bg) : bg;
            aroma_card_set_colors(built, bg, border);
        }
        if (props_get(&bag, "blur_radius")) {
            aroma_card_set_backdrop_blur(built, props_float(&bag, "blur_radius", 14.0f));
        }
        if (props_get(&bag, "corner_radius")) {
            aroma_card_set_corner_radius(built, props_float(&bag, "corner_radius", -1.0f));
        }
        /* Opt-in hover/press feedback: the card lightens under the pointer
           and darkens while held. */
        if (props_bool(&bag, "interactive", false)) {
            float hover = 0.06f, press = -0.10f;
            const char *hs = props_get(&bag, "hover_lift");
            const char *ps = props_get(&bag, "press_lift");
            if (hs) hover = props_float(&bag, "hover_lift", hover);
            if (ps) press = props_float(&bag, "press_lift", press);
            aroma_card_set_states(built, hover, press);
        }
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}


static AromaNode *build_iconbutton(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
    char pack_buf[ICON_PACK_NAME_MAX];
    const char *pack = clean_pack_name(props_get(&bag, "pack"), pack_buf, sizeof(pack_buf));
    const char *ir = props_get(&bag, "icon");
    const char *resolved = ir ? resolve_icon_for_pack(pack, ir) : "";
    char *icon = strdup(resolved ? resolved : "");
    static const char *const variant_names[] = {"standard", "filled", "tonal", "outlined"};
    static const int variant_values[] = {ICON_BUTTON_STANDARD, ICON_BUTTON_FILLED, ICON_BUTTON_TONAL, ICON_BUTTON_OUTLINED};
    AromaIconButtonVariant variant = (AromaIconButtonVariant)match_enum(node, &bag, "variant", ICON_BUTTON_STANDARD, variant_names, variant_values, 4, "icon button variant", "standard, filled, tonal, outlined");
    AromaNode *built = NULL;
    if (icon)
    {
        int btn_size = props_int(&bag, "size", 40);
        int btn_w = props_int(&bag, "width", btn_size);
        int btn_h = props_int(&bag, "height", btn_size);
        if (btn_w < 1)
            btn_w = 1;
        if (btn_h < 1)
            btn_h = 1;
        AromaFont *icon_font = ctx->icon_font ? ctx->icon_font : _widget_font;
        const char *icon_size_prop = props_get(&bag, "icon_size");
        if (icon_size_prop)
        {
            int want_icon_px = props_int(&bag, "icon_size", 0);
            AromaFont *sized_icon = resolve_icon_size_font_for_pack(pack, want_icon_px);
            if (!sized_icon && pack && strcasecmp(pack, "material") != 0)
                sized_icon = resolve_icon_size_font_nearest_for_pack(pack, want_icon_px, NULL);
            if (sized_icon)
                icon_font = sized_icon;
            else
                LOG_WARNING("No icon font registered for size %d for pack '%s' (IconButton '%s'); register it with IncenseRegisterIconPackFontSize",
                            want_icon_px, pack, icon);
        }
        built = aroma_ui_iconbutton(parent, icon, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                    btn_size, variant, on_click ? bridge_void_ptr : NULL, on_click,
                                    icon_font);
        if (built)
        {
            if (btn_w != btn_size || btn_h != btn_size)
                aroma_iconbutton_set_size(built, btn_w, btn_h);
            if (props_get(&bag, "color") || props_get(&bag, "icon_color"))
                aroma_iconbutton_set_colors(built, props_color(&bag, "color", 0x00000000),
                                                  props_color(&bag, "icon_color", 0xFFFFFFFF));
        }
    }
    free(icon);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_icon(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char pack_buf[ICON_PACK_NAME_MAX];
    const char *pack = clean_pack_name(props_get(&bag, "pack"), pack_buf, sizeof(pack_buf));
    AromaNode *built = aroma_icon_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0), props_int(&bag, "size", 24));
    if (built)
    {
        if (node)
            node->id = built->node_id;
        int icon_size = props_int(&bag, "size", 24);
        const char *icon_size_prop = props_get(&bag, "icon_size");
        if (icon_size_prop)
            icon_size = props_int(&bag, "icon_size", icon_size);
        AromaFont *icon_font = ctx->icon_font ? ctx->icon_font : _widget_font;
        AromaFont *sized_icon = resolve_icon_size_font_for_pack(pack, icon_size);
        if (!sized_icon && pack && strcasecmp(pack, "material") != 0)
            sized_icon = resolve_icon_size_font_nearest_for_pack(pack, icon_size, NULL);
        if (sized_icon)
            icon_font = sized_icon;
        const char *tr = props_get(&bag, "text"), *sr = props_get(&bag, "src");
        if (tr)
        {
            const char *resolved = resolve_icon_for_pack(pack, tr);
            char *td = strdup(resolved ? resolved : tr);
            if (td)
            {
                aroma_icon_set_text(built, td, icon_font);
                free(td);
            }
            else
            {
                LOG_ERROR("Out of memory resolving icon text");
            }
        }
        else if (sr && sr[0])
        {
            aroma_icon_set_image(built, (char *)sr);
        }
        else
        {
            ERR_WARN_N(node, "Icon has neither 'text' nor 'src'");
            ERR_SUGGEST("Add either 'text' (icon name) or 'src' (image path)");
        }
        const char *cs = props_get(&bag, "color");
        if (cs)
            aroma_icon_set_color(built, props_color(&bag, "color", 0x000000FF));
        int zi = props_int(&bag, "z_index", 0);
        if (zi)
            aroma_node_set_z_index(built, zi);
    }
    else
    {
        ERR_SYNTAX_N(node, "Failed to create Icon widget");
    }
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}static AromaNode *build_snackbar(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;

    WIDGET_PREAMBLE(node, sp, ctx);

    int dur = props_int(&bag, "duration", 4000);
    if (dur <= 0)
        dur = 4000;

    char *msg = props_str_dup(&bag, "message", "");
    AromaNode *built = NULL;

    if (msg && msg[0])
    {
        built = aroma_snackbar_create(parent, msg, dur);

        if (built)
        {
            if (node)
                node->id = built->node_id;

            aroma_snackbar_set_font(built, _widget_font);

            /* Optional theme overrides; unset slots follow the global theme. */
            const char *cs = props_get(&bag, "color");
            const char *ts = props_get(&bag, "text_color");
            if (cs || ts)
            {
                aroma_snackbar_set_colors(built,
                                          cs ? props_color(&bag, "color", 0) : 0,
                                          ts ? props_color(&bag, "text_color", 0) : 0);
            }
            if (props_get(&bag, "corner_radius"))
            {
                aroma_snackbar_set_corner_radius(built, props_float(&bag, "corner_radius", -1.0f));
            }

            /* Taps: action fires on_click, plain toasts dismiss on tap. */
            aroma_snackbar_setup_events(built, NULL, NULL);

            const char *action_text = props_get(&bag, "action");
            if (action_text && action_text[0])
            {
                CallbackEntry *on_action = resolve_callback(node, &bag, "on_click");
                aroma_snackbar_set_action(built, action_text,
                                          on_action ? bridge_void_ptr : NULL,
                                          on_action);
            }


        int zi = props_int(&bag, "z_index", 0);
        if (zi)
            aroma_node_set_z_index(built, zi);

        maybe_register(&bag, built, ctx);
        build_children(node, built, ctx);

        apply_widget_animations(built, &bag, node);

        bool should_show = props_bool(&bag, "show", true);
        if (should_show)
        {
            aroma_snackbar_show(built);
        }
        }
        else
        {
            ERR_SYNTAX_N(node, "Failed to create Snackbar widget");
        }
    }
    else
    {
        ERR_WARN_N(node, "Snackbar requires a 'message' property");
        ERR_SUGGEST("Add 'message' property with snackbar text");
    }

    free(msg);
    props_free(&bag);
    return built;
}
static AromaNode *build_listview(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_select = resolve_callback(node, &bag, "on_select");
    AromaNode *built = aroma_ui_listview(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                         props_int(&bag, "width", 200), props_int(&bag, "height", 300), on_select ? bridge_listview_select : NULL, on_select, _widget_font);
    if (!built)
    {
        ERR_SYNTAX_N(node, "Failed to create ListView");
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    for (IncenseNode *cur = node->first_child; cur; cur = cur->next_sibling)
    {
        if (!cur || cur->type != INCENSE_OBJECT || !cur->name)
            continue;
        if (strcmp(cur->name, "ListItem") == 0)
        {
            PropBag ib;
            props_collect(cur, &ib);
            char *text = props_str_dup(&ib, "text", "");
            char *secondary = props_str_dup(&ib, "secondary", "");
            const char *icon_name = props_get(&ib, "icon");
            char *icon_code = NULL;
            if (icon_name && icon_name[0])
            {
                const char *resolved = resolve_icon(icon_name);
                icon_code = strdup(resolved ? resolved : "");
            }
            if (text && text[0])
            {
                if (icon_code && icon_code[0])
                    aroma_listview_add_item_with_icon(built, text, secondary, icon_code, NULL);
                else
                    aroma_listview_add_item(built, text, secondary, NULL);
            }
            free(text);
            free(secondary);
            free(icon_code);
            props_free(&ib);
        }
        else if (strcmp(cur->name, "Header") == 0)
        {
            PropBag hb;
            props_collect(cur, &hb);
            char *text = props_str_dup(&hb, "text", "");
            if (text && text[0])
                aroma_listview_add_header(built, text);
            free(text);
            props_free(&hb);
        }
        else if (strcmp(cur->name, "Separator") == 0)
        {
            aroma_listview_add_separator(built);
        }
    }
    aroma_listview_set_font(built, _widget_font);
    if (ctx->icon_font)
        aroma_listview_set_icon_font(built, ctx->icon_font);
    aroma_listview_set_bottom_padding(
        built, AROMA_DP_I(props_int(&bag, "bottom_padding", 0)));
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    int vis = props_int(&bag, "visible", -1);
    if (vis == 0) {
        aroma_node_set_hidden(built, true);
        if (built->parent_node)
            aroma_node_set_hidden(built->parent_node, true);
    } else if (vis == 1) {
        aroma_node_set_hidden(built, false);
        if (built->parent_node)
            aroma_node_set_hidden(built->parent_node, false);
    }
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_dialog(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *title = props_str_dup(&bag, "title", "Dialog");
    char *msg = props_str_dup(&bag, "message", "");
    static const char *const type_names[] = {"basic", "fullscreen"};
    static const int type_values[] = {DIALOG_TYPE_BASIC, DIALOG_TYPE_FULL_SCREEN};
    AromaDialogType type = (AromaDialogType)match_enum(node, &bag, "type", DIALOG_TYPE_BASIC, type_names, type_values, 2, "dialog type", "basic, fullscreen");
    AromaNode *built = NULL;
    if (title && msg)
    {
        built = aroma_ui_dialog(parent, title, msg, props_int(&bag, "width", 320), props_int(&bag, "height", 200), type, _widget_font);
        if (built)
        {


            if (node)
            {
                for (IncenseNode *cur = node->first_child; cur; cur = cur->next_sibling)
                {
                    if (!cur || cur->type != INCENSE_OBJECT || !cur->name)
                        continue;
                    if (strcmp(cur->name, "DialogAction") != 0 && strcmp(cur->name, "Action") != 0)
                        continue;
                    PropBag ab;
                    props_collect(cur, &ab);
                    char *label = props_str_dup(&ab, "text", NULL);
                    if (!label || !label[0])
                    {
                        free(label);
                        label = props_str_dup(&ab, "label", "");
                    }
                    CallbackEntry *oc = resolve_callback(cur, &ab, "on_click");
                    if (label && label[0])
                        aroma_dialog_add_action(built, label, oc ? bridge_void_ptr : NULL, oc);
                    free(label);
                    props_free(&ab);
                }
            }
            aroma_dialog_show(built);
        }
    }
    free(title);
    free(msg);
    if (built)
    {
        if (node)
            node->id = built->node_id;
        int _zi = props_int(&bag, "z_index", 0);
        if (_zi)
            aroma_node_set_z_index(built, _zi);
        int _vis = props_int(&bag, "visible", -1);
        if (_vis == 0)
            aroma_dialog_hide(built);
        apply_widget_animations(built, &bag, node);
        maybe_register(&bag, built, ctx);


        AromaNode *content = aroma_dialog_get_content_area(built);
        build_children(node, content ? content : built, ctx);
        props_free(&bag);
        return built;
    }
    ERR_SYNTAX_N(node, "Failed to create widget");
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_image(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *path = props_str_dup(&bag, "src", "");
    AromaNode *built = NULL;
    if (path)
    {
        built = aroma_ui_image(parent, path, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                               props_int(&bag, "width", 100), props_int(&bag, "height", 100));
        if (built) {
            float cr = props_float(&bag, "corner_radius", -1.0f);
            if (cr < 0.0f)
                cr = props_float(&bag, "radius", 0.0f);
            if (cr > 0.0f)
                aroma_image_set_corner_radius(built, cr);
            static const char *const scale_names[] = {"fill", "fit", "cover"};
            static const int scale_values[] = {AROMA_IMAGE_SCALE_FILL, AROMA_IMAGE_SCALE_FIT, AROMA_IMAGE_SCALE_COVER};
            AromaImageScaleMode sm = (AromaImageScaleMode)match_enum(node, &bag, "scale", AROMA_IMAGE_SCALE_FILL, scale_names, scale_values, 3, "image scale", "fill, fit, cover");
            if (sm != AROMA_IMAGE_SCALE_FILL)
                aroma_image_set_scale_mode(built, sm);
        }
    }
    free(path);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_canvas(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_canvas_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                           props_int(&bag, "width", 200), props_int(&bag, "height", 200));
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_debugoverlay(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_debug_overlay_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0), props_int(&bag, "width", 200));
    if (built)
    {
        if (node)
            node->id = built->node_id;
        aroma_debug_overlay_set_font(built, _widget_font);
        aroma_debug_overlay_set_visible(built, props_bool(&bag, "visible", true));
        int zi = props_int(&bag, "z_index", 0);
        if (zi)
            aroma_node_set_z_index(built, zi);
    }
    else
    {
        ERR_SYNTAX_N(node, "Failed to create DebugOverlay");
    }
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_dropdown(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    AromaNode *built = aroma_dropdown_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                             props_int(&bag, "width", 200), props_int(&bag, "height", 36));
    if (!built)
    {
        ERR_SYNTAX_N(node, "Failed to create Dropdown");
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    IncenseNode *items[MAX_ITEM_NODES];
    int n = collect_item_nodes(node, "Option", items, MAX_ITEM_NODES);
    for (int i = 0; i < n; i++)
    {
        PropBag ob;
        props_collect(items[i], &ob);
        char *text = props_str_dup(&ob, "text", "");
        if (text)
            aroma_dropdown_add_option(built, text);
        free(text);
        props_free(&ob);
    }
    if (on_change)
        aroma_dropdown_set_on_change(built, bridge_dropdown_change, on_change);
    if (props_get(&bag, "max_visible"))
        aroma_dropdown_set_max_visible_rows(built, props_int(&bag, "max_visible", 6));
    aroma_dropdown_setup_events(built, NULL, NULL);
    aroma_dropdown_set_font(built, _widget_font);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_gif(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *path = props_str_dup(&bag, "src", "");
    AromaNode *built = NULL;
    if (path)
    {
        built = aroma_gif_create(parent, path, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                 props_int(&bag, "width", 100), props_int(&bag, "height", 100));
        if (built && props_bool(&bag, "autoplay", true))
            aroma_gif_play(built);
        if (built) {
            float cr = props_float(&bag, "corner_radius", -1.0f);
            if (cr < 0.0f)
                cr = props_float(&bag, "radius", 0.0f);
            if (cr > 0.0f)
                aroma_gif_set_corner_radius(built, cr);
            static const char *const scale_names[] = {"fill", "fit", "cover"};
            static const int scale_values[] = {AROMA_IMAGE_SCALE_FILL, AROMA_IMAGE_SCALE_FIT, AROMA_IMAGE_SCALE_COVER};
            AromaImageScaleMode sm = (AromaImageScaleMode)match_enum(node, &bag, "scale", AROMA_IMAGE_SCALE_FILL, scale_names, scale_values, 3, "image scale", "fill, fit, cover");
            if (sm != AROMA_IMAGE_SCALE_FILL)
                aroma_gif_set_scale_mode(built, sm);
        }
    }
    free(path);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_webview(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_webview_create(parent, props_int(&bag, "x", 0),
                                            props_int(&bag, "y", 0),
                                            props_int(&bag, "width", 320),
                                            props_int(&bag, "height", 240));
    if (built) {
        char *url = props_str_dup(&bag, "url", NULL);
        if (!url || !url[0]) {
            free(url);
            url = props_str_dup(&bag, "src", NULL);
        }
        char *html = props_str_dup(&bag, "html", NULL);
        if (url && url[0]) {
            aroma_webview_load_url(built, url);
        } else if (html && html[0]) {
            aroma_webview_load_html(built, html, NULL);
        }
        free(url);
        free(html);
        float ts = props_float(&bag, "text_scale", 0.0f);
        if (ts > 0.0f)
            aroma_webview_set_text_scale(built, ts);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_video(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *path = props_str_dup(&bag, "src", "");
    AromaNode *built = aroma_video_create(parent, (path && path[0]) ? path : NULL,
                                          props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                          props_int(&bag, "width", 320),
                                          props_int(&bag, "height", 180));
    if (built) {
        aroma_video_set_looping(built, props_bool(&bag, "loop", false));
        aroma_video_set_muted(built, props_bool(&bag, "muted", true));
        aroma_video_set_click_to_toggle(built, props_bool(&bag, "click_to_toggle", false));
        aroma_video_set_show_controls(built, props_bool(&bag, "controls", true));
        if (_widget_font)
            aroma_video_set_font(built, _widget_font);
        float cr = props_float(&bag, "corner_radius", -1.0f);
        if (cr < 0.0f)
            cr = props_float(&bag, "radius", 0.0f);
        if (cr > 0.0f)
            aroma_video_set_corner_radius(built, cr);
        static const char *const scale_names[] = {"fill", "fit", "cover"};
        static const int scale_values[] = {AROMA_IMAGE_SCALE_FILL, AROMA_IMAGE_SCALE_FIT, AROMA_IMAGE_SCALE_COVER};
        AromaImageScaleMode sm = (AromaImageScaleMode)match_enum(node, &bag, "scale", AROMA_IMAGE_SCALE_FIT, scale_names, scale_values, 3, "video scale", "fill, fit, cover");
        if (sm != AROMA_IMAGE_SCALE_FIT)
            aroma_video_set_scale_mode(built, sm);
        if (props_bool(&bag, "autoplay", false))
            aroma_video_play(built);
    }
    free(path);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_loading(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    int radius = props_int(&bag, "radius", 16);
    if (radius <= 0)
        radius = 16;
    int thickness = props_int(&bag, "thickness", 3);
    if (thickness <= 0)
        thickness = 3;
    AromaNode *built = aroma_loading_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                            radius, thickness, props_color(&bag, "color", 0x000000FF));
    if (built && props_get(&bag, "color"))
        aroma_loading_set_color(built, props_color(&bag, "color", 0x000000FF));
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_gauge(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_ui_gauge(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                      props_int(&bag, "width", 200), props_int(&bag, "height", 200));
    if (built)
    {
        if (props_get(&bag, "value"))
            aroma_gauge_set_value(built, props_float(&bag, "value", 0.0f));
        if (props_get(&bag, "min") || props_get(&bag, "max"))
            aroma_gauge_set_range(built, props_float(&bag, "min", 0.0f), props_float(&bag, "max", 1.0f));
        if (props_get(&bag, "track_color") || props_get(&bag, "fill_color"))
            aroma_gauge_set_colors(built, props_color(&bag, "track_color", 0x00000000),
                                         props_color(&bag, "fill_color", 0x00000000));
        if (props_get(&bag, "start_angle") || props_get(&bag, "end_angle"))
            aroma_gauge_set_angles(built, props_float(&bag, "start_angle", 2.35619f),
                                         props_float(&bag, "end_angle", 7.06858f));
        if (props_get(&bag, "track_thickness") || props_get(&bag, "fill_thickness"))
            aroma_gauge_set_thickness(built, props_int(&bag, "track_thickness", 10),
                                      props_int(&bag, "fill_thickness", 10));
        if (props_get(&bag, "ring_inset"))
            aroma_gauge_set_ring_inset(built, props_int(&bag, "ring_inset", 50));
        if (props_bool(&bag, "needle", false))
        {
            aroma_gauge_set_needle(built, true, props_color(&bag, "needle_color", 0xFFFFFFFF),
                                   props_int(&bag, "needle_thickness", 4));
        }
        if (props_bool(&bag, "ticks", false))
        {
            aroma_gauge_set_ticks(built, true,
                                  props_int(&bag, "major_ticks", 5),
                                  props_int(&bag, "minor_ticks", 4),
                                  props_int(&bag, "major_length", 10),
                                  props_int(&bag, "minor_length", 5),
                                  props_color(&bag, "tick_color", 0xFFFFFFFF),
                                  props_int(&bag, "tick_thickness", 1));
        }
        if (props_bool(&bag, "hub", false))
        {
            aroma_gauge_set_hub(built, true, props_int(&bag, "hub_radius", 6),
                                props_color(&bag, "hub_color", 0xFFFFFFFF),
                                props_int(&bag, "hub_thickness", 2));
        }
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_calendar(IncenseNode *node, AromaNode *sp,
                                 BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    if (!on_change)
        on_change = resolve_callback(node, &bag, "on_select");
    AromaNode *built = aroma_calendar_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 340), props_int(&bag, "height", 300));
    if (!built) {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    if (props_get(&bag, "year") || props_get(&bag, "month") ||
        props_get(&bag, "day"))
        aroma_calendar_set_date(built, props_int(&bag, "year", 2026),
                                props_int(&bag, "month", 10),
                                props_int(&bag, "day", 6));
    if (on_change)
        aroma_calendar_set_on_select(built, bridge_date_change, on_change);

    if (props_get(&bag, "popup"))
        aroma_calendar_set_popup(built, props_bool(&bag, "popup", true));
    aroma_calendar_set_font(built, _widget_font);
    aroma_calendar_setup_events(built, NULL, NULL);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_datepicker(IncenseNode *node, AromaNode *sp,
                                    BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    AromaNode *built = aroma_datepicker_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 340), props_int(&bag, "height", 340),
        props_int(&bag, "year", 2026), props_int(&bag, "month", 10),
        props_int(&bag, "day", 6));
    if (!built) {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    if (on_change)
        aroma_datepicker_set_on_change(built, bridge_date_change, on_change);

    if (props_get(&bag, "popup"))
        aroma_datepicker_set_popup(built, props_bool(&bag, "popup", true));
    if (props_get(&bag, "title")) {
        char *title = props_str_dup(&bag, "title", NULL);
        if (title && title[0])
            aroma_datepicker_set_title(built, title);
        free(title);
    }
    aroma_datepicker_set_font(built, _widget_font);
    aroma_datepicker_setup_events(built, NULL, NULL);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_timepicker(IncenseNode *node, AromaNode *sp,
                                    BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    AromaNode *built = aroma_timepicker_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 320), props_int(&bag, "height", 120),
        props_int(&bag, "hour", 12), props_int(&bag, "minute", 0));
    if (!built) {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    if (props_get(&bag, "mode")) {
        char *mode = props_str_dup(&bag, "mode", "");
        if (mode) {
            if (!strcmp(mode, "24h") || !strcmp(mode, "24"))
                aroma_timepicker_set_24h(built, true);
            free(mode);
        }
    }
    if (on_change)
        aroma_timepicker_set_on_change(built, bridge_time_change, on_change);
    if (props_get(&bag, "title")) {
        char *title = props_str_dup(&bag, "title", NULL);
        if (title && title[0])
            aroma_timepicker_set_title(built, title);
        free(title);
    }
    aroma_timepicker_set_font(built, _widget_font);
    aroma_timepicker_setup_events(built, NULL, NULL);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_stepper(IncenseNode *node, AromaNode *sp,
                                 BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    char *mode = props_str_dup(&bag, "mode", "numeric");
    AromaNode *built = NULL;
    if (mode && (!strcmp(mode, "steps") || !strcmp(mode, "wizard"))) {
        IncenseNode *items[AROMA_STEPPER_STEPS_MAX];
        int n = collect_item_nodes(node, "Step", items,
                                   AROMA_STEPPER_STEPS_MAX);
        char *bufs[AROMA_STEPPER_STEPS_MAX];
        const char *labels[AROMA_STEPPER_STEPS_MAX];
        memset(bufs, 0, sizeof(bufs));
        for (int i = 0; i < n; i++) {
            PropBag ib;
            props_collect(items[i], &ib);
            bufs[i] = props_str_dup(&ib, "text", "");
            if (!bufs[i])
                bufs[i] = strdup("");
            labels[i] = bufs[i] ? bufs[i] : "";
            props_free(&ib);
        }
        built = aroma_stepper_create_steps(
            parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
            props_int(&bag, "width", 340), props_int(&bag, "height", 72),
            n > 0 ? labels : NULL, n);
        for (int i = 0; i < n; i++)
            free(bufs[i]);
        if (built && props_get(&bag, "selected"))
            aroma_stepper_set_step_index(built,
                                         props_int(&bag, "selected", 0));
    } else {
        built = aroma_stepper_create_numeric(
            parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
            props_int(&bag, "width", 220), props_int(&bag, "height", 44),
            props_int(&bag, "min", 0), props_int(&bag, "max", 100),
            props_int(&bag, "value", 1),
            props_int(&bag, "step", 1));
        if (built && props_get(&bag, "wrap"))
            aroma_stepper_set_wrap(built, props_bool(&bag, "wrap", true));
    }
    free(mode);
    if (!built) {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    if (on_change)
        aroma_stepper_set_on_change(built, bridge_stepper_change, on_change);
    aroma_stepper_set_font(built, _widget_font);
    aroma_stepper_setup_events(built, NULL, NULL);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_carousel(IncenseNode *node, AromaNode *sp,
                                  BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    AromaNode *built = aroma_carousel_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 340), props_int(&bag, "height", 220));
    if (!built) {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    if (on_change)
        aroma_carousel_set_on_change(built, bridge_stepper_change, on_change);
    aroma_carousel_set_font(built, _widget_font);
    aroma_carousel_setup_events(built, NULL, NULL);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    if (node) {
        for (IncenseNode *ch = node->first_child; ch; ch = ch->next_sibling) {
            if (!ch || ch->type != INCENSE_OBJECT || !ch->name)
                continue;
            if (strcmp(ch->name, "Page") != 0)
                continue;
            AromaNode *page = aroma_carousel_add_page(built);
            if (page)
                build_children(ch, page, ctx);
        }
        build_children(node, built, ctx);
        int sel = props_int(&bag, "selected", 0);
        if (sel)
            aroma_carousel_set_page(built, sel);
        else
            aroma_carousel_set_page(built, 0);
    } else {
        build_children(node, built, ctx);
    }
    props_free(&bag);
    return built;
}

static AromaNode *build_3d_viewer(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_3d_viewer_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                              props_int(&bag, "width", 300), props_int(&bag, "height", 300));
    if (built)
    {
        aroma_3d_viewer_set_auto_rotate(built, props_bool(&bag, "auto_rotate", false));
        aroma_3d_viewer_set_interactive(built, props_bool(&bag, "interactive", true));
        aroma_3d_viewer_set_light_position(built,
            props_float(&bag, "light_x", 1.0f),
            props_float(&bag, "light_y", 1.0f),
            props_float(&bag, "light_z", 1.0f));


        const char *model_path = props_get(&bag, "model");
        if (!model_path || !model_path[0])
            model_path = props_get(&bag, "src");
        if (model_path && model_path[0])
        {

            char state_buf[256];
            const char *resolved_path = model_path;
            if (strncmp(model_path, "state.", 6) == 0 &&
                IncenseStateGetString(model_path + 6, state_buf, sizeof(state_buf)) &&
                state_buf[0])
                resolved_path = state_buf;
            Aroma3DModel *model = NULL;
            if (strcmp(resolved_path, "cube") == 0)
                model = aroma_3d_create_cube();
            else if (strcmp(resolved_path, "fox") == 0)
                model = aroma_3d_create_fox();
            else
                model = aroma_3d_load_model(resolved_path);
            if (model)
                aroma_3d_viewer_set_model(built, model);
            else
                ERR_WARN_N(node, "Failed to load 3D model: %s", resolved_path);
        }


        {
            const char *theta_key = props_get(&bag, "theta") ? "theta"
                : (props_get(&bag, "cam_theta") ? "cam_theta" : NULL);
            const char *phi_key = props_get(&bag, "phi") ? "phi"
                : (props_get(&bag, "cam_phi") ? "cam_phi" : NULL);
            const char *radius_key = props_get(&bag, "radius") ? "radius"
                : (props_get(&bag, "cam_radius") ? "cam_radius" : NULL);
            const char *tx_key = props_get(&bag, "target_x") ? "target_x"
                : (props_get(&bag, "cam_target_x") ? "cam_target_x" : NULL);
            const char *ty_key = props_get(&bag, "target_y") ? "target_y"
                : (props_get(&bag, "cam_target_y") ? "cam_target_y" : NULL);
            const char *tz_key = props_get(&bag, "target_z") ? "target_z"
                : (props_get(&bag, "cam_target_z") ? "cam_target_z" : NULL);
            const char *fov_key = props_get(&bag, "fov") ? "fov"
                : (props_get(&bag, "cam_fov") ? "cam_fov" : NULL);
            const char *near_key = NULL;
            if (props_get(&bag, "near")) near_key = "near";
            else if (props_get(&bag, "cam_near")) near_key = "cam_near";
            else if (props_get(&bag, "near_plane")) near_key = "near_plane";
            else if (props_get(&bag, "cam_near_plane")) near_key = "cam_near_plane";
            const char *far_key = NULL;
            if (props_get(&bag, "far")) far_key = "far";
            else if (props_get(&bag, "cam_far")) far_key = "cam_far";
            else if (props_get(&bag, "far_plane")) far_key = "far_plane";
            else if (props_get(&bag, "cam_far_plane")) far_key = "cam_far_plane";
            if (theta_key || phi_key || radius_key || tx_key || ty_key || tz_key || fov_key || near_key || far_key)
            {
                Aroma3DCamera cam;
                if (!aroma_3d_viewer_get_camera(built, &cam))
                    aroma_3d_camera_init(&cam);
                if (theta_key) cam.theta = props_float(&bag, theta_key, cam.theta);
                if (phi_key) cam.phi = props_float(&bag, phi_key, cam.phi);
                if (radius_key) cam.radius = props_float(&bag, radius_key, cam.radius);
                if (tx_key) cam.target[0] = props_float(&bag, tx_key, cam.target[0]);
                if (ty_key) cam.target[1] = props_float(&bag, ty_key, cam.target[1]);
                if (tz_key) cam.target[2] = props_float(&bag, tz_key, cam.target[2]);
                if (fov_key) cam.fov = props_float(&bag, fov_key, cam.fov);
                if (near_key) cam.near_plane = props_float(&bag, near_key, cam.near_plane);
                if (far_key) cam.far_plane = props_float(&bag, far_key, cam.far_plane);
                aroma_3d_viewer_set_camera(built, &cam);
            }
        }
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_map(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_map_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                        props_int(&bag, "width", 300), props_int(&bag, "height", 300));
    if (!built)
    {
        ERR_SYNTAX_N(node, "Failed to create Map");
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    int zoom = props_int(&bag, "zoom", 4);
    if (zoom < 0)
        zoom = 4;
    aroma_map_set_center(built, (double)props_float(&bag, "lat", 0.0f), (double)props_float(&bag, "lon", 0.0f));
    aroma_map_set_zoom(built, zoom);
    aroma_map_set_show_attribution(built, props_bool(&bag, "attribution", true));
    if (props_get(&bag, "tint"))
        aroma_map_set_tint(built, props_color(&bag, "tint", 0));
    aroma_map_set_route_width(built, props_int(&bag, "route_width", 4));
    IncenseNode *items[MAX_ITEM_NODES];
    int n = collect_item_nodes(node, "Marker", items, MAX_ITEM_NODES);
    for (int i = 0; i < n; i++)
    {
        PropBag mb;
        props_collect(items[i], &mb);
        double mlat = (double)props_float(&mb, "lat", 0.0f), mlon = (double)props_float(&mb, "lon", 0.0f);
        uint32_t mc = props_color(&mb, "color", 0xFF0000FF);
        const char *popup = props_get(&mb, "popup"), *icon = props_get(&mb, "icon");
        if (popup)
        {
            char *p = props_str_dup(&mb, "popup", "");
            if (p)
            {
                if (icon)
                {
                    const char *resolved = resolve_icon(icon);
                    aroma_map_add_icon_popup_marker(
                        built, mlat, mlon, mc,
                        resolved ? resolved : icon,
                        ctx->icon_font ? ctx->icon_font : _widget_font, p);
                }
                else
                {
                    aroma_map_add_popup_marker(built, mlat, mlon, mc, p);
                }
            }
            free(p);
        }
        else if (icon)
        {
            const char *resolved = resolve_icon(icon);
            char *ic = strdup(resolved ? resolved : icon);
            if (ic)
                aroma_map_add_icon_marker_with_font(built, mlat, mlon, mc, ic, ctx->icon_font ? ctx->icon_font : _widget_font);
            free(ic);
        }
        else
        {
            aroma_map_add_marker(built, mlat, mlon, mc);
        }
        props_free(&mb);
    }
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_menu(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_menu_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0));
    if (!built)
    {
        ERR_SYNTAX_N(node, "Failed to create Menu");
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    aroma_menu_set_font(built, _widget_font);
    aroma_menu_set_icon_font(built, ctx->icon_font ? ctx->icon_font : _widget_font);
    int item_count = 0;
    if (node)
    {
        for (IncenseNode *cur = node->first_child; cur; cur = cur->next_sibling)
        {
            if (!cur || cur->type != INCENSE_OBJECT || !cur->name)
                continue;
            if (strcmp(cur->name, "MenuItem") == 0)
            {
                PropBag ib;
                props_collect(cur, &ib);
                char *text = props_str_dup(&ib, "text", "");
                const char *ir = props_get(&ib, "icon");
                CallbackEntry *oc = resolve_callback(node, &ib, "on_click");
                if (text)
                {
                    if (ir)
                    {
                        const char *resolved = resolve_icon(ir);
                        char *ic = strdup(resolved ? resolved : ir);
                        if (ic)
                        {
                            aroma_menu_add_item_with_icon(built, text, ic, oc ? bridge_void_ptr : NULL, oc);
                            free(ic);
                        }
                    }
                    else
                    {
                        aroma_menu_add_item(built, text, oc ? bridge_void_ptr : NULL, oc);
                    }
                }
                free(text);
                props_free(&ib);
                item_count++;
            }
            else if (strcmp(cur->name, "Separator") == 0)
            {
                aroma_menu_add_separator(built);
            }
        }
    }
    if (!item_count)
        ERR_WARN_N(node, "Menu has no items");
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    aroma_menu_setup_events(built, NULL, NULL);
    if (props_get(&bag, "visible") && props_bool(&bag, "visible", false))
        aroma_menu_show(built);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_radiobutton(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
    char *label = props_str_dup(&bag, "label", "");
    AromaNode *built = NULL;
    if (label)
    {
        built = aroma_radiobutton_create(parent, label, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                         props_int(&bag, "width", 160), props_int(&bag, "height", 32), props_int(&bag, "group", 0));
    }
    if (built)
    {
        if (node)
            node->id = built->node_id;
        aroma_radiobutton_set_font(built, _widget_font);
        if (props_bool(&bag, "selected", false))
            aroma_radiobutton_set_selected(built, true);
        if (on_click)
            aroma_radiobutton_set_callback(built, bridge_void_ptr, on_click);
        aroma_radio_button_setup_events(built, NULL, NULL);
        int zi = props_int(&bag, "z_index", 0);
        if (zi)
            aroma_node_set_z_index(built, zi);
    }
    else if (label)
    {
        ERR_SYNTAX_N(node, "Failed to create RadioButton");
    }
    free(label);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_sidebar(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_select = resolve_callback(node, &bag, "on_select");
    IncenseNode *items[AROMA_SIDEBAR_MAX_ITEMS];
    int n = collect_item_nodes(node, "Item", items, AROMA_SIDEBAR_MAX_ITEMS);
    char *label_bufs[AROMA_SIDEBAR_MAX_ITEMS];
    const char *labels[AROMA_SIDEBAR_MAX_ITEMS];
    memset(label_bufs, 0, sizeof(label_bufs));
    memset(labels, 0, sizeof(labels));
    bool alloc_ok = true;
    for (int i = 0; i < n; i++)
    {
        PropBag ib;
        props_collect(items[i], &ib);
        label_bufs[i] = props_str_dup(&ib, "text", "");
        if (!label_bufs[i])
        {
            alloc_ok = false;
            label_bufs[i] = strdup("");
        }
        labels[i] = label_bufs[i] ? label_bufs[i] : "";
        props_free(&ib);
    }
    AromaNode *built = NULL;
    if (alloc_ok || n == 0)
    {
        built = aroma_sidebar_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                     props_int(&bag, "width", 200), props_int(&bag, "height", 400), labels, n);
    }
    else
    {
        ERR_SYNTAX_N(node, "Out of memory building Sidebar labels");
    }
    for (int i = 0; i < n; i++)
        free(label_bufs[i]);
    if (!built)
    {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    aroma_sidebar_set_font(built, _widget_font);
    for (int i = 0; i < n; i++)
    {
        PropBag ib;
        props_collect(items[i], &ib);
        const char *ir = props_get(&ib, "icon");
        if (ir)
        {
            const char *resolved = resolve_icon(ir);
            char *ic = strdup(resolved ? resolved : ir);
            if (ic)
            {
                aroma_sidebar_set_icon(built, i, ic, ctx->icon_font ? ctx->icon_font : _widget_font);
                free(ic);
            }
        }
        props_free(&ib);
    }
    for (int i = 0; i < n; i++)
    {
        AromaNode *cc[MAX_CHILDREN];
        int cc_n = 0;
        for (IncenseNode *ch = items[i]->first_child; ch && cc_n < MAX_CHILDREN; ch = ch->next_sibling)
        {
            if (ch && ch->type == INCENSE_OBJECT)
            {
                AromaNode *bw = build_widget(ch, sp, ctx);
                if (bw)
                    cc[cc_n++] = bw;
            }
        }
        if (cc_n)
            aroma_sidebar_set_content(built, i, cc, cc_n);
    }
    if (on_select)
        aroma_sidebar_set_on_select(built, bridge_node_int, on_select);
    if (built)
        aroma_sidebar_setup_events(built, NULL, NULL);
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_table(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    IncenseNode *columns[MAX_ITEM_NODES];
    int num_cols = collect_item_nodes(node, "Column", columns, MAX_ITEM_NODES);
    if (!num_cols)
    {
        num_cols = props_int(&bag, "columns", 1);
        if (num_cols <= 0)
            num_cols = 1;
    }
    AromaNode *built = aroma_table_create(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                          props_int(&bag, "width", 400), props_int(&bag, "height", 300), num_cols);
    if (!built)
    {
        ERR_SYNTAX_N(node, "Failed to create Table");
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    aroma_table_set_font(built, _widget_font);
    for (int i = 0; i < num_cols && i < MAX_ITEM_NODES; i++)
    {
        if (!columns[i])
            continue;
        PropBag cb;
        props_collect(columns[i], &cb);
        char *hdr = props_str_dup(&cb, "header", "");
        if (hdr)
        {
            aroma_table_set_header(built, i, hdr);
            free(hdr);
        }
        int cw = props_int(&cb, "width", 0);
        if (cw > 0)
            aroma_table_set_col_width(built, i, cw);
        props_free(&cb);
    }
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    build_children(node, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_segmented(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    IncenseNode *items[AROMA_SEGMENTED_MAX];
    int n = collect_item_nodes(node, "Segment", items, AROMA_SEGMENTED_MAX);
    char *label_bufs[AROMA_SEGMENTED_MAX];
    const char *labels[AROMA_SEGMENTED_MAX];
    memset(label_bufs, 0, sizeof(label_bufs));
    memset(labels, 0, sizeof(labels));
    bool alloc_ok = true;
    for (int i = 0; i < n; i++)
    {
        PropBag ib;
        props_collect(items[i], &ib);
        label_bufs[i] = props_str_dup(&ib, "text", "");
        if (!label_bufs[i])
        {
            alloc_ok = false;
            label_bufs[i] = strdup("");
        }
        labels[i] = label_bufs[i] ? label_bufs[i] : "";
        props_free(&ib);
    }
    AromaNode *built = NULL;
    if (alloc_ok || n == 0)
    {
        built = aroma_ui_segmented(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                   props_int(&bag, "width", 280), props_int(&bag, "height", 32),
                                   labels, n, on_change ? bridge_node_int : NULL, on_change, _widget_font);
    }
    else
    {
        ERR_SYNTAX_N(node, "Out of memory building SegmentedControl labels");
    }
    for (int i = 0; i < n; i++)
        free(label_bufs[i]);
    if (!built)
    {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    aroma_segmented_set_font(built, _widget_font);
    int sel = props_int(&bag, "selected", 0);
    if (sel)
        aroma_segmented_set_selected(built, sel);
    if (built)
        aroma_segmented_setup_events(built, NULL, NULL);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_tabs(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
    static const char *const tabs_variant_names[] = {"top", "bar"};
    static const int tabs_variant_values[] = {TABS_VARIANT_TOP, TABS_VARIANT_BAR};
    AromaTabsVariant tabs_variant = (AromaTabsVariant)match_enum(node, &bag, "variant", TABS_VARIANT_TOP, tabs_variant_names, tabs_variant_values, 2, "tabs variant", "top, bar");
    IncenseNode *items[AROMA_TABS_MAX];
    int n = collect_item_nodes(node, "Tab", items, AROMA_TABS_MAX);
    char *label_bufs[AROMA_TABS_MAX];
    const char *labels[AROMA_TABS_MAX];
    memset(label_bufs, 0, sizeof(label_bufs));
    memset(labels, 0, sizeof(labels));
    bool alloc_ok = true;
    for (int i = 0; i < n; i++)
    {
        PropBag ib;
        props_collect(items[i], &ib);
        label_bufs[i] = props_str_dup(&ib, "text", "");
        if (!label_bufs[i])
        {
            alloc_ok = false;
            label_bufs[i] = strdup("");
        }
        labels[i] = label_bufs[i] ? label_bufs[i] : "";
        props_free(&ib);
    }
    AromaNode *built = NULL;
    if (alloc_ok || n == 0)
    {
        built = aroma_ui_tabs(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                              props_int(&bag, "width", 400), props_int(&bag, "height", 48), labels, n, on_change ? bridge_node_int : NULL, on_change, _widget_font);
    }
    else
    {
        ERR_SYNTAX_N(node, "Out of memory building Tabs labels");
    }
    for (int i = 0; i < n; i++)
        free(label_bufs[i]);
    if (!built)
    {
        props_free(&bag);
        return NULL;
    }
    if (node)
        node->id = built->node_id;
    aroma_tabs_set_font(built, _widget_font);
    aroma_tabs_set_variant(built, tabs_variant);
    /* Tabs draw their icon at a fraction of the tab height. Bind a face
       rasterized near that size so the glyph is not upscaled, which blurs it. */
    AromaFont *tabs_icon_font = ctx->icon_font ? ctx->icon_font : _widget_font;
    if (props_get(&bag, "height"))
    {
        int want_icon_px = (int)((float)props_int(&bag, "height", 0) * 0.5f + 0.5f);
        AromaFont *sized_icon = resolve_icon_size_font_nearest(want_icon_px, NULL);
        if (sized_icon)
            tabs_icon_font = sized_icon;
    }
    for (int i = 0; i < n; i++)
    {
        PropBag ib;
        props_collect(items[i], &ib);
        const char *ir = props_get(&ib, "icon");
        if (ir)
        {
            const char *resolved = resolve_icon(ir);
            char *ic = strdup(resolved ? resolved : ir);
            if (ic)
            {
                aroma_tabs_set_icon(built, i, ic, tabs_icon_font);
                free(ic);
            }
        }
        props_free(&ib);
    }
    for (int i = 0; i < n; i++)
    {
        AromaNode *cc[MAX_CHILDREN];
        int cc_n = 0;
        for (IncenseNode *ch = items[i]->first_child; ch && cc_n < MAX_CHILDREN; ch = ch->next_sibling)
        {
            if (ch && ch->type == INCENSE_OBJECT)
            {
                AromaNode *bw = build_widget(ch, sp, ctx);
                if (bw)
                    cc[cc_n++] = bw;
            }
        }
        if (cc_n)
            aroma_tabs_set_content(built, i, cc, cc_n);
    }
    int zi = props_int(&bag, "z_index", 0);
    if (zi)
        aroma_node_set_z_index(built, zi);
    int selected = props_int(&bag, "selected", 0);
    if (selected)
        aroma_tabs_set_selected(built, selected);
    if (built)
        aroma_tabs_setup_events(built, NULL, NULL);
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_tooltip(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *text = props_str_dup(&bag, "text", "");
    static const char *const pos_names[] = {"top", "bottom", "left", "right"};
    static const int pos_values[] = {TOOLTIP_POSITION_TOP, TOOLTIP_POSITION_BOTTOM, TOOLTIP_POSITION_LEFT, TOOLTIP_POSITION_RIGHT};
    AromaTooltipPosition pos = (AromaTooltipPosition)match_enum(node, &bag, "position", TOOLTIP_POSITION_TOP, pos_names, pos_values, 4, "tooltip position", "top, bottom, left, right");
    AromaNode *built = NULL;
    if (text)
    {
        built = aroma_tooltip_create(parent, text, props_int(&bag, "x", 0), props_int(&bag, "y", 0), pos);
        if (built)
            aroma_tooltip_set_font(built, _widget_font);
    }
    free(text);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}
static AromaNode *build_chip(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);

    CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
    char *label = props_str_dup(&bag, "label", "");
    const char *icon_raw = props_get(&bag, "icon");
    char *icon = NULL;

    if (icon_raw && icon_raw[0])
    {
        const char *resolved = resolve_icon(icon_raw);
        icon = strdup(resolved ? resolved : icon_raw);
        if (!icon)
        {
            LOG_ERROR("Out of memory duplicating icon name");
            free(label);
            props_free(&bag);
            return NULL;
        }
    }

    static const char *const type_names[] = {"assist", "filter", "input", "suggestion"};
    static const int type_values[] = {CHIP_TYPE_ASSIST, CHIP_TYPE_FILTER, CHIP_TYPE_INPUT, CHIP_TYPE_SUGGESTION};
    AromaChipType type = (AromaChipType)match_enum(node, &bag, "type", CHIP_TYPE_ASSIST,
                                                     type_names, type_values, 4,
                                                     "chip type",
                                                     "assist, filter, input, suggestion");

    AromaNode *built = NULL;
    if (label && label[0])
    {
        built = aroma_chip_create(parent,
                                  props_int(&bag, "x", 0),
                                  props_int(&bag, "y", 0),
                                  label,
                                  type);

        if (built)
        {
            aroma_chip_set_font(built, _widget_font);

            if (type == CHIP_TYPE_FILTER && props_bool(&bag, "selected", false))
            {
                aroma_chip_set_selected(built, true);
            }

            if (icon && icon[0])
            {
                aroma_chip_set_icon(built, icon, ctx->icon_font ? ctx->icon_font : _widget_font);
            }

            if (on_click)
                aroma_chip_set_callback(built, bridge_void_ptr, on_click);

            int zi = props_int(&bag, "z_index", 0);
            if (zi)
                aroma_node_set_z_index(built, zi);
        }
        else
        {
            ERR_SYNTAX_N(node, "Failed to create Chip widget");
        }
    }
    else
    {
        ERR_WARN_N(node, "Chip requires a 'label' property");
        ERR_SUGGEST("Add 'label' property with chip text");
    }

    free(label);
    free(icon);

    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static void chart_split_list(const char *s, char delim, char **out, size_t cap, size_t *count)
{
    if (!out || cap == 0)
        return;
    *count = 0;
    if (!s || !*s)
        return;
    char *buf = strdup(s);
    if (!buf)
        return;
    char *p = buf;
    while (*p && *count < cap)
    {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            p++;
        if (*p == '\0')
            break;
        char *start = p;
        while (*p && *p != delim)
            p++;
        char *end = p;
        if (*p)
            *p++ = '\0';
        while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
            *--end = '\0';
        if (*start)
        {
            out[(*count)++] = strdup(start);
        }
    }
    free(buf);
}

static bool chart_parse_hex_color(const char *v, uint32_t *out)
{
    if (!v || v[0] != '#' || !out)
        return false;
    errno = 0;
    char *end = NULL;
    unsigned long val = strtoul(v + 1, &end, 16);
    if (end == v + 1 || *end != '\0' || errno == ERANGE)
        return false;
    size_t digits = (size_t)(end - (v + 1));
    if (digits == 3)
    {
        unsigned r = (unsigned)((val >> 8) & 0xFu) * 0x11u;
        unsigned g = (unsigned)((val >> 4) & 0xFu) * 0x11u;
        unsigned b = (unsigned)(val & 0xFu) * 0x11u;
        val = (r << 16) | (g << 8) | b;
    }
    else if (digits <= 6)
        val <<= (6 - digits) * 4;
    else if (digits > 8)
        return false;
    *out = (uint32_t)val;
    return true;
}

static AromaChartLineStyle chart_parse_line_style(const char *v)
{
    if (!v) return AROMA_CHART_SOLID;
    if (strcmp(v, "dashed") == 0) return AROMA_CHART_DASHED;
    if (strcmp(v, "dotted") == 0) return AROMA_CHART_DOTTED;
    if (strcmp(v, "dotdash") == 0) return AROMA_CHART_DOTDASH;
    if (strcmp(v, "longdash") == 0) return AROMA_CHART_LONGDASH;
    if (strcmp(v, "twodash") == 0) return AROMA_CHART_TWODASH;
    return AROMA_CHART_SOLID;
}

static AromaChartPointType chart_parse_point_type(const char *v)
{
    if (!v) return AROMA_CHART_POINT_NONE;
    if (strcmp(v, "none") == 0) return AROMA_CHART_POINT_NONE;
    if (strcmp(v, "crosses") == 0) return AROMA_CHART_POINT_CROSSES;
    if (strcmp(v, "circles") == 0) return AROMA_CHART_POINT_CIRCLES;
    if (strcmp(v, "dots") == 0) return AROMA_CHART_POINT_DOTS;
    if (strcmp(v, "triangles") == 0) return AROMA_CHART_POINT_TRIANGLES;
    if (strcmp(v, "filled triangles") == 0 || strcmp(v, "filled_triangles") == 0)
        return AROMA_CHART_POINT_FILLED_TRIANGLES;
    if (strcmp(v, "pixels") == 0) return AROMA_CHART_POINT_PIXELS;
    if (strcmp(v, "dotlinetoxaxis") == 0 || strcmp(v, "dot_line_to_axis") == 0)
        return AROMA_CHART_POINT_DOT_LINE_TO_AXIS;
    return AROMA_CHART_POINT_NONE;
}

static AromaNode *build_chart(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_ui_chart(parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
                                      props_int(&bag, "width", 300), props_int(&bag, "height", 160));
    if (built)
    {
        static const char *const type_names[] = {"line", "scatter", "line_points", "bar"};
        static const int type_values[] = {AROMA_CHART_LINE, AROMA_CHART_SCATTER, AROMA_CHART_LINE_POINTS, AROMA_CHART_BAR};
        AromaChartType ptype = (AromaChartType)match_enum(node, &bag, "type", AROMA_CHART_LINE,
                                                          type_names, type_values, 4, "chart type", "line, scatter, line_points, bar");
        aroma_chart_set_type(built, ptype);

        const char *series_prop = props_get(&bag, "series");
        if (series_prop && *series_prop)
        {
            char *y_list[AROMA_CHART_MAX_SERIES];
            char *x_list[AROMA_CHART_MAX_SERIES];
            size_t y_count = 0, x_count = 0;
            chart_split_list(series_prop, ';', y_list, AROMA_CHART_MAX_SERIES, &y_count);
            chart_split_list(props_get(&bag, "x_series"), ';', x_list, AROMA_CHART_MAX_SERIES, &x_count);
            for (size_t i = 0; i < y_count; i++)
            {
                const char *xs = (i < x_count) ? x_list[i] : NULL;
                aroma_chart_add_series_csv(built, xs, y_list[i]);
                free(y_list[i]);
            }
            for (size_t i = 0; i < x_count; i++)
                free(x_list[i]);
        }
        else
        {
            char *ys = props_str_dup(&bag, "data", "");
            char *xs = props_str_dup(&bag, "x_data", "");
            if (ys && *ys)
                aroma_chart_add_series_csv(built, (xs && *xs) ? xs : NULL, ys);
            free(ys);
            free(xs);
        }

        const char *colors_prop = props_get(&bag, "series_colors");
        if (!colors_prop) colors_prop = props_get(&bag, "colors");
        if (colors_prop)
        {
            char *list[AROMA_CHART_MAX_SERIES];
            size_t count = 0;
            chart_split_list(colors_prop, ',', list, AROMA_CHART_MAX_SERIES, &count);
            for (size_t i = 0; i < count; i++)
            {
                uint32_t c = 0;
                if (chart_parse_hex_color(list[i], &c))
                    aroma_chart_set_series_color(built, i, c);
                free(list[i]);
            }
        }
        const char *lc = props_get(&bag, "line_color");
        if (lc && !colors_prop)
            aroma_chart_set_line_color(built, props_color(&bag, "line_color", 0x00000000));
        else if (lc)
        {
            /* allow line_color to style series 0 */
            size_t sc = aroma_chart_series_count(built);
            if (sc == 0) aroma_chart_set_line_color(built, props_color(&bag, "line_color", 0x00000000));
            else aroma_chart_set_series_color(built, 0, props_color(&bag, "line_color", 0x00000000));
        }

        const char *points_prop = props_get(&bag, "series_points");
        if (!points_prop) points_prop = props_get(&bag, "points");
        if (!points_prop) points_prop = props_get(&bag, "point_type");
        if (points_prop)
        {
            char *list[AROMA_CHART_MAX_SERIES];
            size_t count = 0;
            chart_split_list(points_prop, ',', list, AROMA_CHART_MAX_SERIES, &count);
            for (size_t i = 0; i < count; i++)
            {
                aroma_chart_set_series_point_type(built, i, chart_parse_point_type(list[i]));
                free(list[i]);
            }
        }

        const char *lines_prop = props_get(&bag, "series_lines");
        if (!lines_prop) lines_prop = props_get(&bag, "lines");
        if (!lines_prop) lines_prop = props_get(&bag, "line");
        if (lines_prop)
        {
            char *list[AROMA_CHART_MAX_SERIES];
            size_t count = 0;
            chart_split_list(lines_prop, ',', list, AROMA_CHART_MAX_SERIES, &count);
            for (size_t i = 0; i < count; i++)
            {
                aroma_chart_set_series_line_style(built, i, chart_parse_line_style(list[i]));
                free(list[i]);
            }
        }

        const char *thick_prop = props_get(&bag, "series_thickness");
        if (!thick_prop) thick_prop = props_get(&bag, "thicknesses");
        if (thick_prop)
        {
            char *list[AROMA_CHART_MAX_SERIES];
            size_t count = 0;
            chart_split_list(thick_prop, ',', list, AROMA_CHART_MAX_SERIES, &count);
            for (size_t i = 0; i < count; i++)
            {
                errno = 0;
                char *end = NULL;
                double v = strtod(list[i], &end);
                if (end != list[i] && errno != ERANGE)
                    aroma_chart_set_series_thickness(built, i, (float)v);
                free(list[i]);
            }
        }

        if (props_get(&bag, "x_labels") || props_get(&bag, "y_labels"))
            aroma_chart_set_tick_labels(built, props_get(&bag, "x_labels"),
                                        props_get(&bag, "y_labels"));

        if (props_get(&bag, "x_min") || props_get(&bag, "x_max") ||
            props_get(&bag, "y_min") || props_get(&bag, "y_max"))
            aroma_chart_set_range(built,
                                  !props_get(&bag, "x_min") && !props_get(&bag, "x_max"),
                                  props_float(&bag, "x_min", 0.0f), props_float(&bag, "x_max", 1.0f),
                                  !props_get(&bag, "y_min") && !props_get(&bag, "y_max"),
                                  props_float(&bag, "y_min", 0.0f), props_float(&bag, "y_max", 1.0f));

        if (props_get(&bag, "grid_color"))
            aroma_chart_set_grid_color(built, props_color(&bag, "grid_color", 0x00000000));
        if (props_get(&bag, "frame_color"))
            aroma_chart_set_frame_color(built, props_color(&bag, "frame_color", 0x00000000));
        if (props_get(&bag, "text_color"))
            aroma_chart_set_text_color(built, props_color(&bag, "text_color", 0x00000000));
        if (props_get(&bag, "line_thickness"))
            aroma_chart_set_line_thickness(built, props_float(&bag, "line_thickness", 2.0f));
        if (props_get(&bag, "bar_gap"))
            aroma_chart_set_bar_gap(built, props_float(&bag, "bar_gap", -1.0f));

        if (props_get(&bag, "pad_left") || props_get(&bag, "pad_top") ||
            props_get(&bag, "pad_right") || props_get(&bag, "pad_bottom"))
            aroma_chart_set_padding(built, props_int(&bag, "pad_left", AROMA_CHART_PAD_LEFT),
                                    props_int(&bag, "pad_top", AROMA_CHART_PAD_TOP),
                                    props_int(&bag, "pad_right", AROMA_CHART_PAD_RIGHT),
                                    props_int(&bag, "pad_bottom", AROMA_CHART_PAD_BOTTOM));

        aroma_chart_set_furniture(built, props_bool(&bag, "grid", true),
                                  props_bool(&bag, "frame", true));

        AromaFont *tick_font = resolve_size_font(props_int(&bag, "size", 12));
        if (!tick_font)
            tick_font = _widget_font;
        if (tick_font)
            aroma_chart_set_font(built, tick_font);
        else
            LOG_WARNING("No font available for Chart axis labels (size %d); register it with IncenseRegisterFontSize",
                        props_int(&bag, "size", 12));
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static int m3_collect_item_labels(IncenseNode *node, const char *item_name,
                                  int max_items, char **bufs,
                                  const char **labels)
{
    IncenseNode *items[MAX_ITEM_NODES];
    int n = collect_item_nodes(node, item_name, items,
                               max_items < MAX_ITEM_NODES ? max_items
                                                          : MAX_ITEM_NODES);
    for (int i = 0; i < n; ++i)
    {
        PropBag ib;
        props_collect(items[i], &ib);
        bufs[i] = props_str_dup(&ib, "text", "");
        if (!bufs[i])
            bufs[i] = strdup("");
        labels[i] = bufs[i] ? bufs[i] : "";
        props_free(&ib);
    }
    return n;
}

static void m3_free_item_labels(char **bufs, int n)
{
    for (int i = 0; i < n; ++i)
        free(bufs[i]);
}

static int m3_collect_optional_nodes(IncenseNode *node, const char *item_name,
                                     IncenseNode *out[], int max_out)
{
    int count = 0;
    if (!node || !item_name || !out || max_out <= 0)
        return 0;
    for (IncenseNode *cur = node->first_child; cur && count < max_out;
         cur = cur->next_sibling)
    {
        if (cur && cur->type == INCENSE_OBJECT && cur->name &&
            strcmp(cur->name, item_name) == 0)
            out[count++] = cur;
    }
    return count;
}

static AromaNode *build_fab(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const size_names[] = {"small", "regular", "large"};
    static const int size_values[] = {AROMA_FAB_SMALL, AROMA_FAB_REGULAR,
                                      AROMA_FAB_LARGE};
    AromaFabSize fab_size = (AromaFabSize)match_enum(
        node, &bag, "size", AROMA_FAB_REGULAR, size_names, size_values, 3,
        "FAB size", "small, regular, large");
    static const char *const variant_names[] = {"primary", "tonal", "surface"};
    static const int variant_values[] = {AROMA_FAB_PRIMARY, AROMA_FAB_TONAL,
                                         AROMA_FAB_SURFACE};
    AromaFabVariant variant = (AromaFabVariant)match_enum(
        node, &bag, "variant", AROMA_FAB_PRIMARY, variant_names, variant_values,
        3, "FAB variant", "primary, tonal, surface");
    char *label = props_str_dup(&bag, "label", "");
    AromaNode *built = aroma_fab_create(parent, props_int(&bag, "x", 0),
                                        props_int(&bag, "y", 0), fab_size,
                                        variant);
    if (built)
    {
        if (label && label[0])
            aroma_fab_set_label(built, label);
        const char *icon = props_get(&bag, "icon");
        if (icon && icon[0])
        {
            const char *resolved = resolve_icon(icon);
            aroma_fab_set_icon(built, resolved ? resolved : icon,
                               ctx->icon_font ? ctx->icon_font : _widget_font);
        }
        aroma_fab_set_font(built, _widget_font);
        CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
        if (on_click)
            aroma_fab_set_on_click(built, bridge_void_ptr, on_click);
        if (props_bool(&bag, "disabled", false))
            aroma_fab_set_disabled(built, true);
        if (props_get(&bag, "color") || props_get(&bag, "text_color"))
            aroma_fab_set_colors(built, props_color(&bag, "color", 0xFF6750A4),
                                 props_color(&bag, "text_color", 0xFFFFFFFF));
        aroma_fab_setup_events(built, NULL, NULL);
    }
    free(label);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_badge(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    int count = props_int(&bag, "count", props_int(&bag, "value", 0));
    AromaNode *built = aroma_badge_create(parent, props_int(&bag, "x", 0),
                                          props_int(&bag, "y", 0), count);
    if (built)
    {
        aroma_badge_set_max(built, props_int(&bag, "max_count", 99));
        if (props_get(&bag, "dot"))
            aroma_badge_set_dot(built, props_bool(&bag, "dot", false));
        aroma_badge_set_font(built, _widget_font);
        if (props_get(&bag, "color") || props_get(&bag, "text_color"))
            aroma_badge_set_colors(built, props_color(&bag, "color", 0xFFB3261E),
                                   props_color(&bag, "text_color", 0xFFFFFFFF));
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_top_app_bar(IncenseNode *node, AromaNode *sp,
                                    BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const variant_names[] = {"small", "center", "medium",
                                                "large"};
    static const int variant_values[] = {AROMA_TOP_APP_BAR_SMALL,
                                         AROMA_TOP_APP_BAR_CENTER,
                                         AROMA_TOP_APP_BAR_MEDIUM,
                                         AROMA_TOP_APP_BAR_LARGE};
    AromaTopAppBarVariant variant = (AromaTopAppBarVariant)match_enum(
        node, &bag, "variant", AROMA_TOP_APP_BAR_SMALL, variant_names,
        variant_values, 4, "top app bar variant",
        "small, center, medium, large");
    int def_height = variant == AROMA_TOP_APP_BAR_LARGE
                         ? 152
                         : variant == AROMA_TOP_APP_BAR_MEDIUM ? 112 : 64;
    char *title = props_str_dup(&bag, "title", "");
    char *subtitle = props_str_dup(&bag, "subtitle", "");
    AromaNode *built = aroma_top_app_bar_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 360),
        props_int(&bag, "height", def_height), title ? title : "", variant);
    if (built)
    {
        aroma_top_app_bar_set_font(built, _widget_font);
        if (subtitle && subtitle[0])
            aroma_top_app_bar_set_subtitle(built, subtitle);
        const char *icon = props_get(&bag, "icon");
        if (icon && icon[0])
        {
            const char *resolved = resolve_icon(icon);
            aroma_top_app_bar_set_leading_icon(
                built, resolved ? resolved : icon,
                ctx->icon_font ? ctx->icon_font : _widget_font);
        }
        CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
        if (on_click)
            aroma_top_app_bar_set_on_leading_click(built, bridge_void_ptr,
                                                   on_click);
        if (props_get(&bag, "color") || props_get(&bag, "text_color"))
            aroma_top_app_bar_set_colors(
                built, props_color(&bag, "color", 0),
                props_color(&bag, "text_color", 0));
        aroma_top_app_bar_setup_events(built, NULL, NULL);
    }
    free(title);
    free(subtitle);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_navigation_bar(IncenseNode *node, AromaNode *sp,
                                       BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *bufs[AROMA_NAVIGATION_BAR_MAX] = {0};
    const char *labels[AROMA_NAVIGATION_BAR_MAX] = {0};
    int n = m3_collect_item_labels(node, "Item", AROMA_NAVIGATION_BAR_MAX,
                                   bufs, labels);
    AromaNode *built = NULL;
    if (n > 0)
        built = aroma_navigation_bar_create(
            parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
            props_int(&bag, "width", 360), props_int(&bag, "height", 80),
            labels, n);
    if (built)
    {
        IncenseNode *items[MAX_ITEM_NODES];
        int item_count = collect_item_nodes(node, "Item", items,
                                            AROMA_NAVIGATION_BAR_MAX);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ib;
            props_collect(items[i], &ib);
            const char *icon = props_get(&ib, "icon");
            if (icon && icon[0])
            {
                const char *resolved = resolve_icon(icon);
                aroma_navigation_bar_set_icon(
                    built, i, resolved ? resolved : icon,
                    ctx->icon_font ? ctx->icon_font : _widget_font);
            }
            if (props_get(&ib, "badge"))
                aroma_navigation_bar_set_badge(built, i,
                                               props_int(&ib, "badge", 0));
            props_free(&ib);
        }
        aroma_navigation_bar_set_font(built, _widget_font);
        aroma_navigation_bar_set_icon_font(
            built, ctx->icon_font ? ctx->icon_font : _widget_font);
        int sel = props_int(&bag, "selected", 0);
        if (sel > 0)
            aroma_navigation_bar_set_selected(built, sel);
        CallbackEntry *on_select = resolve_callback(node, &bag, "on_select");
        if (on_select)
            aroma_navigation_bar_set_on_select(built, bridge_node_int,
                                               on_select);
        aroma_navigation_bar_setup_events(built, NULL, NULL);
    }
    m3_free_item_labels(bufs, n);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_navigation_rail(IncenseNode *node, AromaNode *sp,
                                        BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *bufs[AROMA_NAVIGATION_RAIL_MAX] = {0};
    const char *labels[AROMA_NAVIGATION_RAIL_MAX] = {0};
    int n = m3_collect_item_labels(node, "Item", AROMA_NAVIGATION_RAIL_MAX,
                                   bufs, labels);
    AromaNode *built = NULL;
    if (n > 0)
        built = aroma_navigation_rail_create(
            parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
            props_int(&bag, "width", 80), props_int(&bag, "height", 640),
            labels, n);
    if (built)
    {
        IncenseNode *items[MAX_ITEM_NODES];
        int item_count = collect_item_nodes(node, "Item", items,
                                            AROMA_NAVIGATION_RAIL_MAX);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ib;
            props_collect(items[i], &ib);
            const char *icon = props_get(&ib, "icon");
            if (icon && icon[0])
            {
                const char *resolved = resolve_icon(icon);
                aroma_navigation_rail_set_icon(
                    built, i, resolved ? resolved : icon,
                    ctx->icon_font ? ctx->icon_font : _widget_font);
            }
            if (props_get(&ib, "badge"))
                aroma_navigation_rail_set_badge(built, i,
                                                props_int(&ib, "badge", 0));
            props_free(&ib);
        }
        aroma_navigation_rail_set_font(built, _widget_font);
        aroma_navigation_rail_set_icon_font(
            built, ctx->icon_font ? ctx->icon_font : _widget_font);
        const char *menu_icon = props_get(&bag, "menu_icon");
        if (menu_icon && menu_icon[0])
        {
            const char *resolved = resolve_icon(menu_icon);
            aroma_navigation_rail_set_menu_icon(
                built, resolved ? resolved : menu_icon,
                ctx->icon_font ? ctx->icon_font : _widget_font);
        }
        if (props_bool(&bag, "expanded", false))
            aroma_navigation_rail_set_expanded(built, true);
        int sel = props_int(&bag, "selected", 0);
        if (sel > 0)
            aroma_navigation_rail_set_selected(built, sel);
        CallbackEntry *on_select = resolve_callback(node, &bag, "on_select");
        if (on_select)
            aroma_navigation_rail_set_on_select(built, bridge_node_int,
                                                on_select);
        CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
        if (on_click)
            aroma_navigation_rail_set_on_menu_click(built, bridge_void_ptr,
                                                    on_click);
        aroma_navigation_rail_setup_events(built, NULL, NULL);
    }
    m3_free_item_labels(bufs, n);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_navigation_drawer(IncenseNode *node, AromaNode *sp,
                                          BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const variant_names[] = {"standard", "modal"};
    static const int variant_values[] = {AROMA_NAVIGATION_DRAWER_STANDARD,
                                         AROMA_NAVIGATION_DRAWER_MODAL};
    AromaNavigationDrawerVariant variant =
        (AromaNavigationDrawerVariant)match_enum(
            node, &bag, "variant", AROMA_NAVIGATION_DRAWER_STANDARD,
            variant_names, variant_values, 2, "navigation drawer variant",
            "standard, modal");
    char *bufs[AROMA_NAVIGATION_DRAWER_MAX] = {0};
    const char *labels[AROMA_NAVIGATION_DRAWER_MAX] = {0};
    int n = m3_collect_item_labels(node, "Item", AROMA_NAVIGATION_DRAWER_MAX,
                                   bufs, labels);
    AromaNode *built = NULL;
    if (n > 0)
        built = aroma_navigation_drawer_create(
            parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
            props_int(&bag, "width", 360), props_int(&bag, "height", 640),
            variant, labels, n);
    if (built)
    {
        IncenseNode *items[MAX_ITEM_NODES];
        int item_count = collect_item_nodes(node, "Item", items,
                                            AROMA_NAVIGATION_DRAWER_MAX);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ib;
            props_collect(items[i], &ib);
            const char *icon = props_get(&ib, "icon");
            if (icon && icon[0])
            {
                const char *resolved = resolve_icon(icon);
                aroma_navigation_drawer_set_icon(
                    built, i, resolved ? resolved : icon,
                    ctx->icon_font ? ctx->icon_font : _widget_font);
            }
            props_free(&ib);
        }
        char *title = props_str_dup(&bag, "title", props_get(&bag, "header"));
        char *subtitle = props_str_dup(&bag, "subtitle", "");
        if (title || subtitle)
            aroma_navigation_drawer_set_header(built, title ? title : "",
                                               subtitle ? subtitle : "");
        free(title);
        free(subtitle);
        aroma_navigation_drawer_set_font(built, _widget_font);
        aroma_navigation_drawer_set_icon_font(
            built, ctx->icon_font ? ctx->icon_font : _widget_font);
        int sel = props_int(&bag, "selected", 0);
        if (sel > 0)
            aroma_navigation_drawer_set_selected(built, sel);
        CallbackEntry *on_select = resolve_callback(node, &bag, "on_select");
        if (on_select)
            aroma_navigation_drawer_set_on_select(built, bridge_node_int,
                                                  on_select);
        CallbackEntry *on_dismiss = resolve_callback(node, &bag, "on_dismiss");
        if (on_dismiss)
            aroma_navigation_drawer_set_on_dismiss(built, bridge_void_ptr,
                                                   on_dismiss);
        aroma_navigation_drawer_setup_events(built, NULL, NULL);
        if (variant == AROMA_NAVIGATION_DRAWER_MODAL &&
            props_bool(&bag, "open", false))
            aroma_navigation_drawer_show(built);
    }
    m3_free_item_labels(bufs, n);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_bottom_sheet(IncenseNode *node, AromaNode *sp,
                                     BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const variant_names[] = {"standard", "modal"};
    static const int variant_values[] = {AROMA_BOTTOM_SHEET_STANDARD,
                                         AROMA_BOTTOM_SHEET_MODAL};
    AromaBottomSheetVariant variant = (AromaBottomSheetVariant)match_enum(
        node, &bag, "variant", AROMA_BOTTOM_SHEET_MODAL, variant_names,
        variant_values, 2, "bottom sheet variant", "standard, modal");
    AromaNode *built = aroma_bottom_sheet_create(
        parent, props_int(&bag, "height", 320), variant);
    if (built)
    {
        char *title = props_str_dup(&bag, "title", "");
        char *message = props_str_dup(&bag, "message", "");
        if (title && title[0])
            aroma_bottom_sheet_set_title(built, title);
        if (message && message[0])
            aroma_bottom_sheet_set_message(built, message);
        free(title);
        free(message);
        aroma_bottom_sheet_set_font(built, _widget_font);
        aroma_bottom_sheet_set_draggable(built,
                                         props_bool(&bag, "draggable", true));
        aroma_bottom_sheet_set_dismiss_on_scrim(
            built, props_bool(&bag, "dismiss_on_scrim", true));
        CallbackEntry *on_dismiss = resolve_callback(node, &bag, "on_dismiss");
        if (on_dismiss)
            aroma_bottom_sheet_set_on_dismiss(built, bridge_void_ptr,
                                              on_dismiss);
        IncenseNode *items[MAX_ITEM_NODES];
        int item_count = collect_item_nodes(node, "Action", items,
                                            MAX_ITEM_NODES);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ab;
            props_collect(items[i], &ab);
            char *text = props_str_dup(&ab, "text", props_get(&ab, "label"));
            CallbackEntry *cb = resolve_callback(items[i], &ab, "on_click");
            if (text && text[0])
                aroma_bottom_sheet_add_action(built, text,
                                              cb ? bridge_void_ptr : NULL, cb);
            free(text);
            props_free(&ab);
        }
        AromaNode *content = aroma_bottom_sheet_get_content_area(built);
        build_children(node, content ? content : built, ctx);
        aroma_bottom_sheet_setup_events(built, NULL, NULL);
        if (props_bool(&bag, "open", false))
            aroma_bottom_sheet_show(built);
        if (node)
            node->id = built->node_id;
        int zi = props_int(&bag, "z_index", 0);
        if (zi)
            aroma_node_set_z_index(built, zi);
        int vis = props_int(&bag, "visible", -1);
        if (vis >= 0)
            aroma_node_set_hidden(built, vis == 0);
    }
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_segmented_button(IncenseNode *node, AromaNode *sp,
                                         BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *bufs[AROMA_SEGMENTED_BUTTON_MAX] = {0};
    const char *labels[AROMA_SEGMENTED_BUTTON_MAX] = {0};
    int n = m3_collect_item_labels(node, "Segment", AROMA_SEGMENTED_BUTTON_MAX,
                                   bufs, labels);
    AromaNode *built = NULL;
    if (n > 0)
        built = aroma_segmented_button_create(
            parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
            props_int(&bag, "width", 360), props_int(&bag, "height", 40),
            labels, n, props_bool(&bag, "multi_select", false));
    if (built)
    {
        aroma_segmented_button_set_font(built, _widget_font);
        IncenseNode *items[MAX_ITEM_NODES];
        int item_count = collect_item_nodes(node, "Segment", items,
                                            AROMA_SEGMENTED_BUTTON_MAX);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ib;
            props_collect(items[i], &ib);
            const char *icon = props_get(&ib, "icon");
            if (icon && icon[0])
            {
                const char *resolved = resolve_icon(icon);
                aroma_segmented_button_set_icon(
                    built, i, resolved ? resolved : icon,
                    ctx->icon_font ? ctx->icon_font : _widget_font);
            }
            props_free(&ib);
        }
        int sel = props_int(&bag, "selected", 0);
        if (sel > 0)
            aroma_segmented_button_set_selected(built, sel, true);
        CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
        if (on_change)
            aroma_segmented_button_set_on_change(built, bridge_node_int,
                                                 on_change);
        aroma_segmented_button_setup_events(built, NULL, NULL);
    }
    m3_free_item_labels(bufs, n);
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static void bridge_range_change(AromaNode *node, float start_value,
                                float end_value, void *ud)
{
    CallbackEntry *e = ud;
    if (e && e->fn && e->type == INCENSE_CALLBACK_NODE_FLOAT_FLOAT_PTR)
        ((void (*)(AromaNode *, float, float, void *))e->fn)(
            node, start_value, end_value, e->userdata);
}

static AromaNode *build_range_slider(IncenseNode *node, AromaNode *sp,
                                     BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    float mn = props_float(&bag, "min", 0.0f);
    float mx = props_float(&bag, "max", 100.0f);
    if (mn >= mx)
    {
        ERR_SYNTAX_N(node, "RangeSlider min (%g) >= max (%g)", mn, mx);
        mn = 0.0f;
        mx = 100.0f;
    }
    float start = props_float(&bag, "start", mn);
    float end = props_float(&bag, "value", mx);
    AromaNode *built = aroma_range_slider_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 240), props_int(&bag, "height", 48), mn, mx,
        start, end);
    if (built)
    {
        if (props_get(&bag, "step"))
            aroma_range_slider_set_step(built, props_float(&bag, "step", 0.0f));
        aroma_range_slider_set_ticks(built, props_int(&bag, "ticks", 0));
        CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
        if (on_change)
            aroma_range_slider_set_on_change(built, bridge_range_change,
                                             on_change);
        aroma_range_slider_setup_events(built, NULL, NULL);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_circular_progress(IncenseNode *node, AromaNode *sp,
                                          BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_circular_progress_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "size", 48), props_int(&bag, "thickness", 4));
    if (built)
    {
        static const char *const type_names[] = {"determinate",
                                                 "indeterminate"};
        static const int type_values[] = {0, 1};
        int type = match_enum(node, &bag, "type", 0, type_names, type_values,
                              2, "circular progress type",
                              "determinate, indeterminate");
        if (type == 1)
            aroma_circular_progress_set_indeterminate(built, true);
        else
            aroma_circular_progress_set_progress(
                built, props_float(&bag, "value", 0.0f));
        if (props_get(&bag, "track_color") ||
            props_get(&bag, "indicator_color"))
            aroma_circular_progress_set_colors(
                built, props_color(&bag, "track_color", 0xFFE7E0EC),
                props_color(&bag, "indicator_color", 0xFF6750A4));
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_search_bar(IncenseNode *node, AromaNode *sp,
                                   BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *placeholder = props_str_dup(&bag, "placeholder", "Search");
    AromaNode *built = aroma_search_bar_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 320), props_int(&bag, "height", 56),
        placeholder ? placeholder : "Search");
    free(placeholder);
    if (built)
    {
        char *text = props_str_dup(&bag, "text", "");
        if (text)
            aroma_search_bar_set_text(built, text);
        free(text);
        aroma_search_bar_set_font(built, _widget_font);
        CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
        if (on_change)
            aroma_search_bar_set_on_change(built, bridge_textbox_change,
                                           on_change);
        CallbackEntry *on_submit = resolve_callback(node, &bag, "on_submit");
        if (on_submit)
            aroma_search_bar_set_on_submit(built, bridge_textbox_change,
                                           on_submit);
        CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
        if (on_click)
            aroma_search_bar_set_on_trailing_click(built, bridge_void_ptr,
                                                   on_click);
        aroma_search_bar_setup_events(built, NULL, NULL);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_bottom_app_bar(IncenseNode *node, AromaNode *sp,
                                         BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_bottom_app_bar_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 360), props_int(&bag, "height", 80));
    if (built)
    {
        IncenseNode *items[AROMA_BOTTOM_APP_BAR_ACTION_MAX];
        int item_count = m3_collect_optional_nodes(
            node, "Action", items, AROMA_BOTTOM_APP_BAR_ACTION_MAX);
        AromaFont *ifont = ctx->icon_font ? ctx->icon_font : _widget_font;
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ab;
            props_collect(items[i], &ab);
            const char *icon = props_get(&ab, "icon");
            const char *resolved = icon && icon[0] ? resolve_icon(icon) : NULL;
            CallbackEntry *cb = resolve_callback(items[i], &ab, "on_click");
            if (icon && icon[0])
                aroma_bottom_app_bar_add_action(
                    built, resolved ? resolved : icon, ifont,
                    cb ? bridge_void_ptr : NULL, cb);
            props_free(&ab);
        }
        const char *fab_icon = props_get(&bag, "fab_icon");
        CallbackEntry *fab_cb = resolve_callback(node, &bag, "on_click");
        if (fab_icon && fab_icon[0])
        {
            const char *resolved = resolve_icon(fab_icon);
            aroma_bottom_app_bar_set_fab(
                built, resolved ? resolved : fab_icon, ifont,
                fab_cb ? bridge_void_ptr : NULL, fab_cb);
        }
        else if (fab_cb)
        {
            aroma_bottom_app_bar_set_fab(built, "+", _widget_font,
                                         bridge_void_ptr, fab_cb);
        }
        if (props_get(&bag, "fab_visible"))
            aroma_bottom_app_bar_set_fab_visible(
                built, props_bool(&bag, "fab_visible", true));
        if (props_get(&bag, "color") || props_get(&bag, "text_color"))
            aroma_bottom_app_bar_set_colors(
                built, props_color(&bag, "color", 0),
                props_color(&bag, "text_color", 0));
        aroma_bottom_app_bar_setup_events(built, NULL, NULL);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_side_sheet(IncenseNode *node, AromaNode *sp,
                                   BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const variant_names[] = {"standard", "modal"};
    static const int variant_values[] = {AROMA_SIDE_SHEET_STANDARD,
                                         AROMA_SIDE_SHEET_MODAL};
    AromaSideSheetVariant variant = (AromaSideSheetVariant)match_enum(
        node, &bag, "variant", AROMA_SIDE_SHEET_MODAL, variant_names,
        variant_values, 2, "side sheet variant", "standard, modal");
    AromaNode *built = aroma_side_sheet_create(
        parent, props_int(&bag, "width", 320), variant);
    if (built)
    {
        char *title = props_str_dup(&bag, "title", "");
        if (title && title[0])
            aroma_side_sheet_set_title(built, title);
        free(title);
        aroma_side_sheet_set_font(built, _widget_font);
        aroma_side_sheet_set_icon_font(
            built, ctx->icon_font ? ctx->icon_font : _widget_font);
        if (props_get(&bag, "show_back"))
            aroma_side_sheet_set_show_back(built,
                                           props_bool(&bag, "show_back", false));
        if (props_get(&bag, "show_close"))
            aroma_side_sheet_set_show_close(
                built, props_bool(&bag, "show_close", true));
        CallbackEntry *on_back = resolve_callback(node, &bag, "on_back");
        if (on_back)
            aroma_side_sheet_set_on_back(built, bridge_void_ptr, on_back);
        aroma_side_sheet_set_dismiss_on_scrim(
            built, props_bool(&bag, "dismiss_on_scrim", true));
        CallbackEntry *on_dismiss = resolve_callback(node, &bag, "on_dismiss");
        if (on_dismiss)
            aroma_side_sheet_set_on_dismiss(built, bridge_void_ptr, on_dismiss);

        IncenseNode *items[MAX_ITEM_NODES];
        int item_count = m3_collect_optional_nodes(node, "Action", items,
                                                   MAX_ITEM_NODES);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ab;
            props_collect(items[i], &ab);
            char *text = props_str_dup(&ab, "text", props_get(&ab, "label"));
            CallbackEntry *cb = resolve_callback(items[i], &ab, "on_click");
            if (text && text[0])
                aroma_side_sheet_add_action(built, text,
                                            cb ? bridge_void_ptr : NULL, cb);
            free(text);
            props_free(&ab);
        }
        AromaNode *content = aroma_side_sheet_get_content_area(built);
        build_children(node, content ? content : built, ctx);
        aroma_side_sheet_setup_events(built, NULL, NULL);
        if (variant == AROMA_SIDE_SHEET_MODAL &&
            props_bool(&bag, "open", false))
            aroma_side_sheet_show(built);
        if (node)
            node->id = built->node_id;
        int zi = props_int(&bag, "z_index", 0);
        if (zi)
            aroma_node_set_z_index(built, zi);
        int vis = props_int(&bag, "visible", -1);
        if (vis >= 0)
            aroma_node_set_hidden(built, vis == 0);
    }
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_text_field(IncenseNode *node, AromaNode *sp,
                                   BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    static const char *const variant_names[] = {"filled", "outlined"};
    static const int variant_values[] = {AROMA_TEXT_FIELD_FILLED,
                                         AROMA_TEXT_FIELD_OUTLINED};
    AromaTextFieldVariant variant = (AromaTextFieldVariant)match_enum(
        node, &bag, "variant", AROMA_TEXT_FIELD_FILLED, variant_names,
        variant_values, 2, "text field variant", "filled, outlined");
    char *label = props_str_dup(&bag, "label", "");
    AromaNode *built = aroma_text_field_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 280), props_int(&bag, "height", 56),
        label ? label : "", variant);
    free(label);
    if (built)
    {
        char *text = props_str_dup(&bag, "text", "");
        if (text && text[0])
            aroma_text_field_set_text(built, text);
        free(text);
        char *placeholder = props_str_dup(&bag, "placeholder", "");
        if (placeholder && placeholder[0])
            aroma_text_field_set_placeholder(built, placeholder);
        free(placeholder);
        char *sup = props_str_dup(&bag, "supporting_text", "");
        if (sup && sup[0])
            aroma_text_field_set_supporting_text(built, sup);
        free(sup);
        char *prefix = props_str_dup(&bag, "prefix", "");
        if (prefix && prefix[0])
            aroma_text_field_set_prefix(built, prefix);
        free(prefix);
        char *suffix = props_str_dup(&bag, "suffix", "");
        if (suffix && suffix[0])
            aroma_text_field_set_suffix(built, suffix);
        free(suffix);
        if (props_get(&bag, "max_length"))
            aroma_text_field_set_max_length(built,
                                            props_int(&bag, "max_length", 0));
        if (props_bool(&bag, "password", false))
            aroma_text_field_set_password(built, true);
        if (props_bool(&bag, "disabled", false))
            aroma_text_field_set_disabled(built, true);
        if (props_get(&bag, "error") || props_get(&bag, "error_text"))
        {
            char *err_text = props_str_dup(&bag, "error_text", "");
            aroma_text_field_set_error(
                built, props_bool(&bag, "error", err_text && err_text[0] != '\0'),
                err_text ? err_text : "");
            free(err_text);
        }
        aroma_text_field_set_font(built, _widget_font);
        AromaFont *ifont = ctx->icon_font ? ctx->icon_font : _widget_font;
        const char *licon = props_get(&bag, "icon");
        if (licon && licon[0])
        {
            const char *resolved = resolve_icon(licon);
            aroma_text_field_set_leading_icon(built, resolved ? resolved : licon,
                                              ifont);
        }
        const char *ticon = props_get(&bag, "trailing_icon");
        if (ticon && ticon[0])
        {
            const char *resolved = resolve_icon(ticon);
            aroma_text_field_set_trailing_icon(built, resolved ? resolved : ticon,
                                               ifont);
        }
        CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
        if (on_change)
            aroma_text_field_set_on_change(built, bridge_textbox_change,
                                           on_change);
        CallbackEntry *on_submit = resolve_callback(node, &bag, "on_submit");
        if (on_submit)
            aroma_text_field_set_on_submit(built, bridge_textbox_change,
                                           on_submit);
        CallbackEntry *on_click = resolve_callback(node, &bag, "on_click");
        if (on_click)
            aroma_text_field_set_on_trailing_click(built, bridge_void_ptr,
                                                   on_click);
        aroma_text_field_setup_events(built, NULL, NULL);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_rich_tooltip(IncenseNode *node, AromaNode *sp,
                                     BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *title = props_str_dup(&bag, "title", "");
    char *text = props_str_dup(&bag, "text", "");
    AromaNode *built = aroma_rich_tooltip_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 280), title ? title : "", text ? text : "");
    free(title);
    free(text);
    if (built)
    {
        aroma_rich_tooltip_set_font(built, _widget_font);
        if (props_get(&bag, "anchor_x") || props_get(&bag, "anchor_y") ||
            props_get(&bag, "anchor_width") || props_get(&bag, "anchor_height"))
        {
            static const char *const pos_names[] = {"top", "bottom", "left",
                                                    "right"};
            static const int pos_values[] = {
                AROMA_TOOLTIP_TOP, AROMA_TOOLTIP_BOTTOM, AROMA_TOOLTIP_LEFT,
                AROMA_TOOLTIP_RIGHT};
            AromaTooltipPlacement placement =
                (AromaTooltipPlacement)match_enum(
                    node, &bag, "position", AROMA_TOOLTIP_BOTTOM, pos_names,
                    pos_values, 4, "rich tooltip position",
                    "top, bottom, left, right");
            aroma_rich_tooltip_set_anchor(
                built, props_int(&bag, "anchor_x", 0),
                props_int(&bag, "anchor_y", 0),
                props_int(&bag, "anchor_width", 48),
                props_int(&bag, "anchor_height", 48), placement);
        }
        aroma_rich_tooltip_set_dismiss_on_outside(
            built, props_bool(&bag, "dismiss_on_outside", true));
        CallbackEntry *on_dismiss = resolve_callback(node, &bag, "on_dismiss");
        if (on_dismiss)
            aroma_rich_tooltip_set_on_dismiss(built, bridge_void_ptr,
                                              on_dismiss);
        IncenseNode *items[MAX_ITEM_NODES];
        int item_count = m3_collect_optional_nodes(node, "Action", items,
                                                   MAX_ITEM_NODES);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ab;
            props_collect(items[i], &ab);
            char *label = props_str_dup(&ab, "text", props_get(&ab, "label"));
            CallbackEntry *cb = resolve_callback(items[i], &ab, "on_click");
            if (label && label[0])
                aroma_rich_tooltip_add_action(built, label,
                                              cb ? bridge_void_ptr : NULL, cb);
            free(label);
            props_free(&ab);
        }
        aroma_rich_tooltip_setup_events(built, NULL, NULL);
        if (props_bool(&bag, "open", false))
            aroma_rich_tooltip_show(built);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static AromaNode *build_pull_to_refresh(IncenseNode *node, AromaNode *sp,
                                        BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    AromaNode *built = aroma_pull_to_refresh_create(
        parent, props_int(&bag, "x", 0), props_int(&bag, "y", 0),
        props_int(&bag, "width", 360), props_int(&bag, "height", 480));
    if (built)
    {
        if (props_get(&bag, "threshold"))
            aroma_pull_to_refresh_set_threshold(
                built, props_int(&bag, "threshold", 80));
        CallbackEntry *on_refresh = resolve_callback(node, &bag, "on_refresh");
        if (on_refresh)
            aroma_pull_to_refresh_set_on_refresh(built, bridge_void_ptr,
                                                 on_refresh);
        if (props_bool(&bag, "refreshing", false))
            aroma_pull_to_refresh_set_refreshing(built, true);
        AromaNode *content = aroma_pull_to_refresh_get_content_area(built);
        build_children(node, content ? content : built, ctx);
        aroma_pull_to_refresh_setup_events(built, NULL, NULL);
        if (node)
            node->id = built->node_id;
        int zi = props_int(&bag, "z_index", 0);
        if (zi)
            aroma_node_set_z_index(built, zi);
        int vis = props_int(&bag, "visible", -1);
        if (vis >= 0)
            aroma_node_set_hidden(built, vis == 0);
    }
    apply_widget_animations(built, &bag, node);
    maybe_register(&bag, built, ctx);
    props_free(&bag);
    return built;
}

static AromaNode *build_search_view(IncenseNode *node, AromaNode *sp,
                                    BuildCtx *ctx)
{
    if (!ctx)
        return NULL;
    WIDGET_PREAMBLE(node, sp, ctx);
    char *placeholder = props_str_dup(&bag, "placeholder", "Search");
    AromaNode *built = aroma_search_view_create(
        parent, placeholder ? placeholder : "Search");
    free(placeholder);
    if (built)
    {
        char *text = props_str_dup(&bag, "text", "");
        if (text && text[0])
            aroma_search_view_set_query(built, text);
        free(text);
        aroma_search_view_set_font(built, _widget_font);
        AromaFont *ifont = ctx->icon_font ? ctx->icon_font : _widget_font;
        aroma_search_view_set_icon_font(built, ifont);
        IncenseNode *items[AROMA_SEARCH_VIEW_MAX_ITEMS];
        int item_count = m3_collect_optional_nodes(
            node, "Item", items, AROMA_SEARCH_VIEW_MAX_ITEMS);
        for (int i = 0; i < item_count; ++i)
        {
            PropBag ib;
            props_collect(items[i], &ib);
            char *it_text = props_str_dup(&ib, "text", "");
            char *it_sub = props_str_dup(&ib, "subtitle", "");
            const char *icon = props_get(&ib, "icon");
            const char *resolved = icon && icon[0] ? resolve_icon(icon) : NULL;
            if (it_text && it_text[0])
                aroma_search_view_add_suggestion(
                    built, it_text, it_sub ? it_sub : "",
                    icon && icon[0] ? (resolved ? resolved : icon) : NULL,
                    ifont);
            free(it_text);
            free(it_sub);
            props_free(&ib);
        }
        CallbackEntry *on_change = resolve_callback(node, &bag, "on_change");
        if (on_change)
            aroma_search_view_set_on_change(built, bridge_textbox_change,
                                            on_change);
        CallbackEntry *on_submit = resolve_callback(node, &bag, "on_submit");
        if (on_submit)
            aroma_search_view_set_on_submit(built, bridge_textbox_change,
                                            on_submit);
        CallbackEntry *on_select = resolve_callback(node, &bag, "on_select");
        if (on_select)
            aroma_search_view_set_on_select(built, bridge_search_select,
                                            on_select);
        CallbackEntry *on_dismiss = resolve_callback(node, &bag, "on_dismiss");
        if (on_dismiss)
            aroma_search_view_set_on_dismiss(built, bridge_void_ptr,
                                             on_dismiss);
        aroma_search_view_setup_events(built, NULL, NULL);
        if (props_bool(&bag, "open", false))
            aroma_search_view_show(built);
    }
    WIDGET_POSTAMBLE(built, bag, node, ctx);
}

static const WidgetEntry WIDGET_TABLE[] = {
    {"Action", NULL},
    {"Badge", build_badge},
    {"BottomAppBar", build_bottom_app_bar},
    {"BottomSheet", build_bottom_sheet},
    {"Button", build_button},
    {"Calendar", build_calendar},
    {"Canvas", build_canvas},
    {"Card", build_card},
    {"Carousel", build_carousel},
    {"Chart", build_chart},
    {"Checkbox", build_checkbox},
    {"Chip", build_chip},
    {"CircularProgress", build_circular_progress},
    {"Column", NULL},
    {"Container", build_container},
    {"DatePicker", build_datepicker},
    {"DebugOverlay", build_debugoverlay},
    {"Dialog", build_dialog},
    {"DialogAction", NULL},
    {"Divider", build_divider},
    {"Dropdown", build_dropdown},
    {"FAB", build_fab},
    {"GIF", build_gif},
    {"Gauge", build_gauge},
    {"Header", NULL},
    {"HeaderCell", NULL},
    {"Icon", build_icon},
    {"IconButton", build_iconbutton},
    {"Image", build_image},
    {"Item", NULL},
    {"Label", build_label},
    {"ListItem", NULL},
    {"ListView", build_listview},
    {"Loading", build_loading},
    {"Map", build_map},
    {"Marker", NULL},
    {"Menu", build_menu},
    {"MenuItem", NULL},
    {"NavigationBar", build_navigation_bar},
    {"NavigationDrawer", build_navigation_drawer},
    {"NavigationRail", build_navigation_rail},
    {"Option", NULL},
    {"Page", NULL},
    {"ProgressBar", build_progressbar},
    {"PullToRefresh", build_pull_to_refresh},
    {"RadioButton", build_radiobutton},
    {"RangeSlider", build_range_slider},
    {"RichTooltip", build_rich_tooltip},
    {"Row", NULL},
    {"ScrollView", build_scrollview},
    {"SearchBar", build_search_bar},
    {"SearchView", build_search_view},
    {"Segment", NULL},
    {"SegmentedButton", build_segmented_button},
    {"SegmentedControl", build_segmented},
    {"Separator", NULL},
    {"SideSheet", build_side_sheet},
    {"Sidebar", build_sidebar},
    {"Slider", build_slider},
    {"Snackbar", build_snackbar},
    {"Step", NULL},
    {"Stepper", build_stepper},
    {"Switch", build_switch},
    {"Tab", NULL},
    {"Table", build_table},
    {"Tabs", build_tabs},
    {"TextField", build_text_field},
    {"Textbox", build_textbox},
    {"ThreeDViewer", build_3d_viewer},
    {"TimePicker", build_timepicker},
    {"Tooltip", build_tooltip},
    {"TopAppBar", build_top_app_bar},
    {"Video", build_video},
    {"WebView", build_webview},
    {NULL, NULL}};

#define WIDGET_TABLE_COUNT (sizeof(WIDGET_TABLE) / sizeof(WIDGET_TABLE[0]) - 1)

static int widget_cmp(const void *a, const void *b)
{
    if (!a || !b)
        return 0;
    const char *key = (const char *)a;
    const WidgetEntry *entry = (const WidgetEntry *)b;
    if (!entry->name)
        return 1;
    return strcmp(key, entry->name);
}

static bool s_widget_table_checked = false;

static bool verify_widget_table_sorted(void)
{
    for (size_t i = 1; i < WIDGET_TABLE_COUNT; i++)
    {
        if (!WIDGET_TABLE[i - 1].name || !WIDGET_TABLE[i].name ||
            strcmp(WIDGET_TABLE[i - 1].name, WIDGET_TABLE[i].name) >= 0)
        {
            LOG_ERROR("FATAL: WIDGET_TABLE is not sorted: entry %zu ('%s') must come before entry %zu ('%s') for bsearch to work correctly",
                      i - 1, WIDGET_TABLE[i - 1].name ? WIDGET_TABLE[i - 1].name : "(null)",
                      i, WIDGET_TABLE[i].name ? WIDGET_TABLE[i].name : "(null)");
            s_widget_table_disabled = true;
            return false;
        }
    }
    s_widget_table_checked = true;
    return true;
}

static bool theme_decl_build(IncenseNode *root, AromaTheme *out)
{
    if (!root || !out)
        return false;
    IncenseNode *decl = NULL;
    for (IncenseNode *c = root->first_child; c; c = c->next_sibling)
    {
        if (c->type == INCENSE_OBJECT && c->name && strcmp(c->name, "Theme") == 0)
        {
            decl = c;
            break;
        }
    }
    if (!decl)
        return false;

    PropBag bag;
    props_collect(decl, &bag);

    AromaTheme t = aroma_theme_create_default();
    const char *base = props_get(&bag, "base");
    if (base && base[0])
    {
        if (strcmp(base, "dark") == 0)
            t = aroma_theme_create_dark();
        else if (strcmp(base, "high_contrast") == 0)
            t = aroma_theme_create_high_contrast();
        else if (strcmp(base, "high_contrast_dark") == 0)
            t = aroma_theme_create_high_contrast_dark();
        else if (strcmp(base, "material_black") == 0)
            t = aroma_theme_create_material_black();
        else if (strcmp(base, "light") != 0 && strcmp(base, "default") != 0)
        {
            ERR_WARN_N(decl, "Unknown Theme base '%s'", base);
            ERR_SUGGEST("Use light, dark, default, high_contrast, high_contrast_dark or material_black");
        }
    }

    t.colors.primary = props_color(&bag, "primary", t.colors.primary);
    t.colors.primary_dark = props_color(&bag, "primary_dark", t.colors.primary_dark);
    t.colors.primary_light = props_color(&bag, "primary_light", t.colors.primary_light);
    t.colors.secondary = props_color(&bag, "secondary", t.colors.secondary);
    t.colors.background = props_color(&bag, "background", t.colors.background);
    t.colors.surface = props_color(&bag, "surface", t.colors.surface);
    t.colors.text_primary = props_color(&bag, "text_primary", t.colors.text_primary);
    t.colors.text_secondary = props_color(&bag, "text_secondary", t.colors.text_secondary);
    t.colors.border = props_color(&bag, "border", t.colors.border);
    t.colors.error = props_color(&bag, "error", t.colors.error);
    t.typography.font_color = t.colors.text_primary;

    t.spacing.padding = props_int(&bag, "padding", (int)t.spacing.padding);
    t.spacing.margin = props_int(&bag, "margin", (int)t.spacing.margin);
    t.spacing.border_radius = props_int(&bag, "border_radius", (int)t.spacing.border_radius);
    t.spacing.border_width = props_int(&bag, "border_width", (int)t.spacing.border_width);
    t.spacing.shadow_offset = props_int(&bag, "shadow_offset", (int)t.spacing.shadow_offset);
    t.typography.font_size = props_int(&bag, "font_size", (int)t.typography.font_size);
    t.typography.line_height = props_int(&bag, "line_height", (int)t.typography.line_height);
    t.transition_duration_ms = props_int(&bag, "transition_ms", (int)t.transition_duration_ms);
    t.enable_shadows = props_bool(&bag, "shadows", t.enable_shadows);

    props_free(&bag);
    *out = t;
    return true;
}

bool IncenseRegistryGetTheme(const IncenseRegistry *registry, AromaTheme *out)
{
    if (!registry || !registry->has_theme || !out)
        return false;
    *out = registry->theme;
    return true;
}

static AromaNode *build_widget(IncenseNode *node, AromaNode *sp, BuildCtx *ctx)
{
    if (!node || node->type != INCENSE_OBJECT || !node->name || !ctx)
        return NULL;

    if (strcmp(node->name, "If") == 0 ||
        strcmp(node->name, "Then") == 0 ||
        strcmp(node->name, "Else") == 0 ||
        strcmp(node->name, "Theme") == 0)
    {
        return NULL;
    }

    if (!s_widget_table_checked && !s_widget_table_disabled)
        verify_widget_table_sorted();
    if (s_widget_table_disabled)
    {
        ERR_SYNTAX_N(node, "Widget table is corrupted, cannot build any widgets");
        return NULL;
    }
    const WidgetEntry *e = bsearch(node->name, WIDGET_TABLE, WIDGET_TABLE_COUNT, sizeof(WidgetEntry), widget_cmp);
    if (e)
    {
        AromaNode *built = e->build ? e->build(node, sp, ctx) : NULL;
        if (built)
        {
            /* Apply z_index centrally for every widget: builders that skip
               WIDGET_POSTAMBLE (SegmentedControl, Tabs, ...) would otherwise
               silently ignore it and fall back to declaration order, which put
               e.g. the segmented control behind the card that declares it
               after it.  Draw order and hit testing both sort on z_index, so
               honouring it here keeps the markup authoritative. */
            PropBag zbag;
            props_collect(node, &zbag);
            int zi = props_int(&zbag, "z_index", 0);
            if (zi)
                aroma_node_set_z_index(built, zi);
            props_free(&zbag);
        }
        return built;
    }
    ERR_SYNTAX_N(node, "Unknown widget type '%s'", node->name);
    ERR_SUGGEST("Check widget name spelling or add to WIDGET_TABLE");
    return NULL;
}

static bool embed_buf_append(char **result, size_t *pos, size_t *cap, const char *data, size_t len)
{
    if (!result || !pos || !cap || !data)
        return false;
    if (len == 0)
        return true;
    if (*pos + len + 1 > *cap)
    {
        size_t new_cap = (*pos + len + 1) * 2;
        if (new_cap < *cap)
            new_cap = *cap + len + 4096;
        char *nr = realloc(*result, new_cap);
        if (!nr)
            return false;
        *result = nr;
        *cap = new_cap;
    }
    memcpy(*result + *pos, data, len);
    *pos += len;
    (*result)[*pos] = '\0';
    return true;
}

static bool embed_buf_append_str(char **result, size_t *pos, size_t *cap, const char *s)
{
    if (!s)
        return true;
    return embed_buf_append(result, pos, cap, s, strlen(s));
}

static bool read_entire_file(const char *path, char **out_data, size_t *out_size);

static char *incense_resolve_embed_refs(char *content, EmbedPropStore *props)
{
    if (!content || !props || props->count == 0)
        return content;

    size_t cap = strlen(content) * 2 + 4096;
    char *result = malloc(cap);
    if (!result)
    {
        LOG_ERROR("Out of memory resolving embed references");
        return content;
    }

    size_t out_pos = 0;
    const char *p = content;

    while (*p)
    {
        const char *embed_start = strstr(p, "embed_");
        if (!embed_start)
        {
            if (!embed_buf_append_str(&result, &out_pos, &cap, p))
            {
                free(result);
                return content;
            }
            break;
        }

        if (!embed_buf_append(&result, &out_pos, &cap, p, (size_t)(embed_start - p)))
        {
            free(result);
            return content;
        }

        const char *var_start = embed_start + 6;
        const char *var_end = var_start;
        while (*var_end && (isalnum((unsigned char)*var_end) || *var_end == '_'))
        {
            var_end++;
        }

        size_t var_len = (size_t)(var_end - var_start);
        const char *replacement = NULL;
        if (var_len > 0 && var_len < 64)
        {
            char var_name[64];
            memcpy(var_name, var_start, var_len);
            var_name[var_len] = '\0';

            for (int i = 0; i < props->count; i++)
            {
                if (strcmp(props->props[i].key, var_name) == 0)
                {
                    replacement = props->props[i].value;
                    break;
                }
            }
        }

        const char *insert = replacement ? replacement : embed_start;
        size_t insert_len = replacement ? strlen(replacement) : (size_t)(var_end - embed_start);
        if (!embed_buf_append(&result, &out_pos, &cap, insert, insert_len))
        {
            free(result);
            return content;
        }

        p = var_end;
    }

    free(content);
    return result;
}
static char *incense_resolve_includes_r(const char *source, const char *base_path, EmbedStack *stack, EmbedPropStore *props)
{
    if (!source || !stack)
        return NULL;
    size_t cap = strlen(source) * 2 + 4096;
    char *result = malloc(cap);
    if (!result)
    {
        LOG_ERROR("Out of memory resolving includes");
        return NULL;
    }
    result[0] = '\0';
    size_t pos = 0;
    const char *p = source;

    while (*p)
    {
        if (*p == '@')
        {
            const char *kw = p + 1;
            while (*kw == ' ' || *kw == '\t')
                kw++;
            if (strncmp(kw, "embed", 5) == 0)
            {
                p = kw + 5;
                while (*p == ' ' || *p == '\t')
                    p++;

                if (*p != '"')
                {
                    while (*p && *p != '\n')
                        p++;
                    if (!embed_buf_append_str(&result, &pos, &cap, "// ERROR: Invalid embed syntax\n"))
                    {
                        free(result);
                        return NULL;
                    }
                    continue;
                }
                p++;
                const char *ps = p;
                while (*p && *p != '"' && *p != '\n')
                    p++;
                if (*p != '"')
                {
                    while (*p && *p != '\n')
                        p++;
                    if (!embed_buf_append_str(&result, &pos, &cap, "// ERROR: Unterminated embed path\n"))
                    {
                        free(result);
                        return NULL;
                    }
                    continue;
                }
                size_t plen = (size_t)(p - ps);
                if (plen == 0 || plen >= MAX_EMBED_PATH_LEN)
                {
                    p++;
                    if (!embed_buf_append_str(&result, &pos, &cap, "// ERROR: Invalid embed path length\n"))
                    {
                        free(result);
                        return NULL;
                    }
                    continue;
                }
                char *inc_path = malloc(plen + 1);
                if (!inc_path)
                {
                    LOG_ERROR("Out of memory resolving embed path");
                    free(result);
                    return NULL;
                }
                memcpy(inc_path, ps, plen);
                inc_path[plen] = '\0';
                p++;


                EmbedPropStore inline_props;
                memset(&inline_props, 0, sizeof(inline_props));

                while (*p == ' ' || *p == '\t' || *p == '\n')
                    p++;
                if (*p == '{')
                {
                    p++;
                    while (*p && *p != '}')
                    {
                        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == ',')
                            p++;
                        if (*p == '}')
                            break;

                        const char *key_start = p;
                        while (*p && *p != ':' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '}')
                            p++;
                        size_t key_len = p - key_start;

                        while (*p == ' ' || *p == '\t' || *p == '\n')
                            p++;
                        if (*p == ':')
                        {
                            p++;
                            while (*p == ' ' || *p == '\t' || *p == '\n')
                                p++;

                            const char *val_start = p;
                            size_t val_len = 0;
                            if (*p == '"')
                            {
                                p++;
                                val_start = p;
                                while (*p && *p != '"')
                                {
                                    if (*p == '\\' && *(p + 1))
                                        p++;
                                    p++;
                                }
                                if (*p == '"')
                                {
                                    val_len = p - val_start;
                                    p++;
                                }
                            }
                            else
                            {
                                while (*p && *p != ',' && *p != '}' && *p != ' ' && *p != '\t' && *p != '\n')
                                    p++;
                                val_len = p - val_start;
                            }

                            if (key_len > 0 && key_len < 64 && val_len > 0 && val_len < 256)
                            {
                                char key[64], value[256];
                                memcpy(key, key_start, key_len);
                                key[key_len] = '\0';
                                memcpy(value, val_start, val_len);
                                value[val_len] = '\0';


                                if (inline_props.count < MAX_EMBED_PROPS)
                                {
                                    strncpy(inline_props.props[inline_props.count].key, key, sizeof(inline_props.props[0].key) - 1);
                                    strncpy(inline_props.props[inline_props.count].value, value, sizeof(inline_props.props[0].value) - 1);
                                    inline_props.count++;
                                }


                                embed_props_add(key, value);
                            }
                        }
                        while (*p && *p != ',' && *p != '}')
                            p++;
                        if (*p == ',')
                            p++;
                    }
                    if (*p == '}')
                        p++;
                }

                char *full_path = malloc(MAX_EMBED_PATH_LEN);
                if (!full_path)
                {
                    LOG_ERROR("Out of memory resolving embed path");
                    free(inc_path);
                    free(result);
                    return NULL;
                }
                full_path[0] = '\0';
                if (base_path)
                {
                    const char *sep = strrchr(base_path, '/');
                    const char *sep2 = strrchr(base_path, '\\');
                    if (!sep || (sep2 && sep2 > sep))
                        sep = sep2;
                    if (sep)
                    {
                        size_t dl = (size_t)(sep - base_path) + 1;
                        if (dl < (size_t)MAX_EMBED_PATH_LEN)
                        {
                            memcpy(full_path, base_path, dl);
                            snprintf(full_path + dl, (size_t)MAX_EMBED_PATH_LEN - dl, "%s", inc_path);
                        }
                        else
                        {
                            snprintf(full_path, MAX_EMBED_PATH_LEN, "%s", inc_path);
                        }
                    }
                    else
                    {
                        snprintf(full_path, MAX_EMBED_PATH_LEN, "%s", inc_path);
                    }
                }
                else
                {
                    snprintf(full_path, MAX_EMBED_PATH_LEN, "%s", inc_path);
                }
                free(inc_path);
                full_path[MAX_EMBED_PATH_LEN - 1] = '\0';

                if (stack->depth >= MAX_EMBED_DEPTH)
                {
                    free(full_path);
                    if (!embed_buf_append_str(&result, &pos, &cap, "// ERROR: Maximum embed depth exceeded\n"))
                    {
                        free(result);
                        return NULL;
                    }
                    continue;
                }

                bool circular = false;
                for (size_t i = 0; i < stack->depth; i++)
                {
                    if (strcmp(stack->paths[i], full_path) == 0)
                    {
                        circular = true;
                        break;
                    }
                }
                if (circular)
                {
                    char err_buf[64 + MAX_EMBED_PATH_LEN];
                    snprintf(err_buf, sizeof(err_buf), "// ERROR: Circular embed detected: %s\n", full_path);
                    bool ok = embed_buf_append_str(&result, &pos, &cap, err_buf);
                    free(full_path);
                    if (!ok)
                    {
                        free(result);
                        return NULL;
                    }
                    continue;
                }

                char *file_content = NULL;
                size_t file_size = 0;
                if (read_entire_file(full_path, &file_content, &file_size) &&
                    file_size <= MAX_EMBED_SIZE)
                {
                    /* read_entire_file also covers Android asset lookup */
                }
                else
                {
                    free(file_content);
                    file_content = NULL;
                }
                if (!file_content)
                {
                    char err_buf[64 + MAX_EMBED_PATH_LEN];
                    snprintf(err_buf, sizeof(err_buf), "// ERROR: Failed to embed file: %s\n", full_path);
                    bool ok = embed_buf_append_str(&result, &pos, &cap, err_buf);
                    free(full_path);
                    if (!ok)
                    {
                        free(result);
                        return NULL;
                    }
                    continue;
                }


                EmbedPropStore merged_props = s_embed_props;


                for (int i = 0; i < inline_props.count; i++)
                {
                    bool found = false;
                    for (int j = 0; j < merged_props.count; j++)
                    {
                        if (strcmp(merged_props.props[j].key, inline_props.props[i].key) == 0)
                        {
                            strncpy(merged_props.props[j].value, inline_props.props[i].value,
                                    sizeof(merged_props.props[j].value) - 1);
                            found = true;
                            break;
                        }
                    }
                    if (!found && merged_props.count < MAX_EMBED_PROPS)
                    {
                        strncpy(merged_props.props[merged_props.count].key, inline_props.props[i].key,
                                sizeof(merged_props.props[0].key) - 1);
                        strncpy(merged_props.props[merged_props.count].value, inline_props.props[i].value,
                                sizeof(merged_props.props[0].value) - 1);
                        merged_props.count++;
                    }
                }


                file_content = incense_resolve_embed_refs(file_content, &merged_props);

                strncpy(stack->paths[stack->depth], full_path, MAX_EMBED_PATH_LEN - 1);
                stack->paths[stack->depth][MAX_EMBED_PATH_LEN - 1] = '\0';
                stack->depth++;
                char *processed = incense_resolve_includes_r(file_content, full_path, stack, props);
                stack->depth--;
                free(file_content);
                free(full_path);

                if (processed)
                {
                    bool ok = embed_buf_append_str(&result, &pos, &cap, processed);
                    free(processed);
                    if (!ok)
                    {
                        free(result);
                        return NULL;
                    }
                }
                else
                {
                    if (!embed_buf_append_str(&result, &pos, &cap, "// ERROR: Failed to process embedded file\n"))
                    {
                        free(result);
                        return NULL;
                    }
                }
                continue;
            }
        }
        if (!embed_buf_append(&result, &pos, &cap, p, 1))
        {
            free(result);
            return NULL;
        }
        p++;
    }
    return result;
}
static char *incense_resolve_includes(const char *source, const char *base_path)
{
    if (!source)
        return NULL;
    embed_props_clear();
    embed_props_parse_from_source(source);
    EmbedStack *stack = calloc(1, sizeof(EmbedStack));
    if (!stack)
    {
        LOG_ERROR("Out of memory resolving includes");
        return NULL;
    }
    stack->depth = 0;
    char *result = incense_resolve_includes_r(source, base_path, stack, &s_embed_props);
    free(stack);
    return result;
}

static time_t get_file_modified_time(const char *path)
{
    if (!path || !path[0])
        return 0;
    struct stat s;
    return (stat(path, &s) == 0) ? s.st_mtime : 0;
}

static bool read_entire_file(const char *path, char **out_data, size_t *out_size)
{
    if (!path || !path[0] || !out_data || !out_size)
        return false;
    *out_data = NULL;
    *out_size = 0;
    FILE *fp = fopen(path, "rb");
    if (!fp)
    {
        AromaPlatformInterface *plat = aroma_get_platform_interface();
        if (plat && plat->android_asset_exists && plat->android_asset_size && plat->android_asset_read)
        {
            /* Android packages asset source directories at the asset root,
               so "ui/shell/x.aroma" may be stored as "shell/x.aroma".  Try
               the full path, then every suffix after a separator. */
            const char *try_names[16];
            int try_count = 0;
            try_names[try_count++] = path;
            const char *scan = path;
            while (scan && *scan && try_count < 16)
            {
                const char *sep = strchr(scan, '/');
                if (!sep)
                    break;
                scan = sep + 1;
                if (*scan)
                    try_names[try_count++] = scan;
            }
            for (int ti = 0; ti < try_count; ti++)
            {
                const char *nm = try_names[ti];
                if (!nm || !nm[0])
                    continue;
                if (!plat->android_asset_exists(nm))
                    continue;
                long asz = plat->android_asset_size(nm);
                if (asz < 0 || (size_t)asz > MAX_LOAD_FILE_SIZE)
                    continue;
                char *raw = malloc((size_t)asz + 1);
                if (!raw)
                    return false;
                long got = plat->android_asset_read(nm, raw, asz);
                if (got < 0)
                {
                    free(raw);
                    continue;
                }
                raw[got] = '\0';
                *out_data = raw;
                *out_size = (size_t)got;
                return true;
            }
        }
        return false;
    }
    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        return false;
    }
    long size = ftell(fp);
    if (size < 0)
    {
        fclose(fp);
        return false;
    }
    if ((size_t)size > MAX_LOAD_FILE_SIZE)
    {
        LOG_ERROR("File '%s' exceeds maximum allowed size", path);
        fclose(fp);
        return false;
    }
    if (fseek(fp, 0, SEEK_SET) != 0)
    {
        fclose(fp);
        return false;
    }
    char *raw = malloc((size_t)size + 1);
    if (!raw)
    {
        LOG_ERROR("Out of memory reading file '%s'", path);
        fclose(fp);
        return false;
    }
    size_t rd = 0;
    if (size > 0)
    {
        rd = fread(raw, 1, (size_t)size, fp);
        if (rd != (size_t)size && ferror(fp))
        {
            LOG_ERROR("Error reading file '%s'", path);
            fclose(fp);
            free(raw);
            return false;
        }
    }
    fclose(fp);
    raw[rd] = '\0';
    *out_data = raw;
    *out_size = rd;
    return true;
}

static int find_watcher_index(const char *path)
{
    if (!path)
        return -1;
    for (int i = 0; i < s_hot_watcher_count; i++)
        if (strcmp(s_hot_watchers[i].file_path, path) == 0)
            return i;
    return -1;
}
static bool reload_hot_window(HotReloadWatcher *watcher)
{
    if (!watcher || !watcher->active || !watcher->window)
        return false;

    struct stat buffer;
    if (stat(watcher->file_path, &buffer) != 0)
    {
        if (watcher->on_error)
        {
            char e[1024];
            snprintf(e, sizeof(e), "UI file not found: %s", watcher->file_path);
            watcher->on_error(e);
        }
        return false;
    }
    char *raw = NULL;
    size_t raw_size = 0;
    if (!read_entire_file(watcher->file_path, &raw, &raw_size))
    {
        if (watcher->on_error)
        {
            char e[1024];
            snprintf(e, sizeof(e), "Cannot read UI file: %s", watcher->file_path);
            watcher->on_error(e);
        }
        return false;
    }

    embed_props_clear();
    embed_props_parse_from_source(raw);
    char *processed = incense_resolve_includes(raw, watcher->file_path);
    free(raw);
    if (!processed)
    {
        if (watcher->on_error)
            watcher->on_error("Failed to resolve embeds in UI file");
        return false;
    }
    IncenseDocument *doc = IncenseParseString(processed);
    free(processed);
    if (!doc)
    {
        if (watcher->on_error)
            watcher->on_error("Failed to parse UI file");
        return false;
    }

    IncenseStateClearObservers();
    s_conditional_count = 0;
    memset(s_conditional_states, 0, sizeof(s_conditional_states));

    err_clear();
    aroma_animation_manager_init();
    if (!s_icon_init)
        icon_build_table();
    if (!s_cb_init)
        cb_init_buckets();

    if (!doc->root || !doc->root->name || strcmp(doc->root->name, "Window") != 0)
    {
        if (watcher->on_error)
            watcher->on_error("Root object must be 'Window'");
        IncenseDestroy(doc);
        return false;
    }
    if (watcher->out_registry)
    {
        if (*watcher->out_registry)
        {
            registry_init(&(*watcher->out_registry)->reg);
        }
        else
        {
            *watcher->out_registry = calloc(1, sizeof(IncenseRegistry));
            if (*watcher->out_registry)
                registry_init(&(*watcher->out_registry)->reg);
        }
    }

    FontRegistry *freg = calloc(1, sizeof(FontRegistry));
    if (freg)
    {
        font_registry_init(freg);
        if (s_global_font_registry)
        {
            for (int i = 0; i < s_global_font_registry->count && freg->count < MAX_FONTS; i++)
                font_registry_register(freg, s_global_font_registry->items[i].name, s_global_font_registry->items[i].font);
        }
    }
    else
    {
        LOG_ERROR("Out of memory allocating font registry during hot reload");
    }

    AromaNode *root_node = (AromaNode *)watcher->window;
    AromaWindow *window_data =
        root_node && root_node->node_widget_ptr
            ? (AromaWindow *)root_node->node_widget_ptr
            : NULL;
    if (!root_node || !window_data)
    {
        IncenseDestroy(doc);
        free(freg);
        return false;
    }

    aroma_animation_cleanup_all();

    /* The framework titlebar is one of the root's children and is about to be
     * rebuilt along with the rest of the document. */
    window_data->titlebar_node = NULL;

    uint64_t child_count = root_node->child_count;
    if (child_count > AROMA_MAX_CHILD_NODES)
    {
        LOG_ERROR("Window child_count (%llu) exceeds maximum, clamping", (unsigned long long)child_count);
        child_count = AROMA_MAX_CHILD_NODES;
    }
    AromaNode *child_nodes[AROMA_MAX_CHILD_NODES];
    for (uint64_t i = 0; i < child_count; i++)
        child_nodes[i] = root_node->child_nodes[i];
    for (uint64_t i = 0; i < child_count; i++)
    {
        if (child_nodes[i])
        {
            __destroy_node_tree(child_nodes[i]);
        }
    }
    root_node->child_count = 0;
    if (root_node->child_nodes && root_node->child_capacity > 0)
        memset(root_node->child_nodes, 0,
               root_node->child_capacity * sizeof(*root_node->child_nodes));

    BuildCtx ctx = {
        .registry = (watcher->out_registry && *watcher->out_registry) ? &(*watcher->out_registry)->reg : NULL,
        .font_registry = freg,
        .default_font = watcher->font,
        .icon_font = watcher->icon_font};
    {
        AromaTheme decl_theme;
        if (watcher->out_registry && *watcher->out_registry)
            (*watcher->out_registry)->has_theme = false;
        if (theme_decl_build(doc->root, &decl_theme))
        {
            aroma_theme_set_global(&decl_theme);
            if (watcher->out_registry && *watcher->out_registry)
            {
                (*watcher->out_registry)->theme = decl_theme;
                (*watcher->out_registry)->has_theme = true;
            }
        }
    }
    int new_w = 0, new_h = 0;
    if (doc->root)
    {
        PropBag bag;
        props_collect(doc->root, &bag);
        new_w = props_int(&bag, "width", 0);
        new_h = props_int(&bag, "height", 0);
        props_free(&bag);
    }
    build_children(doc->root, root_node, &ctx);
    IncenseDestroy(doc);
    free(freg);

    int outer_w = new_w;
    int outer_h = new_h + window_data->content_inset_top;
    if (outer_w <= 0)
        outer_w = window_data->rect.width;
    if (outer_h <= window_data->content_inset_top)
        outer_h = window_data->rect.height;

    if (window_data->custom_titlebar)
    {
        AromaNode *titlebar =
            aroma_titlebar_create(root_node, window_data, outer_w);
        window_data->titlebar_node = titlebar;
    }

    if (outer_w > 0 && outer_h > 0 &&
        (window_data->rect.width != outer_w ||
         window_data->rect.height != outer_h))
    {
        window_data->rect.x = 0;
        window_data->rect.y = 0;
        window_data->rect.width = outer_w;
        window_data->rect.height = outer_h;
    }

    if (outer_w > 0 && outer_h > 0)
        aroma_node_update_layout(root_node, 0, 0, outer_w, outer_h);

    watcher->last_modified = get_file_modified_time(watcher->file_path);
    if (watcher->on_reload)
        watcher->on_reload(watcher->window);
    aroma_node_invalidate_tree(root_node);
    LOG_INFO("Hot reload: UI updated in same window from '%s'", watcher->file_path);
    return true;
}

static AromaWindow *IncenseLoadCore(const IncenseDocument *doc, AromaFont *font, AromaFont *icon_font, IncenseRegistry **out_registry)
{
    err_clear();
    aroma_animation_manager_init();
    s_conditional_count = 0;
    memset(s_conditional_states, 0, sizeof(s_conditional_states));
    if (!s_icon_init)
        icon_build_table();
    if (!s_cb_init)
        cb_init_buckets();
    if (out_registry)
        *out_registry = NULL;
    if (!doc || !doc->root)
    {
        err_add(INCENSE_ERROR_SYNTAX, 0, 0, "Invalid document or missing root node");
        return NULL;
    }
    IncenseNode *root = doc->root;
    if (!root->name || strcmp(root->name, "Window") != 0)
    {
        ERR_SYNTAX_N(root, "Root object must be 'Window', got '%s'", root->name ? root->name : "(null)");
        ERR_SUGGEST("Wrap your UI in a Window {} block");
        return NULL;
    }
    PropBag bag;
    props_collect(root, &bag);
    validate_properties(root, &bag);
    int w = props_int(&bag, "width", 800), h = props_int(&bag, "height", 600);
    if (w <= 0 || h <= 0)
    {
        w = 800;
        h = 600;
    }
    bool want_titlebar =
        props_bool(&bag, "titlebar", aroma_ui_get_custom_titlebar_default());
    char *title = props_str_dup(&bag, "title", "Incense App");
    AromaWindow *window = title ? aroma_ui_create_window_with_titlebar(
                                      title, w, h, want_titlebar)
                                : NULL;
    free(title);
    props_free(&bag);
    if (!window)
    {
        ERR_SYNTAX_N(root, "Failed to create window");
        return NULL;
    }

    IncenseRegistry *ireg = calloc(1, sizeof(IncenseRegistry));
    if (ireg)
        registry_init(&ireg->reg);
    else
        LOG_ERROR("Out of memory allocating widget registry");

    FontRegistry *freg = calloc(1, sizeof(FontRegistry));
    if (freg)
    {
        font_registry_init(freg);
        if (s_global_font_registry)
        {
            for (int i = 0; i < s_global_font_registry->count && freg->count < MAX_FONTS; i++)
                font_registry_register(freg, s_global_font_registry->items[i].name, s_global_font_registry->items[i].font);
        }
    }
    else
    {
        LOG_ERROR("Out of memory allocating font registry");
    }

    AromaNode *root_node = (AromaNode *)window;
    AromaWindow *window_data =
        root_node && root_node->node_widget_ptr
            ? (AromaWindow *)root_node->node_widget_ptr
            : NULL;
    AromaTheme decl_theme;
    if (theme_decl_build(root, &decl_theme))
    {
        aroma_theme_set_global(&decl_theme);
        if (ireg)
        {
            ireg->theme = decl_theme;
            ireg->has_theme = true;
        }
    }
    BuildCtx ctx = {.registry = ireg ? &ireg->reg : NULL, .font_registry = freg, .default_font = font, .icon_font = icon_font};
    build_children(root, root_node, &ctx);

    /* Arrange immediately so the first presented frame never flashes
     * widgets stacked at the origin before layout runs.  The native window
     * may be taller than the declared content when framework titlebars are
     * enabled, so lay out against the real outer size. */
    int layout_w = w, layout_h = h;
    if (window_data && window_data->rect.width > 0)
        layout_w = window_data->rect.width;
    if (window_data && window_data->rect.height > 0)
        layout_h = window_data->rect.height;
    aroma_node_update_layout(root_node, 0, 0, layout_w, layout_h);

    free(freg);
    if (out_registry)
        *out_registry = ireg;
    else if (ireg)
        free(ireg);
    return window;
}

static AromaWindow *load_file_core(const char *path, AromaFont *font, AromaFont *icon_font, IncenseRegistry **out_registry)
{
    if (out_registry)
        *out_registry = NULL;
    if (!path || !path[0])
    {
        LOG_ERROR("IncenseLoadFile called with invalid path");
        return NULL;
    }
    char *raw = NULL;
    size_t raw_size = 0;
    if (!read_entire_file(path, &raw, &raw_size))
    {
        LOG_ERROR("Failed to read UI file '%s'", path);
        return NULL;
    }
    embed_props_clear();
    embed_props_parse_from_source(raw);
    char *processed = incense_resolve_includes(raw, path);
    free(raw);
    if (!processed)
    {
        LOG_ERROR("Failed to resolve embeds in '%s'", path);
        return NULL;
    }
    IncenseDocument *doc = IncenseParseString(processed);
    free(processed);
    if (!doc)
    {
        LOG_ERROR("Failed to parse UI file '%s'", path);
        return NULL;
    }
    AromaWindow *win = IncenseLoadCore(doc, font, icon_font, out_registry);
    IncenseDestroy(doc);
    return win;
}

static AromaWindow *load_string_core(const char *source, AromaFont *font, AromaFont *icon_font, IncenseRegistry **out_registry)
{
    if (out_registry)
        *out_registry = NULL;
    if (!source)
    {
        LOG_ERROR("IncenseLoadString called with NULL source");
        return NULL;
    }
    embed_props_clear();
    embed_props_parse_from_source(source);
    char *processed = incense_resolve_includes(source, NULL);
    IncenseDocument *doc = IncenseParseString(processed ? processed : source);
    free(processed);
    if (!doc)
    {
        LOG_ERROR("Failed to parse UI source string");
        return NULL;
    }
    AromaWindow *win = IncenseLoadCore(doc, font, icon_font, out_registry);
    IncenseDestroy(doc);
    return win;
}

AromaWindow *IncenseLoad(const IncenseDocument *doc, AromaFont *font, AromaFont *icon_font)
{
    return IncenseLoadCore(doc, font, icon_font, NULL);
}

AromaWindow *IncenseLoadFile(const char *path, AromaFont *font, AromaFont *icon_font)
{
    return load_file_core(path, font, icon_font, NULL);
}

AromaWindow *IncenseLoadString(const char *source, AromaFont *font, AromaFont *icon_font)
{
    return load_string_core(source, font, icon_font, NULL);
}

AromaWindow *IncenseLoadEx(const IncenseDocument *doc, AromaFont *font, AromaFont *icon_font, IncenseRegistry **out_registry)
{
    if (out_registry)
        *out_registry = NULL;
    return IncenseLoadCore(doc, font, icon_font, out_registry);
}

AromaWindow *IncenseLoadFileEx(const char *path, AromaFont *font, AromaFont *icon_font, IncenseRegistry **out_registry)
{
    if (out_registry)
        *out_registry = NULL;
    return load_file_core(path, font, icon_font, out_registry);
}

AromaWindow *IncenseLoadStringEx(const char *source, AromaFont *font, AromaFont *icon_font, IncenseRegistry **out_registry)
{
    if (out_registry)
        *out_registry = NULL;
    return load_string_core(source, font, icon_font, out_registry);
}

int IncenseHotReloadStart(const char *path, AromaFont *font, AromaFont *icon_font, IncenseRegistry **out_registry)
{
    if (!path || !path[0] || !font)
    {
        LOG_ERROR("Invalid parameters for hot reload");
        return -1;
    }
    if (strlen(path) >= sizeof(s_hot_watchers[0].file_path))
    {
        LOG_ERROR("Hot reload path too long, maximum %zu characters", sizeof(s_hot_watchers[0].file_path) - 1);
        return -1;
    }
    int existing = find_watcher_index(path);
    if (existing >= 0)
    {
        LOG_WARNING("Already watching file: %s", path);
        return existing;
    }
    if (s_hot_watcher_count >= MAX_HOT_RELOAD_WATCHERS)
    {
        LOG_ERROR("Maximum hot reload watchers reached (%d)", MAX_HOT_RELOAD_WATCHERS);
        return -1;
    }
    HotReloadWatcher *watcher = &s_hot_watchers[s_hot_watcher_count];
    memset(watcher, 0, sizeof(HotReloadWatcher));
    strncpy(watcher->file_path, path, sizeof(watcher->file_path) - 1);
    watcher->file_path[sizeof(watcher->file_path) - 1] = '\0';
    watcher->font = font;
    watcher->icon_font = icon_font;
    watcher->out_registry = out_registry;
    watcher->active = true;
    AromaWindow *window = IncenseLoadFileEx(path, font, icon_font, out_registry);
    if (!window)
    {
        LOG_ERROR("Failed to perform initial load for hot reload: %s", path);
        memset(watcher, 0, sizeof(HotReloadWatcher));
        return -1;
    }
    watcher->window = window;
    watcher->last_modified = get_file_modified_time(path);
    int index = s_hot_watcher_count++;
    LOG_INFO("Hot reload started for: %s (watcher #%d)", path, index);
    return index;
}

int IncenseHotReloadCheck(void)
{
    int reloaded = 0;
    for (int i = 0; i < s_hot_watcher_count; i++)
    {
        if (!s_hot_watchers[i].active)
            continue;
        time_t mtime = get_file_modified_time(s_hot_watchers[i].file_path);
        if (mtime > s_hot_watchers[i].last_modified)
        {
            LOG_INFO("Change detected in: %s", s_hot_watchers[i].file_path);
            if (reload_hot_window(&s_hot_watchers[i]))
                reloaded++;
        }
    }
    return reloaded;
}

bool IncenseHotReloadForce(int watcher_index)
{
    if (watcher_index < 0 || watcher_index >= s_hot_watcher_count)
    {
        LOG_ERROR("Invalid watcher index: %d", watcher_index);
        return false;
    }
    if (!s_hot_watchers[watcher_index].active)
    {
        LOG_WARNING("Watcher #%d is not active", watcher_index);
        return false;
    }
    LOG_INFO("Forcing reload of: %s", s_hot_watchers[watcher_index].file_path);
    return reload_hot_window(&s_hot_watchers[watcher_index]);
}

int IncenseHotReloadForceAll(void)
{
    int reloaded = 0;
    for (int i = 0; i < s_hot_watcher_count; i++)
        if (s_hot_watchers[i].active && reload_hot_window(&s_hot_watchers[i]))
            reloaded++;
    return reloaded;
}

AromaWindow *IncenseHotReloadGetWindow(int watcher_index)
{
    if (watcher_index < 0 || watcher_index >= s_hot_watcher_count)
        return NULL;
    return s_hot_watchers[watcher_index].window;
}

void IncenseHotReloadSetCallback(int watcher_index, void (*on_reload)(AromaWindow *))
{
    if (watcher_index >= 0 && watcher_index < s_hot_watcher_count)
        s_hot_watchers[watcher_index].on_reload = on_reload;
}

void IncenseHotReloadSetErrorCallback(int watcher_index, void (*on_error)(const char *))
{
    if (watcher_index >= 0 && watcher_index < s_hot_watcher_count)
        s_hot_watchers[watcher_index].on_error = on_error;
}

void IncenseHotReloadStop(int watcher_index)
{
    if (watcher_index >= 0 && watcher_index < s_hot_watcher_count)
    {
        s_hot_watchers[watcher_index].active = false;
        LOG_INFO("Hot reload stopped for watcher #%d", watcher_index);
    }
}

void IncenseHotReloadStopAll(void)
{
    for (int i = 0; i < s_hot_watcher_count; i++)
        s_hot_watchers[i].active = false;
    LOG_INFO("All hot reload watchers stopped");
}


static bool build_doc_into_parent(const IncenseDocument *doc, AromaNode *parent,
                                  AromaFont *font, AromaFont *icon_font,
                                  IncenseRegistry **out_registry)
{
    err_clear();
    aroma_animation_manager_init();
    s_conditional_count = 0;
    memset(s_conditional_states, 0, sizeof(s_conditional_states));
    if (!s_icon_init)
        icon_build_table();
    if (!s_cb_init)
        cb_init_buckets();
    if (out_registry)
        *out_registry = NULL;
    if (!parent)
    {
        err_add(INCENSE_ERROR_SYNTAX, 0, 0, "Invalid parent node");
        return false;
    }
    if (!doc || !doc->root)
    {
        err_add(INCENSE_ERROR_SYNTAX, 0, 0, "Invalid document or missing root node");
        return false;
    }
    IncenseNode *root = doc->root;
    if (!root->name || strcmp(root->name, "Window") != 0)
    {
        ERR_SYNTAX_N(root, "Root object must be 'Window', got '%s'", root->name ? root->name : "(null)");
        ERR_SUGGEST("Wrap your UI in a Window {} block");
        return false;
    }

    IncenseRegistry *ireg = calloc(1, sizeof(IncenseRegistry));
    if (ireg)
        registry_init(&ireg->reg);
    else
        LOG_ERROR("Out of memory allocating widget registry");

    FontRegistry *freg = calloc(1, sizeof(FontRegistry));
    if (freg)
    {
        font_registry_init(freg);
        if (s_global_font_registry)
        {
            for (int i = 0; i < s_global_font_registry->count && freg->count < MAX_FONTS; i++)
                font_registry_register(freg, s_global_font_registry->items[i].name, s_global_font_registry->items[i].font);
        }
    }
    else
    {
        LOG_ERROR("Out of memory allocating font registry");
    }

    BuildCtx ctx = {.registry = ireg ? &ireg->reg : NULL, .font_registry = freg, .default_font = font, .icon_font = icon_font};
    AromaTheme decl_theme;
    AromaTheme prev_theme = aroma_theme_get_global();
    bool scoped_theme = theme_decl_build(root, &decl_theme);
    if (scoped_theme)
    {
        aroma_theme_set_global(&decl_theme);
        if (ireg)
        {
            ireg->theme = decl_theme;
            ireg->has_theme = true;
        }
    }
    build_children(root, parent, &ctx);
    if (scoped_theme)
        aroma_theme_set_global(&prev_theme);


    aroma_node_invalidate_tree(parent);

    free(freg);
    if (out_registry)
        *out_registry = ireg;
    else if (ireg)
        free(ireg);
    return !IncenseHasFatalError();
}

bool IncenseLoadStringIntoParent(const char *source, AromaNode *parent,
                                 AromaFont *font, AromaFont *icon_font,
                                 IncenseRegistry **out_registry)
{
    if (out_registry)
        *out_registry = NULL;
    if (!source)
    {
        LOG_ERROR("IncenseLoadStringIntoParent called with NULL source");
        return false;
    }
    embed_props_clear();
    embed_props_parse_from_source(source);
    char *processed = incense_resolve_includes(source, NULL);
    IncenseDocument *doc = IncenseParseString(processed ? processed : source);
    free(processed);
    if (!doc)
    {
        LOG_ERROR("Failed to parse UI source string");
        return false;
    }
    bool ok = build_doc_into_parent(doc, parent, font, icon_font, out_registry);
    IncenseDestroy(doc);
    return ok;
}

bool IncenseLoadFileIntoParent(const char *path, AromaNode *parent,
                               AromaFont *font, AromaFont *icon_font,
                               IncenseRegistry **out_registry)
{
    if (out_registry)
        *out_registry = NULL;
    if (!path || !path[0])
    {
        LOG_ERROR("IncenseLoadFileIntoParent called with invalid path");
        return false;
    }
    char *raw = NULL;
    size_t raw_size = 0;
    if (!read_entire_file(path, &raw, &raw_size))
    {
        LOG_ERROR("Failed to read UI file '%s'", path);
        return false;
    }
    embed_props_clear();
    embed_props_parse_from_source(raw);
    char *processed = incense_resolve_includes(raw, path);
    free(raw);
    if (!processed)
    {
        LOG_ERROR("Failed to resolve embeds in '%s'", path);
        return false;
    }
    IncenseDocument *doc = IncenseParseString(processed);
    free(processed);
    if (!doc)
    {
        LOG_ERROR("Failed to parse UI file '%s'", path);
        return false;
    }
    bool ok = build_doc_into_parent(doc, parent, font, icon_font, out_registry);
    IncenseDestroy(doc);
    return ok;
}

const char *aroma_icon_codepoint_from_name(const char *name)
{
    return resolve_icon(name);
}