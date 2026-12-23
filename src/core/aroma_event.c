#include "core/aroma_event.h"
#include "aroma_gesture.h"
#include "core/aroma_node.h"
#include "aroma_ui.h"
#include "core/aroma_common.h"
#include "widgets/aroma_container.h"
#include "widgets/aroma_listview.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_logger.h"
#include "widgets/aroma_dropdown.h"
#include "widgets/aroma_menu.h"
#include "widgets/aroma_stepper.h"
#include "widgets/aroma_calendar.h"
#include "widgets/aroma_datepicker.h"
#include "widgets/aroma_timepicker.h"
#include "backends/aroma_abi.h"

extern void aroma_pull_to_refresh_draw(AromaNode *node, size_t window_id);
#include "backends/platforms/aroma_platform_interface.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <inttypes.h>
#include <assert.h>

#ifdef AROMA_THREAD_SAFE
#include <pthread.h>
#endif

#define AROMA_MAX_LISTENERS_PER_NODE 16
#define AROMA_MAX_EVENT_PATH 256
#define AROMA_MAX_EVENT_QUEUE 256
#define AROMA_MIN_MAP_CAPACITY 16
#define AROMA_NODE_CACHE_SIZE 32
#define AROMA_MAX_TOUCHES 10

typedef struct
{
    uint64_t node_id;
    AromaEventListener listeners[AROMA_MAX_LISTENERS_PER_NODE];
    uint32_t listener_count;
} AromaNodeEventListeners;

typedef struct
{
    uint64_t node_id;
    AromaNode *node_ptr;
    uint32_t last_access;
} AromaNodeCache;

static struct
{
    bool initialized;
    bool shutting_down;
    AromaNodeEventListeners *listener_map;
    uint32_t map_capacity;
    uint32_t map_count;
    AromaEvent *event_queue[AROMA_MAX_EVENT_QUEUE];
    uint32_t queue_head;
    uint32_t queue_tail;
    uint32_t queue_count;
    AromaNode *root_node;
    AromaNodeCache node_cache[AROMA_NODE_CACHE_SIZE];
    uint32_t cache_counter;
#ifdef AROMA_THREAD_SAFE
    pthread_mutex_t mutex;
#endif
} g_event_system = {0};

static AromaEvent g_event_pool[AROMA_MAX_EVENT_QUEUE];
static uint32_t g_event_free_list[AROMA_MAX_EVENT_QUEUE];
static uint32_t g_event_free_head = 0;
static uint32_t g_event_free_count = 0;

static struct
{
    int last_x;
    int last_y;
    bool button_down;
    uint64_t hovered_node_id;
    AromaNode *last_hover_node;
} g_mouse_state = {-1, -1, false, 0, NULL};

static uint64_t g_touch_captures[AROMA_MAX_WINDOWS][AROMA_MAX_TOUCHES] = {{0}};
static uint64_t g_scroll_captures[AROMA_MAX_WINDOWS][AROMA_MAX_TOUCHES] = {{0}};
static bool g_scroll_intercepting[AROMA_MAX_WINDOWS][AROMA_MAX_TOUCHES] = {{false}};
static int g_down_x[AROMA_MAX_WINDOWS][AROMA_MAX_TOUCHES] = {{0}};
static int g_down_y[AROMA_MAX_WINDOWS][AROMA_MAX_TOUCHES] = {{0}};

static AromaGlobalKeyHandler g_global_key_handler = NULL;
static void *g_global_key_handler_data = NULL;

typedef struct
{
    AromaShortcutId id;
    uint32_t key_code;
    uint16_t modifiers;
    AromaShortcutHandler handler;
    void *user_data;
    bool used;
} AromaShortcutBinding;

static AromaShortcutBinding g_shortcuts[AROMA_SHORTCUT_MAX];
static AromaShortcutId g_next_shortcut_id = 1;

static AromaNode *find_scrollable_ancestor(AromaNode *start);
static AromaNode *find_node_cached(uint64_t node_id);

static int window_index_for_root(AromaNode *root)
{
    if (!root)
        return -1;
    for (int i = 0; i < g_window_count; ++i)
    {
        if (g_windows[i].is_active && g_windows[i].root_node == root)
            return i;
    }
    return -1;
}

static bool swipe_should_take_over(int win_idx, int id, int x, int y, uint64_t scroll_id)
{
    if (aroma_datepicker_any_popup_open() ||
        aroma_timepicker_any_popup_open() ||
        aroma_calendar_any_popup_open())
        return false;
    AromaNode *scroll_node = find_node_cached(scroll_id);
    if (!scroll_node || !aroma_container_is_scrollable(scroll_node))
        return false;
    int dx = x - g_down_x[win_idx][id];
    int dy = y - g_down_y[win_idx][id];
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;
    int slop = aroma_container_touch_slop_px();
    if (slop < 1)
        slop = 1;
    AromaScrollDirection dir = aroma_container_get_scroll_direction(scroll_node);
    int cw = 0, ch = 0;
    aroma_container_get_content_size(scroll_node, &cw, &ch);
    AromaRect *r = aroma_node_get_rect(scroll_node);
    int vw = r ? r->width : 0;
    int vh = r ? r->height : 0;
    bool can_h = (dir & AROMA_SCROLL_HORIZONTAL) && cw > vw;
    bool can_v = (dir & AROMA_SCROLL_VERTICAL) && ch > vh;
    if (can_h && adx >= slop && adx > ady)
        return true;
    if (can_v && ady >= slop && ady > adx)
    {
        if (dy > 0 && win_idx >= 0)
        {
            AromaNode *cap = find_node_cached(g_touch_captures[win_idx][id]);
            for (AromaNode *cur = cap; cur && cur != scroll_node;
                 cur = cur->parent_node)
            {
                if (cur->draw_cb == aroma_pull_to_refresh_draw)
                    return false;
            }
        }
        return true;
    }
    return false;
}

#ifdef AROMA_THREAD_SAFE
#define EVENT_LOCK() pthread_mutex_lock(&g_event_system.mutex)
#define EVENT_UNLOCK() pthread_mutex_unlock(&g_event_system.mutex)
#else
#define EVENT_LOCK() ((void)0)
#define EVENT_UNLOCK() ((void)0)
#endif

static inline bool event_node_valid(const AromaNode *n)
{
    if (!n)
        return false;
    if (((uintptr_t)n % _Alignof(AromaNode)) != 0)
        return false;
    return true;
}

static bool is_descendant_of(const AromaNode *node, const AromaNode *ancestor)
{
    const AromaNode *cur = node;
    while (event_node_valid(cur))
    {
        if (cur == ancestor)
            return true;
        cur = cur->parent_node;
    }
    return false;
}

static bool point_in_scrollable_ancestors(const AromaNode *node, int x, int y)
{
    const AromaNode *cur = node->parent_node;

    while (event_node_valid(cur))
    {
        if (cur->node_type == NODE_TYPE_CONTAINER &&
            aroma_container_is_scrollable((AromaNode *)cur))
        {
            AromaRect *viewport = aroma_node_get_rect((AromaNode *)cur);
            if (viewport)
            {

                int viewport_x = viewport->x;
                int viewport_y = viewport->y;
                const AromaNode *ancestor = cur->parent_node;
                while (event_node_valid(ancestor))
                {
                    if (ancestor->node_type == NODE_TYPE_CONTAINER &&
                        aroma_container_is_scrollable((AromaNode *)ancestor))
                    {
                        int scroll_x = 0;
                        int scroll_y = 0;
                        aroma_container_get_effective_scroll((AromaNode *)ancestor,
                                                             &scroll_x, &scroll_y);
                        viewport_x -= scroll_x;
                        viewport_y -= scroll_y;
                    }
                    ancestor = ancestor->parent_node;
                }

                if (x < viewport_x ||
                    x >= viewport_x + viewport->width ||
                    y < viewport_y ||
                    y >= viewport_y + viewport->height)
                    return false;
            }
        }
        cur = cur->parent_node;
    }
    return true;
}

