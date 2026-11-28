#include "gl.h"
#include <SDL.h>
#include <cstdio>
#include <cstring>

#define GL_DEF(ret, name, args) PFN_gl##name gl##name = nullptr;
GL_FUNCS(GL_DEF)
#undef GL_DEF

bool glLoad() {
  bool ok = true;
#define GL_GET(ret, name, args) \
  gl##name = (PFN_gl##name)SDL_GL_GetProcAddress("gl" #name); \
  if (!gl##name) { fprintf(stderr, "gl: missing gl%s\n", #name); ok = false; }
  GL_FUNCS(GL_GET)
#undef GL_GET
  return ok;
}

bool glHasExtension(const char *name) {
  GLint n = 0;
  glGetIntegerv(GL_NUM_EXTENSIONS, &n);
  for (GLint i = 0; i < n; i++) {
    const char *e = (const char *)glGetStringi(GL_EXTENSIONS, i);
    if (e && !strcmp(e, name)) return true;
  }
  return false;
}
