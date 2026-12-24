#include "widgets/aroma_textbox.h"
#include "aroma_m3_common.h"

#include "aroma_ui.h"
#include "backends/aroma_abi.h"
#include "core/aroma_slab_alloc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define AROMA_TEXTBOX_TEXT_MAX 512
#define AROMA_TEXTBOX_CLIPBOARD_MAX 8192

typedef struct AromaTextbox {
    AromaRect rect;
    AromaTextboxVariant variant;
    char text[AROMA_TEXTBOX_TEXT_MAX];
    size_t text_length;
    size_t cursor_pos;
    size_t selection_anchor;
    bool selecting;
    char label[128];
    char placeholder[160];
    char supporting_text[160];
    char error_text[160];
    char prefix[32];
    char suffix[32];
    char leading_icon[24];
    char trailing_icon[24];
    AromaFont *leading_font;
    AromaFont *trailing_font;
    AromaFont *font;
    AromaFont *icon_font;
    bool (*on_focus_changed)(AromaNode *, bool, void *);
    void *focus_user_data;
    int max_length;
    bool error;
    bool password;
    bool disabled;
    bool focused;
    bool hovered;
    float label_progress;
    float hover_mix;
    float focus_mix;
    uint64_t last_ms;
    bool (*on_change)(AromaNode *, const char *, void *);
    void *change_user_data;
    bool (*on_submit)(AromaNode *, const char *, void *);
    void *submit_user_data;
    void (*on_trailing_click)(void *);
    void *trailing_user_data;
    AromaM3Ticker ticker;
} AromaTextbox;

static AromaNode *g_focused_textbox_node = NULL;
static char g_textbox_clipboard[AROMA_TEXTBOX_CLIPBOARD_MAX];
static bool g_textbox_clipboard_valid = false;

static void textbox_clipboard_set(const char *text)
{
    if (!text)
        return;
    snprintf(g_textbox_clipboard, sizeof(g_textbox_clipboard), "%s", text);
    g_textbox_clipboard_valid = true;
    aroma_set_clipboard_text(text);
}

static bool textbox_clipboard_get(char *buffer, size_t buffer_size)
{
    if (!buffer || buffer_size == 0)
        return false;
    buffer[0] = '\0';
    if (aroma_get_clipboard_text_ex(buffer, buffer_size) && buffer[0])
        return true;
    if (g_textbox_clipboard_valid) {
        snprintf(buffer, buffer_size, "%s", g_textbox_clipboard);
        return buffer[0] != '\0';
    }
    return false;
}

extern void aroma_textbox_draw(AromaNode *node, size_t window_id);

static void textbox_cleanup(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    m3_ticker_cancel(&field->ticker);
    if (field->focused)
        m3_set_platform_keyboard(false);
    if (g_focused_textbox_node == node)
        g_focused_textbox_node = NULL;
    if (g_focused_node == node)
        g_focused_node = NULL;
}

static void textbox_sync_focus(AromaNode *node, bool focused)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    if (field->disabled && focused)
        return;
    if (field->focused == focused)
        return;
    if (focused && g_focused_textbox_node &&
        g_focused_textbox_node != node)
        textbox_sync_focus(g_focused_textbox_node, false);

    field->focused = focused;
    field->last_ms = aroma_time_now_ms();
    if (focused) {
        g_focused_textbox_node = node;
        m3_ticker_set(&field->ticker, node, true);
        m3_set_platform_keyboard(true);
    } else {
        if (g_focused_textbox_node == node)
            g_focused_textbox_node = NULL;
        field->selecting = false;
        m3_ticker_set(&field->ticker, node, false);
        m3_set_platform_keyboard(false);
    }
    if (field->on_focus_changed)
        field->on_focus_changed(node, focused, field->focus_user_data);
    aroma_node_invalidate(node);
}

static void textbox_focus_changed(AromaNode *node, bool focused,
                                  void *user_data)
{
    (void)user_data;
    textbox_sync_focus(node, focused);
}

AromaNode *aroma_textbox_create_ex(AromaNode *parent, int x, int y,
                                   int width, int height,
                                   const char *label,
                                   AromaTextboxVariant variant)
{
    if (!parent)
        return NULL;
    AromaTextbox *field =
        (AromaTextbox *)aroma_widget_alloc(sizeof(AromaTextbox));
    if (!field)
        return NULL;
    memset(field, 0, sizeof(*field));
    field->rect.x = m3_dp(x);
    field->rect.y = m3_dp(y);
    field->rect.width = width > 0 ? m3_dp(width) : m3_dp(280);
    field->rect.height = height > 0 ? m3_dp(height) : m3_dp(56);
    field->variant = variant;
    field->last_ms = aroma_time_now_ms();
    snprintf(field->label, sizeof(field->label), "%s", label ? label : "");

    AromaNode *node = __add_child_node(NODE_TYPE_WIDGET, parent, field);
    if (!node) {
        aroma_widget_free(field);
        return NULL;
    }
    node->destroy_cb = textbox_cleanup;
    aroma_node_set_draw_cb(node, aroma_textbox_draw);
    aroma_node_set_accessibility_role(node, AROMA_ACCESSIBILITY_ROLE_TEXT_FIELD);
    aroma_node_set_accessibility_label(node, field->label);
    aroma_node_set_focus_changed_handler(node, textbox_focus_changed, NULL);
    aroma_node_invalidate(node);
    return node;
}

