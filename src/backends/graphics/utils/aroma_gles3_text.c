#ifndef ESP32
#include "aroma_gles3_text.h"
#include "helpers_gles3.h"
#include "core/aroma_logger.h"
#include "aroma_abi.h"
#include "aroma_font.h"
#include <string.h>
#include <stdlib.h>

#define MAX_BATCH_GLYPHS 256
#define MAX_BATCH_VERTICES (MAX_BATCH_GLYPHS * 6)

static GLuint __text_vao = 0;
static GLuint __text_vbo = 0;
static int __text_ref_count = 0;
static int __max_texture_size = 0;

static int __get_max_texture_size(void)
{
    if (__max_texture_size == 0)
    {
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &__max_texture_size);
        if (__max_texture_size <= 0)
            __max_texture_size = 1024;
    }
    return __max_texture_size;
}

static int __create_atlas(GLES3TextRenderer* renderer)
{
    if (renderer->atlas_count >= MAX_ATLAS_COUNT)
    {
        LOG_ERROR("__create_atlas: Maximum atlas count reached");
        return -1;
    }

    int max_size = __get_max_texture_size();
    int atlas_size = renderer->atlas_width;

    if (atlas_size > max_size)
        atlas_size = max_size;

    GlyphAtlas* atlas = &renderer->atlases[renderer->atlas_count];

    glGenTextures(1, &atlas->texture_id);
    if (atlas->texture_id == 0)
    {
        LOG_ERROR("__create_atlas: Failed to create atlas texture");
        return -1;
    }

    glBindTexture(GL_TEXTURE_2D, atlas->texture_id);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, atlas_size, atlas_size,
                 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, NULL);

    GLenum error = glGetError();
    if (error != GL_NO_ERROR)
    {
        LOG_ERROR("__create_atlas: Failed to allocate atlas texture (0x%X)", error);
        glDeleteTextures(1, &atlas->texture_id);
        atlas->texture_id = 0;
        glBindTexture(GL_TEXTURE_2D, 0);
        return -1;
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindTexture(GL_TEXTURE_2D, 0);

    atlas->current_x = ATLAS_PADDING;
    atlas->current_y = ATLAS_PADDING;
    atlas->row_height = 0;
    atlas->memory_used = 0;

    int idx = renderer->atlas_count;
    renderer->atlas_count++;

    return idx;
}

int gles3_text_renderer_init(GLES3TextRenderer* renderer) {
    if (!renderer) {
        return 0;
    }

    memset(renderer, 0, sizeof(GLES3TextRenderer));
    renderer->pixel_scale = 1.0f;

    int max_size = __get_max_texture_size();
    renderer->atlas_width = ATLAS_SIZE;
    renderer->atlas_height = ATLAS_SIZE;

    if (renderer->atlas_width > max_size)
        renderer->atlas_width = max_size;
    if (renderer->atlas_height > max_size)
        renderer->atlas_height = max_size;

    if (__create_atlas(renderer) < 0)
    {
        LOG_ERROR("gles3_text_renderer_init: Failed to create initial atlas");
        return 0;
    }

    if (__text_ref_count == 0) {
        glGenVertexArrays(1, &__text_vao);
        glGenBuffers(1, &__text_vbo);

        if (__text_vao == 0 || __text_vbo == 0) {
            LOG_ERROR("gles3_text_renderer_init: Failed to create shared text VAO/VBO");
            if (__text_vao) glDeleteVertexArrays(1, &__text_vao);
            if (__text_vbo) glDeleteBuffers(1, &__text_vbo);
            __text_vao = 0;
            __text_vbo = 0;
            gles3_text_renderer_cleanup(renderer);
            return 0;
        }

        glBindVertexArray(__text_vao);
        glBindBuffer(GL_ARRAY_BUFFER, __text_vbo);
        glBufferData(GL_ARRAY_BUFFER, MAX_BATCH_VERTICES * 8 * sizeof(float), NULL, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float),
                              (void*)(4 * sizeof(float)));
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);
    }
    __text_ref_count++;

    renderer->vao = __text_vao;
    renderer->vbo = __text_vbo;

    return 1;
}

