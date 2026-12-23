




















#include "test_aroma_event_system.h"
#include "aroma_event.h"
#include "aroma_slab_alloc.h"
#include "aroma_node.h"
#include "aroma_logger.h"
#include "aroma_ui.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>

static int tests_passed = 0;
static int tests_failed = 0;

static int handler_call_count = 0;
static int last_event_type = -1;
static uint64_t last_node_id = 0;
static AromaNode *last_handler_target = NULL;
static int accessibility_action_count = 0;
static char accessibility_announcement[64];
static AromaAccessibilityLiveRegion accessibility_announcement_politeness;

static bool accessibility_action_handler(AromaNode *node,
                                         AromaAccessibilityAction action,
                                         const char *value,
                                         void *user_data) {
    (void)node;
    (void)value;
    int *count = (int *)user_data;
    (*count)++;
    return action == AROMA_ACCESSIBILITY_ACTION_INCREMENT;
}

static void accessibility_announcement_handler(
    const char *text, AromaAccessibilityLiveRegion politeness,
    void *user_data) {
    (void)user_data;
    snprintf(accessibility_announcement,
             sizeof(accessibility_announcement), "%s", text);
    accessibility_announcement_politeness = politeness;
}

static bool test_event_handler(AromaEvent* ev, void* user_data) {
    (void)user_data;
    handler_call_count++;
    last_event_type = ev->event_type;
    last_node_id = ev->target_node_id;
    last_handler_target = ev->target_node;
    return false;
}

static bool consuming_handler(AromaEvent* ev, void* user_data) {
    (void)user_data;
    handler_call_count++;
    aroma_event_consume(ev);
    return true;
}

static void init_test_environment(void) {
    __node_system_init();
    aroma_event_system_init();
}

static void cleanup_test_environment(void) {
    aroma_event_system_shutdown();
    __node_system_destroy();
}

static AromaNode* create_basic_tree(void) {
    void* root_widget = aroma_widget_alloc(32);
    AromaNode* root = __create_node(NODE_TYPE_ROOT, NULL, root_widget);

    void* child_widget = aroma_widget_alloc(32);
    __add_child_node(NODE_TYPE_WIDGET, root, child_widget);

    aroma_event_set_root(root);
    return root;
}

static void test_event_system_init_shutdown(void) {
    init_test_environment();
    cleanup_test_environment();
    tests_passed++;
}