void aroma_textbox_set_text_ex(AromaNode *node, const char *text)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->text, sizeof(field->text), "%s", text ? text : "");
    if (field->max_length > 0 &&
        (int)strlen(field->text) > field->max_length &&
        field->max_length < (int)sizeof(field->text)) {
        field->text[field->max_length] = '\0';
    }
    field->text_length = strlen(field->text);
    field->cursor_pos = field->text_length;
    field->selection_anchor = field->cursor_pos;
    field->selecting = false;
    if (field->text_length > 0)
        field->label_progress = 1.0f;
    aroma_node_set_accessibility_value(node,
                                       field->password ? "" : field->text);
    aroma_node_invalidate(node);
}

const char *aroma_textbox_get_text_ex(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return "";
    return ((AromaTextbox *)node->node_widget_ptr)->text;
}

void aroma_textbox_set_label(AromaNode *node, const char *label)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->label, sizeof(field->label), "%s", label ? label : "");
    aroma_node_set_accessibility_label(node, field->label);
    aroma_node_invalidate(node);
}

void aroma_textbox_set_placeholder_ex(AromaNode *node, const char *placeholder)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->placeholder, sizeof(field->placeholder), "%s",
             placeholder ? placeholder : "");
    aroma_node_set_accessibility_placeholder(node, field->placeholder);
    aroma_node_invalidate(node);
}

void aroma_textbox_set_supporting_text(AromaNode *node, const char *text)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->supporting_text, sizeof(field->supporting_text), "%s",
             text ? text : "");
    aroma_node_set_accessibility_description(node, field->supporting_text);
    aroma_node_invalidate(node);
}

void aroma_textbox_set_error(AromaNode *node, bool error,
                                const char *error_text)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->error = error;
    if (error_text)
        snprintf(field->error_text, sizeof(field->error_text), "%s", error_text);
    else if (!error)
        field->error_text[0] = '\0';
    aroma_node_set_accessibility_state(node, AROMA_ACCESSIBILITY_STATE_INVALID,
                                       error);
    aroma_node_set_accessibility_description(
        node, error && field->error_text[0] ? field->error_text
                                            : field->supporting_text);
    aroma_node_invalidate(node);
}

bool aroma_textbox_has_error(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaTextbox *)node->node_widget_ptr)->error;
}

void aroma_textbox_set_max_length(AromaNode *node, int max_length)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->max_length = max_length > 0 ? max_length : 0;
    if (field->max_length > 0 && (int)field->text_length > field->max_length) {
        field->text[field->max_length] = '\0';
        field->text_length = (size_t)field->max_length;
        if (field->cursor_pos > field->text_length)
            field->cursor_pos = field->text_length;
        aroma_node_set_accessibility_value(
            node, field->password ? "" : field->text);
    }
    aroma_node_invalidate(node);
}

void aroma_textbox_set_prefix(AromaNode *node, const char *prefix)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->prefix, sizeof(field->prefix), "%s", prefix ? prefix : "");
    aroma_node_invalidate(node);
}

void aroma_textbox_set_suffix(AromaNode *node, const char *suffix)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->suffix, sizeof(field->suffix), "%s", suffix ? suffix : "");
    aroma_node_invalidate(node);
}

void aroma_textbox_set_password(AromaNode *node, bool password)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->password = password;
    aroma_node_set_accessibility_flags(node, AROMA_ACCESSIBILITY_FLAG_PASSWORD,
                                       password);
    aroma_node_set_accessibility_value(node,
                                       password ? "" : field->text);
    aroma_node_invalidate(node);
}

bool aroma_textbox_is_password(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaTextbox *)node->node_widget_ptr)->password;
}

void aroma_textbox_set_disabled(AromaNode *node, bool disabled)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->disabled = disabled;
    aroma_node_set_accessibility_state(node, AROMA_ACCESSIBILITY_STATE_DISABLED,
                                       disabled);
    if (disabled) {
        field->hovered = false;
        aroma_textbox_set_focused_ex(node, false);
    }
    aroma_node_invalidate(node);
}

void aroma_textbox_set_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaTextbox *)node->node_widget_ptr)->font = font;
    aroma_node_invalidate(node);
}

void aroma_textbox_set_leading_icon(AromaNode *node, const char *icon,
                                       AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->leading_icon, sizeof(field->leading_icon), "%s",
             icon ? icon : "");
    field->leading_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_textbox_set_trailing_icon(AromaNode *node, const char *icon,
                                        AromaFont *icon_font)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    snprintf(field->trailing_icon, sizeof(field->trailing_icon), "%s",
             icon ? icon : "");
    field->trailing_font = icon_font;
    aroma_node_invalidate(node);
}

void aroma_textbox_set_on_trailing_click(AromaNode *node,
                                            void (*callback)(void *),
                                            void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->on_trailing_click = callback;
    field->trailing_user_data = user_data;
}

void aroma_textbox_set_on_change(AromaNode *node,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->on_change = callback;
    field->change_user_data = user_data;
}

void aroma_textbox_set_on_submit(AromaNode *node,
                                    bool (*callback)(AromaNode *, const char *,
                                                     void *),
                                    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->on_submit = callback;
    field->submit_user_data = user_data;
}

void aroma_textbox_set_focused_ex(AromaNode *node, bool focused)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    if (field->disabled && focused)
        return;
    textbox_sync_focus(node, focused);
    if (focused) {
        aroma_ui_set_focused_node(node);
    } else {
        aroma_ui_clear_focused_node(node);
    }
}

bool aroma_textbox_is_focused_ex(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return false;
    return ((AromaTextbox *)node->node_widget_ptr)->focused;
}