static int __pack_glyph_to_atlas(GLES3TextRenderer* renderer,
                                  const unsigned char* bitmap_data,
                                  int width, int height,
                                  float* u0, float* v0, float* u1, float* v1,
                                  int* out_atlas_index) {
    if (!renderer || !bitmap_data || width <= 0 || height <= 0) {
        return 0;
    }

    if (width > renderer->atlas_width || height > renderer->atlas_height) {
        LOG_ERROR("__pack_glyph_to_atlas: Glyph too large for atlas (%dx%d)", width, height);
        return 0;
    }

    int padded_width = width + ATLAS_PADDING * 2;
    int padded_height = height + ATLAS_PADDING * 2;

    size_t padded_size = (size_t)padded_width * (size_t)padded_height;

    int atlas_idx = 0;
    GlyphAtlas* atlas = NULL;

    for (atlas_idx = 0; atlas_idx < renderer->atlas_count; atlas_idx++)
    {
        atlas = &renderer->atlases[atlas_idx];

        if (atlas->memory_used + padded_size > ATLAS_MAX_SIZE_BYTES)
            continue;

        if (atlas->current_x + padded_width > renderer->atlas_width) {
            atlas->current_x = ATLAS_PADDING;
            atlas->current_y += atlas->row_height + ATLAS_PADDING * 2;
            atlas->row_height = 0;
        }

        if (atlas->current_y + padded_height <= renderer->atlas_height)
            break;

        atlas = NULL;
    }

    if (!atlas)
    {
        atlas_idx = __create_atlas(renderer);
        if (atlas_idx < 0)
        {
            LOG_ERROR("__pack_glyph_to_atlas: Cannot create new atlas, all atlases full");
            return 0;
        }
        atlas = &renderer->atlases[atlas_idx];
    }

    *u0 = (float)(atlas->current_x) / renderer->atlas_width;
    *v0 = (float)(atlas->current_y) / renderer->atlas_height;
    *u1 = (float)(atlas->current_x + width) / renderer->atlas_width;
    *v1 = (float)(atlas->current_y + height) / renderer->atlas_height;

    GLint prev_tex_binding = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex_binding);
    glBindTexture(GL_TEXTURE_2D, atlas->texture_id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    unsigned char* padded_bitmap = (unsigned char*)calloc(padded_width * padded_height, 1);
    if (!padded_bitmap) {
        LOG_ERROR("__pack_glyph_to_atlas: Failed to allocate padded buffer");
        glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex_binding);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        return 0;
    }

    for (int y = 0; y < height; y++) {
        memcpy(padded_bitmap + (y + ATLAS_PADDING) * padded_width + ATLAS_PADDING,
               bitmap_data + y * width, width);
    }

    glTexSubImage2D(GL_TEXTURE_2D, 0,
                    atlas->current_x - ATLAS_PADDING,
                    atlas->current_y - ATLAS_PADDING,
                    padded_width, padded_height,
                    GL_LUMINANCE, GL_UNSIGNED_BYTE, padded_bitmap);

    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        LOG_ERROR("__pack_glyph_to_atlas: glTexSubImage2D failed (0x%X)", error);
        free(padded_bitmap);
        glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex_binding);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        return 0;
    }

    free(padded_bitmap);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex_binding);

    atlas->current_x += padded_width;
    if (height > atlas->row_height) {
        atlas->row_height = height;
    }

    atlas->memory_used += padded_size;
    *out_atlas_index = atlas_idx;

    return 1;
}

void gles3_text_renderer_set_fallback_face(GLES3TextRenderer* renderer, FT_Face face)
{
    if (!renderer) return;
    renderer->fallback_face = face;
}

