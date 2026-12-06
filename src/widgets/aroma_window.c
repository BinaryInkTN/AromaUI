

#include "widgets/aroma_window.h"
#include "core/aroma_node.h"
#include "core/aroma_slab_alloc.h"
#include "core/aroma_event.h"
#include "backends/aroma_abi.h"
#include "backends/platforms/aroma_platform_interface.h"
#include "core/aroma_logger.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifdef __ANDROID__
#include "aroma_android.h"
#endif

static bool window_resize_handler(AromaEvent* event, void* user_data) {
    AromaNode* window_node = (AromaNode*)user_data;
    if (event->event_type == EVENT_TYPE_WINDOW_RESIZE) {
        int w = event->data.resize.width;
        int h = event->data.resize.height;
        LOG_INFO("Handling window resize event for node %llu: new size %dx%d", (unsigned long long)window_node->node_id, w, h);
        aroma_node_update_layout(window_node, 0, 0, w, h);
        return true;
    }
    return false;
}

 AromaNode* aroma_window_create(const char* title, int x, int y, int width, int height)
 {
     return aroma_window_create_ex(title, x, y, width, height, false);
 }

 AromaNode* aroma_window_create_ex(const char* title, int x, int y, int width,
                                   int height, bool custom_titlebar)
 {
     LOG_INFO("Creating window: title=%s %dx%d%s", title ? title : "(null)",
              width, height, custom_titlebar ? " (custom titlebar)" : "");
     AromaWindow* node = (AromaWindow*)aroma_widget_alloc(sizeof(AromaWindow));
     if (!node)
     {
         LOG_ERROR("aroma_window_create_ex: widget_alloc failed");
         return NULL;
     }
#ifdef __ANDROID__
    x = aroma_android_dp_to_px(x);
    y = aroma_android_dp_to_px(y);
    width = aroma_android_dp_to_px(width);
    height = aroma_android_dp_to_px(height);
#endif

      AromaNode* scene_node = (AromaNode*) __create_node(NODE_TYPE_ROOT, NULL, node);
      if(!scene_node)
      {
          LOG_ERROR("aroma_window_create_ex: __create_node failed");
#ifdef ESP32
          __slab_pool_free(&global_memory_system.node_pool, node);
#else
          free(node);
#endif
          return NULL;
      }

    AromaPlatformInterface* platform_interface = aroma_backend_abi.get_platform_interface();
    node->window_id = platform_interface->create_window(title, x, y, width, height);
    LOG_INFO("platform->create_window returned id=%hu", node->window_id);
    node->rect.x = x;
    node->rect.y = y;
    node->custom_titlebar = custom_titlebar;
    node->content_inset_top = 0;
    node->titlebar_node = NULL;
    scene_node->content_inset_top = 0;
    if (title)
    {
        strncpy(node->title, title, sizeof(node->title) - 1);
        node->title[sizeof(node->title) - 1] = '\0';
    }

    /* Native decorations have to go before the first paint when the
     * framework supplies its own chrome. */
    if (custom_titlebar && platform_interface->set_window_decorated)
        platform_interface->set_window_decorated(node->window_id, false);

    if (platform_interface->get_window_size) {
        int pw = 0, ph = 0;
        platform_interface->get_window_size(node->window_id, &pw, &ph);
        if (pw > 0 && ph > 0) {
            width = pw;
            height = ph;
        }
    }

    node->rect.width = width;
    node->rect.height = height;


    aroma_event_subscribe(scene_node->node_id, EVENT_TYPE_WINDOW_RESIZE, window_resize_handler, scene_node, 0);

    return scene_node;
}

void aroma_window_get_size(AromaNode* window_node, int* width, int* height) {
    if (!window_node || window_node->node_type != NODE_TYPE_ROOT || !window_node->node_widget_ptr) {
        if (width) *width = 0;
        if (height) *height = 0;
        return;
    }
    AromaWindow* win = (AromaWindow*)window_node->node_widget_ptr;
    AromaPlatformInterface* platform_interface = aroma_backend_abi.get_platform_interface();
    int w = 0, h = 0;
    if (platform_interface && platform_interface->get_window_size)
        platform_interface->get_window_size(win->window_id, &w, &h);
    if (w <= 0)
        w = win->rect.width;
    if (h <= 0)
        h = win->rect.height;
    if (width) *width = w;
    if (height) *height = h;
}

void aroma_window_set_fullscreen(AromaNode* window_node, bool enable) {
    if (!window_node || window_node->node_type != NODE_TYPE_ROOT || !window_node->node_widget_ptr) {
        return;
    }
    AromaWindow* win = (AromaWindow*)window_node->node_widget_ptr;
    AromaPlatformInterface* platform_interface = aroma_backend_abi.get_platform_interface();
    if (platform_interface->set_fullscreen) {
        platform_interface->set_fullscreen(win->window_id, enable);
    }
}

void aroma_window_destroy(AromaNode* window_node) {
    if (!window_node || window_node->node_type != NODE_TYPE_ROOT) {
        return;
    }


    aroma_event_unsubscribe(window_node->node_id, EVENT_TYPE_WINDOW_RESIZE, window_resize_handler);


    extern void __destroy_node_tree(AromaNode*);
    __destroy_node_tree(window_node);
}
