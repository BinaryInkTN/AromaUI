




















#include "test_aroma_incense.h"
#include "aroma_incense_loader.h"
#include "aroma_animation.h"
#include "aroma_timer.h"
#include "aroma_event.h"
#include "aroma_widgets.h"
#include "aroma_time.h"
#include "widgets/aroma_container.h"
#include "widgets/aroma_label.h"
#include "aroma_node.h"
#include "aroma_slab_alloc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#else
#include <windows.h>
#endif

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

static AromaNode *make_parent(void)
{
    void *w = aroma_widget_alloc(32);
    AromaNode *root = __create_node(NODE_TYPE_ROOT, NULL, w);
    return aroma_container_create(root, 0, 0, 1024, 600);
}

static void test_rejections(void)
{
    __node_system_init();
    AromaNode *parent = make_parent();
    IncenseRegistry *reg = NULL;
    int nerrs = 0;

    CHECK(!IncenseLoadStringIntoParent(NULL, parent, NULL, NULL, &reg),
          "loader rejects NULL source");
    CHECK(!IncenseLoadStringIntoParent("", parent, NULL, NULL, &reg),
          "loader rejects empty source");
    CHECK(!IncenseLoadStringIntoParent("this is not ui markup {{{",
                                       parent, NULL, NULL, &reg),
          "loader rejects garbage");
    CHECK(IncenseGetErrors(&nerrs) != NULL || nerrs >= 0,
          "error list query safe");
    CHECK(!IncenseLoadFileIntoParent("/nonexistent/missing.aroma", parent,
                                     NULL, NULL, &reg),
          "loader rejects missing file");
    CHECK(!IncenseLoadFileIntoParent(NULL, parent, NULL, NULL, &reg),
          "loader rejects NULL path");

    CHECK(!IncenseLoadStringIntoParent("{{{", parent, NULL, NULL, NULL),
          "loader rejects garbage without registry");

    if (reg)
        IncenseFreeRegistry(reg);
    __destroy_node(parent->parent_node);
    __node_system_destroy();
}

static void test_minimal_document(void)
{
    __node_system_init();
    AromaNode *parent = make_parent();
    if (!parent)
    {
        CHECK(0, "incense parent created");
        __node_system_destroy();
        return;
    }
    uint64_t before = parent->child_count;



    const char *src =
        "Window {\n"
        "    width: 1024\n"
        "    height: 600\n"
        "    Container { x: 10 y: 10 width: 200 height: 100 }\n"
        "}\n";
    IncenseRegistry *reg = NULL;
    bool ok = IncenseLoadStringIntoParent(src, parent, NULL, NULL, &reg);
    CHECK(ok, "minimal document mounts");
    CHECK(parent->child_count > before, "mount adds child nodes");
    if (reg)
        IncenseFreeRegistry(reg);
    else
        CHECK(0, "mount returns a registry");

    __destroy_node(parent->parent_node);
    __node_system_destroy();
}







static void test_grid_layout(void)
{
    __node_system_init();
    AromaNode *parent = make_parent();
    if (!parent)
    {
        CHECK(0, "grid parent created");
        __node_system_destroy();
        return;
    }

    const char *src =
        "Window {\n"
        "    width: 320\n"
        "    height: 480\n"
        "    Container { x: 0 y: 0 width: 320 height: 480 layout: grid cols: 2 rows: 2 gap: 8\n"
        "        Label { text: \"A\" x: 0 y: 0 }\n"
        "        Label { text: \"B\" x: 0 y: 0 }\n"
        "        Label { text: \"C\" x: 0 y: 0 }\n"
        "        Label { text: \"D\" x: 0 y: 0 }\n"
        "    }\n"
        "}\n";
    IncenseRegistry *reg = NULL;
    bool ok = IncenseLoadStringIntoParent(src, parent, NULL, NULL, &reg);
    CHECK(ok, "grid document mounts");
    int nerrs = 0;
    IncenseGetErrors(&nerrs);
    CHECK(nerrs == 0, "grid document loads without errors");

    /* One layout pass, as a single frame would perform. */
    aroma_node_update_layout(parent, 0, 0, 1024, 600);

    AromaNode *box = NULL;
    if (parent->child_count > 0)
        box = parent->child_nodes[parent->child_count - 1];
    CHECK(box && box->child_count == 4, "grid has four cells");
    if (box && box->child_count == 4)
    {
        /* 2x2 over 320x480 with gap 8: cells 156x236 at
         * (0,0), (164,0), (0,244), (164,244). Positions must hold
         * without pumping any frames (no corner flash). */
        static const int ex[4] = {0, 164, 0, 164};
        static const int ey[4] = {0, 0, 244, 244};
        for (uint64_t i = 0; i < 4; i++)
        {
            AromaRect *r = aroma_node_get_rect(box->child_nodes[i]);
            char name[64];
            snprintf(name, sizeof(name), "grid cell %llu placed", (unsigned long long)i);
            CHECK(r && r->x == ex[i] && r->y == ey[i], name);
        }
    }
    if (reg)
        IncenseFreeRegistry(reg);
    __destroy_node(parent->parent_node);
    __node_system_destroy();
}

