#ifndef AROMA_BADGE_H
#define AROMA_BADGE_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

AromaNode *aroma_badge_create(AromaNode *parent, int x, int y, int count);
void aroma_badge_set_count(AromaNode *badge, int count);
int aroma_badge_get_count(AromaNode *badge);
void aroma_badge_set_dot(AromaNode *badge, bool dot);
void aroma_badge_set_max(AromaNode *badge, int max_count);
void aroma_badge_set_font(AromaNode *badge, AromaFont *font);
void aroma_badge_set_colors(AromaNode *badge, uint32_t background,
                            uint32_t foreground);
void aroma_badge_destroy(AromaNode *badge);

#ifdef __cplusplus
}
#endif

#endif
