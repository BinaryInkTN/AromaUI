#include "core/aroma_node.h"
#include "core/aroma_logger.h"
#include "core/aroma_event.h"
#include "core/aroma_slab_alloc.h"
#include "aroma_animation.h"
#include "aroma_ui.h"

#include <inttypes.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef AROMA_THREAD_SAFE
#include <pthread.h>
static pthread_mutex_t s_dirty_mutex;
static pthread_once_t s_dirty_once = PTHREAD_ONCE_INIT;

static void init_dirty_mutex(void)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&s_dirty_mutex, &attr);
    pthread_mutexattr_destroy(&attr);
}

static inline void dirty_lock(void)
{
    pthread_once(&s_dirty_once, init_dirty_mutex);
    pthread_mutex_lock(&s_dirty_mutex);
}

static inline void dirty_unlock(void)
{
    pthread_mutex_unlock(&s_dirty_mutex);
}
#else
static inline void dirty_lock(void) {}
static inline void dirty_unlock(void) {}
#endif

struct AromaAccessibilityData {
    char label[AROMA_ACCESSIBILITY_LABEL_MAX];
    char description[AROMA_ACCESSIBILITY_DESCRIPTION_MAX];
    char hint[AROMA_ACCESSIBILITY_HINT_MAX];
    char value[AROMA_ACCESSIBILITY_VALUE_MAX];
    char placeholder[AROMA_ACCESSIBILITY_PLACEHOLDER_MAX];
    uint32_t flags;
    int32_t heading_level;
    int32_t tab_index;
    AromaAccessibilityOrientation orientation;
    AromaAccessibilityLiveRegion live_region;
    bool value_range_valid;
    double range_min;
    double range_max;
    double range_value;
    double range_step;
    uint64_t labelled_by;
    uint64_t described_by;
    uint64_t controls;
    uint64_t owns;
    AromaNodeFocusChangedHandler focus_changed_handler;
    void *focus_changed_user_data;
    AromaAccessibilityActionHandler action_handler;
    void *action_user_data;
};

static atomic_uint_fast64_t s_node_id_counter = 1;
static atomic_uint_fast64_t s_frame_number = 0;
extern AromaNode *g_focused_node;
static AromaAccessibilityAnnouncementHandler s_announcement_handler = NULL;
static void *s_announcement_user_data = NULL;

static AromaNode *s_dirty_nodes[AROMA_MAX_DIRTY_NODES];
static size_t s_dirty_count = 0;

static uint64_t next_node_id(void)
{
    return atomic_fetch_add(&s_node_id_counter, 1);
}

static AromaNode *alloc_node(void)
{
    AromaNode *n = (AromaNode *)__slab_pool_alloc(&global_memory_system.node_pool);
    if (n)
        memset(n, 0, sizeof(AromaNode));
    else
        LOG_CRITICAL("Slab pool exhausted.");

    return n;
}

static void free_node(AromaNode *node)
{
    if (node)
        __slab_pool_free(&global_memory_system.node_pool, node);
}

static bool ensure_child_capacity(AromaNode *parent, uint64_t needed)
{
    if (!parent)
        return false;
    if (needed <= parent->child_capacity)
        return true;

    if (needed > AROMA_MAX_CHILD_NODES)
    {
        LOG_WARNING("Parent %" PRIu64 " requested capacity %" PRIu64 " exceeds max (%d).",
                    parent->node_id, needed, AROMA_MAX_CHILD_NODES);
        return false;
    }

    uint64_t new_cap = parent->child_capacity == 0
                           ? AROMA_CHILD_INITIAL_CAPACITY
                           : parent->child_capacity;
    if (new_cap < 64)
        new_cap *= 2;
    else
        new_cap += new_cap / 2;
    if (new_cap < needed)
        new_cap = needed;
    if (new_cap > AROMA_MAX_CHILD_NODES)
        new_cap = AROMA_MAX_CHILD_NODES;

    if (new_cap > SIZE_MAX / sizeof(AromaNode *))
    {
        LOG_CRITICAL("Capacity overflow for parent %" PRIu64 ".", parent->node_id);
        return false;
    }

    size_t alloc_size = (size_t)new_cap * sizeof(AromaNode *);
    AromaNode **new_arr = (AromaNode **)realloc(parent->child_nodes, alloc_size);
    if (!new_arr)
    {
        LOG_CRITICAL("Failed to grow child_nodes for parent %" PRIu64 " to capacity %" PRIu64 ".",
                     parent->node_id, new_cap);
        return false;
    }

    memset(new_arr + parent->child_capacity, 0,
           (new_cap - parent->child_capacity) * sizeof(AromaNode *));

    parent->child_nodes = new_arr;
    parent->child_capacity = new_cap;
    return true;
}