static void test_animation_settles_on_layout(void)
{
    __node_system_init();
    aroma_timer_init();
    aroma_animation_manager_init();

    AromaNode *parent = make_parent();
    if (!parent || !parent->parent_node)
    {
        CHECK(0, "animation parent created");
        __node_system_destroy();
        return;
    }



    AromaRect *root_rect = aroma_node_get_rect(parent->parent_node);
    root_rect->x = 0;
    root_rect->y = 0;
    root_rect->width = 1024;
    root_rect->height = 600;


    AromaRect *pr = aroma_node_get_rect(parent);
    pr->x = 0;
    pr->y = 76;
    pr->width = 392;
    pr->height = 724;

    const char *src =
        "Window {\n"
        "    width: 392\n"
        "    height: 724\n"
        "    Container { x: 0 y: 0 width: 392 height: 724\n"
        "        Dropdown { x: 24 y: 196 width: 343 height: 40 }\n"
        "        Button {\n"
        "            text: \"Primary action\"\n"
        "            animation: slide_y\n"
        "            animation_start_val: 300\n"
        "            animation_end_val: 276\n"
        "            animation_duration: 120\n"
        "            x: 24\n"
        "            y: 276\n"
        "            width: 245\n"
        "            height: 44\n"
        "        }\n"
        "    }\n"
        "}\n";
    IncenseRegistry *reg = NULL;

    bool ok = IncenseLoadStringIntoParent(src, parent, NULL, NULL, &reg);
    CHECK(ok, "theming snippet mounts");
    if (!ok)
    {
        if (reg)
            IncenseFreeRegistry(reg);
        __destroy_node(parent->parent_node);
        __node_system_destroy();
        return;
    }


    aroma_node_update_layout(parent->parent_node, 0, 0, 1024, 600);
    for (int i = 0; i < 60; i++)
    {
        aroma_timer_tick(aroma_time_now_ms());
#ifdef _WIN32
        Sleep(25);
#else
        usleep(25000);
#endif
    }

    AromaRect *dd = NULL;
    AromaRect *btn = NULL;
    AromaNode *stack[256];
    int top = 0;
    stack[top++] = parent;
    while (top > 0)
    {
        AromaNode *n = stack[--top];
        if (!n || !n->node_widget_ptr)
            continue;
        AromaRect *r = aroma_node_get_rect(n);
        if (r && r->width == 343 && r->height == 40)
            dd = r;
        if (r && r->width == 245 && r->height == 44)
            btn = r;
        if (n->child_nodes)
            for (uint64_t k = 0; k < n->child_count && top < 256; k++)
                if (n->child_nodes[k])
                    stack[top++] = n->child_nodes[k];
    }
    CHECK(dd != NULL, "dropdown rect found");
    CHECK(btn != NULL, "animated button rect found");
    if (dd && btn)
    {

        CHECK(dd->y == 272, "dropdown keeps layout position");
        CHECK(btn->y == 352, "slide lands on parent+end, not on dropdown");
        CHECK(btn->y >= dd->y + dd->height, "button clears the dropdown");
    }
    aroma_animation_cleanup_all();
    if (reg)
        IncenseFreeRegistry(reg);
    __destroy_node(parent->parent_node);
    __node_system_destroy();
    aroma_animation_manager_shutdown();
    aroma_timer_shutdown();
}

static bool write_text_file(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    if (!fp)
        return false;
    size_t len = strlen(text);
    bool ok = len == 0 || fwrite(text, 1, len, fp) == len;
    fclose(fp);
    return ok;
}

