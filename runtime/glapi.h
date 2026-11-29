/* OpenGL declarations. Linux links GL 3.3+ entry points directly (Mesa / libGL export them); on
 * Windows opengl32.dll only exports GL 1.1, so everything newer is a function pointer that
 * gl_load() fills from the context (SDL_GL_GetProcAddress) once one exists. */
#pragma once
#ifndef _WIN32
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
static inline int gl_load(void *(*get)(const char *)) { (void)get; return 1; }
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>

/* GL 1.2+ functions the runtime uses: name, PFN type */
#define GL_FUNCS(X)                                                                  \
    X(glActiveTexture, PFNGLACTIVETEXTUREPROC)                                       \
    X(glAttachShader, PFNGLATTACHSHADERPROC)                                         \
    X(glBindBuffer, PFNGLBINDBUFFERPROC)                                             \
    X(glBindBufferRange, PFNGLBINDBUFFERRANGEPROC)                                   \
    X(glBindFramebuffer, PFNGLBINDFRAMEBUFFERPROC)                                   \
    X(glBindRenderbuffer, PFNGLBINDRENDERBUFFERPROC)                                 \
    X(glBindVertexArray, PFNGLBINDVERTEXARRAYPROC)                                   \
    X(glBlendEquation, PFNGLBLENDEQUATIONPROC)                                       \
    X(glBlitFramebuffer, PFNGLBLITFRAMEBUFFERPROC)                                   \
    X(glBufferData, PFNGLBUFFERDATAPROC)                                             \
    X(glBufferStorage, PFNGLBUFFERSTORAGEPROC)                                       \
    X(glCheckFramebufferStatus, PFNGLCHECKFRAMEBUFFERSTATUSPROC)                     \
    X(glClientWaitSync, PFNGLCLIENTWAITSYNCPROC)                                     \
    X(glCompileShader, PFNGLCOMPILESHADERPROC)                                       \
    X(glCreateProgram, PFNGLCREATEPROGRAMPROC)                                       \
    X(glCreateShader, PFNGLCREATESHADERPROC)                                         \
    X(glDeleteShader, PFNGLDELETESHADERPROC)                                         \
    X(glDeleteSync, PFNGLDELETESYNCPROC)                                             \
    X(glDrawElementsBaseVertex, PFNGLDRAWELEMENTSBASEVERTEXPROC)                     \
    X(glEnableVertexAttribArray, PFNGLENABLEVERTEXATTRIBARRAYPROC)                   \
    X(glFenceSync, PFNGLFENCESYNCPROC)                                               \
    X(glFramebufferRenderbuffer, PFNGLFRAMEBUFFERRENDERBUFFERPROC)                   \
    X(glFramebufferTexture2D, PFNGLFRAMEBUFFERTEXTURE2DPROC)                         \
    X(glGenBuffers, PFNGLGENBUFFERSPROC)                                             \
    X(glGenFramebuffers, PFNGLGENFRAMEBUFFERSPROC)                                   \
    X(glGenerateMipmap, PFNGLGENERATEMIPMAPPROC)                                     \
    X(glGenRenderbuffers, PFNGLGENRENDERBUFFERSPROC)                                 \
    X(glGenVertexArrays, PFNGLGENVERTEXARRAYSPROC)                                   \
    X(glGetProgramInfoLog, PFNGLGETPROGRAMINFOLOGPROC)                               \
    X(glGetProgramiv, PFNGLGETPROGRAMIVPROC)                                         \
    X(glGetShaderInfoLog, PFNGLGETSHADERINFOLOGPROC)                                 \
    X(glGetShaderiv, PFNGLGETSHADERIVPROC)                                           \
    X(glGetUniformBlockIndex, PFNGLGETUNIFORMBLOCKINDEXPROC)                         \
    X(glGetUniformLocation, PFNGLGETUNIFORMLOCATIONPROC)                             \
    X(glLinkProgram, PFNGLLINKPROGRAMPROC)                                           \
    X(glMapBufferRange, PFNGLMAPBUFFERRANGEPROC)                                     \
    X(glRenderbufferStorage, PFNGLRENDERBUFFERSTORAGEPROC)                           \
    X(glShaderSource, PFNGLSHADERSOURCEPROC)                                         \
    X(glUniform1i, PFNGLUNIFORM1IPROC)                                               \
    X(glUniform4f, PFNGLUNIFORM4FPROC)                                               \
    X(glUniformBlockBinding, PFNGLUNIFORMBLOCKBINDINGPROC)                           \
    X(glUnmapBuffer, PFNGLUNMAPBUFFERPROC)                                           \
    X(glUseProgram, PFNGLUSEPROGRAMPROC)                                             \
    X(glVertexAttribPointer, PFNGLVERTEXATTRIBPOINTERPROC)

#define GL_DECLARE(name, type) extern type p_##name;
GL_FUNCS(GL_DECLARE)
#undef GL_DECLARE
#define glActiveTexture p_glActiveTexture
#define glAttachShader p_glAttachShader
#define glBindBuffer p_glBindBuffer
#define glBindBufferRange p_glBindBufferRange
#define glBindFramebuffer p_glBindFramebuffer
#define glBindRenderbuffer p_glBindRenderbuffer
#define glBindVertexArray p_glBindVertexArray
#define glBlendEquation p_glBlendEquation
#define glBlitFramebuffer p_glBlitFramebuffer
#define glBufferData p_glBufferData
#define glBufferStorage p_glBufferStorage
#define glCheckFramebufferStatus p_glCheckFramebufferStatus
#define glClientWaitSync p_glClientWaitSync
#define glCompileShader p_glCompileShader
#define glCreateProgram p_glCreateProgram
#define glCreateShader p_glCreateShader
#define glDeleteShader p_glDeleteShader
#define glDeleteSync p_glDeleteSync
#define glDrawElementsBaseVertex p_glDrawElementsBaseVertex
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glFenceSync p_glFenceSync
#define glFramebufferRenderbuffer p_glFramebufferRenderbuffer
#define glFramebufferTexture2D p_glFramebufferTexture2D
#define glGenBuffers p_glGenBuffers
#define glGenFramebuffers p_glGenFramebuffers
#define glGenerateMipmap p_glGenerateMipmap
#define glGenRenderbuffers p_glGenRenderbuffers
#define glGenVertexArrays p_glGenVertexArrays
#define glGetProgramInfoLog p_glGetProgramInfoLog
#define glGetProgramiv p_glGetProgramiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glGetShaderiv p_glGetShaderiv
#define glGetUniformBlockIndex p_glGetUniformBlockIndex
#define glGetUniformLocation p_glGetUniformLocation
#define glLinkProgram p_glLinkProgram
#define glMapBufferRange p_glMapBufferRange
#define glRenderbufferStorage p_glRenderbufferStorage
#define glShaderSource p_glShaderSource
#define glUniform1i p_glUniform1i
#define glUniform4f p_glUniform4f
#define glUniformBlockBinding p_glUniformBlockBinding
#define glUnmapBuffer p_glUnmapBuffer
#define glUseProgram p_glUseProgram
#define glVertexAttribPointer p_glVertexAttribPointer

/* fills the pointers from the current context; 0 (and a message) if any is missing */
int gl_load(void *(*get)(const char *));
#endif