static int textbox_box_height(AromaTextbox *field)
{
    if (field->rect.height > m3_dp(64))
        return m3_dp(56);
    return field->rect.height;
}

static void textbox_notify_change(AromaNode *node, AromaTextbox *field)
{
    aroma_node_set_accessibility_value(
        node, field->password ? "" : field->text);
    if (field->on_change)
        field->on_change(node, field->text, field->change_user_data);
    aroma_node_invalidate(node);
}

static size_t text_utf8_prev(const char *text, size_t pos)
{
    if (!text || pos == 0)
        return 0;
    pos--;
    while (pos > 0 && ((unsigned char)text[pos] & 0xC0u) == 0x80u)
        pos--;
    return pos;
}

static size_t text_utf8_next(const char *text, size_t len, size_t pos)
{
    if (!text || pos >= len)
        return len;
    pos++;
    while (pos < len && ((unsigned char)text[pos] & 0xC0u) == 0x80u)
        pos++;
    return pos;
}

static bool textbox_has_selection(const AromaTextbox *field)
{
    return field && field->selecting &&
           field->selection_anchor != field->cursor_pos;
}

static void textbox_selection_bounds(const AromaTextbox *field,
                                     size_t *start, size_t *end)
{
    size_t a = field->selection_anchor;
    size_t b = field->cursor_pos;
    if (a > field->text_length)
        a = field->text_length;
    if (b > field->text_length)
        b = field->text_length;
    if (a > b) {
        size_t tmp = a;
        a = b;
        b = tmp;
    }
    if (start)
        *start = a;
    if (end)
        *end = b;
}

static bool textbox_delete_selection(AromaTextbox *field)
{
    if (!textbox_has_selection(field))
        return false;
    size_t start = 0, end = 0;
    textbox_selection_bounds(field, &start, &end);
    if (end <= start) {
        field->selecting = false;
        return false;
    }
    memmove(field->text + start, field->text + end,
            field->text_length - end + 1);
    field->text_length -= end - start;
    field->cursor_pos = start;
    field->selection_anchor = start;
    field->selecting = false;
    return true;
}

static void textbox_move_cursor(AromaTextbox *field, size_t pos, bool extend)
{
    if (!field)
        return;
    if (pos > field->text_length)
        pos = field->text_length;
    if (extend) {
        size_t origin = field->cursor_pos <= field->text_length
                            ? field->cursor_pos
                            : field->text_length;
        if (!field->selecting)
            field->selection_anchor = origin;
        field->cursor_pos = pos;
        field->selecting = field->selection_anchor != field->cursor_pos;
    } else {
        field->selecting = false;
        field->cursor_pos = pos;
    }
}

static void textbox_insert_char(AromaNode *node, AromaTextbox *field,
                                   char ch)
{
    textbox_delete_selection(field);
    if (field->text_length + 1 >= sizeof(field->text))
        return;
    if (field->max_length > 0 && (int)field->text_length >= field->max_length)
        return;
    if (field->cursor_pos > field->text_length)
        field->cursor_pos = field->text_length;
    field->selecting = false;
    memmove(field->text + field->cursor_pos + 1,
            field->text + field->cursor_pos,
            field->text_length - field->cursor_pos + 1);
    field->text[field->cursor_pos++] = ch;
    field->text_length++;
    textbox_notify_change(node, field);
}

static void textbox_insert_text(AromaNode *node, AromaTextbox *field,
                                   const char *text)
{
    if (!text || !*text)
        return;
    size_t add = strlen(text);
    bool deleted = textbox_delete_selection(field);
    size_t capacity = sizeof(field->text) - field->text_length - 1;
    if (add > capacity)
        add = capacity;
    if (field->max_length > 0) {
        int room = field->max_length - (int)field->text_length;
        if (room <= 0) {
            if (deleted)
                textbox_notify_change(node, field);
            return;
        }
        if (add > (size_t)room)
            add = (size_t)room;
    }
    if (add == 0) {
        if (deleted)
            textbox_notify_change(node, field);
        return;
    }
    if (field->cursor_pos > field->text_length)
        field->cursor_pos = field->text_length;
    field->selecting = false;
    memmove(field->text + field->cursor_pos + add,
            field->text + field->cursor_pos,
            field->text_length - field->cursor_pos + 1);
    memcpy(field->text + field->cursor_pos, text, add);
    field->cursor_pos += add;
    field->text_length += add;
    textbox_notify_change(node, field);
}

static void textbox_backspace(AromaNode *node, AromaTextbox *field)
{
    if (textbox_delete_selection(field)) {
        textbox_notify_change(node, field);
        return;
    }
    if (field->cursor_pos == 0 || field->text_length == 0)
        return;
    field->selecting = false;
    size_t prev = text_utf8_prev(field->text, field->cursor_pos);
    memmove(field->text + prev, field->text + field->cursor_pos,
            field->text_length - field->cursor_pos + 1);
    field->text_length -= field->cursor_pos - prev;
    field->cursor_pos = prev;
    textbox_notify_change(node, field);
}

static void textbox_delete(AromaNode *node, AromaTextbox *field)
{
    if (textbox_delete_selection(field)) {
        textbox_notify_change(node, field);
        return;
    }
    if (field->cursor_pos >= field->text_length)
        return;
    field->selecting = false;
    size_t next = text_utf8_next(field->text, field->text_length,
                                 field->cursor_pos);
    memmove(field->text + field->cursor_pos, field->text + next,
            field->text_length - next + 1);
    field->text_length -= next - field->cursor_pos;
    textbox_notify_change(node, field);
}