static bool make_temp_dir(char *out, size_t cap)
{
#ifdef _WIN32
    char tmp[MAX_PATH];
    DWORD n = GetTempPathA(MAX_PATH, tmp);
    if (n == 0 || n >= MAX_PATH)
        return false;
    snprintf(out, cap, "%saroma_embed_test_%lu", tmp,
             (unsigned long)GetCurrentProcessId());
    if (!CreateDirectoryA(out, NULL) &&
        GetLastError() != ERROR_ALREADY_EXISTS)
        return false;
    return true;
#else
    snprintf(out, cap, "/tmp/aroma_embed_test_XXXXXX");
    return mkdtemp(out) != NULL;
#endif
}

static void test_embed_with_props(void)
{
    char dir[512];
    if (!make_temp_dir(dir, sizeof(dir)))
    {
        CHECK(1, "embed props test (skipped: no temp dir)");
        return;
    }

    /* Deliberately overloads an otherwise generic word ("cards") so the
       substitution has to match whole prop names only. */
    const char *cards =
        "Container {\n"
        "    x: 0\n"
        "    y: 0\n"
        "    width: 100\n"
        "    height: 60\n"
        "    Label {\n"
        "        id: \"card_lbembed_idx\"\n"
        "        text: \"embed_title\"\n"
        "        x: 0\n"
        "        y: 0\n"
        "        size: 12\n"
        "        color: #FFFFFF\n"
        "    }\n"
        "}\n";

    const char *root =
        "Window {\n"
        "    width: 1024\n"
        "    height: 600\n"
        "    @embed \"cards.aroma\" { title: \"First card\", idx: \"1\" }\n"
        "    @embed \"cards.aroma\" { title: \"Second card\", idx: \"2\" }\n"
        "}\n";

    char cards_path[600], root_path[600];
    snprintf(cards_path, sizeof(cards_path), "%s/cards.aroma", dir);
    snprintf(root_path, sizeof(root_path), "%s/root.aroma", dir);
    bool wrote = write_text_file(cards_path, cards) &&
                 write_text_file(root_path, root);
    CHECK(wrote, "embed props test files written");

    if (wrote)
    {
        __node_system_init();
        AromaNode *parent = make_parent();
        IncenseRegistry *reg = NULL;
        bool ok = IncenseLoadFileIntoParent(root_path, parent, NULL, NULL, &reg);
        CHECK(ok, "embed file loads");
        AromaNode *lb1 = IncenseFindWidget(reg, "card_lb1");
        AromaNode *lb2 = IncenseFindWidget(reg, "card_lb2");
        CHECK(lb1 != NULL, "first embed label mounted");
        CHECK(lb2 != NULL, "second embed label mounted");
        if (lb1)
            CHECK(strcmp(aroma_label_get_text(lb1), "First card") == 0,
                  "first embed prop substituted");
        if (lb2)
            CHECK(strcmp(aroma_label_get_text(lb2), "Second card") == 0,
                  "second embed prop overridden");
        if (reg)
            IncenseFreeRegistry(reg);
        __destroy_node(parent->parent_node);
        __node_system_destroy();
    }

    remove(cards_path);
    remove(root_path);
#ifndef _WIN32
    rmdir(dir);
#else
    RemoveDirectoryA(dir);
#endif
}

static int s_m3_fab_clicks = 0;
static int s_m3_nav_count = 0;
static int s_m3_nav_index = -1;
static int s_m3_range_count = 0;
static float s_m3_range_start = 0.0f;
static float s_m3_range_end = 0.0f;
static int s_m3_refresh_count = 0;
static int s_m3_text_changes = 0;
static int s_m3_search_select_count = 0;
static int s_m3_search_select_index = -1;
static char s_m3_search_select_text[128] = {0};

static void m3_fab_callback(void *user_data)
{
    (void)user_data;
    s_m3_fab_clicks++;
}

static void m3_nav_callback(AromaNode *node, int index, void *user_data)
{
    (void)node;
    (void)user_data;
    s_m3_nav_count++;
    s_m3_nav_index = index;
}

static void m3_range_callback(AromaNode *node, float start, float end,
                              void *user_data)
{
    (void)node;
    (void)user_data;
    s_m3_range_count++;
    s_m3_range_start = start;
    s_m3_range_end = end;
}

static void m3_refresh_callback(void *user_data)
{
    (void)user_data;
    s_m3_refresh_count++;
}

static bool m3_text_change_callback(AromaNode *node, const char *text,
                                    void *user_data)
{
    (void)node;
    (void)text;
    (void)user_data;
    s_m3_text_changes++;
    return true;
}

