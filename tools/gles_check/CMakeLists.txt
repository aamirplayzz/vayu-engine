# Desktop check of the OpenGL ES back end (see main.cpp). Needs EGL and OpenGL ES 3 libraries - Mesa's
# software renderer is enough:
#
#   cmake -S . -B build-gles -DVAYU_WITH_GLES3=ON -DVAYU_BUILD_GLES_CHECK=ON
#   cmake --build build-gles --target gles_check
#   ./build-gles/tools/gles_check/gles_check out/
#
# Without the Khronos development headers installed, point VAYU_GLES_INCLUDE_DIR at tools/gl_stub and
# VAYU_GLES_LIBRARIES at the .so files (for example /usr/lib/x86_64-linux-gnu/libGLESv2.so.2;.../libEGL.so.1).
add_executable(gles_check main.cpp)
target_link_libraries(gles_check PRIVATE vayu_showcase)
if(VAYU_GLES_INCLUDE_DIR)
  target_include_directories(gles_check SYSTEM PRIVATE ${VAYU_GLES_INCLUDE_DIR})
endif()
vayu_set_warnings(gles_check)