static void dirty_list_remove(AromaNode *node)
{
    if (!node)
        return;
    dirty_lock();
    for (size_t i = 0; i < s_dirty_count; i++)
    {
        if (s_dirty_nodes[i] == node)
        {
            s_dirty_nodes[i] = s_dirty_nodes[--s_dirty_count];
            s_dirty_nodes[s_dirty_count] = NULL;
            dirty_unlock();
            return;
        }
    }
    dirty_unlock();
}

static const char *node_type_str(AromaNodeType t)
{
    static const char *const names[] = {"ROOT", "CONTAINER", "WIDGET"};
    return (unsigned)t < 3 ? names[t] : "UNKNOWN";
}

static void print_tree_r(const AromaNode *node, int depth)
{
    if (!node)
        return;
    for (int i = 0; i < depth; i++)
        fputs("  ", stdout);
    printf("├─ [ID:%" PRIu64 " | %s | children:%" PRIu64 "]\n",
           node->node_id, node_type_str(node->node_type), node->child_count);
    for (uint64_t i = 0; i < node->child_count; i++)
        print_tree_r(node->child_nodes[i], depth + 1);
}

void __node_system_init(void)
{
    aroma_memory_system_init();
    atomic_store(&s_node_id_counter, 1);
    aroma_dirty_list_init();
    LOG_INFO("Node system initialised.");
}

void __node_system_destroy(void)
{
    atomic_store(&s_node_id_counter, 1);
    LOG_INFO("Node system destroyed.");
}

void __reset_node_id_counter(void) { atomic_store(&s_node_id_counter, 1); }
uint64_t __get_current_node_id_counter(void) { return atomic_load(&s_node_id_counter); }
uint64_t __generate_node_id(void) { return next_node_id(); }

AromaNode *__create_node(AromaNodeType node_type,
                         AromaNode *parent_node,
                         void *node_widget_ptr)
{
    if (node_type > NODE_TYPE_WIDGET)
    {
        LOG_ERROR("Invalid node type: %d", node_type);
        return NULL;
    }

    if (node_type == NODE_TYPE_ROOT && parent_node)
    {
        LOG_ERROR("Root node cannot have a parent.");
        return NULL;
    }
    if (node_type != NODE_TYPE_ROOT && !parent_node)
    {
        LOG_ERROR("Non-root node requires a parent.");
        return NULL;
    }

    if (node_type != NODE_TYPE_ROOT && !node_widget_ptr)
    {
        LOG_ERROR("Non-root node requires a widget pointer.");
        return NULL;
    }

    if (parent_node && parent_node->child_count >= AROMA_MAX_CHILD_NODES)
    {
        LOG_WARNING("Parent %" PRIu64 " is at child capacity (%d).",
                    parent_node->node_id, AROMA_MAX_CHILD_NODES);
        return NULL;
    }

    AromaNode *n = alloc_node();
    if (!n)
    {
        LOG_CRITICAL("Out of memory allocating AromaNode.");
        return NULL;
    }

    n->node_id = next_node_id();
    n->node_type = node_type;
    n->parent_node = parent_node;
    n->node_widget_ptr = node_widget_ptr;
    n->z_index = parent_node ? parent_node->z_index : 0;
    n->opacity = 1.0f;
    n->propagate_dirty = true;

    LOG_INFO("Created node ID:%" PRIu64 " type:%s", n->node_id, node_type_str(node_type));
    return n;
}