void gles3_text_renderer_load_font(GLES3TextRenderer* renderer, FT_Face face) {
    if (!renderer || !face) {
        LOG_ERROR("gles3_text_renderer_load_font: Invalid renderer or face");
        return;
    }

    if (!face->size) {
        LOG_ERROR("gles3_text_renderer_load_font: No size set on FT_Face");
        return;
    }


    aroma_font_lock();
    FT_Error error = FT_Load_Char(face, 'M', FT_LOAD_RENDER);
    if (error) {
        LOG_ERROR("gles3_text_renderer_load_font: Failed to load test glyph");
        aroma_font_unlock();
        return;
    }

    renderer->face = face;
    renderer->ascender = face->size->metrics.ascender >> 6;
    renderer->descender = face->size->metrics.descender >> 6;
    renderer->line_height = face->size->metrics.height >> 6;
    renderer->font_height = renderer->ascender;
    renderer->glyph_count = 0;
    renderer->has_kerning = FT_HAS_KERNING(face);

    for (int i = 0; i < renderer->atlas_count; i++)
    {
        GlyphAtlas* atlas = &renderer->atlases[i];
        glBindTexture(GL_TEXTURE_2D, atlas->texture_id);


        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, renderer->atlas_width, renderer->atlas_height,
                     0, GL_LUMINANCE, GL_UNSIGNED_BYTE, NULL);
        atlas->current_x = ATLAS_PADDING;
        atlas->current_y = ATLAS_PADDING;
        atlas->row_height = 0;
        atlas->memory_used = 0;
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    for (uint32_t c = 32; c < 127 && renderer->glyph_count < MAX_GLYPHS; c++) {
        FT_Error load_error = FT_Load_Char(face, c, FT_LOAD_RENDER);
        if (load_error) continue;

        FT_GlyphSlot g = face->glyph;
        if (!g) continue;

        if (g->bitmap.width == 0 || g->bitmap.rows == 0) {
            GLES3Glyph glyph = {
                .codepoint = c,
                .tex_u0 = 0.0f, .tex_v0 = 0.0f,
                .tex_u1 = 0.0f, .tex_v1 = 0.0f,
                .width = 0,
                .height = 0,
                .bearing_x = g->bitmap_left,
                .bearing_y = g->bitmap_top,
                .advance = (int)(g->advance.x >> 6),
                .atlas_index = 0
            };
            renderer->glyphs[renderer->glyph_count++] = glyph;
            continue;
        }

        GLES3Glyph glyph = {
            .codepoint = c,
            .width = (int)g->bitmap.width,
            .height = (int)g->bitmap.rows,
            .bearing_x = g->bitmap_left,
            .bearing_y = g->bitmap_top,
            .advance = (int)(g->advance.x >> 6),
            .atlas_index = 0
        };

        if (!__pack_glyph_to_atlas(renderer,
                                   g->bitmap.buffer,
                                   glyph.width, glyph.height,
                                   &glyph.tex_u0, &glyph.tex_v0,
                                   &glyph.tex_u1, &glyph.tex_v1,
                                   &glyph.atlas_index)) {
            continue;
        }

        renderer->glyphs[renderer->glyph_count++] = glyph;
    }
    aroma_font_unlock();

    LOG_INFO("Loaded %d glyphs into font atlas", renderer->glyph_count);
}

