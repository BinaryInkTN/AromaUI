#ifndef AROMA_CLIPBOARD_H
#define AROMA_CLIPBOARD_H

#include "../src/backends/platforms/aroma_platform_interface.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static inline void aroma_set_clipboard_text(const char* text) {
    if (!text)
        return;
    AromaPlatformInterface* platform = aroma_get_platform_interface();
    if (!platform)
        return;
    if (platform->set_clipboard_text) {
        platform->set_clipboard_text(text);
    } else if (platform->android_set_clipboard_text) {
        platform->android_set_clipboard_text(text);
    }
}

/* Copy the system clipboard into caller-provided storage. */
static inline bool aroma_get_clipboard_text_ex(char* buffer, size_t buffer_size) {
    if (!buffer || buffer_size == 0)
        return false;
    buffer[0] = '\0';
    AromaPlatformInterface* platform = aroma_get_platform_interface();
    if (!platform)
        return false;
    if (platform->get_clipboard_text &&
        platform->get_clipboard_text(buffer, buffer_size) && buffer[0])
        return true;
    if (platform->android_get_clipboard_text) {
        const char* text = platform->android_get_clipboard_text();
        if (text && text[0]) {
            size_t len = strlen(text);
            if (len >= buffer_size)
                len = buffer_size - 1;
            memcpy(buffer, text, len);
            buffer[len] = '\0';
            return true;
        }
    }
    return false;
}

static inline const char* aroma_get_clipboard_text(void) {
    static char buffer[4096];
    if (aroma_get_clipboard_text_ex(buffer, sizeof(buffer)))
        return buffer;
    return NULL;
}

#endif 