#ifndef AROMA_TITLEBAR_H
#define AROMA_TITLEBAR_H

#include "aroma_common.h"
#include "aroma_font.h"
#include "aroma_node.h"
#include "widgets/aroma_window.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Height of the framework-drawn titlebar in design pixels.  The window's
 * declared content size stays the same; the native window grows by this
 * amount and the content is inset below the bar. */
#define AROMA_TITLEBAR_HEIGHT 36

AromaNode *aroma_titlebar_create(AromaNode *window_root, AromaWindow *window,
                                 int width);
void aroma_titlebar_update(AromaNode *node, int width);
void aroma_titlebar_set_font(AromaFont *font);
void aroma_titlebar_shutdown(void);

#ifdef __cplusplus
}
#endif
#endif