static unsigned char* __glyph_bitmap_to_gray(const FT_Bitmap *bm, unsigned char **owned)
{
    *owned = NULL;
    if (!bm || !bm->buffer || bm->width == 0 || bm->rows == 0)
        return NULL;

    if (bm->pixel_mode == FT_PIXEL_MODE_GRAY) {
        /* Ensure tightly packed rows. */
        if ((int)bm->pitch == (int)bm->width)
            return bm->buffer;
        unsigned char *buf = (unsigned char *)malloc((size_t)bm->width * (size_t)bm->rows);
        if (!buf) return NULL;
        for (unsigned int row = 0; row < bm->rows; row++) {
            const unsigned char *src = bm->buffer + (size_t)row * (size_t)bm->pitch;
            memcpy(buf + (size_t)row * (size_t)bm->width, src, bm->width);
        }
        *owned = buf;
        return buf;
    }

    if (bm->pixel_mode == FT_PIXEL_MODE_MONO) {
        unsigned char *buf = (unsigned char *)malloc((size_t)bm->width * (size_t)bm->rows);
        if (!buf) return NULL;
        for (unsigned int row = 0; row < bm->rows; row++) {
            const unsigned char *src = bm->buffer + (size_t)row * (size_t)bm->pitch;
            for (unsigned int col = 0; col < bm->width; col++) {
                unsigned char bit = (src[col >> 3] >> (7 - (col & 7))) & 1;
                buf[(size_t)row * (size_t)bm->width + col] = bit ? 255 : 0;
            }
        }
        *owned = buf;
        return buf;
    }

    if (bm->pixel_mode == FT_PIXEL_MODE_BGRA) {
        /* Convert color emoji bitmap to grayscale alpha for the GL_RED atlas. */
        unsigned char *buf = (unsigned char *)malloc((size_t)bm->width * (size_t)bm->rows);
        if (!buf) return NULL;
        for (unsigned int row = 0; row < bm->rows; row++) {
            const unsigned char *src = bm->buffer + (size_t)row * (size_t)bm->pitch;
            for (unsigned int col = 0; col < bm->width; col++) {
                const unsigned char *px = src + col * 4;
                unsigned char b = px[0], g = px[1], r = px[2], a = px[3];
                /* Luminance modulated by alpha so transparent areas stay empty. */
                unsigned int lum = (unsigned int)(0.2126f * r + 0.7152f * g + 0.0722f * b);
                unsigned int val = (lum * (unsigned int)a) / 255u;
                if (val > 255u) val = 255u;
                buf[(size_t)row * (size_t)bm->width + col] = (unsigned char)val;
            }
        }
        *owned = buf;
        return buf;
    }

    return NULL;
}

