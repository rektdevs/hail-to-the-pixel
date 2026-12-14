// Kept apart from raylib headers: on Windows <windows.h> clashes with raylib names.
#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  define NOGDI
#  define NOUSER
#  include <windows.h>
#  include <GL/gl.h>
#elif defined(__EMSCRIPTEN__)
#  include <GLES3/gl3.h>
#elif defined(__APPLE__)
#  include <OpenGL/gl.h>
#else
#  include <GL/gl.h>
#endif

void ClearDepthOnly() {
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
}
