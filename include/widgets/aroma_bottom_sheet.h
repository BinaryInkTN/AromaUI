#ifndef AROMA_BOTTOM_SHEET_H
#define AROMA_BOTTOM_SHEET_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AromaBottomSheetVariant {
    AROMA_BOTTOM_SHEET_STANDARD = 0,
    AROMA_BOTTOM_SHEET_MODAL
} AromaBottomSheetVariant;

AromaNode *aroma_bottom_sheet_create(AromaNode *parent, int sheet_height,
                                     AromaBottomSheetVariant variant);
void aroma_bottom_sheet_set_title(AromaNode *sheet, const char *title);
void aroma_bottom_sheet_set_message(AromaNode *sheet, const char *message);
void aroma_bottom_sheet_set_font(AromaNode *sheet, AromaFont *font);
AromaNode *aroma_bottom_sheet_get_content_area(AromaNode *sheet);
/* The final action is styled as the primary action. */
bool aroma_bottom_sheet_add_action(AromaNode *sheet, const char *label,
                                   void (*callback)(void *), void *user_data);
void aroma_bottom_sheet_set_draggable(AromaNode *sheet, bool draggable);
void aroma_bottom_sheet_set_dismiss_on_scrim(AromaNode *sheet, bool dismiss);
void aroma_bottom_sheet_set_on_dismiss(AromaNode *sheet,
                                       void (*callback)(void *),
                                       void *user_data);
void aroma_bottom_sheet_show(AromaNode *sheet);
void aroma_bottom_sheet_hide(AromaNode *sheet);
bool aroma_bottom_sheet_is_open(AromaNode *sheet);
bool aroma_bottom_sheet_setup_events(AromaNode *sheet,
                                     void (*on_redraw_callback)(void *),
                                     void *user_data);
void aroma_bottom_sheet_destroy(AromaNode *sheet);

#ifdef __cplusplus
}
#endif

#endif