static inline uint32_t hash_node_id(uint64_t node_id, uint32_t capacity)
{
    uint32_t hash = (uint32_t)(node_id ^ (node_id >> 32));
    return hash & (capacity - 1);
}

static bool expand_listener_map(void)
{
    uint32_t new_capacity = (g_event_system.map_capacity == 0)
                                ? AROMA_MIN_MAP_CAPACITY
                                : g_event_system.map_capacity * 2;
    if (new_capacity < g_event_system.map_capacity)
        return false;

    AromaNodeEventListeners *new_map =
        (AromaNodeEventListeners *)calloc(new_capacity, sizeof(AromaNodeEventListeners));
    if (!new_map)
        return false;

    for (uint32_t i = 0; i < g_event_system.map_capacity; i++)
    {
        uint64_t id = g_event_system.listener_map[i].node_id;
        if (id == 0 || id == UINT64_MAX)
            continue;
        uint32_t idx = hash_node_id(id, new_capacity);
        while (new_map[idx].node_id != 0)
            idx = (idx + 1) & (new_capacity - 1);
        new_map[idx] = g_event_system.listener_map[i];
    }
    free(g_event_system.listener_map);
    g_event_system.listener_map = new_map;
    g_event_system.map_capacity = new_capacity;
    return true;
}

static AromaNode *find_node_cached(uint64_t node_id)
{
    if (!node_id || !g_event_system.root_node)
        return NULL;

    EVENT_LOCK();
    for (int i = 0; i < AROMA_NODE_CACHE_SIZE; i++)
    {
        if (g_event_system.node_cache[i].node_id == node_id)
        {
            g_event_system.node_cache[i].last_access = ++g_event_system.cache_counter;
            AromaNode *hit = g_event_system.node_cache[i].node_ptr;
            EVENT_UNLOCK();
            return hit;
        }
    }

    AromaNode *node = __find_node_by_id(g_event_system.root_node, node_id);
    if (node)
    {
        uint32_t oldest = 0;
        for (int i = 1; i < AROMA_NODE_CACHE_SIZE; i++)
        {
            if (g_event_system.node_cache[i].last_access <
                g_event_system.node_cache[oldest].last_access)
                oldest = i;
        }
        g_event_system.node_cache[oldest].node_id = node_id;
        g_event_system.node_cache[oldest].node_ptr = node;
        g_event_system.node_cache[oldest].last_access = ++g_event_system.cache_counter;
    }
    EVENT_UNLOCK();
    return node;
}

static AromaNodeEventListeners *aroma_event_get_listeners(uint64_t node_id)
{
    if (!g_event_system.initialized || g_event_system.shutting_down || node_id == 0)
        return NULL;

    EVENT_LOCK();
    if (g_event_system.map_capacity == 0)
    {
        g_event_system.map_capacity = AROMA_MIN_MAP_CAPACITY;
        g_event_system.listener_map = (AromaNodeEventListeners *)calloc(
            g_event_system.map_capacity, sizeof(AromaNodeEventListeners));
        if (!g_event_system.listener_map)
        {
            EVENT_UNLOCK();
            return NULL;
        }
    }
    if (g_event_system.map_count * 4 >= g_event_system.map_capacity * 3)
    {
        if (!expand_listener_map())
        {
            EVENT_UNLOCK();
            return NULL;
        }
    }

    uint32_t idx = hash_node_id(node_id, g_event_system.map_capacity);
    uint32_t tombstone_idx = UINT32_MAX;
    while (g_event_system.listener_map[idx].node_id != 0)
    {
        if (g_event_system.listener_map[idx].node_id == node_id)
        {
            EVENT_UNLOCK();
            return &g_event_system.listener_map[idx];
        }
        if (tombstone_idx == UINT32_MAX &&
            g_event_system.listener_map[idx].node_id == UINT64_MAX)
            tombstone_idx = idx;
        idx = (idx + 1) & (g_event_system.map_capacity - 1);
    }
    if (tombstone_idx != UINT32_MAX)
        idx = tombstone_idx;
    g_event_system.listener_map[idx].node_id = node_id;
    g_event_system.listener_map[idx].listener_count = 0;
    g_event_system.map_count++;
    EVENT_UNLOCK();
    return &g_event_system.listener_map[idx];
}

static AromaNodeEventListeners *aroma_event_find_listeners(uint64_t node_id)
{
    if (!g_event_system.initialized || g_event_system.shutting_down ||
        node_id == 0 || g_event_system.map_count == 0)
        return NULL;

    EVENT_LOCK();
    uint32_t idx = hash_node_id(node_id, g_event_system.map_capacity);
    uint32_t start_idx = idx;
    while (g_event_system.listener_map[idx].node_id != 0)
    {
        if (g_event_system.listener_map[idx].node_id == node_id)
        {
            EVENT_UNLOCK();
            return &g_event_system.listener_map[idx];
        }
        idx = (idx + 1) & (g_event_system.map_capacity - 1);
        if (idx == start_idx)
            break;
    }
    EVENT_UNLOCK();
    return NULL;
}

static AromaEvent *aroma_event_alloc(void)
{
    EVENT_LOCK();
    if (g_event_free_count == 0 || g_event_system.shutting_down)
    {
        EVENT_UNLOCK();
        return NULL;
    }
    uint32_t idx = g_event_free_list[g_event_free_head];
    g_event_free_head = (g_event_free_head + 1) % AROMA_MAX_EVENT_QUEUE;
    g_event_free_count--;
    AromaEvent *ev = &g_event_pool[idx];
    memset(ev, 0, sizeof(AromaEvent));
    EVENT_UNLOCK();
    return ev;
}

static void aroma_event_release(AromaEvent *event)
{
    if (!event)
        return;
    EVENT_LOCK();
    uintptr_t idx = (uintptr_t)(event - g_event_pool);
    if (idx < AROMA_MAX_EVENT_QUEUE && g_event_free_count < AROMA_MAX_EVENT_QUEUE)
    {
        uint32_t tail = (g_event_free_head + g_event_free_count) % AROMA_MAX_EVENT_QUEUE;
        g_event_free_list[tail] = (uint32_t)idx;
        g_event_free_count++;
    }
    EVENT_UNLOCK();
}

bool aroma_event_system_init(void)
{
    if (g_event_system.initialized)
        return true;
    memset(&g_event_system, 0, sizeof(g_event_system));
    memset(&g_mouse_state, 0, sizeof(g_mouse_state));
    g_mouse_state.last_x = -1;
    g_mouse_state.last_y = -1;
    for (uint32_t i = 0; i < AROMA_MAX_EVENT_QUEUE; i++)
        g_event_free_list[i] = i;
    g_event_free_count = AROMA_MAX_EVENT_QUEUE;

    g_event_system.map_capacity = AROMA_MIN_MAP_CAPACITY;
    g_event_system.listener_map = (AromaNodeEventListeners *)calloc(
        g_event_system.map_capacity, sizeof(AromaNodeEventListeners));
    if (!g_event_system.listener_map)
        return false;

#ifdef AROMA_THREAD_SAFE
    if (pthread_mutex_init(&g_event_system.mutex, NULL) != 0)
    {
        free(g_event_system.listener_map);
        g_event_system.listener_map = NULL;
        return false;
    }
#endif
    g_event_system.initialized = true;
    return true;
}

