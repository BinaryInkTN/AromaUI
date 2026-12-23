#ifndef AROMA_PULL_TO_REFRESH_H
#define AROMA_PULL_TO_REFRESH_H

#include "aroma_common.h"
#include "aroma_node.h"
#include "aroma_font.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

AromaNode *aroma_pull_to_refresh_create(AromaNode *parent, int x, int y,
                                        int width, int height);
AromaNode *aroma_pull_to_refresh_get_content_area(AromaNode *ptr);
void aroma_pull_to_refresh_set_refreshing(AromaNode *ptr, bool refreshing);
bool aroma_pull_to_refresh_is_refreshing(AromaNode *ptr);
void aroma_pull_to_refresh_set_threshold(AromaNode *ptr, int threshold_dp);
void aroma_pull_to_refresh_set_on_refresh(AromaNode *ptr,
                                          void (*callback)(void *),
                                          void *user_data);
bool aroma_pull_to_refresh_setup_events(AromaNode *ptr,
                                        void (*on_redraw_callback)(void *),
                                        void *user_data);
void aroma_pull_to_refresh_destroy(AromaNode *ptr);

#ifdef __cplusplus
}
#endif

#endif