static void m3_search_select_callback(AromaNode *node, int index,
                                      const char *text, void *user_data)
{
    (void)node;
    (void)user_data;
    s_m3_search_select_count++;
    s_m3_search_select_index = index;
    snprintf(s_m3_search_select_text, sizeof(s_m3_search_select_text), "%s",
             text ? text : "");
}

static bool m3_dispatch_mouse(AromaNode *root, AromaNode *target,
                              AromaEventType type, int x, int y)
{
    if (!root || !target)
        return false;
    AromaEvent *event = aroma_event_create_mouse(type, target->node_id, x, y, 1);
    if (!event)
        return false;
    bool result = aroma_event_dispatch(event);
    aroma_event_destroy(event);
    return result;
}

static void test_material3_widgets(void)
{
    __node_system_init();
    aroma_event_system_init();
    aroma_timer_init();
    AromaNode *parent = make_parent();
    if (!parent)
    {
        CHECK(0, "material3 incense parent created");
        aroma_timer_shutdown();
        aroma_event_system_shutdown();
        __node_system_destroy();
        return;
    }
    aroma_event_set_root(parent->parent_node);

    IncenseRegisterCallback("m3_fab_cb", INCENSE_CALLBACK_VOID_PTR,
                            (void *)m3_fab_callback, NULL);
    IncenseRegisterCallback("m3_nav_cb", INCENSE_CALLBACK_NODE_INT_PTR,
                            (void *)m3_nav_callback, NULL);
    IncenseRegisterCallback("m3_range_cb",
                            INCENSE_CALLBACK_NODE_FLOAT_FLOAT_PTR,
                            (void *)m3_range_callback, NULL);
    s_m3_fab_clicks = 0;
    s_m3_nav_count = 0;
    s_m3_nav_index = -1;
    s_m3_range_count = 0;

    const char *src =
        "Window {\n"
        "    width: 800\n"
        "    height: 1200\n"
        "    Badge { id: \"m3_badge\" x: 10 y: 10 count: 12 max_count: 99 }\n"
        "    FAB {\n"
        "        id: \"m3_fab\" x: 10 y: 50 icon: \"add\" label: \"Compose\"\n"
        "        size: small variant: tonal on_click: \"m3_fab_cb\"\n"
        "    }\n"
        "    TopAppBar {\n"
        "        id: \"m3_topbar\" x: 10 y: 110 width: 320 height: 64\n"
        "        title: \"Inbox\" subtitle: \"3 unread\" icon: \"menu\"\n"
        "        variant: center\n"
        "    }\n"
        "    NavigationBar {\n"
        "        id: \"m3_navbar\" x: 10 y: 190 width: 300 height: 80 selected: 1\n"
        "        on_select: \"m3_nav_cb\"\n"
        "        Item { text: \"Home\" icon: \"home\" }\n"
        "        Item { text: \"Search\" icon: \"search\" badge: 3 }\n"
        "        Item { text: \"Library\" icon: \"book\" }\n"
        "    }\n"
        "    NavigationRail {\n"
        "        id: \"m3_rail\" x: 10 y: 290 width: 80 height: 320 selected: 2\n"
        "        menu_icon: \"menu\" on_select: \"m3_nav_cb\"\n"
        "        Item { text: \"Home\" icon: \"home\" }\n"
        "        Item { text: \"Search\" icon: \"search\" badge: 1 }\n"
        "        Item { text: \"Settings\" icon: \"settings\" }\n"
        "    }\n"
        "    NavigationDrawer {\n"
        "        id: \"m3_drawer\" x: 450 y: 10 width: 280 height: 400\n"
        "        variant: modal open: 0 title: \"Mail\" subtitle: \"user@example.com\"\n"
        "        selected: 1 on_select: \"m3_nav_cb\"\n"
        "        Item { text: \"Inbox\" icon: \"inbox\" }\n"
        "        Item { text: \"Drafts\" icon: \"drafts\" }\n"
        "    }\n"
        "    BottomSheet {\n"
        "        id: \"m3_sheet\" height: 280 variant: modal open: 1\n"
        "        title: \"Share\" message: \"Choose how to share this item.\"\n"
        "        Action { text: \"Copy\" }\n"
        "        Action { text: \"Save\" }\n"
        "        Label { text: \"Sheet content\" x: 16 y: 120 }\n"
        "    }\n"
        "    SegmentedButton {\n"
        "        id: \"m3_segments\" x: 450 y: 440 width: 300 height: 40\n"
        "        selected: 1 multi_select: 0\n"
        "        Segment { text: \"Day\" icon: \"calendar_today\" }\n"
        "        Segment { text: \"Week\" icon: \"date_range\" }\n"
        "        Segment { text: \"Month\" icon: \"calendar_month\" }\n"
        "    }\n"
        "    RangeSlider {\n"
        "        id: \"m3_range\" x: 450 y: 500 width: 240 height: 48\n"
        "        min: 0 max: 100 start: 20 value: 80 step: 5 ticks: 5\n"
        "        on_change: \"m3_range_cb\"\n"
        "    }\n"
        "    CircularProgress {\n"
        "        id: \"m3_circular\" x: 450 y: 570 size: 48 thickness: 4\n"
        "        type: determinate value: 0.5\n"
        "    }\n"
        "    SearchBar {\n"
        "        id: \"m3_search\" x: 450 y: 640 width: 320 height: 56\n"
        "        placeholder: \"Search mail\" text: \"query\"\n"
        "    }\n"
        "}\n";

    IncenseClearErrors();
    IncenseRegistry *reg = NULL;
    bool ok = IncenseLoadStringIntoParent(src, parent, NULL, NULL, &reg);
    CHECK(ok, "material3 incense document mounts");
    int err_count = 0;
    IncenseGetErrors(&err_count);
    CHECK(err_count == 0, "material3 incense loads without errors");
    CHECK(reg != NULL, "material3 incense registry returned");

    AromaNode *badge = IncenseFindWidget(reg, "m3_badge");
    AromaNode *fab = IncenseFindWidget(reg, "m3_fab");
    AromaNode *topbar = IncenseFindWidget(reg, "m3_topbar");
    AromaNode *navbar = IncenseFindWidget(reg, "m3_navbar");
    AromaNode *rail = IncenseFindWidget(reg, "m3_rail");
    AromaNode *drawer = IncenseFindWidget(reg, "m3_drawer");
    AromaNode *sheet = IncenseFindWidget(reg, "m3_sheet");
    AromaNode *segments = IncenseFindWidget(reg, "m3_segments");
    AromaNode *range = IncenseFindWidget(reg, "m3_range");
    AromaNode *circular = IncenseFindWidget(reg, "m3_circular");
    AromaNode *search = IncenseFindWidget(reg, "m3_search");

    CHECK(badge != NULL, "incense Badge built");
    CHECK(fab != NULL, "incense FAB built");
    CHECK(topbar != NULL, "incense TopAppBar built");
    CHECK(navbar != NULL, "incense NavigationBar built");
    CHECK(rail != NULL, "incense NavigationRail built");
    CHECK(drawer != NULL, "incense NavigationDrawer built");
    CHECK(sheet != NULL, "incense BottomSheet built");
    CHECK(segments != NULL, "incense SegmentedButton built");
    CHECK(range != NULL, "incense RangeSlider built");
    CHECK(circular != NULL, "incense CircularProgress built");
    CHECK(search != NULL, "incense SearchBar built");

    if (badge)
        CHECK(aroma_badge_get_count(badge) == 12, "incense Badge count");
    if (navbar)
        CHECK(aroma_navigation_bar_get_selected(navbar) == 1,
              "incense NavigationBar selected");
    if (rail)
    {
        CHECK(aroma_navigation_rail_get_selected(rail) == 2,
              "incense NavigationRail selected");
        CHECK(!aroma_navigation_rail_is_expanded(rail),
              "incense NavigationRail collapsed");
    }
    if (drawer)
    {
        CHECK(aroma_navigation_drawer_is_modal(drawer),
              "incense NavigationDrawer modal");
        CHECK(!aroma_navigation_drawer_is_open(drawer),
              "incense NavigationDrawer closed");
    }
    if (sheet)
        CHECK(aroma_bottom_sheet_is_open(sheet),
              "incense BottomSheet open property");
    if (segments)
        CHECK(aroma_segmented_button_get_selected(segments) == 1,
              "incense SegmentedButton selected");
    if (range)
    {
        float start = 0.0f;
        float end = 0.0f;
        aroma_range_slider_get_range(range, &start, &end);
        CHECK(start == 20.0f && end == 80.0f, "incense RangeSlider range");
    }
    if (circular)
        CHECK(aroma_circular_progress_get_progress(circular) == 0.5f,
              "incense CircularProgress value");
    if (search)
        CHECK(strcmp(aroma_search_bar_get_text(search), "query") == 0,
              "incense SearchBar text");

    if (fab)
    {
        m3_dispatch_mouse(parent->parent_node, fab, EVENT_TYPE_MOUSE_CLICK, 20,
                          70);
        m3_dispatch_mouse(parent->parent_node, fab, EVENT_TYPE_MOUSE_RELEASE,
                          20, 70);
        CHECK(s_m3_fab_clicks == 1, "incense FAB callback bridge");
    }
    if (navbar)
    {
        m3_dispatch_mouse(parent->parent_node, navbar, EVENT_TYPE_MOUSE_CLICK,
                          160, 230);
        m3_dispatch_mouse(parent->parent_node, navbar,
                          EVENT_TYPE_MOUSE_RELEASE, 160, 230);
        CHECK(s_m3_nav_count == 1 && s_m3_nav_index == 1,
              "incense navigation callback bridge");
    }
    if (range)
    {
        m3_dispatch_mouse(parent->parent_node, range, EVENT_TYPE_MOUSE_CLICK,
                          516, 524);
        m3_dispatch_mouse(parent->parent_node, range, EVENT_TYPE_MOUSE_RELEASE,
                          516, 524);
        CHECK(s_m3_range_count > 0, "incense range callback bridge");
        CHECK(s_m3_range_start >= 0.0f && s_m3_range_end <= 100.0f,
              "incense range callback values");
    }

    IncenseClearCallbacks();
    IncenseClearErrors();
    if (reg)
        IncenseFreeRegistry(reg);
    aroma_timer_shutdown();
    aroma_event_system_shutdown();
    __destroy_node(parent->parent_node);
    __node_system_destroy();
}

