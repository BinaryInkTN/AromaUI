

#ifndef AROMA_EVENT_H
#define AROMA_EVENT_H

#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct  AromaNode AromaNode;
typedef struct  AromaEvent AromaEvent;


#define AROMA_KEY_MOD_CAPSLOCK 0x0001u
#define AROMA_KEY_MOD_CTRL 0x0002u

#define AROMA_KEY_MOD_SHIFT 0x0004u

#define AROMA_KEY_MOD_ALT 0x0008u

/* EVENT_TYPE_CUSTOM payload: UTF-8 text committed by a platform IME.
   Custom text controls can subscribe to this on their focused node. */
#define AROMA_TEXT_INPUT_EVENT 0x54455854u


typedef enum AromaEventType {
    EVENT_TYPE_MOUSE_MOVE,
    EVENT_TYPE_MOUSE_CLICK,
    EVENT_TYPE_MOUSE_RELEASE,
    EVENT_TYPE_MOUSE_ENTER,
    EVENT_TYPE_MOUSE_EXIT,
    EVENT_TYPE_MOUSE_HOVER,
    EVENT_TYPE_MOUSE_DOUBLE_CLICK,
    EVENT_TYPE_MOUSE_SCROLL,
    EVENT_TYPE_KEY_PRESS,
    EVENT_TYPE_KEY_RELEASE,
    EVENT_TYPE_FOCUS_GAINED,
    EVENT_TYPE_FOCUS_LOST,
    EVENT_TYPE_WINDOW_RESIZE,
    EVENT_TYPE_TOUCH_DOWN,
    EVENT_TYPE_TOUCH_UP,
    EVENT_TYPE_TOUCH_MOVE,
    EVENT_TYPE_CUSTOM,
    EVENT_TYPE_BACK_PRESS,
    EVENT_TYPE_COUNT
} AromaEventType;


typedef struct  {
    int id;
    int x;
    int y;
} AromaTouchEventData;


typedef struct  {
    int x;
    int y;
    int delta_x;
    int delta_y;
    uint8_t button;
    uint8_t clicks;
    uint16_t modifiers;
    float scroll_x;
    float scroll_y;
} AromaMouseEventData;


typedef struct  {
    int width;
    int height;
} AromaWindowResizeEventData;


typedef struct  {
    uint32_t key_code;
    uint32_t scan_code;
    uint16_t modifiers;
    bool repeat;

    uint8_t _padding;
} AromaKeyEventData;


typedef struct  {
    uint32_t custom_type;
    void* data;
    void (*free_data)(void*);
} AromaCustomEventData;


struct AromaEvent {
    AromaEventType event_type;
    bool consumed;

    uint8_t _padding[3];
    uint64_t target_node_id;
    AromaNode* target_node;
    struct timespec timestamp;

    union {
        AromaMouseEventData mouse;
        AromaTouchEventData touch;
        AromaKeyEventData key;
        AromaWindowResizeEventData resize;
        AromaCustomEventData custom;
    } data;
};


typedef bool (*AromaEventHandler)(AromaEvent* event, void* user_data);


typedef struct  {
    AromaEventType event_type;
    AromaEventHandler handler;
    void* user_data;
    uint32_t priority;
} AromaEventListener;


bool aroma_event_system_init(void);


void aroma_event_system_shutdown(void);


void aroma_event_set_root(AromaNode* root);


AromaNode* aroma_event_get_root(void);


typedef bool (*AromaGlobalKeyHandler)(AromaEvent *event, void *user_data);

/* Optional application-level shortcut handler.  It runs on the UI thread
 * before an event is dispatched to the focused node, so apps can implement
 * global shortcuts such as F5/F7 or Ctrl+Shift+B regardless of focus.  Return
 * true to consume the event. */
void aroma_event_set_global_key_handler(AromaGlobalKeyHandler handler,
                                        void *user_data);