void aroma_event_system_shutdown(void)
{
    if (!g_event_system.initialized)
        return;
    g_event_system.shutting_down = true;
    aroma_event_process_queue();

    AromaEvent *pending[AROMA_MAX_EVENT_QUEUE];
    size_t n_pending = 0;
    EVENT_LOCK();
    while (g_event_system.queue_head != g_event_system.queue_tail &&
           n_pending < AROMA_MAX_EVENT_QUEUE)
    {
        pending[n_pending++] =
            g_event_system.event_queue[g_event_system.queue_head];
        g_event_system.event_queue[g_event_system.queue_head] = NULL;
        g_event_system.queue_head = (g_event_system.queue_head + 1) % AROMA_MAX_EVENT_QUEUE;
        if (g_event_system.queue_count > 0)
            g_event_system.queue_count--;
    }
    if (g_event_system.listener_map)
    {
        free(g_event_system.listener_map);
        g_event_system.listener_map = NULL;
    }
    g_event_system.map_capacity = 0;
    g_event_system.map_count = 0;
    EVENT_UNLOCK();
    for (size_t i = 0; i < n_pending; i++)
        if (pending[i])
            aroma_event_destroy(pending[i]);
#ifdef AROMA_THREAD_SAFE
    pthread_mutex_destroy(&g_event_system.mutex);
#endif
    memset(&g_event_system, 0, sizeof(g_event_system));
    memset(&g_mouse_state, 0, sizeof(g_mouse_state));
    memset(g_event_pool, 0, sizeof(g_event_pool));
    g_global_key_handler = NULL;
    g_global_key_handler_data = NULL;
    memset(g_shortcuts, 0, sizeof(g_shortcuts));
    g_next_shortcut_id = 1;
}

void aroma_event_set_root(AromaNode *root)
{
    g_event_system.root_node = root;
}

AromaNode *aroma_event_get_root(void)
{
    return g_event_system.root_node;
}

void aroma_event_set_global_key_handler(AromaGlobalKeyHandler handler,
                                        void *user_data)
{
    g_global_key_handler = handler;
    g_global_key_handler_data = user_data;
}

#define AROMA_SHORTCUT_MOD_MASK \
    (AROMA_KEY_MOD_CTRL | AROMA_KEY_MOD_SHIFT | AROMA_KEY_MOD_ALT)

static uint32_t shortcut_normalize_key(uint32_t key)
{
    if (key >= 'a' && key <= 'z')
        return key - 'a' + 'A';
    return key;
}

static uint32_t shortcut_event_key(const AromaEvent *event)
{
    uint32_t key = event->data.key.key_code;
    if ((event->data.key.modifiers & AROMA_KEY_MOD_CTRL) &&
        key >= 1 && key <= 26)
        key = (uint32_t)('A' + key - 1);
    return shortcut_normalize_key(key);
}

bool aroma_shortcut_register(uint32_t key_code, uint16_t modifiers,
                             AromaShortcutHandler handler, void *user_data,
                             AromaShortcutId *out_id)
{
    if (out_id)
        *out_id = AROMA_SHORTCUT_INVALID;
    if (!handler || key_code == 0 || !g_event_system.initialized ||
        g_event_system.shutting_down)
        return false;

    uint32_t key = shortcut_normalize_key(key_code);
    uint16_t mods = (uint16_t)(modifiers & AROMA_SHORTCUT_MOD_MASK);

    bool registered = false;
    EVENT_LOCK();
    bool duplicate = false;
    for (int i = 0; i < AROMA_SHORTCUT_MAX; i++)
    {
        AromaShortcutBinding *binding = &g_shortcuts[i];
        if (binding->used && binding->key_code == key &&
            binding->modifiers == mods)
        {
            duplicate = true;
            break;
        }
    }
    if (!duplicate)
    {
        for (int i = 0; i < AROMA_SHORTCUT_MAX; i++)
        {
            AromaShortcutBinding *binding = &g_shortcuts[i];
            if (!binding->used)
            {
                AromaShortcutId id = g_next_shortcut_id++;
                if (id == AROMA_SHORTCUT_INVALID)
                    id = g_next_shortcut_id++;
                binding->id = id;
                binding->key_code = key;
                binding->modifiers = mods;
                binding->handler = handler;
                binding->user_data = user_data;
                binding->used = true;
                if (out_id)
                    *out_id = id;
                registered = true;
                break;
            }
        }
    }
    EVENT_UNLOCK();
    return registered;
}

bool aroma_shortcut_unregister(AromaShortcutId id)
{
    if (id == AROMA_SHORTCUT_INVALID)
        return false;
    bool removed = false;
    bool locked = g_event_system.initialized && !g_event_system.shutting_down;
    if (locked)
        EVENT_LOCK();
    for (int i = 0; i < AROMA_SHORTCUT_MAX; i++)
    {
        if (g_shortcuts[i].used && g_shortcuts[i].id == id)
        {
            memset(&g_shortcuts[i], 0, sizeof(g_shortcuts[i]));
            removed = true;
            break;
        }
    }
    if (locked)
        EVENT_UNLOCK();
    return removed;
}

void aroma_shortcut_clear(void)
{
    bool locked = g_event_system.initialized && !g_event_system.shutting_down;
    if (locked)
        EVENT_LOCK();
    memset(g_shortcuts, 0, sizeof(g_shortcuts));
    g_next_shortcut_id = 1;
    if (locked)
        EVENT_UNLOCK();
}

bool aroma_shortcut_handle_event(AromaEvent *event)
{
    if (!event || event->event_type != EVENT_TYPE_KEY_PRESS ||
        event->consumed || !g_event_system.initialized ||
        g_event_system.shutting_down)
        return false;

    uint32_t key = shortcut_event_key(event);
    uint16_t mods =
        (uint16_t)(event->data.key.modifiers & AROMA_SHORTCUT_MOD_MASK);
    AromaShortcutHandler handler = NULL;
    void *user_data = NULL;

    EVENT_LOCK();
    for (int i = 0; i < AROMA_SHORTCUT_MAX; i++)
    {
        AromaShortcutBinding *binding = &g_shortcuts[i];
        if (binding->used && binding->key_code == key &&
            binding->modifiers == mods)
        {
            handler = binding->handler;
            user_data = binding->user_data;
            break;
        }
    }
    EVENT_UNLOCK();

    if (!handler)
        return false;
    bool consumed = handler(event, user_data);
    if (event->consumed)
        consumed = true;
    if (consumed)
        event->consumed = true;
    return consumed;
}

AromaEvent *aroma_event_create(AromaEventType event_type, uint64_t target_node_id)
{
    if (!g_event_system.initialized || g_event_system.shutting_down ||
        event_type >= EVENT_TYPE_COUNT || target_node_id == 0)
        return NULL;

    AromaNode *target = find_node_cached(target_node_id);
    if (!target)
        return NULL;

    AromaEvent *ev = aroma_event_alloc();
    if (!ev)
        return NULL;

    ev->event_type = event_type;
    ev->target_node_id = target_node_id;
    ev->target_node = target;
    clock_gettime(CLOCK_MONOTONIC, &ev->timestamp);
    return ev;
}

static bool aroma_event_dispatch_internal(AromaEvent *event,
                                          uint64_t *consuming_node_id)
{
    if (!event || g_event_system.shutting_down)
        return false;

    if (!event_node_valid(event->target_node))
        return false;

    uint64_t path[AROMA_MAX_EVENT_PATH];
    uint32_t path_count = 0;
    AromaNode *original_target = event->target_node;
    AromaNode *current = original_target;
    while (event_node_valid(current) && path_count < AROMA_MAX_EVENT_PATH)
    {
        path[path_count++] = current->node_id;
        current = current->parent_node;
    }
    if (consuming_node_id)
        *consuming_node_id = 0;

    for (uint32_t path_index = 0;
         path_index < path_count && !event->consumed; path_index++)
    {
        current = find_node_cached(path[path_index]);
        if (!event_node_valid(current))
            continue;
        AromaNodeEventListeners *ls = aroma_event_find_listeners(current->node_id);
        if (ls)
        {
            AromaEventListener listeners[AROMA_MAX_LISTENERS_PER_NODE];
            uint32_t listener_count = ls->listener_count;
            if (listener_count > AROMA_MAX_LISTENERS_PER_NODE)
                listener_count = AROMA_MAX_LISTENERS_PER_NODE;
            memcpy(listeners, ls->listeners,
                   listener_count * sizeof(listeners[0]));
            for (uint32_t i = 0; i < listener_count && !event->consumed; i++)
            {
                AromaEventListener *listener = &listeners[i];
                if (listener->event_type == event->event_type)
                {

                    event->target_node = current;
                    bool result = listener->handler(event, listener->user_data);
                    event->target_node = original_target;
                    if (result || event->consumed)
                    {
                        event->consumed = true;
                        if (consuming_node_id)
                            *consuming_node_id = current->node_id;
                    }
                }
            }
        }
    }

    return event->consumed;
}

