cmake_minimum_required(VERSION 3.18)
project(VayuEngine VERSION 0.1.0 LANGUAGES C CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(VAYU_IS_TOP_LEVEL ON)
else()
  set(VAYU_IS_TOP_LEVEL OFF)
endif()

option(VAYU_BUILD_TESTS        "Build the unit tests"                      ${VAYU_IS_TOP_LEVEL})
option(VAYU_BUILD_SAMPLES      "Build the sample games"                    ON)
option(VAYU_WARNINGS_AS_ERRORS "Treat compiler warnings as errors"         OFF)
option(VAYU_SANITIZE           "Enable ASan + UBSan (desktop builds only)" OFF)
set(VAYU_ANDROID_SAMPLE "bouncy_balls" CACHE STRING "Sample packaged into the Android app")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(VAYU_SANITIZE AND NOT ANDROID)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

# Strict warnings for every first-party target.
function(vayu_set_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
    if(VAYU_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor)
    if(VAYU_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

add_subdirectory(engine)

if(VAYU_BUILD_SAMPLES)
  add_subdirectory(samples)
endif()

if(VAYU_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