static GLES3Glyph* __get_glyph(GLES3TextRenderer* renderer, uint32_t codepoint) {
    if (!renderer) return NULL;

    for (int i = 0; i < renderer->glyph_count; i++) {
        if (renderer->glyphs[i].codepoint == codepoint) {
            return &renderer->glyphs[i];
        }
    }

    if (renderer->glyph_count >= MAX_GLYPHS) {
        return NULL;
    }

    if (!renderer->face) {
        return NULL;
    }

    aroma_font_lock();

    FT_Face face = renderer->face;
    FT_Int32 load_flags = FT_LOAD_RENDER;
    FT_UInt idx = FT_Get_Char_Index(face, codepoint);
    bool used_fallback = false;

    if (idx == 0 && renderer->fallback_face) {
        FT_UInt fb_idx = FT_Get_Char_Index(renderer->fallback_face, codepoint);
        if (fb_idx != 0) {
            face = renderer->fallback_face;
            idx = fb_idx;
            load_flags = FT_LOAD_RENDER | FT_LOAD_COLOR;
            used_fallback = true;
        }
    }

    FT_Error error = (idx == 0) ? 1 : FT_Load_Char(face, codepoint, load_flags);
    if (error && !used_fallback && renderer->fallback_face) {
        FT_UInt fb_idx = FT_Get_Char_Index(renderer->fallback_face, codepoint);
        if (fb_idx != 0) {
            error = FT_Load_Char(renderer->fallback_face, codepoint, FT_LOAD_RENDER | FT_LOAD_COLOR);
            if (!error) {
                face = renderer->fallback_face;
                used_fallback = true;
            }
        }
    }

    if (error) {
        aroma_font_unlock();
        return NULL;
    }

    FT_GlyphSlot g = face->glyph;
    if (!g) {
        aroma_font_unlock();
        return NULL;
    }

    GLES3Glyph glyph = {
        .codepoint = codepoint,
        .width = (int)g->bitmap.width,
        .height = (int)g->bitmap.rows,
        .bearing_x = g->bitmap_left,
        .bearing_y = g->bitmap_top,
        .advance = (int)(g->advance.x >> 6),
        .atlas_index = 0
    };

    /* Normalize fallback advance to the primary font's raster scale. */
    if (used_fallback && face->size && face->size->metrics.x_ppem > 0 &&
        renderer->face && renderer->face->size &&
        renderer->face->size->metrics.x_ppem > 0 &&
        face->size->metrics.x_ppem != renderer->face->size->metrics.x_ppem) {
        float scale = (float)renderer->face->size->metrics.x_ppem /
                      (float)face->size->metrics.x_ppem;
        glyph.advance = (int)lroundf((float)glyph.advance * scale);
        glyph.bearing_x = (int)lroundf((float)glyph.bearing_x * scale);
        glyph.bearing_y = (int)lroundf((float)glyph.bearing_y * scale);
        /* Don't scale bitmap pixel dimensions; the bitmap is what we have. */
    }

    if (g->bitmap.width > 0 && g->bitmap.rows > 0) {
        unsigned char *owned = NULL;
        unsigned char *pixels = __glyph_bitmap_to_gray(&g->bitmap, &owned);
        if (pixels) {
            if (!__pack_glyph_to_atlas(renderer,
                                       pixels,
                                       glyph.width, glyph.height,
                                       &glyph.tex_u0, &glyph.tex_v0,
                                       &glyph.tex_u1, &glyph.tex_v1,
                                       &glyph.atlas_index)) {
                glyph.width = 0;
                glyph.height = 0;
                glyph.tex_u0 = glyph.tex_v0 = glyph.tex_u1 = glyph.tex_v1 = 0.0f;
            }
            if (owned) free(owned);
        } else {
            /* Unsupported bitmap format; skip rendering but keep advance. */
            glyph.width = 0;
            glyph.height = 0;
            glyph.tex_u0 = glyph.tex_v0 = glyph.tex_u1 = glyph.tex_v1 = 0.0f;
        }
    } else {
        glyph.tex_u0 = glyph.tex_v0 = glyph.tex_u1 = glyph.tex_v1 = 0.0f;
    }

    renderer->glyphs[renderer->glyph_count] = glyph;
    GLES3Glyph* result = &renderer->glyphs[renderer->glyph_count];
    renderer->glyph_count++;
    aroma_font_unlock();
    return result;
}

static int __get_kerning(GLES3TextRenderer* renderer, uint32_t left, uint32_t right)
{
    if (!renderer || !renderer->face || !renderer->has_kerning)
        return 0;

    FT_Vector kerning;
    aroma_font_lock();
    FT_UInt left_index = FT_Get_Char_Index(renderer->face, left);
    FT_UInt right_index = FT_Get_Char_Index(renderer->face, right);

    if (left_index == 0 || right_index == 0)
    {
        aroma_font_unlock();
        return 0;
    }

    FT_Error error = FT_Get_Kerning(renderer->face, left_index, right_index,
                                     FT_KERNING_DEFAULT, &kerning);
    aroma_font_unlock();
    if (error)
        return 0;

    return kerning.x >> 6;
}

