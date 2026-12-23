#ifndef AROMA_FAB_H
#define AROMA_FAB_H

/* Deprecated compatibility names for the FAB mode of AromaButton. */
#include "aroma_button.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef AromaButtonFabSize AromaFabSize;
typedef AromaButtonFabVariant AromaFabVariant;

#define AROMA_FAB_SMALL AROMA_BUTTON_FAB_SMALL
#define AROMA_FAB_REGULAR AROMA_BUTTON_FAB_REGULAR
#define AROMA_FAB_LARGE AROMA_BUTTON_FAB_LARGE

#define AROMA_FAB_PRIMARY AROMA_BUTTON_FAB_PRIMARY
#define AROMA_FAB_TONAL AROMA_BUTTON_FAB_TONAL
#define AROMA_FAB_SURFACE AROMA_BUTTON_FAB_SURFACE

static inline AromaNode *aroma_fab_create(AromaNode *parent, int x, int y,
                                          AromaFabSize size,
                                          AromaFabVariant variant)
{
    return aroma_button_create_fab(parent, x, y, size, variant);
}
static inline void aroma_fab_set_icon(AromaNode *fab, const char *icon,
                                      AromaFont *icon_font)
{
    aroma_button_set_icon(fab, icon, icon_font);
}
static inline void aroma_fab_set_label(AromaNode *fab, const char *label)
{
    aroma_button_set_label(fab, label);
}
static inline void aroma_fab_set_font(AromaNode *fab, AromaFont *font)
{
    aroma_button_set_font(fab, font);
}
static inline void aroma_fab_set_size(AromaNode *fab, AromaFabSize size)
{
    aroma_button_set_fab_size(fab, size);
}
static inline void aroma_fab_set_variant(AromaNode *fab, AromaFabVariant variant)
{
    aroma_button_set_fab_variant(fab, variant);
}
static inline void aroma_fab_set_on_click(AromaNode *fab,
                                          void (*callback)(void *),
                                          void *user_data)
{
    aroma_button_set_fab_on_click(fab, callback, user_data);
}
static inline void aroma_fab_set_disabled(AromaNode *fab, bool disabled)
{
    aroma_button_set_disabled(fab, disabled);
}
static inline void aroma_fab_set_colors(AromaNode *fab, uint32_t background,
                                        uint32_t foreground)
{
    aroma_button_set_fab_colors(fab, background, foreground);
}
static inline bool aroma_fab_setup_events(AromaNode *fab,
                                          void (*on_redraw_callback)(void *),
                                          void *user_data)
{
    return aroma_button_setup_events(fab, on_redraw_callback, user_data);
}
static inline void aroma_fab_destroy(AromaNode *fab)
{
    aroma_button_destroy(fab);
}

#ifdef __cplusplus
}
#endif

#endif