AromaNode *__add_child_node(AromaNodeType node_type,
                            AromaNode *parent_node,
                            void *node_widget_ptr)
{
    if (!parent_node)
    {
        LOG_ERROR("__add_child_node: parent is NULL.");
        return NULL;
    }


    aroma_event_lock();
    bool room = ensure_child_capacity(parent_node, parent_node->child_count + 1);
    aroma_event_unlock();
    if (!room)
    {
        LOG_ERROR("Failed to grow child array for parent %" PRIu64 ".", parent_node->node_id);
        return NULL;
    }

    AromaNode *child = __create_node(node_type, parent_node, node_widget_ptr);
    if (!child)
        return NULL;

    aroma_event_lock();
    parent_node->child_nodes[parent_node->child_count++] = child;
    aroma_event_unlock();
    LOG_INFO("Node %" PRIu64 " added as child of %" PRIu64 ".",
             child->node_id, parent_node->node_id);
    return child;
}

AromaNode *__remove_child_node(AromaNode *parent_node, uint64_t node_id)
{
    if (!parent_node)
    {
        LOG_ERROR("__remove_child_node: parent is NULL.");
        return NULL;
    }


    aroma_event_lock();
    AromaNode *removed = NULL;
    for (uint64_t i = 0; i < parent_node->child_count; i++)
    {
        if (!parent_node->child_nodes[i])
            continue;
        if (parent_node->child_nodes[i]->node_id != node_id)
            continue;

        removed = parent_node->child_nodes[i];

        int64_t last = (int64_t)parent_node->child_count - 1;
        for (int64_t j = (int64_t)i; j < last; j++)
            parent_node->child_nodes[j] = parent_node->child_nodes[j + 1];

        parent_node->child_nodes[--parent_node->child_count] = NULL;
        break;
    }
    aroma_event_unlock();

    if (removed) {
        LOG_INFO("Removed node %" PRIu64 " from parent %" PRIu64 ".",
                 node_id, parent_node->node_id);
        return removed;
    }

    LOG_WARNING("Node %" PRIu64 " not found in parent %" PRIu64 ".",
                node_id, parent_node->node_id);
    return NULL;
}

void aroma_node_remove_all_children(AromaNode *parent_node)
{
    if (!parent_node)
        return;

    while (parent_node->child_count > 0)
    {
        uint64_t child_index = parent_node->child_count - 1;
        AromaNode *child = parent_node->child_nodes[child_index];
        parent_node->child_nodes[child_index] = NULL;
        parent_node->child_count--;
        if (!child)
            continue;
        child->parent_node = NULL;
        __destroy_node(child);
    }
}

void __destroy_node(AromaNode *node)
{
    if (!node)
        return;

    if (g_focused_node == node)
        g_focused_node = NULL;

    if (node->destroy_cb)
    {
        void (*cb)(struct AromaNode *) = node->destroy_cb;
        node->destroy_cb = NULL;
        cb(node);
    }

    if (node->parent_node)
        __remove_child_node(node->parent_node, node->node_id);

    uint64_t count = node->child_count;
    for (uint64_t i = 0; i < count; i++)
    {
        AromaNode *child = node->child_nodes[i];
        if (!child)
            continue;
        child->parent_node = NULL;
        __destroy_node(child);
    }

    aroma_animation_cleanup_node(node);

    if (node->node_widget_ptr)
        aroma_widget_free(node->node_widget_ptr);

    free(node->child_nodes);
    node->child_nodes = NULL;
    node->child_count = 0;
    node->child_capacity = 0;

    dirty_list_remove(node);


    aroma_event_forget_node(node->node_id);

    uint64_t id = node->node_id;
    free(node->accessibility_data);
    free_node(node);
    LOG_INFO("Destroyed node %" PRIu64 ".", id);
}

void __destroy_node_tree(AromaNode *root_node)
{
    if (!root_node)
        return;
    __destroy_node(root_node);
    LOG_INFO("Destroyed node tree.");
}

AromaNode *__find_node_by_id(AromaNode *root, uint64_t node_id)
{
    if (!root)
        return NULL;
    if (root->node_id == node_id)
        return root;
    for (uint64_t i = 0; i < root->child_count; i++)
    {
        AromaNode *found = __find_node_by_id(root->child_nodes[i], node_id);
        if (found)
            return found;
    }
    return NULL;
}

void __print_node_info(AromaNode *node)
{
    if (!node)
    {
        puts("[NULL NODE]");
        return;
    }
    printf("ID:%" PRIu64 " | %s | z:%d | children:%" PRIu64 " | widget:%p\n",
           node->node_id, node_type_str(node->node_type),
           node->z_index, node->child_count, (void *)node->node_widget_ptr);
}