static void textbox_copy_selection(AromaTextbox *field)
{
    if (!textbox_has_selection(field))
        return;
    size_t start = 0, end = 0;
    textbox_selection_bounds(field, &start, &end);
    size_t len = end > start ? end - start : 0;
    if (len >= sizeof(field->text))
        len = sizeof(field->text) - 1;
    char copy[AROMA_TEXTBOX_TEXT_MAX];
    memcpy(copy, field->text + start, len);
    copy[len] = '\0';
    textbox_clipboard_set(copy);
}

static bool textbox_cut_selection(AromaNode *node, AromaTextbox *field)
{
    if (!textbox_has_selection(field))
        return false;
    textbox_copy_selection(field);
    textbox_delete_selection(field);
    textbox_notify_change(node, field);
    return true;
}

static bool textbox_paste_clipboard(AromaNode *node, AromaTextbox *field)
{
    char clip[AROMA_TEXTBOX_CLIPBOARD_MAX];
    if (!textbox_clipboard_get(clip, sizeof(clip)))
        return false;
    textbox_insert_text(node, field, clip);
    return true;
}

static bool textbox_trailing_hit(AromaTextbox *field, int x, int y)
{
    if (!field->trailing_icon[0] && !field->on_trailing_click)
        return false;
    int box_h = textbox_box_height(field);
    int area = m3_dp(48);
    return m3_point_in_rect(x, y, field->rect.x + field->rect.width - area,
                            field->rect.y, area, box_h);
}

static bool textbox_text_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    if (event->event_type != EVENT_TYPE_CUSTOM ||
        event->data.custom.custom_type != AROMA_TEXT_INPUT_EVENT ||
        !event->data.custom.data)
        return false;
    AromaTextbox *field =
        (AromaTextbox *)event->target_node->node_widget_ptr;
    if (!field->focused || field->disabled)
        return false;
    textbox_insert_text(event->target_node, field,
                           (const char *)event->data.custom.data);
    aroma_event_consume(event);
    m3_request_redraw(user_data);
    return true;
}

static bool textbox_keyboard_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaTextbox *field = (AromaTextbox *)event->target_node->node_widget_ptr;
    if (!field->focused || field->disabled)
        return false;
    if (event->event_type != EVENT_TYPE_KEY_PRESS)
        return false;

    uint32_t key = event->data.key.key_code;
    uint16_t mods = event->data.key.modifiers;
    bool ctrl = (mods & AROMA_KEY_MOD_CTRL) != 0;
    bool shift = (mods & AROMA_KEY_MOD_SHIFT) != 0;
    bool alt = (mods & AROMA_KEY_MOD_ALT) != 0;

    /* Backends deliver Ctrl+letter as an ASCII control code (1-26) while
     * also setting the Ctrl modifier.  Accept both forms. */
    uint32_t command = 0;
    if (ctrl) {
        if (key >= 1 && key <= 26)
            command = 'A' + key - 1;
        else if (key >= 'a' && key <= 'z')
            command = key - 'a' + 'A';
        else if (key >= 'A' && key <= 'Z')
            command = key;
    } else if (key == 1 || key == 3 || key == 22 || key == 24) {
        command = 'A' + key - 1;
    }

    if (command == 'A') {
        textbox_move_cursor(field, 0, false);
        field->selection_anchor = 0;
        field->cursor_pos = field->text_length;
        field->selecting = field->text_length > 0;
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
        return true;
    }
    if (command == 'C' || (ctrl && key == 0xFFFF)) {
        textbox_copy_selection(field);
        m3_request_redraw(user_data);
        return true;
    }
    if (command == 'X') {
        textbox_cut_selection(event->target_node, field);
        m3_request_redraw(user_data);
        return true;
    }
    if (command == 'V' || (shift && key == 0xFFFF)) {
        textbox_paste_clipboard(event->target_node, field);
        m3_request_redraw(user_data);
        return true;
    }

    if (key == 8 || key == 0xFF08 || key == 0x0008) {
        textbox_backspace(event->target_node, field);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 0xFFFF || key == 0xFF9F || key == 0x007F || key == 127) {
        textbox_delete(event->target_node, field);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 0xFF51 || key == 0x0025) {
        size_t target;
        if (textbox_has_selection(field) && !shift) {
            textbox_selection_bounds(field, &target, NULL);
        } else {
            target = text_utf8_prev(field->text, field->cursor_pos);
        }
        textbox_move_cursor(field, target, shift);
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 0xFF53 || key == 0x0027) {
        size_t target;
        if (textbox_has_selection(field) && !shift) {
            textbox_selection_bounds(field, NULL, &target);
        } else {
            target = text_utf8_next(field->text, field->text_length,
                                    field->cursor_pos);
        }
        textbox_move_cursor(field, target, shift);
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 0xFF50 || key == 0x0024) {
        textbox_move_cursor(field, 0, shift);
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 0xFF57 || key == 0x0023) {
        textbox_move_cursor(field, field->text_length, shift);
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 27 || key == 0xFF1B) {
        field->selecting = false;
        aroma_textbox_set_focused_ex(event->target_node, false);
        m3_request_redraw(user_data);
        return true;
    }
    if (key == 13 || key == 10 || key == 0xFF0D) {
        if (field->on_submit)
            field->on_submit(event->target_node, field->text,
                             field->submit_user_data);
        field->selecting = false;
        aroma_textbox_set_focused_ex(event->target_node, false);
        m3_request_redraw(user_data);
        return true;
    }
    if ((ctrl || alt) != 0)
        return false;
    if (key >= 32 && key <= 126) {
        textbox_insert_char(event->target_node, field, (char)key);
        m3_request_redraw(user_data);
        return true;
    }
    return false;
}