bool aroma_event_dispatch(AromaEvent *event)
{
    return aroma_event_dispatch_internal(event, NULL);
}

bool aroma_event_queue(AromaEvent *event)
{
    if (!event || !g_event_system.initialized || g_event_system.shutting_down)
    {
        if (event)
            aroma_event_destroy(event);
        return false;
    }
    EVENT_LOCK();
    if (g_event_system.queue_count >= AROMA_MAX_EVENT_QUEUE)
    {
        EVENT_UNLOCK();
        aroma_event_destroy(event);
        return false;
    }
    g_event_system.event_queue[g_event_system.queue_tail] = event;
    g_event_system.queue_tail = (g_event_system.queue_tail + 1) % AROMA_MAX_EVENT_QUEUE;
    g_event_system.queue_count++;
    EVENT_UNLOCK();
    return true;
}

typedef struct AromaFocusItem
{
    AromaNode *node;
    int32_t tab_index;
} AromaFocusItem;

typedef struct AromaFocusTraversal
{
    AromaFocusItem *items;
    size_t count;
    size_t capacity;
    bool allocation_failed;
} AromaFocusTraversal;

static bool node_is_within_root(AromaNode *node, AromaNode *root)
{
    while (event_node_valid(node))
    {
        if (node == root)
            return true;
        node = node->parent_node;
    }
    return false;
}

static bool focus_item_precedes(int32_t first_tab_index,
                                int32_t second_tab_index)
{
    if (first_tab_index == 0)
        return false;
    if (second_tab_index == 0)
        return true;
    return first_tab_index < second_tab_index;
}

static void add_focusable_node(AromaNode *node, AromaFocusTraversal *walk)
{
    int32_t tab_index = aroma_node_get_accessibility_tab_index(node);
    if (tab_index < 0)
        return;

    if (walk->count == walk->capacity)
    {
        size_t new_capacity = walk->capacity ? walk->capacity * 2 : 16;
        if (new_capacity < walk->capacity ||
            new_capacity > SIZE_MAX / sizeof(*walk->items))
        {
            LOG_ERROR("Keyboard focus order capacity overflow.");
            walk->allocation_failed = true;
            return;
        }
        AromaFocusItem *items =
            (AromaFocusItem *)realloc(walk->items,
                                      new_capacity * sizeof(*walk->items));
        if (!items)
        {
            LOG_ERROR("Failed to grow keyboard focus order.");
            walk->allocation_failed = true;
            return;
        }
        walk->items = items;
        walk->capacity = new_capacity;
    }

    size_t position = walk->count;
    while (position > 0 &&
           focus_item_precedes(tab_index,
                               walk->items[position - 1].tab_index))
    {
        walk->items[position] = walk->items[position - 1];
        position--;
    }
    walk->items[position] = (AromaFocusItem){node, tab_index};
    walk->count++;
}

static void collect_focusable_nodes(AromaNode *node, AromaFocusTraversal *walk,
                                    uint32_t depth)
{
    if (!event_node_valid(node) || node->is_hidden ||
        depth >= AROMA_MAX_EVENT_PATH || walk->allocation_failed)
        return;

    if (aroma_node_is_accessibility_focusable(node) &&
        node->accessibility_role != AROMA_ACCESSIBILITY_ROLE_NONE &&
        !(node->accessibility_state & AROMA_ACCESSIBILITY_STATE_DISABLED))
        add_focusable_node(node, walk);

    for (uint64_t i = 0; i < node->child_count; i++)
        collect_focusable_nodes(node->child_nodes[i], walk, depth + 1);
}

static void find_topmost_modal(AromaNode *node, AromaNode **topmost,
                               uint32_t depth)
{
    if (!event_node_valid(node) || node->is_hidden ||
        depth >= AROMA_MAX_EVENT_PATH)
        return;

    if ((aroma_node_get_accessibility_flags(node) &
         AROMA_ACCESSIBILITY_FLAG_MODAL) &&
        (!*topmost || node->z_index >= (*topmost)->z_index))
        *topmost = node;

    for (uint64_t i = 0; i < node->child_count; i++)
        find_topmost_modal(node->child_nodes[i], topmost, depth + 1);
}

static bool move_keyboard_focus(bool reverse)
{
    AromaNode *root = g_event_system.root_node;
    if (!event_node_valid(root))
        return false;

    AromaNode *current = aroma_ui_get_focused_node();
    if (!node_is_within_root(current, root))
        current = NULL;

    AromaNode *scope = NULL;
    for (AromaNode *ancestor = current; ancestor;
         ancestor = ancestor->parent_node)
    {
        if (aroma_node_get_accessibility_flags(ancestor) &
            AROMA_ACCESSIBILITY_FLAG_MODAL)
        {
            scope = ancestor;
            break;
        }
        if (ancestor == root)
            break;
    }
    if (!scope)
        find_topmost_modal(root, &scope, 0);
    if (!scope)
        scope = root;
    if (!node_is_within_root(current, scope))
        current = NULL;

    AromaFocusTraversal walk = {0};
    collect_focusable_nodes(scope, &walk, 0);
    if (walk.allocation_failed || walk.count == 0)
    {
        free(walk.items);
        return false;
    }

    size_t current_index = SIZE_MAX;
    for (size_t i = 0; i < walk.count; i++)
    {
        if (walk.items[i].node == current)
        {
            current_index = i;
            break;
        }
    }
    size_t next_index;
    if (current_index == SIZE_MAX)
        next_index = reverse ? walk.count - 1 : 0;
    else if (reverse)
        next_index = current_index == 0 ? walk.count - 1
                                        : current_index - 1;
    else
        next_index = current_index + 1 == walk.count ? 0
                                                     : current_index + 1;
    AromaNode *next = walk.items[next_index].node;

    if (next != current)
        aroma_ui_set_focused_node(next);
    free(walk.items);
    return true;
}

static bool is_tab_key(uint32_t key_code)
{
    return key_code == 9u || key_code == 0xFF09u;
}

static bool is_activation_key(uint32_t key_code)
{
    return key_code == 10u || key_code == 13u ||
           key_code == 32u || key_code == 0xFF0Du;
}