static void test_event_creation_and_destruction(void) {
    init_test_environment();
    AromaNode* root = create_basic_tree();

    AromaEvent* ev = aroma_event_create(EVENT_TYPE_MOUSE_MOVE, root->node_id);
    assert(ev != NULL);
    assert(ev->event_type == EVENT_TYPE_MOUSE_MOVE);
    assert(ev->target_node == root);

    aroma_event_destroy(ev);
    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_event_subscription_and_dispatch(void) {
    init_test_environment();
    AromaNode* root = create_basic_tree();

    handler_call_count = 0;

    bool ok = aroma_event_subscribe(
        root->node_id,
        EVENT_TYPE_MOUSE_MOVE,
        test_event_handler,
        NULL,
        0
    );
    assert(ok);

    AromaEvent* ev = aroma_event_create(EVENT_TYPE_MOUSE_MOVE, root->node_id);
    assert(ev);

    aroma_event_dispatch(ev);
    aroma_event_destroy(ev);

    assert(handler_call_count == 1);
    assert(last_event_type == EVENT_TYPE_MOUSE_MOVE);
    assert(last_node_id == root->node_id);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_event_bubbling(void) {
    init_test_environment();

    void* root_widget = aroma_widget_alloc(32);
    AromaNode* root = __create_node(NODE_TYPE_ROOT, NULL, root_widget);

    void* container_widget = aroma_widget_alloc(32);
    AromaNode* container = __add_child_node(NODE_TYPE_CONTAINER, root, container_widget);

    void* button_widget = aroma_widget_alloc(32);
    AromaNode* button = __add_child_node(NODE_TYPE_WIDGET, container, button_widget);

    aroma_event_set_root(root);

    handler_call_count = 0;

    aroma_event_subscribe(
        root->node_id,
        EVENT_TYPE_MOUSE_CLICK,
        test_event_handler,
        NULL,
        0
    );

    AromaEvent* ev = aroma_event_create(EVENT_TYPE_MOUSE_CLICK, button->node_id);
    aroma_event_dispatch(ev);
    aroma_event_destroy(ev);

    assert(handler_call_count == 1);
    assert(last_node_id == button->node_id);
    assert(last_handler_target == root);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_event_consumption_stops_bubbling(void) {
    init_test_environment();

    void* root_widget = aroma_widget_alloc(32);
    AromaNode* root = __create_node(NODE_TYPE_ROOT, NULL, root_widget);

    void* child_widget = aroma_widget_alloc(32);
    AromaNode* child = __add_child_node(NODE_TYPE_WIDGET, root, child_widget);

    aroma_event_set_root(root);

    handler_call_count = 0;

    aroma_event_subscribe(
        child->node_id,
        EVENT_TYPE_MOUSE_CLICK,
        consuming_handler,
        NULL,
        10
    );

    aroma_event_subscribe(
        root->node_id,
        EVENT_TYPE_MOUSE_CLICK,
        test_event_handler,
        NULL,
        0
    );

    AromaEvent* ev = aroma_event_create(EVENT_TYPE_MOUSE_CLICK, child->node_id);
    aroma_event_dispatch(ev);
    aroma_event_destroy(ev);

    assert(handler_call_count == 1);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_event_queue_processing(void) {
    init_test_environment();
    AromaNode* root = create_basic_tree();

    handler_call_count = 0;

    aroma_event_subscribe(
        root->node_id,
        EVENT_TYPE_KEY_PRESS,
        test_event_handler,
        NULL,
        0
    );

    AromaEvent* ev = aroma_event_create_key(
        EVENT_TYPE_KEY_PRESS,
        root->node_id,
        42,
        0
    );

    aroma_event_queue(ev);
    aroma_event_process_queue();

    assert(handler_call_count == 1);
    assert(last_event_type == EVENT_TYPE_KEY_PRESS);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_unsubscribe_listener(void) {
    init_test_environment();
    AromaNode* root = create_basic_tree();

    handler_call_count = 0;

    aroma_event_subscribe(
        root->node_id,
        EVENT_TYPE_MOUSE_MOVE,
        test_event_handler,
        NULL,
        0
    );

    bool removed = aroma_event_unsubscribe(
        root->node_id,
        EVENT_TYPE_MOUSE_MOVE,
        test_event_handler
    );
    assert(removed);

    AromaEvent* ev = aroma_event_create(EVENT_TYPE_MOUSE_MOVE, root->node_id);
    aroma_event_dispatch(ev);
    aroma_event_destroy(ev);

    assert(handler_call_count == 0);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}




static void test_hit_test_panel_overlap_steals_button(void) {
    init_test_environment();

    void* root_widget = aroma_widget_alloc(32);
    AromaNode* root = __create_node(NODE_TYPE_ROOT, NULL, root_widget);
    aroma_event_set_root(root);

    void* btn_widget = aroma_widget_alloc(32);
    AromaNode* btn = __add_child_node(NODE_TYPE_WIDGET, root, btn_widget);
    AromaRect *br = aroma_node_get_rect(btn);
    assert(br != NULL);
    br->x = 40; br->y = 100; br->width = 140; br->height = 40;

    void* panel_widget = aroma_widget_alloc(32);
    AromaNode* panel = __add_child_node(NODE_TYPE_CONTAINER, root, panel_widget);
    AromaRect *pr = aroma_node_get_rect(panel);
    assert(pr != NULL);
    pr->x = 0; pr->y = 0; pr->width = 1024; pr->height = 600;


    AromaNode *hit = aroma_event_hit_test(root, 100, 120);
    assert(hit == panel);


    pr->y = 145; pr->height = 105;
    hit = aroma_event_hit_test(root, 100, 120);
    assert(hit == btn);


    hit = aroma_event_hit_test(root, 100, 180);
    assert(hit == panel);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_hit_test_hidden_subtree_pruned(void) {
    init_test_environment();

    void* root_widget = aroma_widget_alloc(32);
    AromaNode* root = __create_node(NODE_TYPE_ROOT, NULL, root_widget);
    aroma_event_set_root(root);

    void* full_widget = aroma_widget_alloc(32);
    AromaNode* full = __add_child_node(NODE_TYPE_WIDGET, root, full_widget);
    AromaRect *fr = aroma_node_get_rect(full);
    assert(fr != NULL);
    fr->x = 0; fr->y = 0; fr->width = 1024; fr->height = 600;
    full->is_hidden = true;


    assert(aroma_event_hit_test(root, 500, 300) == NULL);

    full->is_hidden = false;
    assert(aroma_event_hit_test(root, 500, 300) == full);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_hit_test_container_yields_to_child(void) {
    init_test_environment();

    void* root_widget = aroma_widget_alloc(32);
    AromaNode* root = __create_node(NODE_TYPE_ROOT, NULL, root_widget);
    aroma_event_set_root(root);

    void* panel_widget = aroma_widget_alloc(32);
    AromaNode* panel = __add_child_node(NODE_TYPE_CONTAINER, root, panel_widget);
    AromaRect *pr = aroma_node_get_rect(panel);
    assert(pr != NULL);
    pr->x = 0; pr->y = 0; pr->width = 1024; pr->height = 600;


    void* btn_widget = aroma_widget_alloc(32);
    AromaNode* btn = __add_child_node(NODE_TYPE_WIDGET, root, btn_widget);
    AromaRect *br = aroma_node_get_rect(btn);
    assert(br != NULL);
    br->x = 40; br->y = 100; br->width = 140; br->height = 40;

    assert(aroma_event_hit_test(root, 100, 120) == btn);
    assert(aroma_event_hit_test(root, 500, 400) == panel);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_hit_test_higher_z_wins(void) {
    init_test_environment();

    void* root_widget = aroma_widget_alloc(32);
    AromaNode* root = __create_node(NODE_TYPE_ROOT, NULL, root_widget);
    aroma_event_set_root(root);

    void* low_widget = aroma_widget_alloc(32);
    AromaNode* low = __add_child_node(NODE_TYPE_WIDGET, root, low_widget);
    AromaRect *lr = aroma_node_get_rect(low);
    assert(lr != NULL);
    lr->x = 0; lr->y = 0; lr->width = 200; lr->height = 200;
    low->z_index = 10;

    void* high_widget = aroma_widget_alloc(32);
    AromaNode* high = __add_child_node(NODE_TYPE_WIDGET, root, high_widget);
    AromaRect *hr = aroma_node_get_rect(high);
    assert(hr != NULL);
    hr->x = 0; hr->y = 0; hr->width = 200; hr->height = 200;
    high->z_index = 1;


    assert(aroma_event_hit_test(root, 100, 100) == low);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static void test_invalid_event_parameters(void) {
    init_test_environment();

    AromaEvent* ev = aroma_event_create(EVENT_TYPE_MOUSE_MOVE, 0);
    assert(ev == NULL);

    bool ok = aroma_event_subscribe(
        0,
        EVENT_TYPE_MOUSE_MOVE,
        test_event_handler,
        NULL,
        0
    );
    assert(ok == false);

    cleanup_test_environment();
    tests_passed++;
}

static int shortcut_call_count = 0;

static bool shortcut_consume_handler(AromaEvent* ev, void* user_data) {
    (void)ev;
    (void)user_data;
    shortcut_call_count++;
    return true;
}

static void test_keyboard_shortcuts(void) {
    init_test_environment();
    AromaNode* root = create_basic_tree();
    AromaNode* child = root->child_nodes[0];
    assert(child != NULL);
    assert(aroma_event_subscribe(child->node_id, EVENT_TYPE_KEY_PRESS,
                                 test_event_handler, NULL, 0));

    shortcut_call_count = 0;
    handler_call_count = 0;
    AromaShortcutId ctrl_s = AROMA_SHORTCUT_INVALID;
    assert(aroma_shortcut_register('s', AROMA_KEY_MOD_CTRL,
                                   shortcut_consume_handler, NULL, &ctrl_s));
    assert(ctrl_s != AROMA_SHORTCUT_INVALID);

    /* Ctrl+N arrives as 0x0E from X11/GLPS.  Registration uses the printable
       letter and the matcher normalizes the control code. */
    AromaShortcutId duplicate = AROMA_SHORTCUT_INVALID;
    assert(!aroma_shortcut_register('S', AROMA_KEY_MOD_CTRL,
                                    shortcut_consume_handler, NULL,
                                    &duplicate));
    assert(duplicate == AROMA_SHORTCUT_INVALID);

    AromaEvent* ev = aroma_event_create_key(EVENT_TYPE_KEY_PRESS,
                                            child->node_id, 19,
                                            AROMA_KEY_MOD_CTRL);
    assert(ev != NULL);
    assert(aroma_event_queue(ev));
    aroma_event_process_queue();
    assert(shortcut_call_count == 1);
    assert(handler_call_count == 0);

    /* Extra modifiers must not match a plain Ctrl shortcut. */
    ev = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, child->node_id, 19,
                                AROMA_KEY_MOD_CTRL | AROMA_KEY_MOD_SHIFT);
    assert(ev != NULL);
    assert(aroma_event_queue(ev));
    aroma_event_process_queue();
    assert(shortcut_call_count == 1);
    assert(handler_call_count == 1);

    AromaShortcutId ctrl_shift_s = AROMA_SHORTCUT_INVALID;
    assert(aroma_shortcut_register('S',
                                   AROMA_KEY_MOD_CTRL | AROMA_KEY_MOD_SHIFT,
                                   shortcut_consume_handler, NULL,
                                   &ctrl_shift_s));

    /* Caps Lock is presentation state, not part of the shortcut chord. */
    ev = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, child->node_id, 19,
                                AROMA_KEY_MOD_CTRL | AROMA_KEY_MOD_SHIFT |
                                    AROMA_KEY_MOD_CAPSLOCK);
    assert(ev != NULL);
    assert(aroma_event_queue(ev));
    aroma_event_process_queue();
    assert(shortcut_call_count == 2);
    assert(handler_call_count == 1);

    assert(aroma_shortcut_unregister(ctrl_s));
    assert(!aroma_shortcut_unregister(ctrl_s));

    ev = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, child->node_id, 19,
                                AROMA_KEY_MOD_CTRL);
    assert(ev != NULL);
    assert(aroma_event_queue(ev));
    aroma_event_process_queue();
    assert(shortcut_call_count == 2);
    assert(handler_call_count == 2);

    aroma_shortcut_clear();
    ev = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, child->node_id, 19,
                                AROMA_KEY_MOD_CTRL | AROMA_KEY_MOD_SHIFT);
    assert(ev != NULL);
    assert(aroma_event_queue(ev));
    aroma_event_process_queue();
    assert(shortcut_call_count == 2);
    assert(handler_call_count == 3);

    __destroy_node(root);
    cleanup_test_environment();
    tests_passed++;
}

static int keyboard_mouse_activations = 0;
static int keyboard_touch_activations = 0;
static int keyboard_focus_gained = 0;
static int keyboard_focus_lost = 0;

static bool keyboard_mouse_action(AromaEvent *event, void *user_data) {
    (void)user_data;
    if (event->event_type == EVENT_TYPE_MOUSE_CLICK)
        keyboard_mouse_activations++;
    return true;
}

static bool keyboard_touch_action(AromaEvent *event, void *user_data) {
    (void)user_data;
    if (event->event_type == EVENT_TYPE_TOUCH_UP)
        keyboard_touch_activations++;
    return true;
}

static bool keyboard_focus_observer(AromaEvent *event, void *user_data) {
    (void)user_data;
    if (event->event_type == EVENT_TYPE_FOCUS_GAINED)
        keyboard_focus_gained++;
    else if (event->event_type == EVENT_TYPE_FOCUS_LOST)
        keyboard_focus_lost++;
    return false;
}

static void test_accessibility_keyboard_focus_and_activation(void) {
    init_test_environment();
    aroma_ui_set_focused_node(NULL);

    AromaNode *root = __create_node(
        NODE_TYPE_ROOT, NULL, aroma_widget_alloc(sizeof(AromaRect)));
    assert(root != NULL);
    AromaNode *button = __add_child_node(
        NODE_TYPE_WIDGET, root, aroma_widget_alloc(sizeof(AromaRect)));
    AromaNode *touch_control = __add_child_node(
        NODE_TYPE_WIDGET, root, aroma_widget_alloc(sizeof(AromaRect)));
    assert(button != NULL && touch_control != NULL);

    AromaRect *button_rect = aroma_node_get_rect(button);
    button_rect->width = 80;
    button_rect->height = 40;
    AromaRect *touch_rect = aroma_node_get_rect(touch_control);
    touch_rect->x = 100;
    touch_rect->width = 80;
    touch_rect->height = 40;

    aroma_event_set_root(root);
    assert(aroma_event_subscribe(button->node_id, EVENT_TYPE_MOUSE_CLICK,
                                 keyboard_mouse_action, NULL, 0));
    assert(aroma_event_subscribe(touch_control->node_id, EVENT_TYPE_TOUCH_UP,
                                 keyboard_touch_action, NULL, 0));
    assert(aroma_event_subscribe(button->node_id, EVENT_TYPE_FOCUS_GAINED,
                                 keyboard_focus_observer, NULL, 0));
    assert(aroma_event_subscribe(button->node_id, EVENT_TYPE_FOCUS_LOST,
                                 keyboard_focus_observer, NULL, 0));
    assert(aroma_event_subscribe(touch_control->node_id,
                                 EVENT_TYPE_FOCUS_GAINED,
                                 keyboard_focus_observer, NULL, 0));
    assert(aroma_event_subscribe(touch_control->node_id,
                                 EVENT_TYPE_FOCUS_LOST,
                                 keyboard_focus_observer, NULL, 0));

    keyboard_mouse_activations = 0;
    keyboard_touch_activations = 0;
    keyboard_focus_gained = 0;
    keyboard_focus_lost = 0;

    aroma_node_set_accessibility_role(button, AROMA_ACCESSIBILITY_ROLE_BUTTON);
    aroma_node_set_accessibility_label(button, "Pay now");
    aroma_node_set_accessibility_hint(button, "Confirms the payment");
    aroma_node_set_accessibility_value(button, "10.00 USD");
    aroma_node_set_accessibility_description(button, "Payment action");
    aroma_node_set_accessibility_placeholder(button, "Optional");
    aroma_node_set_accessibility_state(button,
                                       AROMA_ACCESSIBILITY_STATE_SELECTED,
                                       true);
    aroma_node_set_accessibility_flags(
        button, AROMA_ACCESSIBILITY_FLAG_REQUIRED, true);
    aroma_node_set_accessibility_orientation(
        button, AROMA_ACCESSIBILITY_ORIENTATION_VERTICAL);
    aroma_node_set_accessibility_tab_index(button, 2);
    aroma_node_set_accessibility_tab_index(touch_control, 1);
    aroma_node_set_accessibility_relations(
        button, touch_control->node_id, touch_control->node_id,
        touch_control->node_id, touch_control->node_id);
    assert(aroma_node_set_accessibility_range(button, 0, 100, 50, 5));
    assert(!aroma_node_set_accessibility_range(button, 0, 100, 101, 5));
    accessibility_action_count = 0;
    aroma_node_set_accessibility_action_handler(
        button, accessibility_action_handler, &accessibility_action_count);
    AromaAccessibilityInfo info;
    assert(aroma_node_get_accessibility_info(button, &info));
    assert(info.role == AROMA_ACCESSIBILITY_ROLE_BUTTON);
    assert(strcmp(info.label, "Pay now") == 0);
    assert(strcmp(info.description, "Payment action") == 0);
    assert(strcmp(info.hint, "Confirms the payment") == 0);
    assert(strcmp(info.value, "10.00 USD") == 0);
    assert(strcmp(info.placeholder, "Optional") == 0);
    assert(info.state & AROMA_ACCESSIBILITY_STATE_SELECTED);
    assert(info.flags & AROMA_ACCESSIBILITY_FLAG_REQUIRED);
    assert(info.orientation == AROMA_ACCESSIBILITY_ORIENTATION_VERTICAL);
    assert(info.tab_index == 2);
    assert(info.value_range_valid && info.range_min == 0 &&
           info.range_max == 100 && info.range_value == 50 &&
           info.range_step == 5);
    assert(info.labelled_by == touch_control->node_id &&
           info.described_by == touch_control->node_id &&
           info.controls == touch_control->node_id &&
           info.owns == touch_control->node_id);
    assert(aroma_node_perform_accessibility_action(
        button, AROMA_ACCESSIBILITY_ACTION_INCREMENT, NULL));
    assert(accessibility_action_count == 1);
    aroma_accessibility_set_announcement_handler(
        accessibility_announcement_handler, NULL);
    assert(aroma_accessibility_announce(
        "Payment completed", AROMA_ACCESSIBILITY_LIVE_POLITE));
    assert(strcmp(accessibility_announcement, "Payment completed") == 0);
    assert(accessibility_announcement_politeness ==
           AROMA_ACCESSIBILITY_LIVE_POLITE);
    aroma_accessibility_set_announcement_handler(NULL, NULL);
    assert(aroma_node_is_accessibility_focusable(button));
    assert(aroma_node_is_accessibility_focusable(touch_control));

    char utf8_label[AROMA_ACCESSIBILITY_LABEL_MAX + 2];
    memset(utf8_label, 'x', sizeof(utf8_label));
    utf8_label[AROMA_ACCESSIBILITY_LABEL_MAX - 2] = (char)0xE2;
    utf8_label[AROMA_ACCESSIBILITY_LABEL_MAX - 1] = (char)0x82;
    utf8_label[AROMA_ACCESSIBILITY_LABEL_MAX] = (char)0xAC;
    utf8_label[AROMA_ACCESSIBILITY_LABEL_MAX + 1] = '\0';
    aroma_node_set_accessibility_label(button, utf8_label);
    assert(aroma_node_get_accessibility_info(button, &info));
    assert(strlen(info.label) == AROMA_ACCESSIBILITY_LABEL_MAX - 2);

    AromaEvent *event = aroma_event_create_key(EVENT_TYPE_KEY_PRESS,
                                                root->node_id, 9, 0);
    assert(event != NULL && aroma_event_queue(event));
    aroma_event_process_queue();
    assert(aroma_ui_get_focused_node() == touch_control);
    assert(keyboard_focus_gained == 1);

    event = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, root->node_id, 10, 0);
    assert(event != NULL && aroma_event_queue(event));
    aroma_event_process_queue();
    assert(keyboard_touch_activations == 1);

    event = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, root->node_id, 9, 0);
    assert(event != NULL && aroma_event_queue(event));
    aroma_event_process_queue();
    assert(aroma_ui_get_focused_node() == button);
    assert(keyboard_focus_lost == 1 && keyboard_focus_gained == 2);
    assert(aroma_node_get_accessibility_info(button, &info));
    assert(info.state & AROMA_ACCESSIBILITY_STATE_FOCUSED);

    event = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, root->node_id, 10, 0);
    assert(event != NULL && aroma_event_queue(event));
    aroma_event_process_queue();
    assert(keyboard_mouse_activations == 1);

    event = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, root->node_id, 9,
                                   AROMA_KEY_MOD_SHIFT);
    assert(event != NULL && aroma_event_queue(event));
    aroma_event_process_queue();
    assert(aroma_ui_get_focused_node() == touch_control);
    assert(keyboard_focus_lost == 2 && keyboard_focus_gained == 3);

    aroma_node_set_accessibility_state(
        touch_control, AROMA_ACCESSIBILITY_STATE_DISABLED, true);
    assert(aroma_ui_get_focused_node() == NULL);
    event = aroma_event_create_key(EVENT_TYPE_KEY_PRESS, root->node_id, 9, 0);
    assert(event != NULL && aroma_event_queue(event));
    aroma_event_process_queue();
    assert(aroma_ui_get_focused_node() == button);

    __destroy_node(root);
    assert(aroma_ui_get_focused_node() == NULL);
    cleanup_test_environment();
    tests_passed++;
}

void run_event_tests(int* passed, int* failed) {
    set_minimum_log_level(DEBUG_LEVEL_CRITICAL);
    tests_passed = 0;
    tests_failed = 0;

    printf("=== Aroma Event System Tests ===\n");

    LOG_PERFORMANCE(NULL);
    test_event_system_init_shutdown();
    LOG_PERFORMANCE("test_event_system_init_shutdown");

    LOG_PERFORMANCE(NULL);
    test_event_creation_and_destruction();
    LOG_PERFORMANCE("test_event_creation_and_destruction");

    LOG_PERFORMANCE(NULL);
    test_event_subscription_and_dispatch();
    LOG_PERFORMANCE("test_event_subscription_and_dispatch");

    LOG_PERFORMANCE(NULL);
    test_event_bubbling();
    LOG_PERFORMANCE("test_event_bubbling");

    LOG_PERFORMANCE(NULL);
    test_event_consumption_stops_bubbling();
    LOG_PERFORMANCE("test_event_consumption_stops_bubbling");

    LOG_PERFORMANCE(NULL);
    test_event_queue_processing();
    LOG_PERFORMANCE("test_event_queue_processing");

    LOG_PERFORMANCE(NULL);
    test_unsubscribe_listener();
    LOG_PERFORMANCE("test_unsubscribe_listener");

    LOG_PERFORMANCE(NULL);
    test_hit_test_panel_overlap_steals_button();
    LOG_PERFORMANCE("test_hit_test_panel_overlap_steals_button");

    LOG_PERFORMANCE(NULL);
    test_hit_test_hidden_subtree_pruned();
    LOG_PERFORMANCE("test_hit_test_hidden_subtree_pruned");

    LOG_PERFORMANCE(NULL);
    test_hit_test_container_yields_to_child();
    LOG_PERFORMANCE("test_hit_test_container_yields_to_child");

    LOG_PERFORMANCE(NULL);
    test_hit_test_higher_z_wins();
    LOG_PERFORMANCE("test_hit_test_higher_z_wins");

    LOG_PERFORMANCE(NULL);
    test_invalid_event_parameters();
    LOG_PERFORMANCE("test_invalid_event_parameters");

    LOG_PERFORMANCE(NULL);
    test_keyboard_shortcuts();
    LOG_PERFORMANCE("test_keyboard_shortcuts");

    LOG_PERFORMANCE(NULL);
    test_accessibility_keyboard_focus_and_activation();
    LOG_PERFORMANCE("test_accessibility_keyboard_focus_and_activation");

    printf("\nAroma Event System: %d passed, %d failed\n\n",
           tests_passed, tests_failed);

    if (passed) *passed = tests_passed;
    if (failed) *failed = tests_failed;
}
