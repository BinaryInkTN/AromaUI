#include "test_aroma_material3.h"

#include "aroma_widgets.h"
#include "aroma_event.h"
#include "aroma_font.h"
#include "aroma_node.h"
#include "aroma_slab_alloc.h"
#include "aroma_ubuntu_font.h"
#include "backends/aroma_abi.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include "widgets/aroma_m3_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_passed = 0;
static int s_failed = 0;

#define CHECK(cond, name)                                              \
    do {                                                               \
        if (cond) {                                                    \
            s_passed++;                                                \
        } else {                                                       \
            s_failed++;                                                \
            printf("[FAIL] %s (line %d)\n", name, __LINE__);           \
        }                                                              \
    } while (0)

static AromaNode *make_root(void)
{
    void *w = aroma_widget_alloc(32);
    if (w)
        memset(w, 0, 32);
    AromaNode *root = __create_node(NODE_TYPE_ROOT, NULL, w);
    aroma_event_set_root(root);
    return root;
}

static bool inject_mouse(AromaNode *node, AromaEventType type, int x, int y)
{
    AromaEvent *ev = aroma_event_create_mouse(type, node->node_id, x, y, 1);
    if (!ev)
        return false;
    bool result = aroma_event_dispatch(ev);
    aroma_event_destroy(ev);
    return result;
}

static bool inject_key_mods(AromaNode *node, uint32_t key, uint16_t mods)
{
    AromaEvent *ev = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, node->node_id,
                                            key, mods);
    if (!ev)
        return false;
    bool result = aroma_event_dispatch(ev);
    aroma_event_destroy(ev);
    return result;
}

static bool inject_key(AromaNode *node, uint32_t key)
{
    return inject_key_mods(node, key, 0);
}

static bool inject_text(AromaNode *node, const char *text)
{
    if (!node || !text)
        return false;
    size_t len = strlen(text);
    char *copy = (char *)malloc(len + 1);
    if (!copy)
        return false;
    memcpy(copy, text, len + 1);
    AromaEvent *ev = aroma_event_create_custom(node->node_id,
                                               AROMA_TEXT_INPUT_EVENT,
                                               copy, free);
    if (!ev) {
        free(copy);
        return false;
    }
    bool result = aroma_event_dispatch(ev);
    aroma_event_destroy(ev);
    return result;
}

static void mouse_activate(AromaNode *node, int x, int y)
{
    inject_mouse(node, EVENT_TYPE_MOUSE_CLICK, x, y);
    inject_mouse(node, EVENT_TYPE_MOUSE_RELEASE, x, y);
}

typedef struct CallbackState {
    int count;
    int index;
    float start;
    float end;
    char text[256];
} CallbackState;

static void on_void(void *user_data)
{
    CallbackState *state = (CallbackState *)user_data;
    if (state)
        state->count++;
}

static void on_nav(AromaNode *node, int index, void *user_data)
{
    (void)node;
    CallbackState *state = (CallbackState *)user_data;
    if (state) {
        state->count++;
        state->index = index;
    }
}

static void on_range(AromaNode *node, float start, float end, void *user_data)
{
    (void)node;
    CallbackState *state = (CallbackState *)user_data;
    if (state) {
        state->count++;
        state->start = start;
        state->end = end;
    }
}

static bool on_search(AromaNode *node, const char *text, void *user_data)
{
    (void)node;
    CallbackState *state = (CallbackState *)user_data;
    if (state) {
        state->count++;
        snprintf(state->text, sizeof(state->text), "%s", text ? text : "");
    }
    return true;
}

static void on_search_select(AromaNode *node, int index, const char *text,
                             void *user_data)
{
    (void)node;
    CallbackState *state = (CallbackState *)user_data;
    if (state) {
        state->count++;
        state->index = index;
        snprintf(state->text, sizeof(state->text), "%s", text ? text : "");
    }
}