bool aroma_event_activate_node(AromaNode *node)
{
    if (!event_node_valid(node) ||
        !aroma_node_is_accessibility_focusable(node) ||
        (node->accessibility_state & AROMA_ACCESSIBILITY_STATE_DISABLED) ||
        node->accessibility_role == AROMA_ACCESSIBILITY_ROLE_NONE)
        return false;
    for (AromaNode *ancestor = node; ancestor;
         ancestor = ancestor->parent_node)
    {
        if (ancestor->is_hidden)
            return false;
    }

    AromaRect *rect = aroma_node_get_rect(node);
    if (!rect || rect->width <= 0 || rect->height <= 0)
        return false;
    int x = rect->x + rect->width / 2;
    int y = rect->y + rect->height / 2;

    if (aroma_event_node_has_listener(node->node_id, EVENT_TYPE_MOUSE_CLICK))
    {
        AromaEvent *event = aroma_event_create_mouse(
            EVENT_TYPE_MOUSE_CLICK, node->node_id, x, y, 0);
        if (!event)
        {
            LOG_WARNING("Failed to allocate accessibility activation event for node %" PRIu64 ".",
                        node->node_id);
            return false;
        }
        aroma_event_dispatch(event);
        aroma_event_destroy(event);
        return true;
    }

    if (aroma_event_node_has_listener(node->node_id, EVENT_TYPE_TOUCH_UP))
    {
        AromaEvent *down = aroma_event_create(EVENT_TYPE_TOUCH_DOWN,
                                              node->node_id);
        AromaEvent *up = aroma_event_create(EVENT_TYPE_TOUCH_UP, node->node_id);
        if (!down || !up)
        {
            LOG_WARNING("Failed to allocate touch activation events for node %" PRIu64 ".",
                        node->node_id);
            aroma_event_destroy(down);
            aroma_event_destroy(up);
            return false;
        }
        down->data.touch = (AromaTouchEventData){.id = 0, .x = x, .y = y};
        up->data.touch = down->data.touch;
        aroma_event_dispatch(down);
        aroma_event_dispatch(up);
        aroma_event_destroy(down);
        aroma_event_destroy(up);
        return true;
    }

    if (aroma_event_node_has_listener(node->node_id, EVENT_TYPE_MOUSE_RELEASE))
    {
        AromaEvent *event = aroma_event_create_mouse(
            EVENT_TYPE_MOUSE_RELEASE, node->node_id, x, y, 0);
        if (!event)
        {
            LOG_WARNING("Failed to allocate accessibility release event for node %" PRIu64 ".",
                        node->node_id);
            return false;
        }
        aroma_event_dispatch(event);
        aroma_event_destroy(event);
        return true;
    }

    return false;
}

static bool dispatch_keyboard_activation(AromaNode *node)
{
    if (!event_node_valid(node) ||
        node->accessibility_role == AROMA_ACCESSIBILITY_ROLE_TEXT_FIELD ||
        aroma_event_node_has_listener(node->node_id, EVENT_TYPE_KEY_PRESS))
        return false;
    return aroma_event_activate_node(node);
}

void aroma_event_process_queue(void)
{
    if (!g_event_system.initialized)
        return;

    while (g_event_system.queue_head != g_event_system.queue_tail)
    {
        EVENT_LOCK();
        AromaEvent *ev = g_event_system.event_queue[g_event_system.queue_head];
        g_event_system.queue_head = (g_event_system.queue_head + 1) % AROMA_MAX_EVENT_QUEUE;
        g_event_system.queue_count--;
        EVENT_UNLOCK();

        if (ev)
        {
            bool consumed = false;
            if (ev->event_type == EVENT_TYPE_KEY_PRESS && g_global_key_handler)
                consumed = g_global_key_handler(ev, g_global_key_handler_data);
            if (!consumed && ev->event_type == EVENT_TYPE_KEY_PRESS)
                consumed = aroma_shortcut_handle_event(ev);
            AromaNode *focused = aroma_ui_get_focused_node();
            if (!consumed && ev->event_type == EVENT_TYPE_KEY_PRESS &&
                node_is_within_root(focused, g_event_system.root_node))
            {
                ev->target_node = focused;
                ev->target_node_id = focused->node_id;
            }
            if (!consumed)
                consumed = aroma_event_dispatch(ev);
            if (!consumed && ev->event_type == EVENT_TYPE_KEY_PRESS)
            {
                if (is_tab_key(ev->data.key.key_code))
                    consumed = move_keyboard_focus(
                        (ev->data.key.modifiers & AROMA_KEY_MOD_SHIFT) != 0);
                else if (is_activation_key(ev->data.key.key_code))
                    consumed = dispatch_keyboard_activation(focused);
            }
            if (consumed)
                ev->consumed = true;
            aroma_event_destroy(ev);
        }
    }
    aroma_event_resync_hover();
}

void aroma_event_handle_touch(int id, int x, int y, int state)
{
    AromaNode *root_node = g_event_system.root_node;
    int win_idx = window_index_for_root(root_node);

    if (win_idx < 0 && g_window_count > 0)
    {
        win_idx = find_window_index_at_point(x, y);
        if (win_idx >= 0)
            root_node = g_windows[win_idx].root_node;
    }

    if (!root_node || g_event_system.shutting_down ||
        id < 0 || id >= AROMA_MAX_TOUCHES)
    {
        LOG_INFO("EVT_REJECT: root=%p shut=%d id=%d state=%d",
                 (void *)root_node, g_event_system.shutting_down, id, state);
        return;
    }

    if (state == 1)
    {
        aroma_dropdown_handle_outside_touch(x, y);
        for (int i = 0; i < AROMA_MAX_TOUCHES; i++)
        {
            if (win_idx >= 0 && g_scroll_intercepting[win_idx][i])
            {
                return;
            }
        }
    }

    uint64_t target_id = 0;
    AromaNode *target = NULL;

    if (state == 1)
    {
        target = aroma_event_hit_test(root_node, x, y);
        target_id = target ? target->node_id : 0;
        if (win_idx >= 0)
        {
            g_touch_captures[win_idx][id] = target_id;
            g_down_x[win_idx][id] = x;
            g_down_y[win_idx][id] = y;
        }
        AromaNode *scr = target ? find_scrollable_ancestor(target) : NULL;

        AromaNode *overlay_target = NULL;
        if (target && aroma_dropdown_overlay_hit_test(x, y, &overlay_target) &&
            overlay_target == target)
            scr = NULL;

        if (target &&
            aroma_calendar_overlay_hit_test(x, y, &overlay_target) &&
            overlay_target == target)
            scr = NULL;
        if (target &&
            aroma_datepicker_overlay_hit_test(x, y, &overlay_target) &&
            overlay_target == target)
            scr = NULL;
        if (target &&
            aroma_timepicker_overlay_hit_test(x, y, &overlay_target) &&
            overlay_target == target)
            scr = NULL;

        if (target && target->draw_cb == aroma_dropdown_draw)
            scr = NULL;

        if (target && target->draw_cb == aroma_stepper_draw &&
            aroma_stepper_owns_touch(target))
            scr = NULL;
        if (target &&
            ((target->draw_cb == aroma_calendar_draw &&
              aroma_calendar_is_popup_open(target)) ||
             (target->draw_cb == aroma_datepicker_draw &&
              aroma_datepicker_is_popup_open(target)) ||
             (target->draw_cb == aroma_timepicker_draw &&
              aroma_timepicker_is_popup_open(target))))
            scr = NULL;
        if (!scr && target &&
            target->node_type == NODE_TYPE_CONTAINER &&
            aroma_container_is_scrollable(target))
            scr = target;

        if (win_idx >= 0)
            g_scroll_captures[win_idx][id] = scr ? scr->node_id : 0;
    }
    else
    {
        target_id = (win_idx >= 0) ? g_touch_captures[win_idx][id] : 0;

        if (state == 0 && target_id != 0 && (win_idx < 0 || !g_scroll_intercepting[win_idx][id]))
        {
            AromaNode *release_target =
                aroma_event_hit_test(root_node, x, y);
            AromaNode *captured_target = find_node_cached(target_id);
            if (release_target && captured_target &&
                release_target != captured_target &&
                is_descendant_of(release_target, captured_target))
            {
                target_id = release_target->node_id;
            }
        }
        if (target_id == 0)
        {
            target = aroma_event_hit_test(root_node, x, y);
            target_id = target ? target->node_id : 0;
        }
    }

    AromaEventType type;
    if (state == 1)
        type = EVENT_TYPE_TOUCH_DOWN;
    else if (state == 0)
        type = EVENT_TYPE_TOUCH_UP;
    else
        type = EVENT_TYPE_TOUCH_MOVE;

    uint64_t scroll_id = (win_idx >= 0) ? g_scroll_captures[win_idx][id] : 0;
    bool intercepted = false;

    if (win_idx >= 0 && g_scroll_intercepting[win_idx][id])
    {
        AromaEvent *sev = aroma_event_create(type, scroll_id);
        if (sev)
        {
            sev->data.touch.id = id;
            sev->data.touch.x = x;
            sev->data.touch.y = y;
            aroma_event_dispatch(sev);
            intercepted = sev->consumed;
            aroma_event_destroy(sev);
        }
        else
        {
            LOG_WARNING("Failed to create scroll touch event for node %llu",
                        (unsigned long long)scroll_id);
        }
    }

    if ((win_idx < 0 || !g_scroll_intercepting[win_idx][id]) && target_id != 0)
    {
        if (type == EVENT_TYPE_TOUCH_MOVE && scroll_id != 0 && target_id != scroll_id &&
            swipe_should_take_over(win_idx, id, x, y, scroll_id))
        {
            if (win_idx >= 0)
                g_scroll_intercepting[win_idx][id] = true;
            AromaEvent *cancel = aroma_event_create(EVENT_TYPE_TOUCH_UP, target_id);
            if (cancel)
            {
                cancel->data.touch.id = id;
                cancel->data.touch.x = -1;
                cancel->data.touch.y = -1;
                aroma_event_dispatch(cancel);
                aroma_event_destroy(cancel);
            }
            AromaEvent *down = aroma_event_create(EVENT_TYPE_TOUCH_DOWN, scroll_id);
            if (down)
            {
                down->data.touch.id = id;
                down->data.touch.x = g_down_x[win_idx >= 0 ? win_idx : 0][id];
                down->data.touch.y = g_down_y[win_idx >= 0 ? win_idx : 0][id];
                aroma_event_dispatch(down);
                aroma_event_destroy(down);
            }
        }
        if (win_idx >= 0 && g_scroll_intercepting[win_idx][id])
        {
            AromaEvent *sev = aroma_event_create(type, scroll_id);
            if (sev)
            {
                sev->data.touch.id = id;
                sev->data.touch.x = x;
                sev->data.touch.y = y;
                aroma_event_dispatch(sev);
                aroma_event_destroy(sev);
            }
            intercepted = true;
        }
        else
        {
            AromaEvent *evt = aroma_event_create(type, target_id);
            if (evt)
            {
                evt->data.touch.id = id;
                evt->data.touch.x = x;
                evt->data.touch.y = y;
                uint64_t consuming_node_id = 0;
                aroma_event_dispatch_internal(evt, &consuming_node_id);
                if (consuming_node_id == scroll_id && scroll_id != 0)
                    intercepted = true;
                aroma_event_destroy(evt);
            }
        }
    }

    if (intercepted && (win_idx < 0 || !g_scroll_intercepting[win_idx][id]))
    {
        if (win_idx >= 0)
            g_scroll_intercepting[win_idx][id] = true;
        if (target_id != 0 && target_id != scroll_id)
        {
            AromaEvent *cancel = aroma_event_create(EVENT_TYPE_TOUCH_UP, target_id);
            if (cancel)
            {
                cancel->data.touch.id = id;
                cancel->data.touch.x = -1;
                cancel->data.touch.y = -1;
                aroma_event_dispatch(cancel);
                aroma_event_destroy(cancel);
            }
        }
    }

    if (state == 0)
    {
        if (win_idx >= 0)
        {
            g_touch_captures[win_idx][id] = 0;
            g_scroll_captures[win_idx][id] = 0;
            g_scroll_intercepting[win_idx][id] = false;
        }
    }

    aroma_gesture_handle_touch(id, x, y, state);
}

