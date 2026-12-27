/*
 * Windows OpenGL compatibility layer for the GLES3 renderer.
 *
 * The GLES3 backend targets OpenGL ES 3.0. On Windows, GLPS creates a WGL
 * desktop OpenGL context, so:
 *   - GL entry points are resolved at runtime through opengl32.dll or
 *     wglGetProcAddress (opengl32 only exports GL 1.1 symbols).
 *   - GLSL ES 300 shaders are translated to desktop GLSL 330.
 */
#ifdef _WIN32

#include <windows.h>
#include <GLES3/gl3.h>

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static void *gl_load_proc(const char *name)
{
    static HMODULE opengl32 = NULL;
    void *proc = NULL;

    if (!opengl32)
        opengl32 = GetModuleHandleA("opengl32.dll");
    if (opengl32)
        proc = (void *)GetProcAddress(opengl32, name);
    if (!proc)
        proc = (void *)wglGetProcAddress(name);
    return proc;
}

#define GL_WIN_FN_RET(ret, name, args, params)                                \
    typedef ret(GL_APIENTRY *PFN_##name) args;                                \
    static PFN_##name p_##name;                                               \
    ret GL_APIENTRY name args                                                 \
    {                                                                         \
        if (!p_##name)                                                        \
            p_##name = (PFN_##name)gl_load_proc(#name);                       \
        if (p_##name)                                                         \
            return p_##name params;                                           \
        return (ret)0;                                                        \
    }

#define GL_WIN_FN_VOID(name, args, params)                                    \
    typedef void(GL_APIENTRY *PFN_##name) args;                               \
    static PFN_##name p_##name;                                               \
    void GL_APIENTRY name args                                                \
    {                                                                         \
        if (!p_##name)                                                        \
            p_##name = (PFN_##name)gl_load_proc(#name);                       \
        if (p_##name)                                                         \
            p_##name params;                                                  \
    }

GL_WIN_FN_VOID(glActiveTexture, (GLenum texture), (texture))
GL_WIN_FN_VOID(glAttachShader, (GLuint program, GLuint shader), (program, shader))
GL_WIN_FN_VOID(glBindBuffer, (GLenum target, GLuint buffer), (target, buffer))
GL_WIN_FN_VOID(glBindFramebuffer, (GLenum target, GLuint framebuffer), (target, framebuffer))
GL_WIN_FN_VOID(glBindRenderbuffer, (GLenum target, GLuint renderbuffer), (target, renderbuffer))
GL_WIN_FN_VOID(glBindTexture, (GLenum target, GLuint texture), (target, texture))
GL_WIN_FN_VOID(glBindVertexArray, (GLuint array), (array))
GL_WIN_FN_VOID(glBlendFunc, (GLenum sfactor, GLenum dfactor), (sfactor, dfactor))
GL_WIN_FN_VOID(glBlendFuncSeparate,
               (GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha),
               (sfactorRGB, dfactorRGB, sfactorAlpha, dfactorAlpha))
GL_WIN_FN_VOID(glBlitFramebuffer,
               (GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1,
                GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1,
                GLbitfield mask, GLenum filter),
               (srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter))
GL_WIN_FN_VOID(glBufferData, (GLenum target, GLsizeiptr size, const void *data, GLenum usage),
               (target, size, data, usage))
GL_WIN_FN_VOID(glBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void *data),
               (target, offset, size, data))
GL_WIN_FN_RET(GLenum, glCheckFramebufferStatus, (GLenum target), (target))
GL_WIN_FN_VOID(glClear, (GLbitfield mask), (mask))
GL_WIN_FN_VOID(glClearBufferfv, (GLenum buffer, GLint drawbuffer, const GLfloat *value),
               (buffer, drawbuffer, value))
GL_WIN_FN_VOID(glClearColor, (GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha),
               (red, green, blue, alpha))
GL_WIN_FN_VOID(glColorMask, (GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha),
               (red, green, blue, alpha))
GL_WIN_FN_VOID(glCompileShader, (GLuint shader), (shader))
GL_WIN_FN_VOID(glCopyTexSubImage2D,
               (GLenum target, GLint level, GLint xoffset, GLint yoffset,
                GLint x, GLint y, GLsizei width, GLsizei height),
               (target, level, xoffset, yoffset, x, y, width, height))
GL_WIN_FN_RET(GLuint, glCreateProgram, (void), ())
GL_WIN_FN_RET(GLuint, glCreateShader, (GLenum type), (type))
GL_WIN_FN_VOID(glDeleteBuffers, (GLsizei n, const GLuint *buffers), (n, buffers))
GL_WIN_FN_VOID(glDeleteFramebuffers, (GLsizei n, const GLuint *framebuffers), (n, framebuffers))
GL_WIN_FN_VOID(glDeleteProgram, (GLuint program), (program))
GL_WIN_FN_VOID(glDeleteRenderbuffers, (GLsizei n, const GLuint *renderbuffers), (n, renderbuffers))
GL_WIN_FN_VOID(glDeleteShader, (GLuint shader), (shader))
GL_WIN_FN_VOID(glDeleteTextures, (GLsizei n, const GLuint *textures), (n, textures))
GL_WIN_FN_VOID(glDeleteVertexArrays, (GLsizei n, const GLuint *arrays), (n, arrays))
GL_WIN_FN_VOID(glDepthFunc, (GLenum func), (func))
GL_WIN_FN_VOID(glDepthMask, (GLboolean flag), (flag))
GL_WIN_FN_VOID(glDisable, (GLenum cap), (cap))
GL_WIN_FN_VOID(glDrawArrays, (GLenum mode, GLint first, GLsizei count), (mode, first, count))
GL_WIN_FN_VOID(glDrawElements, (GLenum mode, GLsizei count, GLenum type, const void *indices),
               (mode, count, type, indices))
GL_WIN_FN_VOID(glEnable, (GLenum cap), (cap))
GL_WIN_FN_VOID(glEnableVertexAttribArray, (GLuint index), (index))
GL_WIN_FN_VOID(glFramebufferRenderbuffer,
               (GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer),
               (target, attachment, renderbuffertarget, renderbuffer))
GL_WIN_FN_VOID(glFramebufferTexture2D,
               (GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level),
               (target, attachment, textarget, texture, level))
GL_WIN_FN_VOID(glGenBuffers, (GLsizei n, GLuint *buffers), (n, buffers))
GL_WIN_FN_VOID(glGenerateMipmap, (GLenum target), (target))
GL_WIN_FN_VOID(glGenFramebuffers, (GLsizei n, GLuint *framebuffers), (n, framebuffers))
GL_WIN_FN_VOID(glGenRenderbuffers, (GLsizei n, GLuint *renderbuffers), (n, renderbuffers))
GL_WIN_FN_VOID(glGenTextures, (GLsizei n, GLuint *textures), (n, textures))
GL_WIN_FN_VOID(glGenVertexArrays, (GLsizei n, GLuint *arrays), (n, arrays))
GL_WIN_FN_RET(GLint, glGetAttribLocation, (GLuint program, const GLchar *name), (program, name))
GL_WIN_FN_VOID(glGetBooleanv, (GLenum pname, GLboolean *data), (pname, data))
GL_WIN_FN_RET(GLenum, glGetError, (void), ())
GL_WIN_FN_VOID(glGetIntegerv, (GLenum pname, GLint *data), (pname, data))
GL_WIN_FN_VOID(glGetProgramiv, (GLuint program, GLenum pname, GLint *params), (program, pname, params))
GL_WIN_FN_VOID(glGetProgramInfoLog,
               (GLuint program, GLsizei bufSize, GLsizei *length, GLchar *infoLog),
               (program, bufSize, length, infoLog))
GL_WIN_FN_VOID(glGetShaderiv, (GLuint shader, GLenum pname, GLint *params), (shader, pname, params))
GL_WIN_FN_VOID(glGetShaderInfoLog,
               (GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog),
               (shader, bufSize, length, infoLog))
GL_WIN_FN_RET(GLint, glGetUniformLocation, (GLuint program, const GLchar *name), (program, name))
GL_WIN_FN_RET(GLboolean, glIsEnabled, (GLenum cap), (cap))
GL_WIN_FN_RET(GLboolean, glIsTexture, (GLuint texture), (texture))
GL_WIN_FN_VOID(glLinkProgram, (GLuint program), (program))
GL_WIN_FN_VOID(glPixelStorei, (GLenum pname, GLint param), (pname, param))
GL_WIN_FN_VOID(glRenderbufferStorageMultisample,
               (GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height),
               (target, samples, internalformat, width, height))
GL_WIN_FN_VOID(glScissor, (GLint x, GLint y, GLsizei width, GLsizei height), (x, y, width, height))
GL_WIN_FN_VOID(glTexImage2D,
               (GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height,
                GLint border, GLenum format, GLenum type, const void *pixels),
               (target, level, internalformat, width, height, border, format, type, pixels))
GL_WIN_FN_VOID(glTexParameteri, (GLenum target, GLenum pname, GLint param), (target, pname, param))
GL_WIN_FN_VOID(glTexSubImage2D,
               (GLenum target, GLint level, GLint xoffset, GLint yoffset,
                GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels),
               (target, level, xoffset, yoffset, width, height, format, type, pixels))
GL_WIN_FN_VOID(glUniform1f, (GLint location, GLfloat v0), (location, v0))
GL_WIN_FN_VOID(glUniform1i, (GLint location, GLint v0), (location, v0))
GL_WIN_FN_VOID(glUniform2f, (GLint location, GLfloat v0, GLfloat v1), (location, v0, v1))
GL_WIN_FN_VOID(glUniform3f, (GLint location, GLfloat v0, GLfloat v1, GLfloat v2), (location, v0, v1, v2))
GL_WIN_FN_VOID(glUniform4f, (GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3),
               (location, v0, v1, v2, v3))
GL_WIN_FN_VOID(glUniformMatrix3fv,
               (GLint location, GLsizei count, GLboolean transpose, const GLfloat *value),
               (location, count, transpose, value))
GL_WIN_FN_VOID(glUniformMatrix4fv,
               (GLint location, GLsizei count, GLboolean transpose, const GLfloat *value),
               (location, count, transpose, value))
GL_WIN_FN_VOID(glUseProgram, (GLuint program), (program))
GL_WIN_FN_VOID(glVertexAttribPointer,
               (GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride,
                const void *pointer),
               (index, size, type, normalized, stride, pointer))
GL_WIN_FN_VOID(glViewport, (GLint x, GLint y, GLsizei width, GLsizei height), (x, y, width, height))

static char *gl_translate_shader(const char *src, size_t len, size_t *out_len)
{
    if (!src)
        return NULL;

    /* Worst case: every line gets a slightly longer #version line. */
    size_t cap = len + 64;
    char *out = (char *)malloc(cap);
    if (!out)
        return NULL;

    size_t o = 0;
    size_t i = 0;
    bool saw_version = false;
    while (i < len)
    {
        size_t line_start = i;
        while (i < len && src[i] != '\n')
            i++;
        size_t line_len = i - line_start;
        if (i < len && src[i] == '\n')
            i++;

        /* Trim leading whitespace for directive detection. */
        size_t s = line_start;
        while (s < line_start + line_len && (src[s] == ' ' || src[s] == '\t' || src[s] == '\r'))
            s++;
        size_t trimmed_len = line_start + line_len - s;

        if (!saw_version && trimmed_len >= 15 &&
            strncmp(src + s, "#version 300 es", 15) == 0)
        {
            static const char version_line[] = "#version 330 core\n";
            memcpy(out + o, version_line, sizeof(version_line) - 1);
            o += sizeof(version_line) - 1;
            saw_version = true;
            continue;
        }
        if (trimmed_len >= 10 && strncmp(src + s, "precision ", 10) == 0)
        {
            /* Drop GLSL ES precision qualifiers: not valid in desktop GLSL. */
            continue;
        }

        if (o + line_len + 2 > cap)
        {
            cap = (o + line_len + 2) * 2;
            char *grown = (char *)realloc(out, cap);
            if (!grown)
            {
                free(out);
                return NULL;
            }
            out = grown;
        }
        memcpy(out + o, src + line_start, line_len);
        o += line_len;
        if (i > line_start + line_len)
            out[o++] = '\n';
    }
    out[o] = '\0';
    if (out_len)
        *out_len = o;
    return out;
}

typedef void(GL_APIENTRY *PFN_glShaderSource)(GLuint shader, GLsizei count,
                                              const GLchar *const *string,
                                              const GLint *length);
static PFN_glShaderSource p_glShaderSource;

void GL_APIENTRY glShaderSource(GLuint shader, GLsizei count,
                                const GLchar *const *string, const GLint *length)
{
    if (!p_glShaderSource)
        p_glShaderSource = (PFN_glShaderSource)gl_load_proc("glShaderSource");
    if (!p_glShaderSource)
        return;

    if (!string || count <= 0)
    {
        p_glShaderSource(shader, count, string, length);
        return;
    }

    size_t total = 0;
    for (GLsizei i = 0; i < count; i++)
    {
        size_t n = length ? (size_t)(length[i] < 0 ? (GLint)strlen(string[i]) : length[i])
                          : strlen(string[i]);
        total += n;
    }
    char *combined = (char *)malloc(total + 1);
    if (!combined)
    {
        p_glShaderSource(shader, count, string, length);
        return;
    }
    size_t pos = 0;
    for (GLsizei i = 0; i < count; i++)
    {
        size_t n = length ? (size_t)(length[i] < 0 ? (GLint)strlen(string[i]) : length[i])
                          : strlen(string[i]);
        memcpy(combined + pos, string[i], n);
        pos += n;
    }
    combined[pos] = '\0';

    size_t translated_len = 0;
    char *translated = gl_translate_shader(combined, pos, &translated_len);
    free(combined);
    if (!translated)
    {
        p_glShaderSource(shader, count, string, length);
        return;
    }
    const GLchar *src = translated;
    GLint len = (GLint)translated_len;
    p_glShaderSource(shader, 1, &src, &len);
    free(translated);
}

#endif /* _WIN32 */
