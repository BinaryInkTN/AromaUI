#ifndef AROMA_TEXT_FIELD_H
#define AROMA_TEXT_FIELD_H

/* Deprecated compatibility names for the textbox. */
#include "aroma_textbox.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef AromaTextboxVariant AromaTextFieldVariant;
#define AROMA_TEXT_FIELD_FILLED AROMA_TEXTBOX_FILLED
#define AROMA_TEXT_FIELD_OUTLINED AROMA_TEXTBOX_OUTLINED

static inline AromaNode *aroma_text_field_create(
    AromaNode *parent, int x, int y, int width, int height, const char *label,
    AromaTextFieldVariant variant)
{
    return aroma_textbox_create_ex(parent, x, y, width, height, label, variant);
}
static inline void aroma_text_field_set_text(AromaNode *node, const char *text)
{
    aroma_textbox_set_text_ex(node, text);
}
static inline const char *aroma_text_field_get_text(AromaNode *node)
{
    return aroma_textbox_get_text_ex(node);
}
static inline void aroma_text_field_set_label(AromaNode *node,
                                              const char *label)
{
    aroma_textbox_set_label(node, label);
}
static inline void aroma_text_field_set_placeholder(AromaNode *node,
                                                    const char *text)
{
    aroma_textbox_set_placeholder_ex(node, text);
}
static inline void aroma_text_field_set_supporting_text(AromaNode *node,
                                                        const char *text)
{
    aroma_textbox_set_supporting_text(node, text);
}
static inline void aroma_text_field_set_error(AromaNode *node, bool error,
                                              const char *text)
{
    aroma_textbox_set_error(node, error, text);
}
static inline bool aroma_text_field_has_error(AromaNode *node)
{
    return aroma_textbox_has_error(node);
}
static inline void aroma_text_field_set_max_length(AromaNode *node, int n)
{
    aroma_textbox_set_max_length(node, n);
}
static inline void aroma_text_field_set_prefix(AromaNode *node,
                                               const char *text)
{
    aroma_textbox_set_prefix(node, text);
}
static inline void aroma_text_field_set_suffix(AromaNode *node,
                                               const char *text)
{
    aroma_textbox_set_suffix(node, text);
}
static inline void aroma_text_field_set_password(AromaNode *node, bool password)
{
    aroma_textbox_set_password(node, password);
}
static inline bool aroma_text_field_is_password(AromaNode *node)
{
    return aroma_textbox_is_password(node);
}
static inline void aroma_text_field_set_disabled(AromaNode *node, bool disabled)
{
    aroma_textbox_set_disabled(node, disabled);
}
static inline void aroma_text_field_set_font(AromaNode *node, AromaFont *font)
{
    aroma_textbox_set_font(node, font);
}
static inline void aroma_text_field_set_leading_icon(AromaNode *node,
                                                     const char *icon,
                                                     AromaFont *font)
{
    aroma_textbox_set_leading_icon(node, icon, font);
}
static inline void aroma_text_field_set_trailing_icon(AromaNode *node,
                                                      const char *icon,
                                                      AromaFont *font)
{
    aroma_textbox_set_trailing_icon(node, icon, font);
}
static inline void aroma_text_field_set_on_trailing_click(
    AromaNode *node, void (*callback)(void *), void *user_data)
{
    aroma_textbox_set_on_trailing_click(node, callback, user_data);
}
static inline void aroma_text_field_set_on_change(
    AromaNode *node, bool (*callback)(AromaNode *, const char *, void *),
    void *user_data)
{
    aroma_textbox_set_on_change(node, callback, user_data);
}
static inline void aroma_text_field_set_on_submit(
    AromaNode *node, bool (*callback)(AromaNode *, const char *, void *),
    void *user_data)
{
    aroma_textbox_set_on_submit(node, callback, user_data);
}
static inline void aroma_text_field_set_focused(AromaNode *node, bool focused)
{
    aroma_textbox_set_focused_ex(node, focused);
}
static inline bool aroma_text_field_is_focused(AromaNode *node)
{
    return aroma_textbox_is_focused_ex(node);
}
static inline bool aroma_text_field_setup_events(
    AromaNode *node, void (*on_redraw_callback)(void *), void *user_data)
{
    return aroma_textbox_setup_events_ex(node, on_redraw_callback, user_data);
}
static inline void aroma_text_field_destroy(AromaNode *node)
{
    aroma_textbox_destroy(node);
}

#ifdef __cplusplus
}
#endif
#endif