void aroma_event_handle_pointer_move(int x, int y, bool button_down)
{
    AromaNode *root_node = g_event_system.root_node;
    int win_idx = window_index_for_root(root_node);

    if (win_idx < 0 && g_window_count > 0)
    {
        win_idx = find_window_index_at_point(x, y);
        if (win_idx >= 0)
            root_node = g_windows[win_idx].root_node;
    }

    if (!root_node || g_event_system.shutting_down)
        return;

    static AromaNode *g_mouse_hover_node[AROMA_MAX_WINDOWS] = {NULL};
    static bool g_mouse_button_down[AROMA_MAX_WINDOWS] = {false};
    static int g_mouse_last_x[AROMA_MAX_WINDOWS] = {-1};
    static int g_mouse_last_y[AROMA_MAX_WINDOWS] = {-1};
    static uint64_t g_mouse_hovered_node_id[AROMA_MAX_WINDOWS] = {0};

    bool was_down = (win_idx >= 0) ? g_mouse_button_down[win_idx] : g_mouse_state.button_down;
    if (win_idx >= 0)
    {
        g_mouse_button_down[win_idx] = button_down;
        g_mouse_last_x[win_idx] = x;
        g_mouse_last_y[win_idx] = y;
    }
    else
    {
        g_mouse_state.button_down = button_down;
        g_mouse_state.last_x = x;
        g_mouse_state.last_y = y;
    }

    AromaNode *target = aroma_event_hit_test(root_node, x, y);
    uint64_t current_id = target ? target->node_id : 0;

#ifdef __ANDROID__
    if (button_down && !was_down)
    {
        bool scroll_active = false;
        for (int i = 0; i < AROMA_MAX_TOUCHES; i++)
        {
            if (win_idx >= 0 && g_scroll_intercepting[win_idx][i])
            {
                scroll_active = true;
                break;
            }
        }
        if (!scroll_active)
        {
            AromaEvent *ev = aroma_event_create_mouse(EVENT_TYPE_MOUSE_CLICK, current_id, x, y, 0);
            if (ev)
            {
                aroma_event_dispatch(ev);
                aroma_event_destroy(ev);
            }
        }
    }
#else
    (void)was_down;
#endif

    if (button_down)
    {
        AromaNode *focused = aroma_ui_get_focused_node();
        if (event_node_valid(focused) && focused->node_id != current_id)
        {
            aroma_ui_clear_focused_node(focused);
            AromaPlatformInterface *platform = aroma_backend_abi.get_platform_interface();
            if (platform && platform->hide_keyboard)
                platform->hide_keyboard();
        }
    }

    if (button_down && !was_down)
        aroma_gesture_handle_touch(0, x, y, 1);
    else if (button_down && was_down)
        aroma_gesture_handle_touch(0, x, y, 2);
    else if (!button_down && was_down)
        aroma_gesture_handle_touch(0, x, y, 0);
}

void aroma_event_resync_hover(void)
{
#if !defined(__ANDROID__) && !defined(__linux__)
    if (!g_event_system.root_node || g_event_system.shutting_down ||
        g_mouse_state.last_x < 0 || g_mouse_state.last_y < 0)
        return;

    AromaNode *target = aroma_event_hit_test(g_event_system.root_node,
                                             g_mouse_state.last_x,
                                             g_mouse_state.last_y);
    uint64_t current_id = target ? target->node_id : 0;

    if (current_id != g_mouse_state.hovered_node_id)
    {
        if (g_mouse_state.hovered_node_id != 0)
        {
            AromaNode *old = find_node_cached(g_mouse_state.hovered_node_id);
            if (event_node_valid(old))
            {
                AromaEvent *ev = aroma_event_create_mouse(
                    EVENT_TYPE_MOUSE_EXIT, old->node_id,
                    g_mouse_state.last_x, g_mouse_state.last_y, 0);
                if (ev)
                {
                    aroma_event_dispatch(ev);
                    aroma_event_destroy(ev);
                }
            }
        }
        if (event_node_valid(target))
        {
            AromaEvent *ev = aroma_event_create_mouse(
                EVENT_TYPE_MOUSE_ENTER, target->node_id,
                g_mouse_state.last_x, g_mouse_state.last_y, 0);
            if (ev)
            {
                aroma_event_dispatch(ev);
                aroma_event_destroy(ev);
            }
        }
        g_mouse_state.hovered_node_id = current_id;
        g_mouse_state.last_hover_node = target;
    }
#endif
}