void __print_node_tree(AromaNode *root_node)
{
    if (!root_node)
    {
        puts("[ERROR] root is NULL");
        return;
    }
    puts("\n========== AROMA SCENE GRAPH ==========");
    printf("Root ID: %" PRIu64 "\n\n", root_node->node_id);
    print_tree_r(root_node, 0);
    puts("=======================================\n");
}

void aroma_node_set_z_index(AromaNode *node, int32_t z)
{
    if (node)
        node->z_index = z;
}
int32_t aroma_node_get_z_index(AromaNode *node) { return node ? node->z_index : 0; }

void aroma_node_set_theme_override(AromaNode *node, const AromaTheme *theme)
{
    if (!node || node->theme_override == theme)
        return;
    node->theme_override = theme;
    aroma_node_invalidate_tree(node);
}

const AromaTheme *aroma_node_get_theme_override(AromaNode *node)
{
    return node ? node->theme_override : NULL;
}

AromaNode *aroma_node_get_window(AromaNode *node)
{
    if (!node)
        return NULL;
    while (node->parent_node)
        node = node->parent_node;
    return node;
}

void aroma_node_set_draw_cb(AromaNode *node, AromaNodeDrawFn cb)
{
    if (node)
        node->draw_cb = cb;
}
AromaNodeDrawFn aroma_node_get_draw_cb(AromaNode *node) { return node ? node->draw_cb : NULL; }

void aroma_node_set_hit_test_cb(AromaNode *node, AromaNodeHitTestFn hit_test_cb,
                                void *user_data)
{
    if (!node)
        return;
    node->hit_test_cb = hit_test_cb;
    node->hit_test_user_data = user_data;
}

void aroma_node_set_hidden(AromaNode *node, bool hidden)
{
    if (!node || node->is_hidden == hidden)
        return;
    node->is_hidden = hidden;
    if (hidden)
    {
        AromaNode *focused = g_focused_node;
        unsigned int depth = 0;
        for (AromaNode *current = focused; current && depth++ < 4096;
             current = current->parent_node)
        {
            if (current == node)
            {
                aroma_ui_clear_focused_node(focused);
                break;
            }
        }
    }
    if (node->parent_node)
        aroma_node_invalidate(node->parent_node);
}

bool aroma_node_is_hidden(AromaNode *node) { return node ? node->is_hidden : true; }

static void copy_accessibility_text(char *destination, size_t capacity,
                                    const char *source)
{
    if (!source)
    {
        destination[0] = '\0';
        return;
    }

    size_t source_length = strlen(source);
    size_t copy_length = source_length < capacity ? source_length : capacity - 1;
    if (copy_length < source_length)
    {
        while (copy_length > 0 &&
               ((unsigned char)source[copy_length] & 0xC0u) == 0x80u)
            copy_length--;
    }
    memcpy(destination, source, copy_length);
    destination[copy_length] = '\0';
}

static AromaAccessibilityData *ensure_accessibility_data(AromaNode *node)
{
    if (!node->accessibility_data)
    {
        node->accessibility_data =
            (AromaAccessibilityData *)calloc(1, sizeof(*node->accessibility_data));
        if (!node->accessibility_data)
            LOG_ERROR("Failed to allocate accessibility data for node %" PRIu64 ".",
                      node->node_id);
    }
    return node->accessibility_data;
}

void aroma_node_set_accessibility_role(AromaNode *node,
                                       AromaAccessibilityRole role)
{
    if (!node)
        return;
    if ((unsigned)role > AROMA_ACCESSIBILITY_ROLE_FORM)
    {
        LOG_WARNING("Invalid accessibility role: %d", (int)role);
        return;
    }
    if (node->accessibility_role == role)
        return;
    node->accessibility_role = role;
    aroma_node_invalidate(node);
}

void aroma_node_set_accessibility_label(AromaNode *node, const char *label)
{
    if (!node || (!node->accessibility_data && !label))
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        copy_accessibility_text(data->label, sizeof(data->label), label);
}

void aroma_node_set_accessibility_description(AromaNode *node,
                                              const char *description)
{
    if (!node || (!node->accessibility_data && !description))
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        copy_accessibility_text(data->description, sizeof(data->description),
                                description);
}