static bool textbox_focus_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaTextbox *field = (AromaTextbox *)event->target_node->node_widget_ptr;
    if (event->event_type == EVENT_TYPE_FOCUS_GAINED) {
        if (!field->focused)
            aroma_textbox_set_focused_ex(event->target_node, true);
        m3_request_redraw(user_data);
        return true;
    }
    if (event->event_type == EVENT_TYPE_FOCUS_LOST) {
        if (field->focused)
            aroma_textbox_set_focused_ex(event->target_node, false);
        m3_request_redraw(user_data);
        return true;
    }
    return false;
}

static bool textbox_pointer_event(AromaEvent *event, void *user_data)
{
    if (!event || !event->target_node || !event->target_node->node_widget_ptr)
        return false;
    AromaTextbox *field = (AromaTextbox *)event->target_node->node_widget_ptr;
    if (field->disabled)
        return false;

    int x = 0, y = 0;
    if (!m3_event_point(event, &x, &y))
        return false;
    m3_adjust_for_scroll(event->target_node, &x, &y);

    int box_h = textbox_box_height(field);
    bool inside = m3_point_in_rect(x, y, field->rect.x, field->rect.y,
                                   field->rect.width, box_h);
    bool trailing = textbox_trailing_hit(field, x, y);
    bool changed = false;

    switch (event->event_type) {
    case EVENT_TYPE_MOUSE_ENTER:
    case EVENT_TYPE_MOUSE_MOVE:
        if (field->hovered != inside) {
            field->hovered = inside;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_EXIT:
        if (field->hovered) {
            field->hovered = false;
            changed = true;
        }
        break;
    case EVENT_TYPE_MOUSE_CLICK:
    case EVENT_TYPE_TOUCH_DOWN:
        if (inside) {
            aroma_textbox_set_focused_ex(event->target_node, true);
            if (trailing && field->on_trailing_click) {
                field->on_trailing_click(field->trailing_user_data);
            } else {
                field->cursor_pos = field->text_length;
            }
            aroma_node_invalidate(event->target_node);
            m3_request_redraw(user_data);
            return true;
        }
        break;
    default:
        break;
    }

    if (changed) {
        aroma_node_invalidate(event->target_node);
        m3_request_redraw(user_data);
    }
    return changed;
}

bool aroma_textbox_setup_events_ex(AromaNode *node,
                                   void (*on_redraw_callback)(void *),
                                   void *user_data)
{
    if (!node)
        return false;
    (void)user_data;
    void *ud = (void *)on_redraw_callback;
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_ENTER, textbox_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_EXIT, textbox_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_MOVE, textbox_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_MOUSE_CLICK, textbox_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_TOUCH_DOWN, textbox_pointer_event, ud, 30);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_KEY_PRESS, textbox_keyboard_event, ud, 20);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_CUSTOM, textbox_text_event, ud, 20);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_FOCUS_GAINED, textbox_focus_event, ud, 20);
    aroma_event_subscribe(node->node_id, EVENT_TYPE_FOCUS_LOST, textbox_focus_event, ud, 20);
    return true;
}

static void textbox_build_masked(const AromaTextbox *field, char *out,
                                    size_t out_size)
{
    if (!out || out_size == 0)
        return;
    if (!field->password) {
        snprintf(out, out_size, "%s", field->text);
        return;
    }
    size_t len = field->text_length;
    if (len >= out_size)
        len = out_size - 1;
    for (size_t i = 0; i < len; ++i)
        out[i] = '*';
    out[len] = '\0';
}

static uint32_t textbox_notch_bg(AromaNode *node, int x, int y,
                                      uint32_t fallback)
{
    uint32_t color = fallback;
    if (!node)
        return color;
    for (AromaNode *anc = node->parent_node; anc; anc = anc->parent_node) {
        if (aroma_card_get_fill_color(anc, &color))
            return color;
    }
    if (node->parent_node) {
        AromaNode *parent = node->parent_node;
        for (uint64_t i = 0; i < parent->child_count; ++i) {
            AromaNode *sib = parent->child_nodes[i];
            if (!sib || sib == node || sib->is_hidden)
                continue;
            if (sib->node_id > node->node_id && sib->z_index == node->z_index)
                continue;
            if (aroma_card_get_fill_color(sib, &color)) {
                AromaRect *r = aroma_node_get_rect(sib);
                if (r && m3_point_in_rect(x, y, r->x, r->y, r->width, r->height))
                    return color;
            }
        }
    }
    return color;
}