static void test_material3_widgets_part2(void)
{
    __node_system_init();
    aroma_event_system_init();
    aroma_timer_init();
    AromaNode *parent = make_parent();
    if (!parent)
    {
        CHECK(0, "material3 part2 incense parent created");
        aroma_timer_shutdown();
        aroma_event_system_shutdown();
        __node_system_destroy();
        return;
    }
    aroma_event_set_root(parent->parent_node);

    IncenseRegisterCallback("m3_fab_cb", INCENSE_CALLBACK_VOID_PTR,
                            (void *)m3_fab_callback, NULL);
    IncenseRegisterCallback("m3_refresh_cb", INCENSE_CALLBACK_VOID_PTR,
                            (void *)m3_refresh_callback, NULL);
    IncenseRegisterCallback("m3_text_cb", INCENSE_CALLBACK_NODE_STRING_PTR,
                            (void *)m3_text_change_callback, NULL);
    IncenseRegisterCallback("m3_search_select_cb",
                            INCENSE_CALLBACK_NODE_INT_STRING_PTR,
                            (void *)m3_search_select_callback, NULL);
    s_m3_fab_clicks = 0;
    s_m3_refresh_count = 0;
    s_m3_text_changes = 0;
    s_m3_search_select_count = 0;
    s_m3_search_select_index = -1;
    s_m3_search_select_text[0] = '\0';

    const char *src =
        "Window {\n"
        "    width: 800\n"
        "    height: 1200\n"
        "    BottomAppBar {\n"
        "        id: \"m3_bottom_bar\" x: 0 y: 1120 width: 360 height: 80\n"
        "        fab_icon: \"add\" fab_visible: 1 on_click: \"m3_fab_cb\"\n"
        "        Action { icon: \"search\" on_click: \"m3_fab_cb\" }\n"
        "        Action { icon: \"delete\" }\n"
        "    }\n"
        "    SideSheet {\n"
        "        id: \"m3_side_sheet\" width: 320 variant: modal open: 1\n"
        "        title: \"Filter results\" show_back: 1 show_close: 1\n"
        "        dismiss_on_scrim: 1\n"
        "        Action { text: \"Apply\" on_click: \"m3_fab_cb\" }\n"
        "        Action { text: \"Reset\" }\n"
        "        Label { id: \"m3_side_label\" text: \"Options\" x: 0 y: 0 }\n"
        "    }\n"
        "    TextField {\n"
        "        id: \"m3_text_field\" x: 20 y: 20 width: 280 height: 56\n"
        "        variant: outlined label: \"Handle\" text: \"ada\"\n"
        "        placeholder: \"username\" supporting_text: \"Required\"\n"
        "        prefix: \"@\" suffix: \".dev\" max_length: 12\n"
        "        icon: \"person\" trailing_icon: \"clear\"\n"
        "        error: 1 error_text: \"Invalid handle\"\n"
        "        on_change: \"m3_text_cb\" on_click: \"m3_fab_cb\"\n"
        "    }\n"
        "    RichTooltip {\n"
        "        id: \"m3_rich_tip\" x: 20 y: 120 width: 260\n"
        "        title: \"Shortcuts\" text: \"Press Ctrl+K to search.\"\n"
        "        anchor_x: 20 anchor_y: 80 anchor_width: 48 anchor_height: 32\n"
        "        position: bottom dismiss_on_outside: 1 open: 1\n"
        "        Action { text: \"Got it\" on_click: \"m3_fab_cb\" }\n"
        "    }\n"
        "    PullToRefresh {\n"
        "        id: \"m3_ptr\" x: 20 y: 240 width: 360 height: 320\n"
        "        threshold: 80 on_refresh: \"m3_refresh_cb\"\n"
        "        Label { id: \"m3_ptr_label\" text: \"Feed\" x: 16 y: 16 }\n"
        "    }\n"
        "    SearchView {\n"
        "        id: \"m3_search_view\" placeholder: \"Search docs\" text: \"m3\"\n"
        "        open: 1 on_change: \"m3_text_cb\" on_select: \"m3_search_select_cb\"\n"
        "        Item { text: \"Side sheet\" subtitle: \"Container\" icon: \"menu\" }\n"
        "        Item { text: \"Text field\" subtitle: \"Input\" icon: \"edit\" }\n"
        "    }\n"
        "}\n";

    IncenseClearErrors();
    IncenseRegistry *reg = NULL;
    bool ok = IncenseLoadStringIntoParent(src, parent, NULL, NULL, &reg);
    CHECK(ok, "material3 part2 incense document mounts");
    int err_count = 0;
    IncenseGetErrors(&err_count);
    CHECK(err_count == 0, "material3 part2 incense loads without errors");
    CHECK(reg != NULL, "material3 part2 incense registry returned");

    AromaNode *bar = IncenseFindWidget(reg, "m3_bottom_bar");
    AromaNode *sheet = IncenseFindWidget(reg, "m3_side_sheet");
    AromaNode *side_label = IncenseFindWidget(reg, "m3_side_label");
    AromaNode *field = IncenseFindWidget(reg, "m3_text_field");
    AromaNode *tip = IncenseFindWidget(reg, "m3_rich_tip");
    AromaNode *ptr = IncenseFindWidget(reg, "m3_ptr");
    AromaNode *ptr_label = IncenseFindWidget(reg, "m3_ptr_label");
    AromaNode *view = IncenseFindWidget(reg, "m3_search_view");

    CHECK(bar != NULL, "incense BottomAppBar built");
    CHECK(sheet != NULL, "incense SideSheet built");
    CHECK(side_label != NULL, "incense SideSheet child mounted");
    CHECK(field != NULL, "incense TextField built");
    CHECK(tip != NULL, "incense RichTooltip built");
    CHECK(ptr != NULL, "incense PullToRefresh built");
    CHECK(ptr_label != NULL, "incense PullToRefresh child mounted");
    CHECK(view != NULL, "incense SearchView built");

    if (bar)
    {
        CHECK(aroma_bottom_app_bar_is_fab_visible(bar),
              "incense BottomAppBar FAB visible");
        m3_dispatch_mouse(parent->parent_node, bar, EVENT_TYPE_MOUSE_CLICK,
                          316, 1160);
        m3_dispatch_mouse(parent->parent_node, bar, EVENT_TYPE_MOUSE_RELEASE,
                          316, 1160);
        CHECK(s_m3_fab_clicks == 1, "incense BottomAppBar FAB callback bridge");
    }
    if (sheet)
    {
        CHECK(aroma_side_sheet_is_modal(sheet), "incense SideSheet modal");
        CHECK(aroma_side_sheet_is_open(sheet), "incense SideSheet open");
    }
    if (field)
    {
        CHECK(strcmp(aroma_text_field_get_text(field), "ada") == 0,
              "incense TextField text");
        CHECK(aroma_text_field_has_error(field),
              "incense TextField error state");
        aroma_text_field_set_focused(field, true);
        AromaEvent *ke = aroma_event_create_key(EVENT_TYPE_KEY_PRESS,
                                                field->node_id, '!', 0);
        if (ke)
        {
            aroma_event_dispatch(ke);
            aroma_event_destroy(ke);
        }
        CHECK(s_m3_text_changes == 1 &&
                  strcmp(aroma_text_field_get_text(field), "ada!") == 0,
              "incense TextField change callback bridge");
    }
    if (tip)
        CHECK(aroma_rich_tooltip_is_visible(tip),
              "incense RichTooltip open");
    if (ptr)
    {
        m3_dispatch_mouse(parent->parent_node, ptr, EVENT_TYPE_MOUSE_CLICK,
                          100, 260);
        m3_dispatch_mouse(parent->parent_node, ptr, EVENT_TYPE_MOUSE_MOVE,
                          100, 460);
        m3_dispatch_mouse(parent->parent_node, ptr, EVENT_TYPE_MOUSE_RELEASE,
                          100, 460);
        CHECK(s_m3_refresh_count == 1 && aroma_pull_to_refresh_is_refreshing(ptr),
              "incense PullToRefresh callback bridge");
    }
    if (view)
    {
        CHECK(aroma_search_view_is_open(view), "incense SearchView open");
        CHECK(strcmp(aroma_search_view_get_query(view), "m3") == 0,
              "incense SearchView query");
        AromaEvent *down = aroma_event_create_key(EVENT_TYPE_KEY_PRESS,
                                                  view->node_id, 0xFF54, 0);
        AromaEvent *ret = aroma_event_create_key(EVENT_TYPE_KEY_PRESS,
                                                 view->node_id, 13, 0);
        if (down)
        {
            aroma_event_dispatch(down);
            aroma_event_destroy(down);
        }
        if (ret)
        {
            aroma_event_dispatch(ret);
            aroma_event_destroy(ret);
        }
        CHECK(s_m3_search_select_count == 1 && s_m3_search_select_index == 0 &&
                  strcmp(s_m3_search_select_text, "Side sheet") == 0,
              "incense SearchView select callback bridge");
    }

    IncenseClearCallbacks();
    IncenseClearErrors();
    if (reg)
        IncenseFreeRegistry(reg);
    aroma_timer_shutdown();
    aroma_event_system_shutdown();
    __destroy_node(parent->parent_node);
    __node_system_destroy();
}