void aroma_node_set_accessibility_hint(AromaNode *node, const char *hint)
{
    if (!node || (!node->accessibility_data && !hint))
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        copy_accessibility_text(data->hint, sizeof(data->hint), hint);
}

void aroma_node_set_accessibility_value(AromaNode *node, const char *value)
{
    if (!node || (!node->accessibility_data && !value))
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        copy_accessibility_text(data->value, sizeof(data->value), value);
}

void aroma_node_set_accessibility_placeholder(AromaNode *node,
                                              const char *placeholder)
{
    if (!node || (!node->accessibility_data && !placeholder))
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        copy_accessibility_text(data->placeholder,
                                sizeof(data->placeholder), placeholder);
}

void aroma_node_set_accessibility_state(AromaNode *node, uint32_t state,
                                        bool enabled)
{
    if (!node)
        return;
    const uint32_t valid_states =
        AROMA_ACCESSIBILITY_STATE_DISABLED |
        AROMA_ACCESSIBILITY_STATE_CHECKED |
        AROMA_ACCESSIBILITY_STATE_SELECTED |
        AROMA_ACCESSIBILITY_STATE_EXPANDED |
        AROMA_ACCESSIBILITY_STATE_BUSY |
        AROMA_ACCESSIBILITY_STATE_INVALID |
        AROMA_ACCESSIBILITY_STATE_PRESSED |
        AROMA_ACCESSIBILITY_STATE_MIXED;
    if (state & ~valid_states)
        LOG_WARNING("Ignoring unsupported accessibility state bits 0x%08x.",
                    state & ~valid_states);
    state &= valid_states;
    uint32_t previous_state = node->accessibility_state;
    if (enabled)
        node->accessibility_state |= state;
    else
        node->accessibility_state &= ~state;
    if (node->accessibility_state != previous_state)
    {
        aroma_node_invalidate(node);
        if (enabled && (state & AROMA_ACCESSIBILITY_STATE_DISABLED))
            aroma_ui_clear_focused_node(node);
    }
}

void aroma_node_set_accessibility_flags(AromaNode *node, uint32_t flags,
                                        bool enabled)
{
    if (!node)
        return;
    const uint32_t valid_flags =
        AROMA_ACCESSIBILITY_FLAG_REQUIRED |
        AROMA_ACCESSIBILITY_FLAG_READ_ONLY |
        AROMA_ACCESSIBILITY_FLAG_MULTILINE |
        AROMA_ACCESSIBILITY_FLAG_PASSWORD |
        AROMA_ACCESSIBILITY_FLAG_MODAL;
    if (flags & ~valid_flags)
        LOG_WARNING("Ignoring unsupported accessibility flags 0x%08x.",
                    flags & ~valid_flags);
    flags &= valid_flags;
    uint32_t previous_flags = node->accessibility_data
                                  ? node->accessibility_data->flags
                                  : 0;
    uint32_t new_flags = enabled ? previous_flags | flags
                                 : previous_flags & ~flags;
    if (new_flags == previous_flags)
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        data->flags = new_flags;
}

uint32_t aroma_node_get_accessibility_flags(const AromaNode *node)
{
    return node && node->accessibility_data
               ? node->accessibility_data->flags
               : 0;
}

void aroma_node_set_accessibility_orientation(
    AromaNode *node, AromaAccessibilityOrientation orientation)
{
    if (!node)
        return;
    if ((unsigned)orientation > AROMA_ACCESSIBILITY_ORIENTATION_VERTICAL)
    {
        LOG_WARNING("Invalid accessibility orientation: %d",
                    (int)orientation);
        return;
    }
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        data->orientation = orientation;
}

void aroma_node_set_accessibility_heading_level(AromaNode *node,
                                                int32_t level)
{
    if (!node)
        return;
    if (level < 0 || level > 6)
    {
        LOG_WARNING("Invalid accessibility heading level: %d", level);
        return;
    }
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        data->heading_level = level;
}

void aroma_node_set_accessibility_tab_index(AromaNode *node, int32_t index)
{
    if (!node)
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        data->tab_index = index;
}

int32_t aroma_node_get_accessibility_tab_index(const AromaNode *node)
{
    return node && node->accessibility_data
               ? node->accessibility_data->tab_index
               : 0;
}