void aroma_textbox_draw(AromaNode *node, size_t window_id)
{
    if (!node || !node->node_widget_ptr || aroma_node_is_hidden(node) ||
        !m3_node_is_visible(node))
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx || !gfx->fill_rectangle)
        return;

    uint64_t now = aroma_time_now_ms();
    float dt = m3_frame_dt(&field->last_ms);
    bool floated = field->focused || field->text[0] != '\0';
    bool label_animating = m3_approach(&field->label_progress,
                                       floated ? 1.0f : 0.0f, dt, 16.0f);
    bool hover_animating = m3_approach(&field->hover_mix,
                                       field->hovered ? 1.0f : 0.0f, dt, 18.0f);
    bool focus_animating = m3_approach(&field->focus_mix,
                                       field->focused ? 1.0f : 0.0f, dt, 18.0f);
    bool animating = label_animating || hover_animating || focus_animating;
    m3_ticker_set_period(&field->ticker, node,
                         animating || field->focused,
                         animating ? 8u : 530u);

    AromaTheme theme = m3_theme();
    AromaFont *font = field->font ? field->font : m3_default_font(node);
    int box_x = field->rect.x;
    int box_y = field->rect.y;
    int box_w = field->rect.width;
    int box_h = textbox_box_height(field);

    uint32_t fg = theme.colors.text_primary;
    uint32_t muted = theme.colors.text_secondary;
    uint32_t accent = field->error
                          ? theme.colors.error
                          : aroma_color_blend(m3_outline(),
                                              theme.colors.primary,
                                              field->focus_mix);
    uint32_t label_color = field->error
                               ? theme.colors.error
                               : aroma_color_blend(muted,
                                                   theme.colors.primary,
                                                   field->focus_mix);
    if (field->disabled) {
        fg = aroma_color_blend(fg, theme.colors.surface, 0.55f);
        muted = aroma_color_blend(muted, theme.colors.surface, 0.55f);
        accent = aroma_color_blend(m3_outline(), theme.colors.surface, 0.55f);
        label_color = muted;
    }

    if (field->variant == AROMA_TEXTBOX_FILLED) {
        uint32_t fill = m3_surface_container_highest();
        if (field->disabled)
            fill = aroma_color_blend(theme.colors.surface, fg, 0.04f);
        else if (!field->focused)
            fill = m3_state_color(fill, fg, 0.04f * field->hover_mix);
        float rad = m3_dp_f(4);
        gfx->fill_rectangle(window_id, box_x, box_y, box_w, box_h, fill, true, rad);
        /* Square off bottom corners per M3 filled text field spec. */
        gfx->fill_rectangle(window_id, box_x, box_y + box_h / 2, box_w,
                            box_h - box_h / 2, fill, false, 0.0f);
        int ind_h = m3_dp(1);
        if (field->error)
            ind_h = m3_dp(2);
        else if (field->focus_mix > 0.5f)
            ind_h = m3_dp(2);
        gfx->fill_rectangle(window_id, box_x, box_y + box_h - ind_h, box_w,
                            ind_h, accent, false, 0.0f);
    } else {
        uint32_t fill = theme.colors.surface;
        int stroke = (field->focused || field->error) ? m3_dp(2) : m3_dp(1);
        if (gfx->draw_hollow_rectangle) {
            gfx->draw_hollow_rectangle(window_id, box_x, box_y, box_w, box_h,
                                       accent, stroke, true, m3_dp_f(4));
        }
        (void)fill;
    }

    int left_pad = field->leading_icon[0] ? m3_dp(48) : m3_dp(16);
    int right_pad = field->trailing_icon[0] ? m3_dp(48) : m3_dp(16);
    int inner_x = box_x + left_pad;
    int inner_w = box_w - left_pad - right_pad;
    if (inner_w < m3_dp(16))
        inner_w = m3_dp(16);

    if (field->leading_icon[0]) {
        AromaFont *lf = field->leading_font ? field->leading_font :
                             (field->icon_font ? field->icon_font : font);
        if (lf) {
            m3_draw_icon(window_id, lf, field->leading_icon,
                         box_x + m3_dp(24), box_y + box_h / 2, m3_dp(24),
                         muted);
        }
    }
    if (field->trailing_icon[0]) {
        AromaFont *tf = field->trailing_font ? field->trailing_font :
                             (field->icon_font ? field->icon_font : font);
        if (tf) {
            m3_draw_icon(window_id, tf, field->trailing_icon,
                         box_x + box_w - m3_dp(24), box_y + box_h / 2,
                         m3_dp(24), field->error ? theme.colors.error : muted);
        }
    }

    float base_scale = 1.0f;
    int line_h = font ? aroma_font_get_line_height(font) : m3_dp(16);
    if (font) {
        int px = aroma_font_get_px_size(font);
        if (px > 0)
            base_scale = (float)m3_dp(16) / (float)px;
        if (base_scale > 1.15f)
            base_scale = 1.15f;
        if (base_scale < 0.55f)
            base_scale = 0.55f;
    }
    int text_h = (int)(line_h * base_scale + 0.5f);
    int text_y = field->variant == AROMA_TEXTBOX_FILLED && field->label[0]
                     ? box_y + m3_dp(24)
                     : box_y + (box_h - text_h) / 2;

    if (field->label[0] && font) {
        float lp = field->label_progress;
        float label_scale = m3_lerp(base_scale, base_scale * 0.75f, lp);
        int rest_y = box_y + (box_h - text_h) / 2;
        int float_y = field->variant == AROMA_TEXTBOX_FILLED
                          ? box_y + m3_dp(8)
                          : box_y - (int)(line_h * label_scale * 0.5f);
        int label_x = (int)m3_lerp((float)inner_x,
                                   (float)(box_x + m3_dp(16)), lp);
        int label_y = (int)m3_lerp((float)rest_y, (float)float_y, lp);
        if (field->variant == AROMA_TEXTBOX_OUTLINED && lp > 0.25f) {
            float lw = m3_text_width(window_id, font, field->label, label_scale);
            int pad = m3_dp(4);
            uint32_t notch_bg =
                textbox_notch_bg(node, label_x, box_y, theme.colors.surface);
            gfx->fill_rectangle(window_id, label_x - pad, box_y - m3_dp(2),
                                (int)(lw + 0.5f) + pad * 2, m3_dp(5),
                                notch_bg, false, 0.0f);
        }
        m3_draw_text(window_id, font, field->label, label_x, label_y,
                     box_w - m3_dp(32), label_color, label_scale);
    }

    char masked[AROMA_TEXTBOX_TEXT_MAX];
    textbox_build_masked(field, masked, sizeof(masked));

    int cur_draw_x = inner_x;
    if (field->prefix[0] && font && (field->focused || field->text[0])) {
        float pw = m3_text_width(window_id, font, field->prefix, base_scale);
        m3_draw_text(window_id, font, field->prefix, cur_draw_x, text_y,
                     inner_w, muted, base_scale);
        cur_draw_x += (int)(pw + 0.5f) + m3_dp(4);
    }

    int suffix_w = 0;
    if (field->suffix[0] && font && (field->focused || field->text[0])) {
        suffix_w = (int)(m3_text_width(window_id, font, field->suffix,
                                       base_scale) + 0.5f) + m3_dp(4);
    }
    int avail_w = box_x + box_w - right_pad - cur_draw_x - suffix_w;
    if (avail_w < m3_dp(8))
        avail_w = m3_dp(8);

    size_t view_start = 0;
    size_t cpos = field->cursor_pos <= field->text_length
                      ? field->cursor_pos
                      : field->text_length;
    if (masked[0]) {
        float full_w = m3_text_width(window_id, font, masked, base_scale);
        const char *display = masked;
        char slice[AROMA_TEXTBOX_TEXT_MAX];
        if (full_w > (float)avail_w && avail_w > 0) {
            size_t end_idx = cpos;
            if (end_idx == 0) {
                view_start = 0;
            } else {
                view_start = end_idx;
                while (view_start > 0) {
                    size_t prev = view_start - 1;
                    while (prev > 0 &&
                           ((unsigned char)masked[prev] & 0xC0) == 0x80)
                        prev--;
                    size_t seg_len = end_idx - prev;
                    if (seg_len >= sizeof(slice))
                        break;
                    memcpy(slice, masked + prev, seg_len);
                    slice[seg_len] = '\0';
                    if (m3_text_width(window_id, font, slice, base_scale) >
                        (float)avail_w)
                        break;
                    view_start = prev;
                }
            }
            snprintf(slice, sizeof(slice), "%s", masked + view_start);
            display = slice;
        }
        if (field->focused && font && textbox_has_selection(field)) {
            size_t sel_start = 0, sel_end = 0;
            textbox_selection_bounds(field, &sel_start, &sel_end);
            size_t disp_len = strlen(display);
            size_t vis_start = sel_start > view_start
                                   ? sel_start - view_start
                                   : 0;
            size_t vis_end = sel_end > view_start
                                 ? sel_end - view_start
                                 : 0;
            if (vis_start > disp_len)
                vis_start = disp_len;
            if (vis_end > disp_len)
                vis_end = disp_len;
            if (vis_end > vis_start) {
                char prefix[AROMA_TEXTBOX_TEXT_MAX];
                memcpy(prefix, display, vis_start);
                prefix[vis_start] = '\0';
                float start_px =
                    m3_text_width(window_id, font, prefix, base_scale);
                memcpy(prefix, display, vis_end);
                prefix[vis_end] = '\0';
                float end_px =
                    m3_text_width(window_id, font, prefix, base_scale);
                if (start_px > (float)avail_w)
                    start_px = (float)avail_w;
                if (end_px > (float)avail_w)
                    end_px = (float)avail_w;
                if (end_px > start_px) {
                    gfx->fill_rectangle(
                        window_id, cur_draw_x + (int)(start_px + 0.5f),
                        text_y, (int)(end_px - start_px + 0.5f), text_h,
                        m3_alpha(theme.colors.primary, 0.28f), true,
                        m3_dp_f(2));
                }
            }
        }
        m3_draw_text(window_id, font, display, cur_draw_x, text_y, avail_w,
                     fg, base_scale);
    } else if (field->placeholder[0] &&
               (field->focused || !field->label[0])) {
        m3_draw_text(window_id, font, field->placeholder, cur_draw_x, text_y,
                     avail_w, muted, base_scale);
    }

    if (field->suffix[0] && font && (field->focused || field->text[0])) {
        m3_draw_text(window_id, font, field->suffix,
                     box_x + box_w - right_pad - suffix_w + m3_dp(4),
                     text_y, suffix_w, muted, base_scale);
    }

    if (field->focused && font) {
        if (((now / 530u) & 1u) == 0u) {
            char before_cursor[AROMA_TEXTBOX_TEXT_MAX];
            size_t vis_cpos = cpos > view_start ? (cpos - view_start) : 0;
            if (vis_cpos >= sizeof(before_cursor))
                vis_cpos = sizeof(before_cursor) - 1;
            memcpy(before_cursor, masked + view_start, vis_cpos);
            before_cursor[vis_cpos] = '\0';
            float cw = m3_text_width(window_id, font, before_cursor, base_scale);
            if (cw > (float)avail_w)
                cw = (float)avail_w;
            int caret_x = cur_draw_x + (int)(cw + 0.5f) + 1;
            gfx->fill_rectangle(window_id, caret_x, text_y, m3_dp(2), text_h,
                                field->error ? theme.colors.error
                                             : theme.colors.primary,
                                false, 0.0f);
        }
    }

    const char *bottom_text =
        (field->error && field->error_text[0]) ? field->error_text
                                               : field->supporting_text;
    if ((bottom_text && bottom_text[0]) || field->max_length > 0) {
        float sup_scale = base_scale * 0.75f;
        int sup_y = box_y + box_h + m3_dp(4);
        if (bottom_text && bottom_text[0]) {
            m3_draw_text(window_id, font, bottom_text, box_x + m3_dp(16), sup_y,
                         box_w - m3_dp(72),
                         field->error ? theme.colors.error : muted, sup_scale);
        }
        if (field->max_length > 0) {
            char counter[32];
            snprintf(counter, sizeof(counter), "%zu/%d", field->text_length,
                     field->max_length);
            float cw = m3_text_width(window_id, font, counter, sup_scale);
            m3_draw_text(window_id, font, counter,
                         box_x + box_w - m3_dp(16) - (int)(cw + 0.5f),
                         sup_y, (int)(cw + 0.5f) + m3_dp(4),
                         field->error ? theme.colors.error : muted, sup_scale);
        }
    }
}

