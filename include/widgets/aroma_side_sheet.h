#ifndef AROMA_SIDE_SHEET_H
#define AROMA_SIDE_SHEET_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AromaSideSheetVariant {
    AROMA_SIDE_SHEET_STANDARD = 0,
    AROMA_SIDE_SHEET_MODAL
} AromaSideSheetVariant;

AromaNode *aroma_side_sheet_create(AromaNode *parent, int sheet_width,
                                   AromaSideSheetVariant variant);
void aroma_side_sheet_set_title(AromaNode *sheet, const char *title);
void aroma_side_sheet_set_font(AromaNode *sheet, AromaFont *font);
void aroma_side_sheet_set_icon_font(AromaNode *sheet, AromaFont *icon_font);
void aroma_side_sheet_set_show_back(AromaNode *sheet, bool show_back);
void aroma_side_sheet_set_show_close(AromaNode *sheet, bool show_close);
void aroma_side_sheet_set_on_back(AromaNode *sheet, void (*callback)(void *),
                                  void *user_data);
AromaNode *aroma_side_sheet_get_content_area(AromaNode *sheet);
bool aroma_side_sheet_add_action(AromaNode *sheet, const char *label,
                                 void (*callback)(void *), void *user_data);
void aroma_side_sheet_set_dismiss_on_scrim(AromaNode *sheet, bool dismiss);
void aroma_side_sheet_set_on_dismiss(AromaNode *sheet,
                                     void (*callback)(void *),
                                     void *user_data);
void aroma_side_sheet_show(AromaNode *sheet);
void aroma_side_sheet_hide(AromaNode *sheet);
bool aroma_side_sheet_is_open(AromaNode *sheet);
bool aroma_side_sheet_is_modal(AromaNode *sheet);
bool aroma_side_sheet_setup_events(AromaNode *sheet,
                                   void (*on_redraw_callback)(void *),
                                   void *user_data);
void aroma_side_sheet_destroy(AromaNode *sheet);

#ifdef __cplusplus
}
#endif

#endif
