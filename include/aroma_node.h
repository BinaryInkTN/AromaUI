#ifndef AROMA_NODE_H
#define AROMA_NODE_H
#include "aroma_common.h"
#include "aroma_style.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_MAX_CHILD_NODES 128
#define AROMA_NODE_ID_INVALID 0
#define AROMA_MAX_DIRTY_NODES 1024
#define AROMA_CHILD_INITIAL_CAPACITY 4

typedef struct  AromaNode AromaNode;

typedef void (*AromaNodeDrawFn)(AromaNode* node, size_t window_id);

typedef bool (*AromaNodeHitTestFn)(AromaNode* node, int x, int y, void* user_data);

typedef enum AromaNodeType {
    NODE_TYPE_ROOT,
    NODE_TYPE_CONTAINER,
    NODE_TYPE_WIDGET
} AromaNodeType;

typedef enum AromaAccessibilityRole {
    AROMA_ACCESSIBILITY_ROLE_NONE,
    AROMA_ACCESSIBILITY_ROLE_CONTROL,
    AROMA_ACCESSIBILITY_ROLE_BUTTON,
    AROMA_ACCESSIBILITY_ROLE_CHECKBOX,
    AROMA_ACCESSIBILITY_ROLE_RADIO,
    AROMA_ACCESSIBILITY_ROLE_SWITCH,
    AROMA_ACCESSIBILITY_ROLE_SLIDER,
    AROMA_ACCESSIBILITY_ROLE_TEXT_FIELD,
    AROMA_ACCESSIBILITY_ROLE_IMAGE,
    AROMA_ACCESSIBILITY_ROLE_HEADING,
    AROMA_ACCESSIBILITY_ROLE_STATUS,
    AROMA_ACCESSIBILITY_ROLE_PROGRESS,
    AROMA_ACCESSIBILITY_ROLE_LIST,
    AROMA_ACCESSIBILITY_ROLE_LIST_ITEM,
    AROMA_ACCESSIBILITY_ROLE_TAB,
    AROMA_ACCESSIBILITY_ROLE_LINK,
    AROMA_ACCESSIBILITY_ROLE_DIALOG,
    AROMA_ACCESSIBILITY_ROLE_MENU_ITEM,
    AROMA_ACCESSIBILITY_ROLE_TOGGLE_BUTTON,
    AROMA_ACCESSIBILITY_ROLE_SEARCH_BOX,
    AROMA_ACCESSIBILITY_ROLE_COMBO_BOX,
    AROMA_ACCESSIBILITY_ROLE_OPTION,
    AROMA_ACCESSIBILITY_ROLE_TAB_LIST,
    AROMA_ACCESSIBILITY_ROLE_MENU,
    AROMA_ACCESSIBILITY_ROLE_TOOLBAR,
    AROMA_ACCESSIBILITY_ROLE_NAVIGATION,
    AROMA_ACCESSIBILITY_ROLE_ALERT,
    AROMA_ACCESSIBILITY_ROLE_SEPARATOR,
    AROMA_ACCESSIBILITY_ROLE_TABLE,
    AROMA_ACCESSIBILITY_ROLE_ROW,
    AROMA_ACCESSIBILITY_ROLE_CELL,
    AROMA_ACCESSIBILITY_ROLE_COLUMN_HEADER,
    AROMA_ACCESSIBILITY_ROLE_GRID,
    AROMA_ACCESSIBILITY_ROLE_TREE,
    AROMA_ACCESSIBILITY_ROLE_TREE_ITEM,
    AROMA_ACCESSIBILITY_ROLE_SPIN_BUTTON,
    AROMA_ACCESSIBILITY_ROLE_SCROLLBAR,
    AROMA_ACCESSIBILITY_ROLE_ARTICLE,
    AROMA_ACCESSIBILITY_ROLE_REGION,
    AROMA_ACCESSIBILITY_ROLE_FORM
} AromaAccessibilityRole;

typedef enum AromaAccessibilityState {
    AROMA_ACCESSIBILITY_STATE_DISABLED = 1u << 0,
    AROMA_ACCESSIBILITY_STATE_CHECKED = 1u << 1,
    AROMA_ACCESSIBILITY_STATE_SELECTED = 1u << 2,
    AROMA_ACCESSIBILITY_STATE_EXPANDED = 1u << 3,
    AROMA_ACCESSIBILITY_STATE_BUSY = 1u << 4,
    AROMA_ACCESSIBILITY_STATE_INVALID = 1u << 5,
    AROMA_ACCESSIBILITY_STATE_PRESSED = 1u << 6,
    AROMA_ACCESSIBILITY_STATE_MIXED = 1u << 7,
    AROMA_ACCESSIBILITY_STATE_FOCUSED = 1u << 8
} AromaAccessibilityState;