void aroma_textbox_destroy(AromaNode *node)
{
    if (node)
        __destroy_node(node);
}


/* -------------------------------------------------------------------------
 * Legacy textbox API.  Both names now drive the same text field
 * implementation so there is only one editable-text widget in the library.
 * ------------------------------------------------------------------------- */

AromaNode *aroma_textbox_create(AromaNode *parent, int x, int y, int width,
                                int height)
{
    return aroma_textbox_create_ex(parent, x, y, width, height, NULL,
                                   AROMA_TEXTBOX_FILLED);
}

void aroma_textbox_set_placeholder(AromaNode *node, const char *placeholder)
{
    aroma_textbox_set_placeholder_ex(node, placeholder);
}

void aroma_textbox_set_text(AromaNode *node, const char *text)
{
    if (!text)
        return;
    aroma_textbox_set_text_ex(node, text);
}

const char *aroma_textbox_get_text(AromaNode *node)
{
    return aroma_textbox_get_text_ex(node);
}

void aroma_textbox_set_focused(AromaNode *node, bool focused)
{
    aroma_textbox_set_focused_ex(node, focused);
}

bool aroma_textbox_is_focused(AromaNode *node)
{
    return aroma_textbox_is_focused_ex(node);
}

AromaNode *aroma_textbox_get_focused(void)
{
    if (!g_focused_node || !g_focused_node->node_widget_ptr)
        return NULL;
    if (g_focused_node->draw_cb != aroma_textbox_draw)
        return NULL;
    return g_focused_node;
}