AromaNode *aroma_event_hit_test(AromaNode *root, int x, int y)
{
    if (!event_node_valid(root))
        return NULL;
    if (root->is_hidden || g_event_system.shutting_down)
        return NULL;
    if (root->hit_test_cb &&
        !root->hit_test_cb(root, x, y, root->hit_test_user_data))
        return NULL;
    if (root->parent_node && !point_in_scrollable_ancestors(root, x, y))
        return NULL;

    if (!root->parent_node)
    {
        AromaNode *overlay_target = NULL;
        if (aroma_dropdown_overlay_hit_test(x, y, &overlay_target))
            return overlay_target;
        if (aroma_menu_overlay_hit_test(x, y, &overlay_target))
            return overlay_target;
        if (aroma_calendar_overlay_hit_test(x, y, &overlay_target))
            return overlay_target;
        if (aroma_datepicker_overlay_hit_test(x, y, &overlay_target))
            return overlay_target;
        if (aroma_timepicker_overlay_hit_test(x, y, &overlay_target))
            return overlay_target;
    }

    AromaNode *best = NULL;
    int32_t best_z = INT32_MIN;

    if (root->child_count > AROMA_MAX_CHILD_NODES)
    {
        LOG_ERROR("hit_test: node %llu has corrupt child_count %llu",
                  (unsigned long long)root->node_id,
                  (unsigned long long)root->child_count);
    }
    else
    {
        for (uint64_t i = 0; i < root->child_count; i++)
        {
            AromaNode *child = root->child_nodes[i];
            if (!event_node_valid(child))
                continue;

            AromaNode *hit = aroma_event_hit_test(child, x, y);
            if (hit && hit->z_index >= best_z)
            {
                best = hit;
                best_z = hit->z_index;
            }
        }
    }
    if (root->node_type == NODE_TYPE_WIDGET ||
        root->node_type == NODE_TYPE_CONTAINER)
    {

        if (root->draw_cb == aroma_listview_draw &&
            root->parent_node &&
            aroma_container_is_scrollable(root->parent_node))
        {
            AromaRect *viewport = aroma_node_get_rect(root->parent_node);
            if (viewport)
            {
                int viewport_x = viewport->x;
                int viewport_y = viewport->y;
                AromaNode *ancestor = root->parent_node->parent_node;
                while (event_node_valid(ancestor))
                {
                    if (ancestor->node_type == NODE_TYPE_CONTAINER &&
                        aroma_container_is_scrollable(ancestor))
                    {
                        int sx = 0;
                        int sy = 0;
                        aroma_container_get_effective_scroll(ancestor, &sx, &sy);
                        viewport_x -= sx;
                        viewport_y -= sy;
                    }
                    ancestor = ancestor->parent_node;
                }

                if (x >= viewport_x && x < viewport_x + viewport->width &&
                    y >= viewport_y && y < viewport_y + viewport->height)
                {
                    bool should_win = (root->z_index >= best_z);
                    if (should_win)
                    {
                        best = root;
                        best_z = root->z_index;
                    }
                }
                return best;
            }
        }

        int adjusted_x = x;
        int adjusted_y = y;

        AromaNode *cur = root->parent_node;
        while (event_node_valid(cur))
        {
            if (cur->node_type == NODE_TYPE_CONTAINER && aroma_container_is_scrollable(cur))
            {
                int delta_x = 0, delta_y = 0;
                aroma_container_get_effective_scroll(cur, &delta_x, &delta_y);
                adjusted_x += delta_x;
                adjusted_y += delta_y;
            }
            cur = cur->parent_node;
        }

        AromaRect *bounds = aroma_node_get_rect(root);

        if (bounds &&
            adjusted_x >= bounds->x && adjusted_x < (bounds->x + bounds->width) &&
            adjusted_y >= bounds->y && adjusted_y < (bounds->y + bounds->height))
        {

            bool should_win = (best == NULL) ||
                              (root->node_type != NODE_TYPE_CONTAINER &&
                               root->z_index > best_z);
            if (should_win)
            {
                best = root;
                best_z = root->z_index;
            }
        }
    }
    return best;
}

static AromaNode *find_scrollable_ancestor(AromaNode *start)
{
    if (!event_node_valid(start))
        return NULL;

    AromaNode *cur = start->parent_node;
    while (event_node_valid(cur))
    {
        if (cur->node_type == NODE_TYPE_CONTAINER &&
            aroma_container_is_scrollable(cur))
            return cur;
        AromaNode *next = cur->parent_node;
        cur = next;
    }
    return NULL;
}

bool aroma_event_subscribe(uint64_t node_id, AromaEventType type,
                           AromaEventHandler handler, void *user_data,
                           uint32_t priority)
{
    if (!handler || node_id == 0 || g_event_system.shutting_down)
        return false;

    AromaNodeEventListeners *ls = aroma_event_get_listeners(node_id);
    if (!ls)
        return false;

    EVENT_LOCK();
    for (uint32_t i = 0; i < ls->listener_count; i++)
    {
        if (ls->listeners[i].event_type == type &&
            ls->listeners[i].handler == handler &&
            ls->listeners[i].user_data == user_data)
        {
            EVENT_UNLOCK();
            return false;
        }
    }
    if (ls->listener_count >= AROMA_MAX_LISTENERS_PER_NODE)
    {
        EVENT_UNLOCK();
        return false;
    }
    uint32_t pos = ls->listener_count;
    for (uint32_t i = 0; i < ls->listener_count; i++)
    {
        if (priority > ls->listeners[i].priority)
        {
            pos = i;
            break;
        }
    }
    for (uint32_t i = ls->listener_count; i > pos; i--)
        ls->listeners[i] = ls->listeners[i - 1];

    ls->listeners[pos] = (AromaEventListener){
        .event_type = type,
        .handler = handler,
        .user_data = user_data,
        .priority = priority};
    ls->listener_count++;
    EVENT_UNLOCK();

    if (type == EVENT_TYPE_MOUSE_CLICK || type == EVENT_TYPE_MOUSE_RELEASE ||
        type == EVENT_TYPE_TOUCH_UP)
    {
        AromaNode *node = find_node_cached(node_id);
        if (node)
        {
            if (!node->accessibility_focusable_explicit)
                node->accessibility_focusable = true;
            if (node->accessibility_role == AROMA_ACCESSIBILITY_ROLE_NONE)
                node->accessibility_role = AROMA_ACCESSIBILITY_ROLE_CONTROL;
        }
    }
    return true;
}

bool aroma_event_node_has_listener(uint64_t node_id, AromaEventType type)
{
    if (!node_id)
        return false;
    AromaNodeEventListeners *ls = aroma_event_find_listeners(node_id);
    if (!ls)
        return false;
    bool found = false;
    EVENT_LOCK();
    for (uint32_t i = 0; i < ls->listener_count; i++)
    {
        if (ls->listeners[i].event_type == type)
        {
            found = true;
            break;
        }
    }
    EVENT_UNLOCK();
    return found;
}

bool aroma_event_unsubscribe(uint64_t node_id, AromaEventType type,
                             AromaEventHandler handler)
{
    if (!handler || node_id == 0)
        return false;

    AromaNodeEventListeners *ls = aroma_event_find_listeners(node_id);
    if (!ls)
        return false;

    EVENT_LOCK();
    for (uint32_t i = 0; i < ls->listener_count; i++)
    {
        if (ls->listeners[i].event_type == type &&
            ls->listeners[i].handler == handler)
        {
            for (uint32_t k = i; k < ls->listener_count - 1; k++)
                ls->listeners[k] = ls->listeners[k + 1];
            ls->listener_count--;
            if (ls->listener_count == 0)
            {
                ls->node_id = UINT64_MAX;
                g_event_system.map_count--;
            }
            EVENT_UNLOCK();

            if (type == EVENT_TYPE_MOUSE_CLICK ||
                type == EVENT_TYPE_MOUSE_RELEASE ||
                type == EVENT_TYPE_TOUCH_UP)
            {
                AromaNode *node = find_node_cached(node_id);
                if (node && !node->accessibility_focusable_explicit)
                {
                    node->accessibility_focusable =
                        aroma_event_node_has_listener(node_id,
                                                      EVENT_TYPE_MOUSE_CLICK) ||
                        aroma_event_node_has_listener(node_id,
                                                      EVENT_TYPE_MOUSE_RELEASE) ||
                        aroma_event_node_has_listener(node_id,
                                                      EVENT_TYPE_TOUCH_UP);
                }
            }
            return true;
        }
    }
    EVENT_UNLOCK();
    return false;
}