typedef enum AromaAccessibilityFlag {
    AROMA_ACCESSIBILITY_FLAG_REQUIRED = 1u << 0,
    AROMA_ACCESSIBILITY_FLAG_READ_ONLY = 1u << 1,
    AROMA_ACCESSIBILITY_FLAG_MULTILINE = 1u << 2,
    AROMA_ACCESSIBILITY_FLAG_PASSWORD = 1u << 3,
    AROMA_ACCESSIBILITY_FLAG_MODAL = 1u << 4
} AromaAccessibilityFlag;

typedef enum AromaAccessibilityOrientation {
    AROMA_ACCESSIBILITY_ORIENTATION_HORIZONTAL,
    AROMA_ACCESSIBILITY_ORIENTATION_VERTICAL
} AromaAccessibilityOrientation;

typedef enum AromaAccessibilityLiveRegion {
    AROMA_ACCESSIBILITY_LIVE_OFF,
    AROMA_ACCESSIBILITY_LIVE_POLITE,
    AROMA_ACCESSIBILITY_LIVE_ASSERTIVE
} AromaAccessibilityLiveRegion;

typedef enum AromaAccessibilityAction {
    AROMA_ACCESSIBILITY_ACTION_ACTIVATE,
    AROMA_ACCESSIBILITY_ACTION_FOCUS,
    AROMA_ACCESSIBILITY_ACTION_INCREMENT,
    AROMA_ACCESSIBILITY_ACTION_DECREMENT,
    AROMA_ACCESSIBILITY_ACTION_SET_VALUE,
    AROMA_ACCESSIBILITY_ACTION_EXPAND,
    AROMA_ACCESSIBILITY_ACTION_COLLAPSE,
    AROMA_ACCESSIBILITY_ACTION_DISMISS,
    AROMA_ACCESSIBILITY_ACTION_SCROLL_FORWARD,
    AROMA_ACCESSIBILITY_ACTION_SCROLL_BACKWARD,
    AROMA_ACCESSIBILITY_ACTION_SELECT,
    AROMA_ACCESSIBILITY_ACTION_CLEAR_SELECTION
} AromaAccessibilityAction;

#define AROMA_ACCESSIBILITY_LABEL_MAX 128
#define AROMA_ACCESSIBILITY_DESCRIPTION_MAX 128
#define AROMA_ACCESSIBILITY_HINT_MAX 128
#define AROMA_ACCESSIBILITY_VALUE_MAX 128
#define AROMA_ACCESSIBILITY_PLACEHOLDER_MAX 128

typedef struct AromaAccessibilityInfo {
    AromaAccessibilityRole role;
    uint32_t state;
    uint32_t flags;
    bool focusable;
    bool hidden;
    bool value_range_valid;
    int32_t heading_level;
    int32_t tab_index;
    AromaAccessibilityOrientation orientation;
    AromaAccessibilityLiveRegion live_region;
    AromaRect bounds;
    double range_min;
    double range_max;
    double range_value;
    double range_step;
    uint64_t labelled_by;
    uint64_t described_by;
    uint64_t controls;
    uint64_t owns;
    char label[AROMA_ACCESSIBILITY_LABEL_MAX];
    char description[AROMA_ACCESSIBILITY_DESCRIPTION_MAX];
    char hint[AROMA_ACCESSIBILITY_HINT_MAX];
    char value[AROMA_ACCESSIBILITY_VALUE_MAX];
    char placeholder[AROMA_ACCESSIBILITY_PLACEHOLDER_MAX];
} AromaAccessibilityInfo;

typedef struct AromaAccessibilityData AromaAccessibilityData;
typedef void (*AromaNodeFocusChangedHandler)(AromaNode *node, bool focused,
                                             void *user_data);
typedef bool (*AromaAccessibilityActionHandler)(
    AromaNode *node, AromaAccessibilityAction action, const char *value,
    void *user_data);
typedef void (*AromaAccessibilityAnnouncementHandler)(
    const char *text, AromaAccessibilityLiveRegion politeness,
    void *user_data);

typedef enum {
    AROMA_LAYOUT_NONE,
    AROMA_LAYOUT_FILL_PARENT,
    AROMA_LAYOUT_CENTER,
    AROMA_LAYOUT_ANCHOR
} AromaLayoutType;

typedef enum {
    AROMA_LAYOUT_MODE_NONE,
    AROMA_LAYOUT_MODE_FLEX,
    AROMA_LAYOUT_MODE_GRID
} AromaLayoutMode;

