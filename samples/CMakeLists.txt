# The Vayu showcase: one game, built for Android (as libvayu_app.so, loaded by NativeActivity) and for
# desktop (a headless runner that renders with the software device and saves screenshots).
add_library(vayu_showcase STATIC
  showcase/Showcase.cpp
  showcase/PhysicsScene.cpp
  showcase/Scene3D.cpp
  showcase/StressScene.cpp
  showcase/ProceduralAssets.cpp)
target_include_directories(vayu_showcase PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/showcase)
target_link_libraries(vayu_showcase PUBLIC vayu::engine)
vayu_set_warnings(vayu_showcase)

if(ANDROID)
  # The library name must match android.app.lib_name in AndroidManifest.xml.
  add_library(vayu_app SHARED showcase/main_android.cpp)
  target_link_libraries(vayu_app PRIVATE vayu_showcase)
  # native_app_glue is a static library: keep the entry point NativeActivity looks up.
  target_link_options(vayu_app PRIVATE "SHELL:-u ANativeActivity_onCreate")
  # Phones with 16 KB memory pages need native libraries aligned to 16 KB (harmless on 4 KB devices).
  target_link_options(vayu_app PRIVATE "-Wl,-z,max-page-size=16384")
  vayu_set_warnings(vayu_app)
else()
  add_executable(showcase_headless showcase/main_headless.cpp)
  target_link_libraries(showcase_headless PRIVATE vayu_showcase)
  vayu_set_warnings(showcase_headless)
  if(VAYU_BUILD_TESTS)
    add_test(NAME showcase_selftest
             COMMAND showcase_headless --selftest ${CMAKE_CURRENT_BINARY_DIR}/screenshots)
  endif()
endif()
