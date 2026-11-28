# Vayu engine library.
file(GLOB VAYU_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/src/*/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/headless/*.cpp)

# Backends that need platform headers are opt-in below.
list(FILTER VAYU_SOURCES EXCLUDE REGEX "/gfx/GLES3Device\\.cpp$")
list(FILTER VAYU_SOURCES EXCLUDE REGEX "/audio/AAudioDevice\\.cpp$")

if(ANDROID)
  set(_vayu_gles_default ON)
else()
  set(_vayu_gles_default OFF)
endif()
option(VAYU_WITH_GLES3 "Build the OpenGL ES 3 renderer backend" ${_vayu_gles_default})
set(VAYU_GLES_INCLUDE_DIR "" CACHE PATH "Extra include dir holding GLES3/ and EGL/ headers (desktop GLES builds)")
set(VAYU_GLES_LIBRARIES "GLESv2;EGL" CACHE STRING "Libraries to link for desktop GLES builds")

add_library(vayu_engine STATIC ${VAYU_SOURCES})
add_library(vayu::engine ALIAS vayu_engine)
target_include_directories(vayu_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(vayu_engine PUBLIC cxx_std_17)
find_package(Threads REQUIRED)
target_link_libraries(vayu_engine PUBLIC Threads::Threads)
vayu_set_warnings(vayu_engine)

if(VAYU_WITH_GLES3)
  target_sources(vayu_engine PRIVATE src/gfx/GLES3Device.cpp)
  target_compile_definitions(vayu_engine PUBLIC VAYU_HAS_GLES3=1)
  if(NOT ANDROID)
    if(VAYU_GLES_INCLUDE_DIR)
      target_include_directories(vayu_engine SYSTEM PRIVATE ${VAYU_GLES_INCLUDE_DIR})
    endif()
    target_link_libraries(vayu_engine PUBLIC ${VAYU_GLES_LIBRARIES})
  endif()
endif()

if(ANDROID)
  # NativeActivity glue shipped with the NDK.
  if(DEFINED ANDROID_NDK)
    set(_vayu_ndk "${ANDROID_NDK}")
  else()
    set(_vayu_ndk "${CMAKE_ANDROID_NDK}")
  endif()
  set(_vayu_glue_dir "${_vayu_ndk}/sources/android/native_app_glue")
  add_library(vayu_native_app_glue STATIC ${_vayu_glue_dir}/android_native_app_glue.c)
  target_include_directories(vayu_native_app_glue PUBLIC ${_vayu_glue_dir})

  target_sources(vayu_engine PRIVATE
    src/audio/AAudioDevice.cpp
    src/platform/android/AndroidHost.cpp
    src/platform/android/AndroidFileSystem.cpp)
  target_compile_definitions(vayu_engine PUBLIC VAYU_HAS_AAUDIO=1)
  target_link_libraries(vayu_engine PUBLIC vayu_native_app_glue android log EGL GLESv3 aaudio)
endif()