typedef enum {
    AROMA_FLEX_ROW,
    AROMA_FLEX_COLUMN
} AromaFlexDirection;

typedef enum {
    AROMA_JUSTIFY_START,
    AROMA_JUSTIFY_CENTER,
    AROMA_JUSTIFY_END,
    AROMA_JUSTIFY_SPACE_BETWEEN,
    AROMA_JUSTIFY_SPACE_AROUND,
    AROMA_JUSTIFY_SPACE_EVENLY
} AromaJustifyContent;

typedef enum {
    AROMA_ALIGN_START,
    AROMA_ALIGN_CENTER,
    AROMA_ALIGN_END,
    AROMA_ALIGN_STRETCH
} AromaAlignItems;

typedef struct   {

    AromaLayoutType type;
    int left;
    int top;
    int right;
    int bottom;
    float width_percent;
    float height_percent;


    float flex_grow;
    float flex_shrink;
    int flex_basis;


    AromaLayoutMode mode;
    AromaFlexDirection flex_direction;
    AromaJustifyContent justify_content;
    AromaAlignItems align_items;
    int gap;


    int grid_cols;
    int grid_rows;
    int grid_row_gap;
    int grid_col_gap;


    int _fit_ox;
    int _fit_ow;
    bool _fit_has;

    int _cache_x;
    int _cache_y;


    bool _placed;


    bool _managed;
} AromaLayout;

struct  AromaNode
{
    AromaNodeType node_type;
    uint64_t node_id;
    int32_t z_index;
    float opacity;

    AromaNode* parent_node;
    AromaNode** child_nodes;
    void *node_widget_ptr;
    AromaNodeDrawFn draw_cb;
    void (*destroy_cb)(struct AromaNode* node);
    AromaNodeHitTestFn hit_test_cb;
    void *hit_test_user_data;
    const AromaTheme *theme_override;

    uint64_t child_count;
    uint64_t child_capacity;
    uint64_t dirty_frame;

    bool is_dirty;
    bool subtree_dirty;
    bool is_hidden;
    bool propagate_dirty;
    /* True when an invalidation may have changed layout inputs.  Visual-only
     * updates (video frames, progress values) keep this false so the frame
     * can be rendered without re-running the full tree layout pass. */
    bool layout_dirty;

   
    int32_t content_inset_top;

    /* Vertical content pan applied by keyboard avoidance.  A negative value
     * shifts the root's children upward without moving the root itself. */
    int32_t content_offset_y;

    AromaLayout layout;

    AromaAccessibilityRole accessibility_role;
    uint32_t accessibility_state;
    AromaAccessibilityData *accessibility_data;
    bool accessibility_focusable;
    bool accessibility_focusable_explicit;
};

#define AROMA_NODE_AS(node, Type) ((Type*)((node) ? (node)->node_widget_ptr : NULL))

static inline void* aroma_node_get_widget_ptr(AromaNode* node)
{
    return node ? node->node_widget_ptr : NULL;
}

static inline AromaRect* aroma_node_get_rect(AromaNode* node)
{
    return node ? (AromaRect*)node->node_widget_ptr : NULL;
}
void __node_system_init(void);
void __node_system_destroy(void);

AromaNode* __create_node(AromaNodeType node_type, AromaNode* parent_node, void *node_widget_ptr);

AromaNode* __add_child_node(AromaNodeType node_type, AromaNode* parent_node, void *node_widget_ptr);

AromaNode* __remove_child_node(AromaNode* parent_node, uint64_t node_id);

void aroma_node_remove_all_children(AromaNode* parent_node);

void __destroy_node(AromaNode* node);

void __destroy_node_tree(AromaNode* root_node);

AromaNode* __find_node_by_id(AromaNode* root, uint64_t node_id);

uint64_t __generate_node_id(void);
void __reset_node_id_counter(void);


void aroma_node_set_layout_anchor(AromaNode* node, int left, int top, int right, int bottom);

void aroma_node_set_layout_fill(AromaNode* node);

void aroma_node_set_layout_center(AromaNode* node);


void aroma_node_set_layout_mode(AromaNode* node, AromaLayoutMode mode);

void aroma_node_set_flex_direction(AromaNode* node, AromaFlexDirection dir);

void aroma_node_set_justify_content(AromaNode* node, AromaJustifyContent justify);

void aroma_node_set_align_items(AromaNode* node, AromaAlignItems align);

void aroma_node_set_flex_grow(AromaNode* node, float grow);

void aroma_node_set_gap(AromaNode* node, int gap);

void aroma_node_set_grid_cols(AromaNode* node, int cols);

void aroma_node_set_grid_rows(AromaNode* node, int rows);

void aroma_node_update_layout(AromaNode* root, int parent_x, int parent_y, int parent_width, int parent_height);


