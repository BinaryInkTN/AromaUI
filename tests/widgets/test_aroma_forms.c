




















#include "test_aroma_forms.h"
#include "widgets/aroma_textbox.h"
#include "widgets/aroma_dropdown.h"
#include "widgets/aroma_container.h"
#include "widgets/aroma_button.h"
#include "widgets/aroma_checkbox.h"
#include "widgets/aroma_switch.h"
#include "widgets/aroma_slider.h"
#include "widgets/aroma_progressbar.h"
#include "aroma_node.h"
#include "aroma_slab_alloc.h"
#include "aroma_ui.h"

#include <stdio.h>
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
    return __create_node(NODE_TYPE_ROOT, NULL, w);
}

static void test_textbox(void)
{
    __node_system_init();
    AromaNode *root = make_root();

    CHECK(aroma_textbox_create(NULL, 0, 0, 200, 40) == NULL,
          "textbox rejects NULL parent");

    AromaNode *tb = aroma_textbox_create(root, 10, 10, 200, 40);
    CHECK(tb != NULL, "textbox created");
    AromaNode *tb2 = aroma_textbox_create(root, 10, 60, 200, 40);
    CHECK(tb2 != NULL, "second textbox created");
    if (!tb)
    {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    CHECK(strcmp(aroma_textbox_get_text(tb), "") == 0,
          "textbox starts empty");
    CHECK(strcmp(aroma_textbox_get_text(NULL), "") == 0,
          "textbox get NULL-safe");

    aroma_textbox_set_text(tb, "Hello");
    CHECK(strcmp(aroma_textbox_get_text(tb), "Hello") == 0,
          "textbox text roundtrips");
    AromaAccessibilityInfo info;
    CHECK(aroma_node_get_accessibility_info(tb, &info) &&
              info.role == AROMA_ACCESSIBILITY_ROLE_TEXT_FIELD &&
              strcmp(info.value, "Hello") == 0,
          "textbox exposes text semantics");
    aroma_textbox_set_text(tb, NULL);
    CHECK(strcmp(aroma_textbox_get_text(tb), "Hello") == 0,
          "textbox NULL set keeps text");
    aroma_textbox_set_text(NULL, "x");

    aroma_textbox_set_placeholder(tb, "Type here");
    aroma_textbox_set_placeholder(tb, NULL);
    aroma_textbox_set_focused(tb, true);
    aroma_textbox_set_focused(tb2, true);
    CHECK(!aroma_textbox_is_focused(tb) &&
              aroma_textbox_is_focused(tb2),
          "only one textbox stays focused");
    aroma_textbox_set_focused(tb2, false);
    aroma_textbox_set_focused(NULL, true);
    aroma_ui_set_focused_node(tb);
    aroma_ui_set_focused_node(tb2);
    CHECK(!aroma_textbox_is_focused(tb) &&
              aroma_textbox_is_focused(tb2),
          "central focus manager updates textbox state");
    aroma_ui_set_focused_node(NULL);
    CHECK(!aroma_textbox_is_focused(tb2),
          "clearing central focus blurs textbox");
    aroma_textbox_set_font(tb, NULL);
    aroma_textbox_set_on_text_changed(tb, NULL, NULL);
    aroma_textbox_set_on_focus_changed(tb, NULL, NULL);

    aroma_textbox_destroy(NULL);
    aroma_textbox_destroy(tb);
    aroma_textbox_destroy(tb2);
    __destroy_node(root);
    __node_system_destroy();
}

static void test_dropdown(void)
{
    __node_system_init();
    AromaNode *root = make_root();

    CHECK(aroma_dropdown_create(NULL, 0, 0, 200, 40) == NULL,
          "dropdown rejects NULL parent");

    AromaNode *dd = aroma_dropdown_create(root, 10, 10, 200, 40);
    CHECK(dd != NULL, "dropdown created");
    if (!dd)
    {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }
    aroma_dropdown_add_option(dd, "Red");
    aroma_dropdown_add_option(dd, "Green");
    aroma_dropdown_add_option(dd, "Blue");
    aroma_dropdown_add_option(dd, NULL);
    aroma_dropdown_add_option(NULL, "x");
    CHECK(1, "dropdown options added safely");
    AromaAccessibilityInfo info;
    CHECK(aroma_node_get_accessibility_info(dd, &info) &&
              info.role == AROMA_ACCESSIBILITY_ROLE_COMBO_BOX &&
              strcmp(info.value, "Red") == 0,
          "dropdown exposes selection semantics");

    aroma_dropdown_set_on_change(dd, NULL, NULL);
    aroma_dropdown_set_font(dd, NULL);
    aroma_dropdown_set_text_color(dd, 0xFF000000);

    AromaDropdown *priv = (AromaDropdown *)dd->node_widget_ptr;
    CHECK(priv != NULL, "dropdown exposes state");
    CHECK(priv->max_visible_rows == AROMA_DROPDOWN_DEFAULT_MAX_ROWS &&
              priv->scroll_offset == 0,
          "list capped at 6 rows by default, unscrolled");
    aroma_dropdown_set_max_visible_rows(dd, 2);
    CHECK(priv->max_visible_rows == 2, "row cap configurable");
    aroma_dropdown_set_max_visible_rows(dd, 0);
    CHECK(priv->max_visible_rows == 0, "row cap removable");
    aroma_dropdown_set_max_visible_rows(NULL, 3);


    aroma_dropdown_destroy(dd);
    aroma_dropdown_destroy(NULL);

    __destroy_node(root);
    __node_system_destroy();
}

static void test_builtin_accessibility_semantics(void)
{
    __node_system_init();
    AromaNode *root = make_root();
    AromaNode *button = aroma_button_create(root, "Continue", 0, 0, 120, 40);
    AromaNode *checkbox = aroma_checkbox_create(root, "Remember", 0, 50, 180, 32);
    AromaNode *toggle = aroma_switch_create(root, 0, 90, 52, 28, true);
    AromaNode *slider = aroma_slider_create(root, 0, 130, 180, 32, 0, 10, 5);
    AromaNode *progress = aroma_progressbar_create(
        root, 0, 170, 180, 8, PROGRESS_TYPE_DETERMINATE);
    CHECK(button && checkbox && toggle && slider && progress,
          "accessible controls created");

    AromaAccessibilityInfo info;
    CHECK(aroma_node_get_accessibility_info(button, &info) &&
              info.role == AROMA_ACCESSIBILITY_ROLE_BUTTON &&
              strcmp(info.label, "Continue") == 0,
          "button exposes role and label");
    CHECK(aroma_node_get_accessibility_info(checkbox, &info) &&
              info.role == AROMA_ACCESSIBILITY_ROLE_CHECKBOX &&
              strcmp(info.label, "Remember") == 0,
          "checkbox exposes role and label");
    CHECK(aroma_node_get_accessibility_info(toggle, &info) &&
              info.role == AROMA_ACCESSIBILITY_ROLE_SWITCH &&
              (info.state & AROMA_ACCESSIBILITY_STATE_CHECKED),
          "switch exposes checked state");
    CHECK(aroma_node_get_accessibility_info(slider, &info) &&
              info.role == AROMA_ACCESSIBILITY_ROLE_SLIDER &&
              info.value_range_valid && info.range_value == 5,
          "slider exposes range value");
    CHECK(aroma_node_get_accessibility_info(progress, &info) &&
              info.role == AROMA_ACCESSIBILITY_ROLE_PROGRESS,
          "progress exposes role");

    aroma_checkbox_set_checked(checkbox, true);
    aroma_switch_set_state(toggle, false);
    aroma_slider_set_value(slider, 8);
    CHECK(aroma_node_get_accessibility_info(checkbox, &info) &&
              (info.state & AROMA_ACCESSIBILITY_STATE_CHECKED),
          "checkbox state stays synchronized");
    CHECK(aroma_node_get_accessibility_info(toggle, &info) &&
              !(info.state & AROMA_ACCESSIBILITY_STATE_CHECKED),
          "switch state stays synchronized");
    CHECK(aroma_node_get_accessibility_info(slider, &info) &&
              info.range_value == 8,
          "slider value stays synchronized");

    __destroy_node(root);
    __node_system_destroy();
}

static void test_scrolled_textbox_bounds(void)
{
    __node_system_init();
    AromaNode *root = make_root();
    AromaNode *viewport = aroma_container_create(root, 0, 0, 200, 100);
    CHECK(viewport != NULL, "scroll viewport created");
    if (!viewport)
    {
        __destroy_node(root);
        __node_system_destroy();
        return;
    }

    aroma_container_set_scrollable(viewport, true);
    aroma_container_set_content_size(viewport, 200, 500);
    aroma_container_set_scroll(viewport, 0, 0);
    AromaNode *field = aroma_textbox_create(viewport, 20, 90, 140, 40);
    CHECK(field != NULL, "textbox created in scroll viewport");
    if (field)
    {
        AromaRect *raw_bounds = aroma_node_get_rect(field);
        int scroll_y = 0;
        aroma_node_set_accessibility_focusable(field, true);
        aroma_ui_set_focused_node(field);
        aroma_container_get_effective_scroll(viewport, NULL, &scroll_y);
        AromaAccessibilityInfo info;
        bool got_info = aroma_node_get_accessibility_info(field, &info);
        CHECK(got_info &&
                  raw_bounds && scroll_y >= 30 &&
                  (info.state & AROMA_ACCESSIBILITY_STATE_FOCUSED) &&
                  info.bounds.y == raw_bounds->y - scroll_y &&
                  info.bounds.y + info.bounds.height <= 100,
              "focusing textbox scrolls it into view");

        int first_render_y = got_info ? info.bounds.y : 0;
        aroma_container_set_scroll(viewport, 0, scroll_y + 25);
        aroma_container_get_effective_scroll(viewport, NULL, &scroll_y);
        got_info = aroma_node_get_accessibility_info(field, &info);
        CHECK(got_info &&
                  info.bounds.y == raw_bounds->y - scroll_y &&
                  info.bounds.y == first_render_y - 25,
              "focused textbox follows further scrolling");
        aroma_ui_set_focused_node(NULL);
    }

    __destroy_node(root);
    __node_system_destroy();
}

void run_forms_tests(int *passed, int *failed)
{
    s_passed = 0;
    s_failed = 0;
    printf("=== Aroma Forms Tests ===\n");
    test_textbox();
    test_dropdown();
    test_builtin_accessibility_semantics();
    test_scrolled_textbox_bounds();
    printf("Aroma Forms: %d passed, %d failed\n", s_passed, s_failed);
    *passed = s_passed;
    *failed = s_failed;
}