static void test_fab(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_button_create_fab(NULL, 0, 0, AROMA_BUTTON_FAB_REGULAR,
                           AROMA_BUTTON_FAB_PRIMARY) == NULL,
          "FAB rejects NULL parent");

    AromaNode *fab = aroma_button_create_fab(root, 10, 20, AROMA_BUTTON_FAB_REGULAR,
                                      AROMA_BUTTON_FAB_PRIMARY);
    CHECK(fab != NULL, "FAB created");
    if (!fab) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }

    CallbackState state;
    memset(&state, 0, sizeof(state));
    aroma_button_set_icon(fab, "A", NULL);
    aroma_button_set_label(fab, "Compose");
    aroma_button_set_font(fab, NULL);
    aroma_button_set_fab_size(fab, AROMA_BUTTON_FAB_LARGE);
    aroma_button_set_fab_size(fab, AROMA_BUTTON_FAB_SMALL);
    aroma_button_set_fab_size(fab, AROMA_BUTTON_FAB_REGULAR);
    aroma_button_set_fab_variant(fab, AROMA_BUTTON_FAB_TONAL);
    aroma_button_set_fab_variant(fab, AROMA_BUTTON_FAB_SURFACE);
    aroma_button_set_fab_variant(fab, AROMA_BUTTON_FAB_PRIMARY);
    aroma_button_set_fab_colors(fab, 0xFF123456, 0xFFFFFFFF);
    aroma_button_set_fab_on_click(fab, on_void, &state);
    CHECK(aroma_button_setup_events(fab, NULL, NULL), "FAB events installed");
    mouse_activate(fab, 20, 30);
    CHECK(state.count == 1, "FAB click fires");
    aroma_button_set_disabled(fab, true);
    mouse_activate(fab, 20, 30);
    CHECK(state.count == 1, "disabled FAB ignores click");
    aroma_button_set_disabled(fab, false);

    aroma_button_set_icon(NULL, "A", NULL);
    aroma_button_set_label(NULL, "x");
    aroma_button_set_font(NULL, NULL);
    aroma_button_set_fab_size(NULL, AROMA_BUTTON_FAB_SMALL);
    aroma_button_set_fab_variant(NULL, AROMA_BUTTON_FAB_TONAL);
    aroma_button_set_fab_on_click(NULL, NULL, NULL);
    aroma_button_set_disabled(NULL, true);
    aroma_button_set_fab_colors(NULL, 0, 0);
    CHECK(!aroma_button_setup_events(NULL, NULL, NULL), "FAB rejects NULL events");
    aroma_button_destroy(NULL);
    aroma_button_destroy(fab);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_badge(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_badge_create(NULL, 0, 0, 1) == NULL,
          "Badge rejects NULL parent");

    AromaNode *badge = aroma_badge_create(root, 10, 10, 5);
    CHECK(badge != NULL, "Badge created");
    if (!badge) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(aroma_badge_get_count(badge) == 5, "Badge count round-trips");
    CHECK(aroma_badge_get_count(NULL) == 0, "Badge NULL count safe");
    aroma_badge_set_count(badge, 120);
    CHECK(aroma_badge_get_count(badge) == 120, "Badge count updates");
    aroma_badge_set_max(badge, 99);
    aroma_badge_set_dot(badge, true);
    aroma_badge_set_dot(badge, false);
    aroma_badge_set_font(badge, NULL);
    aroma_badge_set_colors(badge, 0xFFAA0000, 0xFFFFFFFF);
    aroma_badge_set_count(NULL, 1);
    aroma_badge_set_dot(NULL, true);
    aroma_badge_set_max(NULL, 1);
    aroma_badge_set_font(NULL, NULL);
    aroma_badge_set_colors(NULL, 0, 0);
    aroma_badge_destroy(NULL);
    aroma_badge_destroy(badge);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_top_app_bar(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_top_app_bar_create(NULL, 0, 0, 320, 64, "Title",
                                   AROMA_TOP_APP_BAR_SMALL) == NULL,
          "TopAppBar rejects NULL parent");

    AromaNode *bar = aroma_top_app_bar_create(root, 0, 0, 360, 64, "Title",
                                              AROMA_TOP_APP_BAR_SMALL);
    CHECK(bar != NULL, "TopAppBar created");
    if (!bar) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState state;
    memset(&state, 0, sizeof(state));
    aroma_top_app_bar_set_title(bar, "Inbox");
    aroma_top_app_bar_set_subtitle(bar, "3 unread");
    aroma_top_app_bar_set_font(bar, NULL);
    aroma_top_app_bar_set_leading_icon(bar, "A", NULL);
    aroma_top_app_bar_set_on_leading_click(bar, on_void, &state);
    CHECK(aroma_top_app_bar_add_action(bar, "B", NULL, on_void, &state),
          "TopAppBar action added");
    aroma_top_app_bar_set_scroll(bar, -4, 0);
    aroma_top_app_bar_set_scroll(bar, 10, 20);
    aroma_top_app_bar_set_colors(bar, 0xFF202020, 0xFFFFFFFF);
    CHECK(aroma_top_app_bar_setup_events(bar, NULL, NULL),
          "TopAppBar events installed");
    mouse_activate(bar, 276, 32);
    CHECK(state.count == 1, "TopAppBar action fires on release");
    mouse_activate(bar, 28, 32);
    CHECK(state.count == 2, "TopAppBar leading action fires");
    aroma_top_app_bar_clear_actions(bar);

    aroma_top_app_bar_set_title(NULL, "x");
    aroma_top_app_bar_set_subtitle(NULL, "x");
    aroma_top_app_bar_set_font(NULL, NULL);
    aroma_top_app_bar_set_leading_icon(NULL, "A", NULL);
    aroma_top_app_bar_set_on_leading_click(NULL, NULL, NULL);
    CHECK(!aroma_top_app_bar_add_action(NULL, "A", NULL, NULL, NULL),
          "TopAppBar action rejects NULL");
    aroma_top_app_bar_clear_actions(NULL);
    aroma_top_app_bar_set_scroll(NULL, 0, 0);
    aroma_top_app_bar_set_colors(NULL, 0, 0);
    CHECK(!aroma_top_app_bar_setup_events(NULL, NULL, NULL),
          "TopAppBar events reject NULL");
    aroma_top_app_bar_destroy(NULL);
    aroma_top_app_bar_destroy(bar);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_navigation_bar(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    const char *labels[] = {"Home", "Search", "Library"};
    CHECK(aroma_navigation_bar_create(NULL, 0, 0, 300, 80, labels, 3) == NULL,
          "NavigationBar rejects NULL parent");
    CHECK(aroma_navigation_bar_create(root, 0, 0, 300, 80, NULL, 3) == NULL,
          "NavigationBar rejects NULL labels");

    AromaNode *bar = aroma_navigation_bar_create(root, 0, 0, 300, 80, labels, 3);
    CHECK(bar != NULL, "NavigationBar created");
    if (!bar) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState state;
    memset(&state, 0, sizeof(state));
    aroma_navigation_bar_set_icon(bar, 0, "A", NULL);
    aroma_navigation_bar_set_badge(bar, 1, 4);
    aroma_navigation_bar_set_badge_dot(bar, 2, true);
    aroma_navigation_bar_set_font(bar, NULL);
    aroma_navigation_bar_set_icon_font(bar, NULL);
    aroma_navigation_bar_set_on_select(bar, on_nav, &state);
    CHECK(aroma_navigation_bar_setup_events(bar, NULL, NULL),
          "NavigationBar events installed");
    mouse_activate(bar, 150, 40);
    CHECK(aroma_navigation_bar_get_selected(bar) == 1,
          "NavigationBar selects clicked item");
    CHECK(state.count == 1 && state.index == 1,
          "NavigationBar selection callback fires");
    aroma_navigation_bar_set_selected(bar, 2);
    CHECK(aroma_navigation_bar_get_selected(bar) == 2,
          "NavigationBar programmatic selection");
    CHECK(aroma_navigation_bar_get_selected(NULL) == -1,
          "NavigationBar NULL selection safe");

    aroma_navigation_bar_set_icon(NULL, 0, "A", NULL);
    aroma_navigation_bar_set_selected(NULL, 0);
    aroma_navigation_bar_set_badge(NULL, 0, 1);
    aroma_navigation_bar_set_badge_dot(NULL, 0, true);
    aroma_navigation_bar_set_on_select(NULL, NULL, NULL);
    aroma_navigation_bar_set_font(NULL, NULL);
    aroma_navigation_bar_set_icon_font(NULL, NULL);
    CHECK(!aroma_navigation_bar_setup_events(NULL, NULL, NULL),
          "NavigationBar events reject NULL");
    aroma_navigation_bar_destroy(NULL);
    aroma_navigation_bar_destroy(bar);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_navigation_rail(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    const char *labels[] = {"Home", "Search", "Settings"};
    AromaNode *rail = aroma_navigation_rail_create(root, 0, 0, 80, 400,
                                                   labels, 3);
    CHECK(rail != NULL, "NavigationRail created");
    if (!rail) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState state;
    memset(&state, 0, sizeof(state));
    aroma_navigation_rail_set_icon(rail, 0, "A", NULL);
    aroma_navigation_rail_set_badge(rail, 1, 2);
    aroma_navigation_rail_set_badge_dot(rail, 2, true);
    aroma_navigation_rail_set_menu_icon(rail, "B", NULL);
    aroma_navigation_rail_set_on_menu_click(rail, on_void, &state);
    aroma_navigation_rail_set_on_select(rail, on_nav, &state);
    aroma_navigation_rail_set_font(rail, NULL);
    aroma_navigation_rail_set_icon_font(rail, NULL);
    CHECK(aroma_navigation_rail_setup_events(rail, NULL, NULL),
          "NavigationRail events installed");
    mouse_activate(rail, 40, 32);
    CHECK(state.count == 1, "NavigationRail menu click fires");
    mouse_activate(rail, 40, 160);
    CHECK(aroma_navigation_rail_get_selected(rail) == 1,
          "NavigationRail selects clicked item");
    CHECK(state.count == 2 && state.index == 1,
          "NavigationRail selection callback fires");
    CHECK(!aroma_navigation_rail_is_expanded(rail),
          "NavigationRail starts collapsed");
    aroma_navigation_rail_set_expanded(rail, true);
    CHECK(aroma_navigation_rail_is_expanded(rail),
          "NavigationRail expands");
    aroma_navigation_rail_set_expanded(rail, false);
    aroma_navigation_rail_set_selected(rail, 2);

    aroma_navigation_rail_set_icon(NULL, 0, "A", NULL);
    aroma_navigation_rail_set_selected(NULL, 0);
    aroma_navigation_rail_set_badge(NULL, 0, 1);
    aroma_navigation_rail_set_badge_dot(NULL, 0, true);
    aroma_navigation_rail_set_on_select(NULL, NULL, NULL);
    aroma_navigation_rail_set_menu_icon(NULL, "A", NULL);
    aroma_navigation_rail_set_on_menu_click(NULL, NULL, NULL);
    aroma_navigation_rail_set_font(NULL, NULL);
    aroma_navigation_rail_set_icon_font(NULL, NULL);
    aroma_navigation_rail_set_expanded(NULL, true);
    CHECK(!aroma_navigation_rail_is_expanded(NULL),
          "NavigationRail NULL expanded safe");
    CHECK(!aroma_navigation_rail_setup_events(NULL, NULL, NULL),
          "NavigationRail events reject NULL");
    aroma_navigation_rail_destroy(NULL);
    aroma_navigation_rail_destroy(rail);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_navigation_drawer(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    const char *labels[] = {"Inbox", "Drafts", "Sent"};
    AromaNode *drawer = aroma_navigation_drawer_create(
        root, 0, 0, 280, 400, AROMA_NAVIGATION_DRAWER_STANDARD, labels, 3);
    CHECK(drawer != NULL, "NavigationDrawer created");
    if (!drawer) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState state;
    memset(&state, 0, sizeof(state));
    aroma_navigation_drawer_set_header(drawer, "Mail", "user@example.com");
    aroma_navigation_drawer_set_icon(drawer, 0, "A", NULL);
    aroma_navigation_drawer_set_font(drawer, NULL);
    aroma_navigation_drawer_set_icon_font(drawer, NULL);
    aroma_navigation_drawer_set_on_select(drawer, on_nav, &state);
    aroma_navigation_drawer_set_on_dismiss(drawer, on_void, &state);
    CHECK(aroma_navigation_drawer_setup_events(drawer, NULL, NULL),
          "NavigationDrawer events installed");
    mouse_activate(drawer, 100, 130);
    CHECK(aroma_navigation_drawer_get_selected(drawer) == 0,
          "NavigationDrawer selects item");
    CHECK(state.count == 1 && state.index == 0,
          "NavigationDrawer selection callback fires");
    CHECK(aroma_navigation_drawer_is_open(drawer),
          "standard drawer starts open");
    CHECK(!aroma_navigation_drawer_is_modal(drawer),
          "standard drawer is not modal");

    AromaNode *modal = aroma_navigation_drawer_create(
        root, 0, 0, 280, 400, AROMA_NAVIGATION_DRAWER_MODAL, labels, 3);
    CHECK(modal != NULL, "modal NavigationDrawer created");
    if (modal) {
        CHECK(aroma_navigation_drawer_is_modal(modal),
              "modal drawer reports modal");
        CHECK(!aroma_navigation_drawer_is_open(modal),
              "modal drawer starts closed");
        aroma_navigation_drawer_show(modal);
        CHECK(aroma_navigation_drawer_is_open(modal),
              "modal drawer opens");
        aroma_navigation_drawer_hide(modal);
        CHECK(!aroma_navigation_drawer_is_open(modal),
              "modal drawer hides");
        aroma_navigation_drawer_destroy(modal);
    }

    aroma_navigation_drawer_set_header(NULL, "x", "y");
    aroma_navigation_drawer_set_icon(NULL, 0, "A", NULL);
    aroma_navigation_drawer_set_selected(NULL, 0);
    CHECK(aroma_navigation_drawer_get_selected(NULL) == -1,
          "NavigationDrawer NULL selection safe");
    aroma_navigation_drawer_set_on_select(NULL, NULL, NULL);
    aroma_navigation_drawer_set_on_dismiss(NULL, NULL, NULL);
    aroma_navigation_drawer_set_font(NULL, NULL);
    aroma_navigation_drawer_set_icon_font(NULL, NULL);
    aroma_navigation_drawer_show(NULL);
    aroma_navigation_drawer_hide(NULL);
    CHECK(!aroma_navigation_drawer_is_open(NULL),
          "NavigationDrawer NULL open safe");
    CHECK(!aroma_navigation_drawer_is_modal(NULL),
          "NavigationDrawer NULL modal safe");
    CHECK(!aroma_navigation_drawer_setup_events(NULL, NULL, NULL),
          "NavigationDrawer events reject NULL");
    aroma_navigation_drawer_destroy(NULL);
    aroma_navigation_drawer_destroy(drawer);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_bottom_sheet(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_bottom_sheet_create(NULL, 300, AROMA_BOTTOM_SHEET_MODAL) == NULL,
          "BottomSheet rejects NULL parent");
    AromaNode *sheet = aroma_bottom_sheet_create(root, 300,
                                                 AROMA_BOTTOM_SHEET_MODAL);
    CHECK(sheet != NULL, "BottomSheet created");
    if (!sheet) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(aroma_bottom_sheet_get_content_area(sheet) != NULL,
          "BottomSheet exposes content area");
    CHECK(aroma_bottom_sheet_get_content_area(NULL) == NULL,
          "BottomSheet NULL content area safe");
    aroma_bottom_sheet_set_title(sheet, "Share");
    aroma_bottom_sheet_set_message(sheet, "Choose how to share this item.");
    aroma_bottom_sheet_set_font(sheet, NULL);
    aroma_bottom_sheet_set_draggable(sheet, true);
    aroma_bottom_sheet_set_dismiss_on_scrim(sheet, true);
    CallbackState action_state;
    CallbackState dismiss_state;
    memset(&action_state, 0, sizeof(action_state));
    memset(&dismiss_state, 0, sizeof(dismiss_state));
    aroma_bottom_sheet_set_on_dismiss(sheet, on_void, &dismiss_state);
    CHECK(aroma_bottom_sheet_add_action(sheet, "Cancel", on_void,
                                        &action_state),
          "BottomSheet action added");
    CHECK(aroma_bottom_sheet_add_action(sheet, "Copy", on_void,
                                        &action_state),
          "BottomSheet second action added");
    CHECK(aroma_bottom_sheet_add_action(sheet, "Save", on_void,
                                        &action_state),
          "BottomSheet third action added");
    CHECK(!aroma_bottom_sheet_add_action(sheet, "Extra", on_void,
                                         &action_state),
          "BottomSheet rejects fourth action");
    CHECK(aroma_bottom_sheet_setup_events(sheet, NULL, NULL),
          "BottomSheet events installed");
    CHECK(!aroma_bottom_sheet_is_open(sheet), "BottomSheet starts closed");
    aroma_bottom_sheet_show(sheet);
    CHECK(aroma_bottom_sheet_is_open(sheet), "BottomSheet opens");

    mouse_activate(sheet, 300, 600);
    CHECK(action_state.count == 1, "BottomSheet action fires");
    CHECK(!aroma_bottom_sheet_is_open(sheet),
          "BottomSheet action dismisses");
    CHECK(dismiss_state.count == 0,
          "BottomSheet action skips on_dismiss");

    aroma_bottom_sheet_show(sheet);
    mouse_activate(sheet, 20, 100);
    CHECK(!aroma_bottom_sheet_is_open(sheet) && dismiss_state.count == 1,
          "BottomSheet scrim tap dismisses and notifies");

    aroma_bottom_sheet_show(sheet);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_CLICK, 20, 100);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_MOVE, 20, 220);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_MOVE, 20, 100);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_RELEASE, 20, 100);
    CHECK(aroma_bottom_sheet_is_open(sheet) && dismiss_state.count == 1,
          "BottomSheet scrim drag away does not dismiss");

    aroma_bottom_sheet_hide(sheet);
    CHECK(!aroma_bottom_sheet_is_open(sheet), "BottomSheet hides");
    CHECK(dismiss_state.count == 1,
          "BottomSheet programmatic hide does not notify");

    aroma_bottom_sheet_show(sheet);
    inject_key(sheet, 0xFF1B);
    CHECK(!aroma_bottom_sheet_is_open(sheet) && dismiss_state.count == 2,
          "BottomSheet Escape dismisses and notifies");

    aroma_bottom_sheet_show(sheet);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_CLICK, 180, 450);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_MOVE, 180, 510);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_RELEASE, 180, 510);
    CHECK(aroma_bottom_sheet_is_open(sheet) && dismiss_state.count == 2,
          "BottomSheet drag past midpoint settles open");

    inject_mouse(sheet, EVENT_TYPE_MOUSE_CLICK, 180, 450);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_MOVE, 180, 630);
    inject_mouse(sheet, EVENT_TYPE_MOUSE_RELEASE, 180, 630);
    CHECK(!aroma_bottom_sheet_is_open(sheet) && dismiss_state.count == 3,
          "BottomSheet drag past midpoint dismisses");

    aroma_bottom_sheet_set_title(NULL, "x");
    aroma_bottom_sheet_set_message(NULL, "x");
    aroma_bottom_sheet_set_font(NULL, NULL);
    CHECK(!aroma_bottom_sheet_add_action(NULL, "x", NULL, NULL),
          "BottomSheet action rejects NULL");
    aroma_bottom_sheet_set_draggable(NULL, true);
    aroma_bottom_sheet_set_dismiss_on_scrim(NULL, true);
    aroma_bottom_sheet_set_on_dismiss(NULL, NULL, NULL);
    aroma_bottom_sheet_show(NULL);
    aroma_bottom_sheet_hide(NULL);
    CHECK(!aroma_bottom_sheet_is_open(NULL), "BottomSheet NULL open safe");
    CHECK(!aroma_bottom_sheet_setup_events(NULL, NULL, NULL),
          "BottomSheet events reject NULL");
    aroma_bottom_sheet_destroy(NULL);
    aroma_bottom_sheet_destroy(sheet);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_segmented_button(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    const char *labels[] = {"Day", "Week", "Month"};
    AromaNode *button = aroma_segmented_create_ex(
        root, 0, 0, 300, 40, labels, 3, false);
    CHECK(button != NULL, "SegmentedButton created");
    if (!button) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState state;
    memset(&state, 0, sizeof(state));
    CHECK(aroma_segmented_get_selected(button) == 0,
          "SegmentedButton starts on first");
    CHECK(aroma_segmented_is_item_selected(button, 0),
          "SegmentedButton reports selection");
    aroma_segmented_set_icon(button, 0, "A", NULL);
    aroma_segmented_set_font(button, NULL);
    aroma_segmented_set_on_change(button, on_nav, &state);
    CHECK(aroma_segmented_setup_events(button, NULL, NULL),
          "SegmentedButton events installed");
    mouse_activate(button, 250, 20);
    CHECK(aroma_segmented_get_selected(button) == 2,
          "SegmentedButton selects clicked segment");
    CHECK(state.count == 1 && state.index == 2,
          "SegmentedButton callback fires");
    aroma_segmented_set_item_selected(button, 1, true);
    CHECK(aroma_segmented_get_selected(button) == 1,
          "SegmentedButton programmatic selection");
    CHECK(aroma_segmented_get_selected(NULL) == -1,
          "SegmentedButton NULL selection safe");

    AromaNode *multi = aroma_segmented_create_ex(
        root, 0, 60, 300, 40, labels, 3, true);
    CHECK(multi != NULL, "multi SegmentedButton created");
    if (multi) {
        CHECK(!aroma_segmented_is_item_selected(multi, 0),
              "multi SegmentedButton starts empty");
        aroma_segmented_set_item_selected(multi, 0, true);
        CHECK(aroma_segmented_is_item_selected(multi, 0),
              "multi SegmentedButton selects");
        aroma_segmented_set_item_selected(multi, 0, false);
        CHECK(!aroma_segmented_is_item_selected(multi, 0),
              "multi SegmentedButton deselects");
        aroma_segmented_destroy(multi);
    }

    aroma_segmented_set_icon(NULL, 0, "A", NULL);
    aroma_segmented_set_item_selected(NULL, 0, true);
    CHECK(!aroma_segmented_is_item_selected(NULL, 0),
          "SegmentedButton NULL selected safe");
    aroma_segmented_set_on_change(NULL, NULL, NULL);
    aroma_segmented_set_font(NULL, NULL);
    CHECK(!aroma_segmented_setup_events(NULL, NULL, NULL),
          "SegmentedButton events reject NULL");
    aroma_segmented_destroy(NULL);
    aroma_segmented_destroy(button);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_range_slider(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_slider_create_range(NULL, 0, 0, 200, 48, 0, 100, 20, 80) ==
              NULL,
          "RangeSlider rejects NULL parent");
    AromaNode *slider = aroma_slider_create_range(root, 0, 0, 200, 48, 0,
                                                  100, 20, 80);
    CHECK(slider != NULL, "RangeSlider created");
    if (!slider) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    float start = 0.0f, end = 0.0f;
    aroma_slider_get_range(slider, &start, &end);
    CHECK(start == 20.0f && end == 80.0f, "RangeSlider initial range");
    CallbackState state;
    memset(&state, 0, sizeof(state));
    aroma_slider_set_on_range_change(slider, on_range, &state);
    CHECK(aroma_slider_setup_events(slider, NULL, NULL),
          "RangeSlider events installed");
    inject_mouse(slider, EVENT_TYPE_MOUSE_CLICK, 50, 24);
    CHECK(state.count > 0, "RangeSlider reports click changes");
    CHECK(state.start >= 20.0f && state.start <= 30.0f,
          "RangeSlider moves nearest thumb");
    inject_mouse(slider, EVENT_TYPE_MOUSE_MOVE, 100, 24);
    inject_mouse(slider, EVENT_TYPE_MOUSE_RELEASE, 100, 24);
    aroma_slider_get_range(slider, &start, &end);
    CHECK(start > 30.0f && end == 80.0f, "RangeSlider drags start thumb");
    inject_mouse(slider, EVENT_TYPE_MOUSE_CLICK, 160, 24);
    inject_mouse(slider, EVENT_TYPE_MOUSE_MOVE, 120, 24);
    inject_mouse(slider, EVENT_TYPE_MOUSE_RELEASE, 120, 24);
    aroma_slider_get_range(slider, &start, &end);
    CHECK(end < 80.0f && end >= start, "RangeSlider drags end thumb");
    aroma_slider_set_step(slider, 10.0f);
    aroma_slider_set_range(slider, -10.0f, 200.0f);
    aroma_slider_get_range(slider, &start, &end);
    CHECK(start == 0.0f && end == 100.0f, "RangeSlider clamps range");
    aroma_slider_set_ticks(slider, 5);
    aroma_slider_set_range(slider, 90.0f, 10.0f);
    aroma_slider_get_range(slider, &start, &end);
    CHECK(start <= end, "RangeSlider orders reversed range");

    aroma_slider_set_range(NULL, 0, 0);
    aroma_slider_get_range(NULL, &start, &end);
    aroma_slider_set_step(NULL, 1);
    aroma_slider_set_ticks(NULL, 2);
    aroma_slider_set_on_range_change(NULL, NULL, NULL);
    CHECK(!aroma_slider_setup_events(NULL, NULL, NULL),
          "RangeSlider events reject NULL");
    aroma_slider_destroy(NULL);
    aroma_slider_destroy(slider);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_circular_progress(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_progressbar_create_circular(NULL, 0, 0, 48, 4) == NULL,
          "CircularProgress rejects NULL parent");
    AromaNode *progress = aroma_progressbar_create_circular(root, 0, 0, 48, 4);
    CHECK(progress != NULL, "CircularProgress created");
    if (!progress) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(aroma_progressbar_is_indeterminate(progress),
          "CircularProgress starts indeterminate");
    aroma_progressbar_set_progress(progress, 0.5f);
    CHECK(!aroma_progressbar_is_indeterminate(progress),
          "CircularProgress determinate after progress");
    CHECK(aroma_progressbar_get_progress(progress) == 0.5f,
          "CircularProgress progress round-trips");
    aroma_progressbar_set_progress(progress, 2.0f);
    CHECK(aroma_progressbar_get_progress(progress) == 1.0f,
          "CircularProgress clamps progress");
    aroma_progressbar_set_indeterminate(progress, true);
    CHECK(aroma_progressbar_is_indeterminate(progress),
          "CircularProgress returns to indeterminate");
    aroma_progressbar_set_colors(progress, 0xFF00FF00, 0xFFFF0000);
    CHECK(aroma_progressbar_get_progress(NULL) == 0.0f,
          "CircularProgress NULL progress safe");
    CHECK(!aroma_progressbar_is_indeterminate(NULL),
          "CircularProgress NULL indeterminate safe");
    aroma_progressbar_set_progress(NULL, 0.1f);
    aroma_progressbar_set_indeterminate(NULL, true);
    aroma_progressbar_set_colors(NULL, 0, 0);
    aroma_progressbar_destroy(NULL);
    aroma_progressbar_destroy(progress);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_search_bar(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_search_bar_create(NULL, 0, 0, 320, 56, "Search") == NULL,
          "SearchBar rejects NULL parent");
    AromaNode *search = aroma_search_bar_create(root, 0, 0, 320, 56, "Search");
    CHECK(search != NULL, "SearchBar created");
    if (!search) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState state;
    memset(&state, 0, sizeof(state));
    CHECK(strcmp(aroma_search_bar_get_text(search), "") == 0,
          "SearchBar starts empty");
    aroma_search_bar_set_text(search, "hello");
    CHECK(strcmp(aroma_search_bar_get_text(search), "hello") == 0,
          "SearchBar text round-trips");
    aroma_search_bar_set_placeholder(search, "Find");
    aroma_search_bar_set_font(search, NULL);
    aroma_search_bar_set_leading_icon(search, "A", NULL);
    aroma_search_bar_set_trailing_icon(search, "B", NULL);
    aroma_search_bar_set_on_change(search, on_search, &state);
    aroma_search_bar_set_on_submit(search, on_search, &state);
    aroma_search_bar_set_on_trailing_click(search, on_void, &state);
    CHECK(aroma_search_bar_setup_events(search, NULL, NULL),
          "SearchBar events installed");
    aroma_search_bar_set_focused(search, true);
    CHECK(aroma_search_bar_is_focused(search), "SearchBar focuses");
    CHECK(aroma_textbox_get_focused() == NULL,
          "SearchBar focus is not reported as textbox focus");
    inject_key(search, 'a');
    inject_key(search, 'b');
    CHECK(strcmp(aroma_search_bar_get_text(search), "helloab") == 0,
          "SearchBar typing appends text");
    CHECK(state.count >= 2 && strcmp(state.text, "helloab") == 0,
          "SearchBar change callback fires");
    inject_key(search, 8);
    CHECK(strcmp(aroma_search_bar_get_text(search), "helloa") == 0,
          "SearchBar backspace");
    CHECK(inject_text(search, " world"),
          "SearchBar accepts IME text input");
    CHECK(strcmp(aroma_search_bar_get_text(search), "helloa world") == 0,
          "SearchBar IME text is reflected");
    CHECK(state.count >= 2 && strcmp(state.text, "helloa world") == 0,
          "SearchBar IME text fires change callback");
    int submits_before = state.count;
    inject_key(search, 13);
    CHECK(state.count == submits_before + 1,
          "SearchBar submit callback fires");
    CHECK(!aroma_search_bar_is_focused(search),
          "SearchBar submit ends editing");
    mouse_activate(search, 300, 28);
    CHECK(state.count >= 1, "SearchBar trailing click callback");
    aroma_search_bar_set_focused(search, false);
    CHECK(!aroma_search_bar_is_focused(search), "SearchBar blurs");
    CHECK(strcmp(aroma_search_bar_get_text(NULL), "") == 0,
          "SearchBar NULL text safe");
    CHECK(!aroma_search_bar_is_focused(NULL), "SearchBar NULL focus safe");
    aroma_search_bar_set_text(NULL, "x");
    aroma_search_bar_set_placeholder(NULL, "x");
    aroma_search_bar_set_font(NULL, NULL);
    aroma_search_bar_set_leading_icon(NULL, "A", NULL);
    aroma_search_bar_set_trailing_icon(NULL, "A", NULL);
    aroma_search_bar_set_on_change(NULL, NULL, NULL);
    aroma_search_bar_set_on_submit(NULL, NULL, NULL);
    aroma_search_bar_set_on_trailing_click(NULL, NULL, NULL);
    aroma_search_bar_set_focused(NULL, true);
    CHECK(!aroma_search_bar_setup_events(NULL, NULL, NULL),
          "SearchBar events reject NULL");
    aroma_search_bar_destroy(NULL);
    aroma_search_bar_destroy(search);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_bottom_app_bar(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_bottom_app_bar_create(NULL, 0, 0, 360, 80) == NULL,
          "BottomAppBar rejects NULL parent");
    AromaNode *bar = aroma_bottom_app_bar_create(root, 0, 0, 360, 80);
    CHECK(bar != NULL, "BottomAppBar created");
    if (!bar) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState action_state = {0};
    CallbackState fab_state = {0};
    CHECK(!aroma_bottom_app_bar_is_fab_visible(bar),
          "BottomAppBar FAB hidden initially");
    CHECK(aroma_bottom_app_bar_add_action(bar, "A", NULL, on_void, &action_state),
          "BottomAppBar adds action 1");
    CHECK(aroma_bottom_app_bar_add_action(bar, "B", NULL, on_void, &action_state),
          "BottomAppBar adds action 2");
    CHECK(aroma_bottom_app_bar_add_action(bar, "C", NULL, on_void, &action_state),
          "BottomAppBar adds action 3");
    CHECK(aroma_bottom_app_bar_add_action(bar, "D", NULL, on_void, &action_state),
          "BottomAppBar adds action 4");
    CHECK(!aroma_bottom_app_bar_add_action(bar, "E", NULL, on_void, &action_state),
          "BottomAppBar caps actions at 4");
    aroma_bottom_app_bar_set_fab(bar, "+", NULL, on_void, &fab_state);
    CHECK(aroma_bottom_app_bar_is_fab_visible(bar),
          "BottomAppBar FAB visible after set");
    aroma_bottom_app_bar_set_colors(bar, 0xFFEEE8F4, 0xFF1D1B20);
    CHECK(aroma_bottom_app_bar_setup_events(bar, NULL, NULL),
          "BottomAppBar events installed");
    mouse_activate(bar, 32, 40);
    CHECK(action_state.count == 1, "BottomAppBar action click fires");
    mouse_activate(bar, 316, 40);
    CHECK(fab_state.count == 1, "BottomAppBar FAB click fires");
    aroma_bottom_app_bar_set_fab_visible(bar, false);
    CHECK(!aroma_bottom_app_bar_is_fab_visible(bar),
          "BottomAppBar hides FAB");
    mouse_activate(bar, 316, 40);
    CHECK(fab_state.count == 1, "BottomAppBar ignores click when FAB hidden");
    aroma_bottom_app_bar_clear_actions(bar);
    CHECK(aroma_bottom_app_bar_add_action(bar, "A", NULL, NULL, NULL),
          "BottomAppBar can re-add after clear");

    CHECK(!aroma_bottom_app_bar_add_action(NULL, "A", NULL, NULL, NULL),
          "BottomAppBar NULL add_action safe");
    aroma_bottom_app_bar_clear_actions(NULL);
    aroma_bottom_app_bar_set_fab(NULL, "+", NULL, NULL, NULL);
    aroma_bottom_app_bar_set_fab_visible(NULL, true);
    CHECK(!aroma_bottom_app_bar_is_fab_visible(NULL),
          "BottomAppBar NULL fab_visible safe");
    aroma_bottom_app_bar_set_colors(NULL, 0, 0);
    CHECK(!aroma_bottom_app_bar_setup_events(NULL, NULL, NULL),
          "BottomAppBar events reject NULL");
    aroma_bottom_app_bar_destroy(NULL);
    aroma_bottom_app_bar_destroy(bar);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_side_sheet(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_side_sheet_create(NULL, 300, AROMA_SIDE_SHEET_MODAL) == NULL,
          "SideSheet rejects NULL parent");
    AromaNode *std = aroma_side_sheet_create(root, 280,
                                             AROMA_SIDE_SHEET_STANDARD);
    CHECK(std != NULL, "Standard SideSheet created");
    if (std) {
        CHECK(aroma_side_sheet_is_open(std), "Standard SideSheet starts open");
        CHECK(!aroma_side_sheet_is_modal(std), "Standard SideSheet non-modal");
        aroma_side_sheet_destroy(std);
    }

    AromaNode *sheet = aroma_side_sheet_create(root, 300,
                                               AROMA_SIDE_SHEET_MODAL);
    CHECK(sheet != NULL, "Modal SideSheet created");
    if (!sheet) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(aroma_side_sheet_is_modal(sheet), "Modal SideSheet reports modal");
    CHECK(!aroma_side_sheet_is_open(sheet), "Modal SideSheet starts closed");
    CHECK(aroma_side_sheet_get_content_area(sheet) != NULL,
          "SideSheet exposes content area");
    CallbackState back_state = {0};
    CallbackState dismiss_state = {0};
    CallbackState action_state = {0};
    aroma_side_sheet_set_title(sheet, "Filters");
    aroma_side_sheet_set_font(sheet, NULL);
    aroma_side_sheet_set_icon_font(sheet, NULL);
    aroma_side_sheet_set_show_back(sheet, true);
    aroma_side_sheet_set_show_close(sheet, true);
    aroma_side_sheet_set_on_back(sheet, on_void, &back_state);
    aroma_side_sheet_set_dismiss_on_scrim(sheet, true);
    aroma_side_sheet_set_on_dismiss(sheet, on_void, &dismiss_state);
    CHECK(aroma_side_sheet_add_action(sheet, "Apply", on_void, &action_state),
          "SideSheet adds action 1");
    CHECK(aroma_side_sheet_add_action(sheet, "Reset", on_void, &action_state),
          "SideSheet adds action 2");
    CHECK(!aroma_side_sheet_add_action(sheet, "Extra", on_void, &action_state),
          "SideSheet caps actions at 2");
    CHECK(aroma_side_sheet_setup_events(sheet, NULL, NULL),
          "SideSheet events installed");

    aroma_side_sheet_show(sheet);
    CHECK(aroma_side_sheet_is_open(sheet), "SideSheet opens");
    mouse_activate(sheet, 90, 30);
    CHECK(back_state.count == 1, "SideSheet back button fires");
    mouse_activate(sheet, 328, 30);
    CHECK(!aroma_side_sheet_is_open(sheet), "SideSheet close dismisses");
    CHECK(dismiss_state.count == 1, "SideSheet dismiss callback fires");

    aroma_side_sheet_show(sheet);
    mouse_activate(sheet, 20, 100);
    CHECK(!aroma_side_sheet_is_open(sheet) && dismiss_state.count == 2,
          "SideSheet scrim dismisses");

    aroma_side_sheet_show(sheet);
    inject_key(sheet, 27);
    CHECK(!aroma_side_sheet_is_open(sheet) && dismiss_state.count == 3,
          "SideSheet Escape dismisses");

    aroma_side_sheet_set_title(NULL, "x");
    aroma_side_sheet_set_font(NULL, NULL);
    aroma_side_sheet_set_icon_font(NULL, NULL);
    aroma_side_sheet_set_show_back(NULL, true);
    aroma_side_sheet_set_show_close(NULL, true);
    aroma_side_sheet_set_on_back(NULL, NULL, NULL);
    CHECK(aroma_side_sheet_get_content_area(NULL) == NULL,
          "SideSheet NULL content area safe");
    CHECK(!aroma_side_sheet_add_action(NULL, "x", NULL, NULL),
          "SideSheet NULL add_action safe");
    aroma_side_sheet_set_dismiss_on_scrim(NULL, false);
    aroma_side_sheet_set_on_dismiss(NULL, NULL, NULL);
    aroma_side_sheet_show(NULL);
    aroma_side_sheet_hide(NULL);
    CHECK(!aroma_side_sheet_is_open(NULL), "SideSheet NULL open safe");
    CHECK(!aroma_side_sheet_is_modal(NULL), "SideSheet NULL modal safe");
    CHECK(!aroma_side_sheet_setup_events(NULL, NULL, NULL),
          "SideSheet events reject NULL");
    aroma_side_sheet_destroy(NULL);
    aroma_side_sheet_destroy(sheet);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_text_field(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_textbox_create_ex(NULL, 0, 0, 280, 56, "Email",
                                  AROMA_TEXTBOX_FILLED) == NULL,
          "Textbox rejects NULL parent");
    AromaNode *outlined = aroma_textbox_create_ex(
        root, 0, 0, 280, 56, "Name", AROMA_TEXTBOX_OUTLINED);
    CHECK(outlined != NULL, "Outlined Textbox created");
    if (outlined)
        aroma_textbox_destroy(outlined);

    AromaNode *field = aroma_textbox_create_ex(
        root, 0, 0, 280, 56, "Username", AROMA_TEXTBOX_FILLED);
    CHECK(field != NULL, "Filled Textbox created");
    if (!field) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CallbackState change_state = {0};
    CallbackState submit_state = {0};
    CallbackState trailing_state = {0};
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "") == 0,
          "Textbox starts empty");
    aroma_textbox_set_label(field, "Handle");
    aroma_textbox_set_placeholder_ex(field, "you");
    aroma_textbox_set_supporting_text(field, "Choose a handle");
    aroma_textbox_set_prefix(field, "@");
    aroma_textbox_set_suffix(field, ".dev");
    aroma_textbox_set_max_length(field, 4);
    aroma_textbox_set_font(field, NULL);
    aroma_textbox_set_leading_icon(field, "A", NULL);
    aroma_textbox_set_trailing_icon(field, "X", NULL);
    aroma_textbox_set_on_change(field, on_search, &change_state);
    aroma_textbox_set_on_submit(field, on_search, &submit_state);
    aroma_textbox_set_on_trailing_click(field, on_void, &trailing_state);
    CHECK(aroma_textbox_setup_events_ex(field, NULL, NULL),
          "Textbox events installed");

    aroma_textbox_set_focused_ex(field, true);
    CHECK(aroma_textbox_is_focused_ex(field), "Textbox focuses");
    inject_key(field, 'a');
    inject_key(field, 'b');
    inject_key(field, 'c');
    inject_key(field, 'd');
    inject_key(field, 'e');
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abcd") == 0,
          "Textbox enforces max_length");
    CHECK(change_state.count == 4 && strcmp(change_state.text, "abcd") == 0,
          "Textbox change callback fires");
    aroma_textbox_set_max_length(field, 10);
    CHECK(inject_text(field, "\xC3\xA9"), "Textbox accepts platform IME text");
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abcd\xC3\xA9") == 0,
          "Textbox appends IME text");
    inject_key(field, 8);
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abcd") == 0,
          "Textbox backspace removes a UTF-8 codepoint");
    inject_key(field, 0xFF51); /* Left */
    inject_key(field, 8);      /* Backspace -> "abd" */
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abd") == 0,
          "Textbox cursor movement + backspace");
    inject_key_mods(field, 1, AROMA_KEY_MOD_CTRL); /* Select all */
    inject_key_mods(field, 3, AROMA_KEY_MOD_CTRL); /* Copy */
    inject_key(field, 0xFF53);                     /* Collapse to end */
    inject_key(field, 'x');
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abdx") == 0,
          "Textbox types after copying selection");
    inject_key_mods(field, 22, AROMA_KEY_MOD_CTRL); /* Paste */
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abdxabd") == 0,
          "Textbox pastes clipboard text");
    inject_key_mods(field, 1, AROMA_KEY_MOD_CTRL);  /* Select all */
    inject_key_mods(field, 24, AROMA_KEY_MOD_CTRL); /* Cut */
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "") == 0,
          "Textbox cuts selected text");
    inject_key_mods(field, 22, AROMA_KEY_MOD_CTRL); /* Paste */
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abdxabd") == 0,
          "Textbox pastes cut text");
    inject_key_mods(field, 1, AROMA_KEY_MOD_CTRL); /* Select all */
    inject_key(field, 'q');
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "q") == 0,
          "Textbox replaces selected text");
    aroma_textbox_set_text_ex(field, "abd");
    inject_key(field, 13);
    CHECK(submit_state.count == 1 && strcmp(submit_state.text, "abd") == 0,
          "Textbox submit callback fires");
    CHECK(!aroma_textbox_is_focused_ex(field),
          "Textbox submit ends editing");
    mouse_activate(field, 254, 28);
    CHECK(trailing_state.count == 1, "Textbox trailing click fires");

    aroma_textbox_set_password(field, true);
    CHECK(aroma_textbox_is_password(field), "Textbox toggles password");
    aroma_textbox_set_error(field, true, "Invalid handle");
    CHECK(aroma_textbox_has_error(field), "Textbox sets error state");
    aroma_textbox_set_error(field, false, NULL);
    CHECK(!aroma_textbox_has_error(field), "Textbox clears error state");
    aroma_textbox_set_disabled(field, true);
    CHECK(!aroma_textbox_is_focused_ex(field),
          "Textbox blurs when disabled");
    inject_key(field, 'z');
    CHECK(strcmp(aroma_textbox_get_text_ex(field), "abd") == 0,
          "Textbox ignores keys when disabled");

    CHECK(strcmp(aroma_textbox_get_text_ex(NULL), "") == 0,
          "Textbox NULL text safe");
    CHECK(!aroma_textbox_has_error(NULL), "Textbox NULL error safe");
    CHECK(!aroma_textbox_is_password(NULL), "Textbox NULL password safe");
    CHECK(!aroma_textbox_is_focused_ex(NULL), "Textbox NULL focus safe");
    aroma_textbox_set_text_ex(NULL, "x");
    aroma_textbox_set_label(NULL, "x");
    aroma_textbox_set_placeholder_ex(NULL, "x");
    aroma_textbox_set_supporting_text(NULL, "x");
    aroma_textbox_set_max_length(NULL, 5);
    aroma_textbox_set_prefix(NULL, "@");
    aroma_textbox_set_suffix(NULL, ".com");
    aroma_textbox_set_disabled(NULL, true);
    aroma_textbox_set_font(NULL, NULL);
    aroma_textbox_set_leading_icon(NULL, "A", NULL);
    aroma_textbox_set_trailing_icon(NULL, "B", NULL);
    aroma_textbox_set_on_trailing_click(NULL, NULL, NULL);
    aroma_textbox_set_on_change(NULL, NULL, NULL);
    aroma_textbox_set_on_submit(NULL, NULL, NULL);
    CHECK(!aroma_textbox_setup_events_ex(NULL, NULL, NULL),
          "Textbox events reject NULL");
    aroma_textbox_destroy(NULL);
    aroma_textbox_destroy(field);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_rich_tooltip(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_tooltip_create_ex(NULL, 0, 0, 260, "Title", "Body") == NULL,
          "RichTooltip rejects NULL parent");
    AromaNode *tip = aroma_tooltip_create_ex(
        root, 40, 40, 260, "Saved searches", "Your recent queries appear here.");
    CHECK(tip != NULL, "RichTooltip created");
    if (!tip) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(!aroma_tooltip_is_visible(tip),
          "RichTooltip starts hidden");
    CallbackState action_state = {0};
    CallbackState dismiss_state = {0};
    aroma_tooltip_set_title(tip, "Quick tip");
    aroma_tooltip_set_text(tip, "Long press items to reorder.");
    aroma_tooltip_set_font(tip, NULL);
    aroma_tooltip_set_anchor(tip, 60, 80, 48, 48, AROMA_TOOLTIP_BOTTOM);
    CHECK(aroma_tooltip_add_action(tip, "Learn more", on_void,
                                        &action_state),
          "RichTooltip adds action 1");
    CHECK(aroma_tooltip_add_action(tip, "Got it", on_void,
                                        &action_state),
          "RichTooltip adds action 2");
    CHECK(!aroma_tooltip_add_action(tip, "Third", on_void, &action_state),
          "RichTooltip caps actions at 2");
    aroma_tooltip_set_dismiss_on_outside(tip, true);
    aroma_tooltip_set_on_dismiss(tip, on_void, &dismiss_state);
    CHECK(aroma_tooltip_setup_events(tip, NULL, NULL),
          "RichTooltip events installed");

    aroma_tooltip_show_now(tip);
    CHECK(aroma_tooltip_is_visible(tip), "RichTooltip shows");
    mouse_activate(tip, 2, 2);
    CHECK(!aroma_tooltip_is_visible(tip) && dismiss_state.count == 1,
          "RichTooltip dismisses on outside click");
    aroma_tooltip_show_now(tip);
    aroma_tooltip_hide(tip);
    CHECK(!aroma_tooltip_is_visible(tip), "RichTooltip hides");

    aroma_tooltip_set_title(NULL, "x");
    aroma_tooltip_set_text(NULL, "x");
    aroma_tooltip_set_font(NULL, NULL);
    aroma_tooltip_set_anchor(NULL, 0, 0, 10, 10, AROMA_TOOLTIP_TOP);
    CHECK(!aroma_tooltip_add_action(NULL, "x", NULL, NULL),
          "RichTooltip NULL add_action safe");
    aroma_tooltip_set_dismiss_on_outside(NULL, true);
    aroma_tooltip_set_on_dismiss(NULL, NULL, NULL);
    aroma_tooltip_show_now(NULL);
    aroma_tooltip_hide(NULL);
    CHECK(!aroma_tooltip_is_visible(NULL), "RichTooltip NULL visible safe");
    CHECK(!aroma_tooltip_setup_events(NULL, NULL, NULL),
          "RichTooltip events reject NULL");
    aroma_tooltip_destroy(NULL);
    aroma_tooltip_destroy(tip);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_pull_to_refresh(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_pull_to_refresh_create(NULL, 0, 0, 360, 480) == NULL,
          "PullToRefresh rejects NULL parent");
    AromaNode *ptr = aroma_pull_to_refresh_create(root, 0, 0, 360, 480);
    CHECK(ptr != NULL, "PullToRefresh created");
    if (!ptr) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(aroma_pull_to_refresh_get_content_area(ptr) != NULL,
          "PullToRefresh exposes content area");
    CHECK(!aroma_pull_to_refresh_is_refreshing(ptr),
          "PullToRefresh starts idle");
    CallbackState state = {0};
    aroma_pull_to_refresh_set_threshold(ptr, 80);
    aroma_pull_to_refresh_set_on_refresh(ptr, on_void, &state);
    CHECK(aroma_pull_to_refresh_setup_events(ptr, NULL, NULL),
          "PullToRefresh events installed");

    inject_mouse(ptr, EVENT_TYPE_MOUSE_CLICK, 100, 100);
    inject_mouse(ptr, EVENT_TYPE_MOUSE_MOVE, 100, 140);
    inject_mouse(ptr, EVENT_TYPE_MOUSE_RELEASE, 100, 140);
    CHECK(!aroma_pull_to_refresh_is_refreshing(ptr) && state.count == 0,
          "PullToRefresh short pull does not trigger");

    inject_mouse(ptr, EVENT_TYPE_MOUSE_CLICK, 100, 100);
    inject_mouse(ptr, EVENT_TYPE_MOUSE_MOVE, 100, 300);
    inject_mouse(ptr, EVENT_TYPE_MOUSE_RELEASE, 100, 300);
    CHECK(aroma_pull_to_refresh_is_refreshing(ptr) && state.count == 1,
          "PullToRefresh full pull triggers refresh");

    aroma_pull_to_refresh_set_refreshing(ptr, false);
    CHECK(!aroma_pull_to_refresh_is_refreshing(ptr),
          "PullToRefresh programmatic stop refreshing");

    CHECK(aroma_pull_to_refresh_get_content_area(NULL) == NULL,
          "PullToRefresh NULL content area safe");
    aroma_pull_to_refresh_set_refreshing(NULL, true);
    CHECK(!aroma_pull_to_refresh_is_refreshing(NULL),
          "PullToRefresh NULL refreshing safe");
    aroma_pull_to_refresh_set_threshold(NULL, 64);
    aroma_pull_to_refresh_set_on_refresh(NULL, NULL, NULL);
    CHECK(!aroma_pull_to_refresh_setup_events(NULL, NULL, NULL),
          "PullToRefresh events reject NULL");
    aroma_pull_to_refresh_destroy(NULL);
    aroma_pull_to_refresh_destroy(ptr);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static void test_search_view(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    CHECK(aroma_search_view_create(NULL, "Search") == NULL,
          "SearchView rejects NULL parent");
    AromaNode *view = aroma_search_view_create(root, "Search mail");
    CHECK(view != NULL, "SearchView created");
    if (!view) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(!aroma_search_view_is_open(view), "SearchView starts closed");
    CHECK(strcmp(aroma_search_view_get_query(view), "") == 0,
          "SearchView starts empty");

    for (int i = 0; i < AROMA_SEARCH_VIEW_MAX_ITEMS; ++i) {
        char label[32];
        snprintf(label, sizeof(label), "Item %d", i);
        CHECK(aroma_search_view_add_suggestion(view, label, "Recent", NULL, NULL),
              "SearchView adds suggestion");
    }
    CHECK(!aroma_search_view_add_suggestion(view, "Overflow", NULL, NULL, NULL),
          "SearchView caps suggestions at max");
    aroma_search_view_clear_suggestions(view);
    CHECK(aroma_search_view_add_suggestion(view, "Alpha", "Sub", NULL, NULL),
          "SearchView adds suggestion after clear");
    CHECK(aroma_search_view_add_suggestion(view, "Beta", NULL, NULL, NULL),
          "SearchView adds second suggestion");

    CallbackState change_state = {0};
    CallbackState submit_state = {0};
    CallbackState select_state = {0};
    CallbackState dismiss_state = {0};
    aroma_search_view_set_placeholder(view, "Find...");
    aroma_search_view_set_font(view, NULL);
    aroma_search_view_set_icon_font(view, NULL);
    aroma_search_view_set_on_change(view, on_search, &change_state);
    aroma_search_view_set_on_submit(view, on_search, &submit_state);
    aroma_search_view_set_on_select(view, on_search_select, &select_state);
    aroma_search_view_set_on_dismiss(view, on_void, &dismiss_state);
    CHECK(aroma_search_view_setup_events(view, NULL, NULL),
          "SearchView events installed");

    aroma_search_view_show(view);
    CHECK(aroma_search_view_is_open(view), "SearchView opens");
    CHECK(inject_text(view, "\xC3\xA9!"),
          "SearchView accepts platform IME text");
    CHECK(strcmp(aroma_search_view_get_query(view), "\xC3\xA9!") == 0,
          "SearchView appends IME text");
    inject_key(view, 8);
    inject_key(view, 8);
    CHECK(strcmp(aroma_search_view_get_query(view), "") == 0,
          "SearchView backspace removes UTF-8 codepoints");
    inject_key(view, 'h');
    inject_key(view, 'i');
    CHECK(strcmp(aroma_search_view_get_query(view), "hi") == 0,
          "SearchView typing updates query");
    CHECK(change_state.count == 5, "SearchView change callback fires");
    inject_key(view, 8);
    CHECK(strcmp(aroma_search_view_get_query(view), "h") == 0,
          "SearchView backspace removes char");
    inject_key(view, 13);
    CHECK(submit_state.count == 1 && strcmp(submit_state.text, "h") == 0,
          "SearchView Enter submits query");

    inject_key(view, 0xFF54); /* Down */
    inject_key(view, 13);     /* Enter selects highlighted item */
    CHECK(select_state.count == 1 && select_state.index == 0 &&
              strcmp(select_state.text, "Alpha") == 0,
          "SearchView Down+Enter selects suggestion");

    aroma_search_view_set_query(view, "hello");
    mouse_activate(view, 332, 28);
    CHECK(strcmp(aroma_search_view_get_query(view), "") == 0,
          "SearchView clear button resets query");

    mouse_activate(view, 28, 28);
    CHECK(!aroma_search_view_is_open(view) && dismiss_state.count == 1,
          "SearchView back button dismisses");

    aroma_search_view_show(view);
    inject_key(view, 27);
    CHECK(!aroma_search_view_is_open(view) && dismiss_state.count == 2,
          "SearchView Escape dismisses");

    CHECK(strcmp(aroma_search_view_get_query(NULL), "") == 0,
          "SearchView NULL query safe");
    aroma_search_view_set_query(NULL, "x");
    aroma_search_view_set_placeholder(NULL, "x");
    CHECK(!aroma_search_view_add_suggestion(NULL, "x", NULL, NULL, NULL),
          "SearchView NULL add_suggestion safe");
    aroma_search_view_clear_suggestions(NULL);
    aroma_search_view_set_font(NULL, NULL);
    aroma_search_view_set_icon_font(NULL, NULL);
    aroma_search_view_set_on_change(NULL, NULL, NULL);
    aroma_search_view_set_on_submit(NULL, NULL, NULL);
    aroma_search_view_set_on_select(NULL, NULL, NULL);
    aroma_search_view_set_on_dismiss(NULL, NULL, NULL);
    aroma_search_view_show(NULL);
    aroma_search_view_hide(NULL);
    CHECK(!aroma_search_view_is_open(NULL), "SearchView NULL open safe");
    CHECK(!aroma_search_view_setup_events(NULL, NULL, NULL),
          "SearchView events reject NULL");
    aroma_search_view_destroy(NULL);
    aroma_search_view_destroy(view);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static bool inject_scroll(AromaNode *node, int x, int y, float dy)
{
    AromaEvent *ev = aroma_event_create_scroll(node->node_id, x, y, 0.0f, dy);
    if (!ev)
        return false;
    bool result = aroma_event_dispatch(ev);
    aroma_event_destroy(ev);
    return result;
}

static void test_search_view_scrolling(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    AromaRect *bounds = aroma_node_get_rect(root);
    if (bounds)
        *bounds = (AromaRect){0, 0, 360, 400};

    AromaNode *view = aroma_search_view_create(root, "Search");
    CHECK(view != NULL, "scrolling SearchView created");
    if (!view) {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    for (int i = 0; i < 10; ++i) {
        char label[32];
        snprintf(label, sizeof(label), "Item %d", i);
        aroma_search_view_add_suggestion(view, label, "Sub", NULL, NULL);
    }
    CallbackState select_state = {0};
    aroma_search_view_set_on_select(view, on_search_select, &select_state);
    CHECK(aroma_search_view_setup_events(view, NULL, NULL),
          "scrolling SearchView events installed");
    aroma_search_view_show(view);

    CHECK(inject_scroll(view, 180, 200, -4.0f),
          "SearchView accepts wheel scrolling");
    select_state.count = 0;
    select_state.index = -1;
    mouse_activate(view, 180, 75);
    CHECK(select_state.count == 1 && select_state.index == 3,
          "SearchView scrolls suggestions under the pointer");

    CHECK(inject_scroll(view, 180, 200, 4.0f),
          "SearchView accepts reverse wheel scrolling");
    select_state.count = 0;
    select_state.index = -1;
    mouse_activate(view, 180, 75);
    CHECK(select_state.count == 1 && select_state.index == 0,
          "SearchView scrolls suggestions back to the top");

    aroma_search_view_destroy(view);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

static char s_wrapped_lines[8][256];
static int s_wrapped_count;

static float wrapped_measure_text(size_t window_id, AromaFont *font,
                                  const char *text, float scale)
{
    (void)window_id;
    (void)font;
    (void)scale;
    return text ? (float)strlen(text) * 7.0f : 0.0f;
}

static void wrapped_render_text(size_t window_id, AromaFont *font,
                                const char *text, int x, int y, uint32_t color,
                                float scale)
{
    (void)window_id;
    (void)font;
    (void)x;
    (void)y;
    (void)color;
    (void)scale;
    if (!text || s_wrapped_count >= (int)(sizeof(s_wrapped_lines) /
                                          sizeof(s_wrapped_lines[0])))
        return;
    snprintf(s_wrapped_lines[s_wrapped_count],
             sizeof(s_wrapped_lines[s_wrapped_count]), "%s", text);
    s_wrapped_count++;
}

static AromaGraphicsInterface s_wrapped_gfx;

static AromaGraphicsInterface *wrapped_get_graphics_interface(void)
{
    return &s_wrapped_gfx;
}

static void test_wrapped_text_keeps_words(void)
{
    AromaFont *font = aroma_font_create_from_memory(aroma_ubuntu_ttf,
                                                    aroma_ubuntu_ttf_len, 14);
    CHECK(font != NULL, "wrapped-text font loads");
    if (!font)
        return;

    memset(&s_wrapped_gfx, 0, sizeof(s_wrapped_gfx));
    s_wrapped_gfx.measure_text = wrapped_measure_text;
    s_wrapped_gfx.render_text = wrapped_render_text;
    s_wrapped_count = 0;

    AromaGraphicsInterface *(*real_get_graphics_interface)(void) =
        aroma_backend_abi.get_graphics_interface;
    aroma_backend_abi.get_graphics_interface = wrapped_get_graphics_interface;

    m3_draw_text_wrapped(1, font,
                         "Tune the gallery's presentation without leaving "
                         "the page.",
                         0, 0, 210, 20, 3, 0xFFFFFFFF, 1.0f);

    aroma_backend_abi.get_graphics_interface = real_get_graphics_interface;

    char combined[1024];
    combined[0] = '\0';
    for (int i = 0; i < s_wrapped_count; ++i) {
        if (i > 0)
            strncat(combined, " ", sizeof(combined) - strlen(combined) - 1);
        strncat(combined, s_wrapped_lines[i],
                sizeof(combined) - strlen(combined) - 1);
    }
    CHECK(s_wrapped_count >= 2, "wrapped text uses more than one line");
    CHECK(strstr(combined, "presentation") != NULL,
          "wrapped text keeps a word that starts a new line");
    CHECK(strcmp(combined,
                 "Tune the gallery's presentation without leaving the page.") ==
              0,
          "wrapped text preserves the complete message");

    aroma_font_destroy(font);
}

static void test_overlay_bounds_respect_content_inset(void)
{
    __node_system_init();
    AromaNode *root = make_root();
    AromaRect *rect = aroma_node_get_rect(root);
    CHECK(rect != NULL, "overlay-bounds root rect available");
    if (rect) {
        *rect = (AromaRect){0, 0, 400, 896};
        root->content_inset_top = 36;

        AromaRect bounds;
        m3_overlay_bounds(root, &bounds);
        CHECK(bounds.x == 0 && bounds.y == 36 && bounds.width == 400 &&
                  bounds.height == 860,
              "overlay bounds use the content area below a custom titlebar");

        root->content_inset_top = 0;
        m3_overlay_bounds(root, &bounds);
        CHECK(bounds.x == 0 && bounds.y == 0 && bounds.width == 400 &&
                  bounds.height == 896,
              "overlay bounds use the full root without chrome");
    }
    __destroy_node(root);
    __node_system_destroy();
}

static void test_overlay_child_hit_test(void)
{
    __node_system_init();
    aroma_event_system_init();
    AromaNode *root = make_root();
    AromaRect *root_rect = aroma_node_get_rect(root);
    if (root_rect)
        *root_rect = (AromaRect){0, 0, 400, 860};

    AromaNode *sheet = aroma_side_sheet_create(
        root, 300, AROMA_SIDE_SHEET_MODAL);
    CHECK(sheet != NULL, "hit-test side sheet created");
    if (!sheet) {
        aroma_event_system_shutdown();
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    aroma_side_sheet_setup_events(sheet, NULL, NULL);
    aroma_side_sheet_show(sheet);

    AromaNode *content = aroma_side_sheet_get_content_area(sheet);
    CHECK(content != NULL, "hit-test sheet content available");
    AromaNode *sw = NULL;
    if (content) {
        sw = aroma_switch_create(content, 40, 20, 52, 32, false);
        CHECK(sw != NULL, "switch inside side sheet created");
        if (sw)
            aroma_switch_setup_events(sw, NULL, NULL);
        aroma_container_set_rect(content, 20, 100, 200, 300);
    }

    if (sw) {
        AromaRect *r = aroma_node_get_rect(sw);
        CHECK(r != NULL, "switch rect available");
        if (r) {
            int cx = r->x + r->width / 2;
            int cy = r->y + r->height / 2;
            AromaNode *hit = aroma_event_hit_test(root, cx, cy);
            CHECK(hit == sw,
                  "overlay child wins hit test over its sheet ancestor");
            inject_mouse(hit ? hit : sw, EVENT_TYPE_MOUSE_CLICK, cx, cy);
            inject_mouse(hit ? hit : sw, EVENT_TYPE_MOUSE_RELEASE, cx, cy);
            CHECK(aroma_switch_get_state(sw),
                  "switch inside sheet toggles through root hit test");
        }
    }

    aroma_side_sheet_destroy(sheet);
    aroma_event_system_shutdown();
    __destroy_node(root);
    __node_system_destroy();
}

void run_material3_tests(int *passed, int *failed)
{
    s_passed = 0;
    s_failed = 0;
    printf("=== Aroma Material 3 Tests ===\n");
    test_fab();
    test_badge();
    test_top_app_bar();
    test_navigation_bar();
    test_navigation_rail();
    test_navigation_drawer();
    test_bottom_sheet();
    test_segmented_button();
    test_range_slider();
    test_circular_progress();
    test_search_bar();
    test_bottom_app_bar();
    test_side_sheet();
    test_text_field();
    test_rich_tooltip();
    test_pull_to_refresh();
    test_search_view();
    test_search_view_scrolling();
    test_wrapped_text_keeps_words();
    test_overlay_bounds_respect_content_inset();
    test_overlay_child_hit_test();
    printf("Aroma Material 3: %d passed, %d failed\n", s_passed, s_failed);
    *passed = s_passed;
    *failed = s_failed;
}
