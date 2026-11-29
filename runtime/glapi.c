/* GL entry points on Windows (see glapi.h); nothing to do elsewhere. */
#ifdef _WIN32
#include <stdio.h>
#include "glapi.h"

#define GL_DEFINE(name, type) type p_##name;
GL_FUNCS(GL_DEFINE)
#undef GL_DEFINE

int gl_load(void *(*get)(const char *)) {
    int ok = 1;
#define GL_RESOLVE(name, type)                                                    \
    if (!(p_##name = (type)get(#name))) {                                         \
        fprintf(stderr, "gl: driver has no %s (OpenGL 4.4 or newer is needed)\n", #name); \
        ok = 0;                                                                   \
    }
    GL_FUNCS(GL_RESOLVE)
#undef GL_RESOLVE
    return ok;
}
#endif