void aroma_layout_note_placed(AromaNode *node);

uint64_t __get_current_node_id_counter(void);

void __print_node_tree(AromaNode* root_node);
void __print_node_info(AromaNode* node);

void aroma_node_set_z_index(AromaNode* node, int32_t z_index);

int32_t aroma_node_get_z_index(AromaNode* node);


void aroma_node_set_theme_override(AromaNode* node, const AromaTheme* theme);
const AromaTheme* aroma_node_get_theme_override(AromaNode* node);

AromaNode* aroma_node_get_window(AromaNode* node);

void aroma_node_invalidate(AromaNode* node);

void aroma_node_invalidate_visual(AromaNode* node);

void aroma_node_invalidate_tree(AromaNode* root);

bool aroma_node_is_dirty(AromaNode* node);

void aroma_node_mark_clean(AromaNode* node);

void aroma_node_set_draw_cb(AromaNode* node, AromaNodeDrawFn draw_cb);
void aroma_node_set_hit_test_cb(AromaNode* node, AromaNodeHitTestFn hit_test_cb,
                                void* user_data);

AromaNodeDrawFn aroma_node_get_draw_cb(AromaNode* node);

void aroma_node_set_hidden(AromaNode* node, bool hidden);

bool aroma_node_is_hidden(AromaNode* node);


void aroma_node_set_accessibility_role(AromaNode* node,
                                       AromaAccessibilityRole role);
void aroma_node_set_accessibility_label(AromaNode* node, const char* label);
void aroma_node_set_accessibility_description(AromaNode* node,
                                              const char* description);
void aroma_node_set_accessibility_hint(AromaNode* node, const char* hint);
void aroma_node_set_accessibility_value(AromaNode* node, const char* value);
void aroma_node_set_accessibility_placeholder(AromaNode* node,
                                              const char* placeholder);
void aroma_node_set_accessibility_state(AromaNode* node, uint32_t state,
                                        bool enabled);
void aroma_node_set_accessibility_flags(AromaNode* node, uint32_t flags,
                                        bool enabled);
uint32_t aroma_node_get_accessibility_flags(const AromaNode* node);
void aroma_node_set_accessibility_orientation(
    AromaNode* node, AromaAccessibilityOrientation orientation);
void aroma_node_set_accessibility_heading_level(AromaNode* node,
                                                int32_t level);
void aroma_node_set_accessibility_tab_index(AromaNode* node, int32_t index);
int32_t aroma_node_get_accessibility_tab_index(const AromaNode* node);
void aroma_node_set_accessibility_live_region(
    AromaNode* node, AromaAccessibilityLiveRegion politeness);
bool aroma_node_set_accessibility_range(AromaNode* node, double minimum,
                                        double maximum, double value,
                                        double step);
void aroma_node_clear_accessibility_range(AromaNode* node);
void aroma_node_set_accessibility_relations(AromaNode* node,
                                            uint64_t labelled_by,
                                            uint64_t described_by,
                                            uint64_t controls,
                                            uint64_t owns);
bool aroma_node_get_accessibility_info(const AromaNode* node,
                                       AromaAccessibilityInfo* info);

bool aroma_node_get_render_bounds(const AromaNode* node, AromaRect* bounds);
void aroma_node_set_accessibility_focusable(AromaNode* node, bool focusable);
bool aroma_node_is_accessibility_focusable(const AromaNode* node);
void aroma_node_set_focus_changed_handler(
    AromaNode* node, AromaNodeFocusChangedHandler handler, void* user_data);
void aroma_node_notify_focus_changed(AromaNode* node, bool focused);
void aroma_node_set_accessibility_action_handler(
    AromaNode* node, AromaAccessibilityActionHandler handler,
    void* user_data);
bool aroma_node_perform_accessibility_action(
    AromaNode* node, AromaAccessibilityAction action, const char* value);
void aroma_accessibility_set_announcement_handler(
    AromaAccessibilityAnnouncementHandler handler, void* user_data);
bool aroma_accessibility_announce(const char* text,
                                  AromaAccessibilityLiveRegion politeness);

void aroma_dirty_list_init(void);
void aroma_dirty_list_clear(void);
void aroma_dirty_list_clear_for_root(AromaNode* root);
AromaNode** aroma_dirty_list_get(size_t* count);
size_t aroma_dirty_list_copy(AromaNode** out_nodes, size_t max_nodes);
bool aroma_dirty_list_add(AromaNode* node);
bool aroma_dirty_list_has_entries(void);

uint64_t aroma_frame_number(void);
void aroma_frame_advance(void);
#ifdef __cplusplus
}
#endif
#endif