void aroma_event_lock(void)
{
    EVENT_LOCK();
}

void aroma_event_unlock(void)
{
    EVENT_UNLOCK();
}

void aroma_event_forget_node(uint64_t node_id)
{
    if (!node_id || !g_event_system.initialized)
        return;

    AromaEvent *dropped[AROMA_MAX_EVENT_QUEUE];
    size_t n_dropped = 0;
    EVENT_LOCK();
    for (int i = 0; i < AROMA_NODE_CACHE_SIZE; i++)
    {
        if (g_event_system.node_cache[i].node_id == node_id)
        {
            g_event_system.node_cache[i].node_id = 0;
            g_event_system.node_cache[i].node_ptr = NULL;
        }
    }
    if (g_event_system.map_count > 0 && g_event_system.map_capacity > 0)
    {
        uint32_t idx = hash_node_id(node_id, g_event_system.map_capacity);
        uint32_t start = idx;
        while (g_event_system.listener_map[idx].node_id != 0)
        {
            if (g_event_system.listener_map[idx].node_id == node_id)
            {
                g_event_system.listener_map[idx].node_id = UINT64_MAX;
                g_event_system.listener_map[idx].listener_count = 0;
                g_event_system.map_count--;
                break;
            }
            idx = (idx + 1) & (g_event_system.map_capacity - 1);
            if (idx == start)
                break;
        }
    }
    {

        uint32_t n = g_event_system.queue_count;
        uint32_t cur = g_event_system.queue_head;
        for (uint32_t k = 0; k < n; k++)
        {
            AromaEvent *ev = g_event_system.event_queue[cur];
            if (ev && ev->target_node_id == node_id)
            {
                g_event_system.event_queue[cur] = NULL;
                if (n_dropped < AROMA_MAX_EVENT_QUEUE)
                    dropped[n_dropped++] = ev;
            }
            cur = (cur + 1) % AROMA_MAX_EVENT_QUEUE;
        }
    }
    EVENT_UNLOCK();
    for (size_t k = 0; k < n_dropped; k++)
        aroma_event_destroy(dropped[k]);
}

AromaEvent *aroma_event_create_mouse(AromaEventType type, uint64_t node_id,
                                     int x, int y, uint8_t button)
{
    AromaEvent *ev = aroma_event_alloc();
    if (!ev)
        return NULL;
    ev->event_type = type;
    ev->target_node_id = node_id;
    ev->target_node = find_node_cached(node_id);
    ev->data.mouse.x = x;
    ev->data.mouse.y = y;
    ev->data.mouse.button = button;
    ev->data.mouse.clicks = (type == EVENT_TYPE_MOUSE_CLICK) ? 1 : 0;
    clock_gettime(CLOCK_MONOTONIC, &ev->timestamp);
    return ev;
}

AromaEvent *aroma_event_create_key(AromaEventType type, uint64_t node_id,
                                   uint32_t key_code, uint16_t modifiers)
{
    AromaEvent *ev = aroma_event_alloc();
    if (!ev)
        return NULL;
    ev->event_type = type;
    ev->target_node_id = node_id;
    ev->target_node = find_node_cached(node_id);
    ev->data.key.key_code = key_code;
    ev->data.key.modifiers = modifiers;
    clock_gettime(CLOCK_MONOTONIC, &ev->timestamp);
    return ev;
}

AromaEvent *aroma_event_create_resize(uint64_t node_id, int width, int height)
{
    AromaEvent *ev = aroma_event_alloc();
    if (!ev)
        return NULL;
    ev->event_type = EVENT_TYPE_WINDOW_RESIZE;
    ev->target_node_id = node_id;
    ev->target_node = find_node_cached(node_id);
    ev->data.resize.width = width;
    ev->data.resize.height = height;
    clock_gettime(CLOCK_MONOTONIC, &ev->timestamp);
    return ev;
}

AromaEvent *aroma_event_create_custom(uint64_t node_id, uint32_t custom_type,
                                      void *data, void (*free_func)(void *))
{
    AromaEvent *ev = aroma_event_alloc();
    if (!ev)
        return NULL;
    ev->event_type = EVENT_TYPE_CUSTOM;
    ev->target_node_id = node_id;
    ev->target_node = find_node_cached(node_id);
    ev->data.custom.custom_type = custom_type;
    ev->data.custom.data = data;
    ev->data.custom.free_data = free_func;
    clock_gettime(CLOCK_MONOTONIC, &ev->timestamp);
    return ev;
}

AromaEvent *aroma_event_create_scroll_ex(uint64_t node_id, int x, int y,
                                         float scroll_x, float scroll_y,
                                         uint16_t modifiers)
{
    AromaEvent *ev = aroma_event_alloc();
    if (!ev)
        return NULL;
    ev->event_type = EVENT_TYPE_MOUSE_SCROLL;
    ev->target_node_id = node_id;
    ev->target_node = find_node_cached(node_id);
    ev->data.mouse.x = x;
    ev->data.mouse.y = y;
    ev->data.mouse.modifiers = modifiers;
    ev->data.mouse.scroll_x = scroll_x;
    ev->data.mouse.scroll_y = scroll_y;
    clock_gettime(CLOCK_MONOTONIC, &ev->timestamp);
    return ev;
}

AromaEvent *aroma_event_create_scroll(uint64_t node_id, int x, int y,
                                      float scroll_x, float scroll_y)
{
    return aroma_event_create_scroll_ex(node_id, x, y, scroll_x, scroll_y, 0);
}

AromaEvent *aroma_event_create_back(uint64_t target_node_id)
{
    if (!g_event_system.initialized || g_event_system.shutting_down)
        return NULL;
    uint64_t node_id = target_node_id;
    AromaNode *target = NULL;
    if (node_id != 0)
    {
        target = find_node_cached(node_id);
        if (!target)
            return NULL;
    }
    else
    {
        target = g_event_system.root_node;
        if (!target)
            return NULL;
        node_id = target->node_id;
    }
    AromaEvent *ev = aroma_event_alloc();
    if (!ev)
        return NULL;
    ev->event_type = EVENT_TYPE_BACK_PRESS;
    ev->target_node_id = node_id;
    ev->target_node = target;
    clock_gettime(CLOCK_MONOTONIC, &ev->timestamp);
    return ev;
}

void aroma_event_destroy(AromaEvent *event)
{
    if (!event)
        return;
    if (event->event_type == EVENT_TYPE_CUSTOM &&
        event->data.custom.free_data &&
        event->data.custom.data)
    {
        event->data.custom.free_data(event->data.custom.data);
    }
    aroma_event_release(event);
}

void aroma_event_consume(AromaEvent *ev)
{
    if (ev)
        ev->consumed = true;
}

const char *aroma_event_type_name(AromaEventType event_type)
{
    static const char *names[] = {
        "MOUSE_MOVE", "MOUSE_CLICK", "MOUSE_RELEASE", "MOUSE_ENTER",
        "MOUSE_EXIT", "MOUSE_HOVER", "MOUSE_DOUBLE_CLICK", "MOUSE_SCROLL",
        "KEY_PRESS", "KEY_RELEASE", "FOCUS_GAINED", "FOCUS_LOST",
        "WINDOW_RESIZE", "TOUCH_DOWN", "TOUCH_UP", "TOUCH_MOVE",
        "CUSTOM", "BACK_PRESS", "UNKNOWN"};
    if ((int)event_type < 0)
        return "UNKNOWN";
    if (event_type < EVENT_TYPE_COUNT)
        return names[event_type];
    return names[EVENT_TYPE_COUNT];
}