/* Keyboard shortcuts ------------------------------------------------------
 *
 * A shortcut is a key plus a modifier mask.  Registering one makes it run on
 * the UI thread before the focused node sees the key press, which means a
 * shortcut works regardless of which widget currently owns focus.  Return
 * true from the handler to consume the event.  Caps Lock is ignored when
 * matching.
 *
 * Letters are case-insensitive and may be registered as either 'n' or 'N'.
 * Backends commonly deliver Ctrl+letter as an ASCII control code (Ctrl+N is
 * 0x0E); the shortcut matcher normalizes that form automatically, so callers
 * can always use the letter they would print on a keyboard shortcut. */
#define AROMA_SHORTCUT_MAX 128
typedef uint32_t AromaShortcutId;
#define AROMA_SHORTCUT_INVALID 0u
typedef bool (*AromaShortcutHandler)(AromaEvent *event, void *user_data);

/* Register a shortcut.  modifiers may contain AROMA_KEY_MOD_CTRL,
 * AROMA_KEY_MOD_SHIFT and AROMA_KEY_MOD_ALT.  A duplicate key/modifier pair is
 * rejected.  out_id may be NULL; when provided it receives the handle used by
 * aroma_shortcut_unregister(). */
bool aroma_shortcut_register(uint32_t key_code, uint16_t modifiers,
                             AromaShortcutHandler handler, void *user_data,
                             AromaShortcutId *out_id);

/* Remove a shortcut registered with aroma_shortcut_register(). */
bool aroma_shortcut_unregister(AromaShortcutId id);

/* Remove every registered shortcut. */
void aroma_shortcut_clear(void);

/* Dispatch a key event through the shortcut table.  Returns true when a
 * handler consumed the event.  aroma_event_process_queue() calls this
 * automatically before the focused-node dispatch. */
bool aroma_shortcut_handle_event(AromaEvent *event);


AromaEvent* aroma_event_create(AromaEventType event_type, uint64_t target_node_id);


bool aroma_event_dispatch(AromaEvent* event);


bool aroma_event_queue(AromaEvent* event);


void aroma_event_process_queue(void);


void aroma_event_handle_touch(int id, int x, int y, int state);


void aroma_event_handle_pointer_move(int x, int y, bool button_down);
AromaEvent* aroma_event_create_resize(uint64_t node_id, int width, int height);
void aroma_event_resync_hover(void);

bool aroma_event_subscribe(uint64_t node_id, AromaEventType event_type,
                          AromaEventHandler handler, void* user_data, uint32_t priority);

bool aroma_event_node_has_listener(uint64_t node_id, AromaEventType event_type);
bool aroma_event_activate_node(AromaNode* node);

bool aroma_event_unsubscribe(uint64_t node_id, AromaEventType event_type,
                            AromaEventHandler handler);

AromaEvent* aroma_event_create_mouse(AromaEventType event_type, uint64_t target_node_id,
                                    int x, int y, uint8_t button);

AromaEvent* aroma_event_create_scroll(uint64_t target_node_id, int x, int y, float scroll_x, float scroll_y);

/* Like aroma_event_create_scroll(), but records the modifier keys held while
   scrolling.  Used by backends that support Ctrl+wheel zooming. */
AromaEvent* aroma_event_create_scroll_ex(uint64_t target_node_id, int x, int y,
                                         float scroll_x, float scroll_y,
                                         uint16_t modifiers);

AromaEvent* aroma_event_create_key(AromaEventType event_type, uint64_t target_node_id,
                                   uint32_t key_code, uint16_t modifiers);

AromaEvent* aroma_event_create_custom(uint64_t target_node_id, uint32_t custom_type,
                                      void* data, void (*free_func)(void*));


AromaEvent* aroma_event_create_back(uint64_t target_node_id);

void aroma_event_destroy(AromaEvent* event);

void aroma_event_consume(AromaEvent* event);
void aroma_event_set_disabled(AromaEvent* event, bool disabled);


void aroma_event_forget_node(uint64_t node_id);


void aroma_event_lock(void);
void aroma_event_unlock(void);
AromaNode* aroma_event_hit_test(AromaNode* root, int x, int y);

const char* aroma_event_type_name(AromaEventType event_type);
#ifdef __cplusplus
}
#endif
#endif