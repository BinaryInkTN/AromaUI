#ifndef AROMA_WINDOW_H
#define AROMA_WINDOW_H

#include "aroma_common.h"
#include "aroma_node.h"
#ifdef __cplusplus
extern "C" {
#endif

#define AROMA_WINDOW_TITLE_MAX_LENGTH 256

typedef struct  AromaWindow
{
    AromaRect rect;
    char title[AROMA_WINDOW_TITLE_MAX_LENGTH];
    uint16_t window_id;

    /* Number of design pixels reserved at the top of the native window for
     * framework-drawn window chrome.  Zero when native decorations are used
     * or when the app draws its own titlebar. */
    int content_inset_top;
    bool custom_titlebar;

    AromaNode *titlebar_node;
} AromaWindow;

AromaNode* aroma_window_create(const char* title, int x, int y, int width, int height);
AromaNode* aroma_window_create_ex(const char* title, int x, int y, int width,
                                  int height, bool custom_titlebar);
void aroma_window_get_size(AromaNode* window_node, int* width, int* height);
void aroma_window_destroy(AromaNode* window_node);


void aroma_window_set_fullscreen(AromaNode* window_node, bool enable);

#ifdef __cplusplus
}
#endif
#endif