static uint32_t __utf8_next(const char** p) {
    if (!p || !*p) return 0;

    const unsigned char* s = (const unsigned char*)*p;
    uint32_t c = *s;
    if (c == 0) return 0;

    int len = 0;
    if (c < 0x80) len = 1;
    else if ((c & 0xE0) == 0xC0) len = 2;
    else if ((c & 0xF0) == 0xE0) len = 3;
    else if ((c & 0xF8) == 0xF0) len = 4;
    else { *p += 1; return 0xFFFD; }

    if (len == 1) {
        *p += 1;
        return c;
    }

    for (int i = 1; i < len; i++) {
        if (s[i] == 0 || (s[i] & 0xC0) != 0x80) {
            *p += 1;
            return 0xFFFD;
        }
    }

    uint32_t v = 0;
    if (len == 2) v = c & 0x1F;
    else if (len == 3) v = c & 0x0F;
    else if (len == 4) v = c & 0x07;

    for (int i = 1; i < len; i++) {
        v = (v << 6) | (s[i] & 0x3F);
    }
    *p += len;
    return v;
}

/* -------------------------------------------------------------------------
 * Deferred text batch
 *
 * Labels used to be submitted with one draw call each.  Containers draw a
 * background, then text, then the next item, so those draw calls interleave
 * with the shape batch and force it to flush every few quads.  Text is now
 * accumulated and submitted only when a later draw can overlap it (or at a
 * clip/window boundary).  Runs of labels therefore collapse into one draw
 * call while z-order stays intact wherever content actually overlaps.
 * ---------------------------------------------------------------------- */

static float s_text_vertices[MAX_BATCH_VERTICES * 8];
static int s_text_vertex_count = 0;
static GLuint s_text_vao = 0;
static GLuint s_text_vbo = 0;
static GLuint s_text_program = 0;
static GLuint s_text_texture = 0;
static GLint s_text_loc_projection = -1;
static GLint s_text_loc_text = -1;
static float s_text_projection[16];
static size_t s_text_window = (size_t)-1;
static float s_text_min_x = 0.0f;
static float s_text_min_y = 0.0f;
static float s_text_max_x = 0.0f;
static float s_text_max_y = 0.0f;
static bool s_text_bounds_valid = false;
static GLES3TextFlushShapesCallback s_flush_shapes_cb = NULL;

void gles3_text_set_flush_shapes_callback(GLES3TextFlushShapesCallback cb)
{
    s_flush_shapes_cb = cb;
}

static void __text_batch_reset(void)
{
    s_text_vertex_count = 0;
    s_text_vao = 0;
    s_text_vbo = 0;
    s_text_program = 0;
    s_text_texture = 0;
    s_text_window = (size_t)-1;
    s_text_bounds_valid = false;
}

static inline void __text_batch_vertex(float x, float y, float u, float v,
                                       float r, float g, float b, float a)
{
    float *dst = &s_text_vertices[s_text_vertex_count * 8];
    dst[0] = x;
    dst[1] = y;
    dst[2] = u;
    dst[3] = v;
    dst[4] = r;
    dst[5] = g;
    dst[6] = b;
    dst[7] = a;
    s_text_vertex_count++;
}

void gles3_text_flush(void)
{
    /* Backgrounds queued before these labels must hit the framebuffer
     * first, otherwise the deferred text ends up behind its own card. */
    if (s_flush_shapes_cb)
        s_flush_shapes_cb();

    if (s_text_vertex_count > 0 &&
        s_text_vao != 0 && s_text_vbo != 0 &&
        s_text_program != 0 && s_text_texture != 0)
    {
        glBindVertexArray(s_text_vao);
        glBindBuffer(GL_ARRAY_BUFFER, s_text_vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        (GLsizeiptr)(s_text_vertex_count * 8 * sizeof(float)),
                        s_text_vertices);
        glUseProgram(s_text_program);
        glUniformMatrix4fv(s_text_loc_projection, 1, GL_FALSE,
                           s_text_projection);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s_text_texture);
        glUniform1i(s_text_loc_text, 0);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                            GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, 0, s_text_vertex_count);
        glBindVertexArray(0);
    }

    __text_batch_reset();
}