void aroma_node_set_accessibility_live_region(
    AromaNode *node, AromaAccessibilityLiveRegion politeness)
{
    if (!node)
        return;
    if ((unsigned)politeness > AROMA_ACCESSIBILITY_LIVE_ASSERTIVE)
    {
        LOG_WARNING("Invalid accessibility live-region value: %d",
                    (int)politeness);
        return;
    }
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (data)
        data->live_region = politeness;
}

bool aroma_node_set_accessibility_range(AromaNode *node, double minimum,
                                        double maximum, double value,
                                        double step)
{
    if (!node)
        return false;
    if (!isfinite(minimum) || !isfinite(maximum) || !isfinite(value) ||
        !isfinite(step) || minimum > maximum || value < minimum ||
        value > maximum || step < 0.0)
    {
        LOG_WARNING("Invalid accessibility value range for node %" PRIu64 ".",
                    node->node_id);
        return false;
    }
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (!data)
        return false;
    data->value_range_valid = true;
    data->range_min = minimum;
    data->range_max = maximum;
    data->range_value = value;
    data->range_step = step;
    return true;
}

void aroma_node_clear_accessibility_range(AromaNode *node)
{
    if (node && node->accessibility_data)
        node->accessibility_data->value_range_valid = false;
}

void aroma_node_set_accessibility_relations(AromaNode *node,
                                            uint64_t labelled_by,
                                            uint64_t described_by,
                                            uint64_t controls,
                                            uint64_t owns)
{
    if (!node)
        return;
    if (!node->accessibility_data && !labelled_by && !described_by &&
        !controls && !owns)
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (!data)
        return;
    data->labelled_by = labelled_by;
    data->described_by = described_by;
    data->controls = controls;
    data->owns = owns;
}

static bool accessibility_node_hidden(const AromaNode *node)
{
    unsigned int depth = 0;
    while (node && depth++ < 4096)
    {
        if (node->is_hidden)
            return true;
        node = node->parent_node;
    }
    return false;
}

bool aroma_node_get_accessibility_info(const AromaNode *node,
                                       AromaAccessibilityInfo *info)
{
    if (!node || !info)
        return false;
    memset(info, 0, sizeof(*info));
    info->role = node->accessibility_role;
    info->state = node->accessibility_state;
    if (g_focused_node == node)
        info->state |= AROMA_ACCESSIBILITY_STATE_FOCUSED;
    info->focusable = node->accessibility_focusable;
    info->hidden = accessibility_node_hidden(node);
    info->orientation = AROMA_ACCESSIBILITY_ORIENTATION_HORIZONTAL;
    if (node->node_type != NODE_TYPE_ROOT && node->node_widget_ptr)
        aroma_node_get_render_bounds(node, &info->bounds);
    if (node->accessibility_data)
    {
        const AromaAccessibilityData *data = node->accessibility_data;
        info->flags = data->flags;
        info->heading_level = data->heading_level;
        info->tab_index = data->tab_index;
        info->orientation = data->orientation;
        info->live_region = data->live_region;
        info->value_range_valid = data->value_range_valid;
        info->range_min = data->range_min;
        info->range_max = data->range_max;
        info->range_value = data->range_value;
        info->range_step = data->range_step;
        info->labelled_by = data->labelled_by;
        info->described_by = data->described_by;
        info->controls = data->controls;
        info->owns = data->owns;
        memcpy(info->label, data->label, sizeof(info->label));
        memcpy(info->description, data->description,
               sizeof(info->description));
        memcpy(info->hint, data->hint, sizeof(info->hint));
        memcpy(info->value, data->value, sizeof(info->value));
        memcpy(info->placeholder, data->placeholder,
               sizeof(info->placeholder));
    }
    return true;
}

void aroma_node_set_accessibility_focusable(AromaNode *node, bool focusable)
{
    if (!node)
        return;
    if (node->accessibility_focusable == focusable &&
        node->accessibility_focusable_explicit)
        return;
    node->accessibility_focusable = focusable;
    node->accessibility_focusable_explicit = true;
    aroma_node_invalidate(node);
    if (!focusable)
        aroma_ui_clear_focused_node(node);
}

bool aroma_node_is_accessibility_focusable(const AromaNode *node)
{
    return node && node->accessibility_focusable;
}