void aroma_textbox_set_icon_font(AromaNode *node, AromaFont *font)
{
    if (!node || !node->node_widget_ptr)
        return;
    ((AromaTextbox *)node->node_widget_ptr)->icon_font = font;
    aroma_node_invalidate(node);
}

void aroma_textbox_set_on_text_changed(
    AromaNode *node, bool (*callback)(AromaNode *, const char *, void *),
    void *user_data)
{
    aroma_textbox_set_on_change(node, callback, user_data);
}

void aroma_textbox_set_on_focus_changed(
    AromaNode *node, bool (*callback)(AromaNode *, bool, void *),
    void *user_data)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    field->on_focus_changed = callback;
    field->focus_user_data = user_data;
}

void aroma_textbox_on_click(AromaNode *node, int mouse_x, int mouse_y)
{
    (void)mouse_x;
    (void)mouse_y;
    aroma_textbox_set_focused_ex(node, true);
}

void aroma_textbox_on_char(AromaNode *node, char character)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    if (!field->focused || field->disabled)
        return;
    textbox_insert_char(node, field, character);
    aroma_ui_request_frame();
}

void aroma_textbox_on_backspace(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    if (!field->focused || field->disabled)
        return;
    textbox_backspace(node, field);
    aroma_ui_request_frame();
}

void aroma_textbox_on_delete(AromaNode *node)
{
    if (!node || !node->node_widget_ptr)
        return;
    AromaTextbox *field = (AromaTextbox *)node->node_widget_ptr;
    if (!field->focused || field->disabled)
        return;
    textbox_delete(node, field);
    aroma_ui_request_frame();
}

bool aroma_textbox_setup_events(
    AromaNode *node, void (*on_redraw_callback)(void *),
    bool (*on_text_changed_callback)(AromaNode *, const char *, void *),
    void *user_data)
{
    if (on_text_changed_callback)
        aroma_textbox_set_on_change(node, on_text_changed_callback,
                                       user_data);
    return aroma_textbox_setup_events_ex(node, on_redraw_callback, user_data);
}

static bool s_legacy_virtual_keyboard_enabled = false;

void aroma_textbox_enable_virtual_keyboard(AromaNode *node, bool enable)
{
    (void)node;
    s_legacy_virtual_keyboard_enabled = enable;
}

bool aroma_textbox_is_virtual_keyboard_enabled(AromaNode *node)
{
    (void)node;
    return s_legacy_virtual_keyboard_enabled;
}

void aroma_textbox_show_virtual_keyboard(AromaNode *node)
{
    if (!node || !s_legacy_virtual_keyboard_enabled)
        return;
    aroma_textbox_set_focused_ex(node, true);
    m3_set_platform_keyboard(true);
}

void aroma_textbox_hide_virtual_keyboard(AromaNode *node)
{
    (void)node;
    m3_set_platform_keyboard(false);
}