bool gles3_text_pending_overlaps(size_t window_id, int x, int y, int w, int h)
{
    if (s_text_vertex_count <= 0)
        return false;
    if (s_text_window != window_id)
        return true;
    if (!s_text_bounds_valid)
        return false;

    float fx = (float)x;
    float fy = (float)y;
    float fw = (float)w;
    float fh = (float)h;
    return !(fx >= s_text_max_x || fx + fw <= s_text_min_x ||
             fy >= s_text_max_y || fy + fh <= s_text_min_y);
}

void gles3_text_render_text(GLES3TextRenderer* renderer, GLuint program,
                            const char* text, float x, float y, float scale,
                            uint32_t color, size_t window_id) {
    if (!renderer || !text || !program || scale <= 0.0f) {
        return;
    }

    /* Glyphs are rasterized at design_px * pixel_scale; convert the raster
     * space metrics to design units so callers keep working in design px. */
    scale *= renderer->pixel_scale;
    if (scale <= 0.0f)
        return;

    if (renderer->vao == 0 || renderer->vbo == 0) {
        LOG_ERROR("gles3_text_render_text: Invalid VAO or VBO");
        return;
    }

    AromaPlatformInterface* platform = aroma_backend_abi.get_platform_interface();
    if (!platform) {
        LOG_ERROR("gles3_text_render_text: Platform interface not available");
        return;
    }

    int window_width, window_height;
    if (!platform->get_window_size) {
        LOG_ERROR("Platform interface missing for window size\n");
        return;
    }
    platform->get_window_size(window_id, &window_width, &window_height);

    if (window_width <= 0 || window_height <= 0) {
        LOG_ERROR("gles3_text_render_text: Invalid window dimensions");
        return;
    }

    mat4x4 projection;
    mat4x4_ortho(projection, 0.0f, (float)window_width, (float)window_height, 0.0f, -1.0f, 1.0f);

    vec3 text_color;
    convert_hex_to_rgb(&text_color, color);
    uint8_t alpha_byte = (uint8_t)((color >> 24) & 0xFFu);
    float text_alpha = (alpha_byte == 0u) ? 1.0f : (float)alpha_byte / 255.0f;

    float current_x = x;
    const char* p = text;
    uint32_t prev_codepoint = 0;

    while (*p != '\0') {
        uint32_t codepoint = __utf8_next(&p);
        if (codepoint == 0) break;

        if (prev_codepoint != 0)
        {
            int kerning = __get_kerning(renderer, prev_codepoint, codepoint);
            current_x += kerning * scale;
        }
        prev_codepoint = codepoint;

        GLES3Glyph* g = __get_glyph(renderer, codepoint);
        if (!g) continue;

        if (g->width == 0 || g->height == 0) {
            current_x += g->advance * scale;
            continue;
        }

        GLuint atlas_texture = renderer->atlases[g->atlas_index].texture_id;
        if (s_text_vertex_count > 0 &&
            (s_text_program != program ||
             s_text_window != window_id ||
             s_text_texture != atlas_texture ||
             s_text_vao != renderer->vao ||
             s_text_vbo != renderer->vbo ||
             s_text_vertex_count + 6 > MAX_BATCH_VERTICES))
        {
            gles3_text_flush();
        }

        if (s_text_vertex_count == 0)
        {
            s_text_program = program;
            s_text_window = window_id;
            s_text_texture = atlas_texture;
            s_text_vao = renderer->vao;
            s_text_vbo = renderer->vbo;
            memcpy(s_text_projection, projection, sizeof(s_text_projection));
            s_text_loc_projection = glGetUniformLocation(program, "projection");
            s_text_loc_text = glGetUniformLocation(program, "text");
            s_text_bounds_valid = false;
        }

        float x_pos = current_x + g->bearing_x * scale;
        float y_pos = y + (renderer->font_height - g->bearing_y) * scale;

        float w = (float)g->width * scale;
        float h = (float)g->height * scale;

        __text_batch_vertex(x_pos,     y_pos,     g->tex_u0, g->tex_v0,
                            text_color[0], text_color[1], text_color[2],
                            text_alpha);
        __text_batch_vertex(x_pos,     y_pos + h, g->tex_u0, g->tex_v1,
                            text_color[0], text_color[1], text_color[2],
                            text_alpha);
        __text_batch_vertex(x_pos + w, y_pos + h, g->tex_u1, g->tex_v1,
                            text_color[0], text_color[1], text_color[2],
                            text_alpha);
        __text_batch_vertex(x_pos,     y_pos,     g->tex_u0, g->tex_v0,
                            text_color[0], text_color[1], text_color[2],
                            text_alpha);
        __text_batch_vertex(x_pos + w, y_pos + h, g->tex_u1, g->tex_v1,
                            text_color[0], text_color[1], text_color[2],
                            text_alpha);
        __text_batch_vertex(x_pos + w, y_pos,     g->tex_u1, g->tex_v0,
                            text_color[0], text_color[1], text_color[2],
                            text_alpha);

        if (!s_text_bounds_valid)
        {
            s_text_min_x = x_pos;
            s_text_min_y = y_pos;
            s_text_max_x = x_pos + w;
            s_text_max_y = y_pos + h;
            s_text_bounds_valid = true;
        }
        else
        {
            if (x_pos < s_text_min_x) s_text_min_x = x_pos;
            if (y_pos < s_text_min_y) s_text_min_y = y_pos;
            if (x_pos + w > s_text_max_x) s_text_max_x = x_pos + w;
            if (y_pos + h > s_text_max_y) s_text_max_y = y_pos + h;
        }

        current_x += (float)g->advance * scale;
    }

}