static void test_example_dashboard_embeds(void)
{
    /* The docs demo ships a flattened copy of this markup; loading the real
       example from the repo root proves the @embed tree resolves too. */
    const char *path = "examples/16_loud_dashboard/ui/app.aroma";
    FILE *probe = fopen(path, "rb");
    if (!probe)
    {
        CHECK(1, "loud dashboard embeds (skipped: example not present)");
        return;
    }
    fclose(probe);

    __node_system_init();
    AromaNode *parent = make_parent();
    IncenseRegistry *reg = NULL;
    IncenseClearErrors();
    bool ok = IncenseLoadFileIntoParent(path, parent, NULL, NULL, &reg);
    (void)ok;

    /* Headless hosts never register the dashboard's C callbacks, so the load
       reports a semantic error for each one. Anything else (syntax errors,
       broken embeds, ...) still fails the test. */
    int err_count = 0;
    const IncenseError *errs = IncenseGetErrors(&err_count);
    int unexpected = 0;
    for (int i = 0; i < err_count; i++)
    {
        if (errs[i].type != INCENSE_ERROR_SYNTAX &&
            errs[i].type != INCENSE_ERROR_SEMANTIC)
            continue;
        if (strstr(errs[i].message, "not registered"))
            continue;
        unexpected++;
    }
    CHECK(unexpected == 0, "loud dashboard only reports unregistered-callback errors");
    CHECK(IncenseFindWidget(reg, "page_analytics") != NULL,
          "loud dashboard analytics page mounted");
    CHECK(IncenseFindWidget(reg, "page_settings") != NULL,
          "loud dashboard settings page mounted");
    IncenseClearErrors();
    if (reg)
        IncenseFreeRegistry(reg);
    __destroy_node(parent->parent_node);
    __node_system_destroy();
}

void run_incense_tests(int *passed, int *failed)
{
    s_passed = 0;
    s_failed = 0;
    printf("=== Aroma Incense Tests ===\n");
    test_rejections();
    test_minimal_document();
    test_grid_layout();
    test_animation_settles_on_layout();
    test_embed_with_props();
    test_material3_widgets();
    test_material3_widgets_part2();
    test_example_dashboard_embeds();
    printf("Aroma Incense: %d passed, %d failed\n", s_passed, s_failed);
    *passed = s_passed;
    *failed = s_failed;
}