void aroma_node_set_focus_changed_handler(
    AromaNode *node, AromaNodeFocusChangedHandler handler, void *user_data)
{
    if (!node || (!node->accessibility_data && !handler))
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (!data)
        return;
    data->focus_changed_handler = handler;
    data->focus_changed_user_data = user_data;
}

void aroma_node_notify_focus_changed(AromaNode *node, bool focused)
{
    if (!node || !node->accessibility_data ||
        !node->accessibility_data->focus_changed_handler)
        return;
    node->accessibility_data->focus_changed_handler(
        node, focused, node->accessibility_data->focus_changed_user_data);
}

void aroma_node_set_accessibility_action_handler(
    AromaNode *node, AromaAccessibilityActionHandler handler,
    void *user_data)
{
    if (!node)
        return;
    if (!node->accessibility_data && !handler)
        return;
    AromaAccessibilityData *data = ensure_accessibility_data(node);
    if (!data)
        return;
    data->action_handler = handler;
    data->action_user_data = user_data;
}

bool aroma_node_perform_accessibility_action(
    AromaNode *node, AromaAccessibilityAction action, const char *value)
{
    if (!node)
        return false;
    if ((unsigned)action > AROMA_ACCESSIBILITY_ACTION_CLEAR_SELECTION)
    {
        LOG_WARNING("Invalid accessibility action: %d", (int)action);
        return false;
    }
    if (node->accessibility_state & AROMA_ACCESSIBILITY_STATE_DISABLED ||
        accessibility_node_hidden(node))
        return false;

    if (node->accessibility_data && node->accessibility_data->action_handler &&
        node->accessibility_data->action_handler(
            node, action, value, node->accessibility_data->action_user_data))
        return true;

    if (action == AROMA_ACCESSIBILITY_ACTION_FOCUS)
    {
        if (node->accessibility_role == AROMA_ACCESSIBILITY_ROLE_NONE)
            return false;
        aroma_ui_set_focused_node(node);
        return aroma_ui_get_focused_node() == node;
    }
    if (action == AROMA_ACCESSIBILITY_ACTION_ACTIVATE)
        return aroma_event_activate_node(node);
    return false;
}

void aroma_accessibility_set_announcement_handler(
    AromaAccessibilityAnnouncementHandler handler, void *user_data)
{
    s_announcement_handler = handler;
    s_announcement_user_data = user_data;
}

bool aroma_accessibility_announce(const char *text,
                                  AromaAccessibilityLiveRegion politeness)
{
    if (!text || !text[0])
        return false;
    if ((unsigned)politeness > AROMA_ACCESSIBILITY_LIVE_ASSERTIVE)
    {
        LOG_WARNING("Invalid accessibility announcement politeness: %d",
                    (int)politeness);
        return false;
    }
    if (!s_announcement_handler)
        return false;
    s_announcement_handler(text, politeness, s_announcement_user_data);
    return true;
}

void aroma_dirty_list_init(void)
{
    dirty_lock();
    s_dirty_count = 0;
    atomic_store(&s_frame_number, 0);
    memset(s_dirty_nodes, 0, sizeof(s_dirty_nodes));
    dirty_unlock();
}

bool aroma_dirty_list_add(AromaNode *node)
{
    if (!node)
        return false;
    dirty_lock();
    if (s_dirty_count >= AROMA_MAX_DIRTY_NODES)
    {
        dirty_unlock();
        LOG_WARNING("Dirty list full — dropping node %" PRIu64 ".", node->node_id);
        return false;
    }
    s_dirty_nodes[s_dirty_count++] = node;
    dirty_unlock();
    return true;
}

static void dirty_list_clear_entry(AromaNode *n)
{
    if (!n)
        return;

    n->is_dirty = false;
    n->subtree_dirty = false;
    n->layout_dirty = false;

    AromaNode *p = n->parent_node;
    while (p)
    {
        if (!p->subtree_dirty)
            break;
        p->subtree_dirty = false;
        p = p->parent_node;
    }
}

void aroma_dirty_list_clear(void)
{
    dirty_lock();
    for (size_t i = 0; i < s_dirty_count; i++)
    {
        dirty_list_clear_entry(s_dirty_nodes[i]);
        s_dirty_nodes[i] = NULL;
    }
    s_dirty_count = 0;
    dirty_unlock();
}