float gles3_text_measure_text(const GLES3TextRenderer* renderer, const char* text, float scale) {
    if (!renderer || !text || scale <= 0.0f) {
        return 0.0f;
    }

    GLES3TextRenderer* mutable_renderer = (GLES3TextRenderer*)renderer;

    /* Raster space -> design units, matching render_text. */
    scale *= renderer->pixel_scale;

    float width = 0.0f;
    uint32_t prev_codepoint = 0;
    const char* p = text;
    while (*p != '\0') {
        uint32_t codepoint = __utf8_next(&p);
        if (codepoint == 0) break;

        if (prev_codepoint != 0)
        {
            int kerning = __get_kerning(mutable_renderer, prev_codepoint, codepoint);
            width += kerning * scale;
        }
        prev_codepoint = codepoint;

        GLES3Glyph* g = __get_glyph(mutable_renderer, codepoint);
        if (g) {
            width += (float)g->advance * scale;
        }
    }

    return width;
}

int gles3_text_get_atlas_count(const GLES3TextRenderer* renderer)
{
    if (!renderer) return 0;
    return renderer->atlas_count;
}

GLuint gles3_text_get_atlas_texture(const GLES3TextRenderer* renderer, int index)
{
    if (!renderer || index < 0 || index >= renderer->atlas_count) return 0;
    return renderer->atlases[index].texture_id;
}

void gles3_text_renderer_cleanup(GLES3TextRenderer* renderer) {
    if (!renderer) {
        return;
    }

    gles3_text_flush();

    for (int i = 0; i < renderer->atlas_count; i++)
    {
        if (renderer->atlases[i].texture_id)
        {
            glDeleteTextures(1, &renderer->atlases[i].texture_id);
            renderer->atlases[i].texture_id = 0;
        }
    }

    renderer->glyph_count = 0;
    renderer->face = NULL;
    renderer->vao = 0;
    renderer->vbo = 0;
    renderer->atlas_count = 0;

    __text_ref_count--;
    if (__text_ref_count == 0) {
        if (__text_vao) {
            glDeleteVertexArrays(1, &__text_vao);
            __text_vao = 0;
        }
        if (__text_vbo) {
            glDeleteBuffers(1, &__text_vbo);
            __text_vbo = 0;
        }
    }
}

#endif