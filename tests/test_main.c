






























#include "test_aroma_slab_alloc.h"
#include "test_aroma_node.h"
#include "test_aroma_event_system.h"
#include "test_aroma_drawlist.h"
#include "test_aroma_timing.h"
#include "test_aroma_velocity.h"
#include "test_aroma_event_forget.h"
#include "test_aroma_color.h"
#include "test_aroma_theme.h"
#include "test_aroma_testfw.h"
#include "test_aroma_font_measure.h"
#include "test_aroma_button.h"
#include "test_aroma_container.h"
#include "test_aroma_label.h"
#include "test_aroma_glass.h"
#include "test_aroma_inputs.h"
#include "test_aroma_slider.h"
#include "test_aroma_progress.h"
#include "test_aroma_chip.h"
#include "test_aroma_selection.h"
#include "test_aroma_segmented.h"
#include "test_aroma_material3.h"
#include "test_aroma_3dviewer.h"
#include "test_aroma_overlays.h"
#include "test_aroma_display.h"
#include "test_aroma_forms.h"
#include "test_aroma_canvas.h"
#include "test_aroma_chart.h"
#include "test_aroma_video.h"
#include "test_aroma_webview.h"
#include "test_aroma_table.h"
#include "test_aroma_pickers.h"
#include "test_aroma_incense.h"
#include <stdio.h>

static int s_total_passed = 0;
static int s_total_failed = 0;
static int s_cat_passed = 0;
static int s_cat_failed = 0;

static void begin_category(const char *name)
{
    s_cat_passed = 0;
    s_cat_failed = 0;
    printf("\n--- %s ---\n", name);
}

static void tally(int passed, int failed)
{
    s_cat_passed += passed;
    s_cat_failed += failed;
    s_total_passed += passed;
    s_total_failed += failed;
}

static void end_category(void)
{
    printf("Category: %d passed, %d failed\n", s_cat_passed, s_cat_failed);
}

int main(void)
{
    int passed, failed;


    begin_category("core");
    run_slab_allocator_tests(&passed, &failed);
    tally(passed, failed);
    run_node_tests(&passed, &failed);
    tally(passed, failed);
    run_event_tests(&passed, &failed);
    tally(passed, failed);
    run_drawlist_tests(&passed, &failed);
    tally(passed, failed);
    run_timing_tests(&passed, &failed);
    tally(passed, failed);
    run_velocity_tests(&passed, &failed);
    tally(passed, failed);
    run_event_forget_tests(&passed, &failed);
    tally(passed, failed);
    run_color_tests(&passed, &failed);
    tally(passed, failed);
    run_theme_tests(&passed, &failed);
    tally(passed, failed);
    run_testfw_tests(&passed, &failed);
    tally(passed, failed);
    run_font_measure_tests(&passed, &failed);
    tally(passed, failed);
    end_category();


    begin_category("widgets");
    run_button_tests(&passed, &failed);
    tally(passed, failed);
    run_container_tests(&passed, &failed);
    tally(passed, failed);
    run_label_tests(&passed, &failed);
    tally(passed, failed);
    run_glass_tests(&passed, &failed);
    tally(passed, failed);
    run_inputs_tests(&passed, &failed);
    tally(passed, failed);
    run_slider_tests(&passed, &failed);
    tally(passed, failed);
    run_progress_tests(&passed, &failed);
    tally(passed, failed);
    run_chip_tests(&passed, &failed);
    tally(passed, failed);
    run_selection_tests(&passed, &failed);
    tally(passed, failed);
    run_segmented_tests(&passed, &failed);
    tally(passed, failed);
    run_material3_tests(&passed, &failed);
    tally(passed, failed);
    run_3dviewer_tests(&passed, &failed);
    tally(passed, failed);
    run_overlays_tests(&passed, &failed);
    tally(passed, failed);
    run_display_tests(&passed, &failed);
    tally(passed, failed);
    run_forms_tests(&passed, &failed);
    tally(passed, failed);
    run_canvas_tests(&passed, &failed);
    tally(passed, failed);
    run_chart_tests(&passed, &failed);
    tally(passed, failed);
    run_video_tests(&passed, &failed);
    tally(passed, failed);
    run_webview_tests(&passed, &failed);
    tally(passed, failed);
    run_table_tests(&passed, &failed);
    tally(passed, failed);
    run_pickers_tests(&passed, &failed);
    tally(passed, failed);
    end_category();


    begin_category("markup");
    run_incense_tests(&passed, &failed);
    tally(passed, failed);
    end_category();

    printf("\n=== Summary ===\n");
    printf("Total: %d passed, %d failed\n", s_total_passed, s_total_failed);

    if (s_total_failed == 0)
    {
        printf("\nAll tests passed!\n");
    }
    else
    {
        printf("\nSome tests failed!\n");
    }

    return s_total_failed > 0 ? 1 : 0;
}