void aroma_dirty_list_clear_for_root(AromaNode *root)
{
    if (!root)
        return;

    dirty_lock();
    size_t write = 0;
    for (size_t i = 0; i < s_dirty_count; i++)
    {
        AromaNode *n = s_dirty_nodes[i];
        bool belongs = false;

        AromaNode *top = NULL;
        if (n)
        {
            AromaNode *cur = n;
            int guard = 0;
            while (cur && guard++ < 4096)
            {
                if (cur == root)
                {
                    belongs = true;
                    break;
                }
                top = cur;
                cur = cur->parent_node;
            }
        }

        if (belongs)
        {
            dirty_list_clear_entry(n);
            continue;
        }

       
        if (n && top && top != root && !top->parent_node &&
            top->node_type != NODE_TYPE_ROOT)
        {
            dirty_list_clear_entry(n);
            continue;
        }

        s_dirty_nodes[write++] = n;
    }

    for (size_t i = write; i < s_dirty_count; i++)
        s_dirty_nodes[i] = NULL;
    s_dirty_count = write;
    dirty_unlock();
}

AromaNode **aroma_dirty_list_get(size_t *count)
{
    dirty_lock();
    if (count)
        *count = s_dirty_count;
    dirty_unlock();
    return s_dirty_nodes;
}

size_t aroma_dirty_list_copy(AromaNode **out_nodes, size_t max_nodes)
{
    if (!out_nodes || max_nodes == 0)
        return 0;
    dirty_lock();
    size_t n = s_dirty_count < max_nodes ? s_dirty_count : max_nodes;
    if (n > 0)
        memcpy(out_nodes, s_dirty_nodes, n * sizeof(AromaNode *));
    dirty_unlock();
    return n;
}

bool aroma_dirty_list_has_entries(void)
{
    dirty_lock();
    bool has = s_dirty_count > 0;
    dirty_unlock();
    return has;
}

void aroma_node_invalidate(AromaNode *node)
{
    if (!node)
        return;

    dirty_lock();
    /* Upgrading an already-dirty node must still mark layout as changed: it
     * may have first been invalidated visually (e.g. video/progress tick) and
     * now have a geometry/text change queued for the same frame. */
    node->layout_dirty = true;
    if (node->is_dirty)
    {
        dirty_unlock();
        return;
    }

    if (!aroma_dirty_list_add(node))
    {
        dirty_unlock();
        return;
    }

    node->is_dirty = true;
    node->dirty_frame = (uint64_t)atomic_load(&s_frame_number);

    if (!node->propagate_dirty)
    {
        dirty_unlock();
        return;
    }
    AromaNode *p = node->parent_node;
    while (p)
    {
        if (p->subtree_dirty)
            break;
        p->subtree_dirty = true;
        p = p->parent_node;
    }
    dirty_unlock();
}

void aroma_node_invalidate_visual(AromaNode *node)
{
    if (!node)
        return;

    dirty_lock();
    if (node->is_dirty)
    {
        dirty_unlock();
        return;
    }

    if (!aroma_dirty_list_add(node))
    {
        dirty_unlock();
        return;
    }

    node->is_dirty = true;
    node->dirty_frame = (uint64_t)atomic_load(&s_frame_number);

    if (!node->propagate_dirty)
    {
        dirty_unlock();
        return;
    }
    AromaNode *p = node->parent_node;
    while (p)
    {
        if (p->subtree_dirty)
            break;
        p->subtree_dirty = true;
        p = p->parent_node;
    }
    dirty_unlock();
}

void aroma_node_invalidate_tree(AromaNode *root)
{
    if (!root)
        return;
    aroma_node_invalidate(root);
    for (uint64_t i = 0; i < root->child_count; i++)
        aroma_node_invalidate_tree(root->child_nodes[i]);
}

bool aroma_node_is_dirty(AromaNode *node)
{
    if (!node)
        return false;
    dirty_lock();
    bool d = node->is_dirty;
    dirty_unlock();
    return d;
}

void aroma_node_mark_clean(AromaNode *node)
{
    if (!node)
        return;
    dirty_lock();
    node->is_dirty = false;
    node->dirty_frame = (uint64_t)atomic_load(&s_frame_number);
    dirty_unlock();
}

uint64_t aroma_frame_number(void) { return (uint64_t)atomic_load(&s_frame_number); }
void aroma_frame_advance(void) { atomic_fetch_add(&s_frame_number, 1); }