#!/bin/sh
# Compiles (without linking) the Android-only sources against hand-written stand-ins for the NDK headers,
# so that typos and type errors show up on a desktop PC in seconds instead of in a Gradle build.
# It proves nothing about run-time behaviour on a phone and the stubs only cover the functions that Vayu
# uses; the real build is tools/../platform/android (see ANDROID.md).
#
#   tools/android_stubs/syntax_check.sh [c++ compiler]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
cxx=${1:-${CXX:-c++}}
status=0
for source in \
    engine/src/audio/AAudioDevice.cpp \
    engine/src/platform/android/AndroidFileSystem.cpp \
    engine/src/platform/android/AndroidHost.cpp \
    samples/showcase/main_android.cpp; do
  printf '%s ... ' "$source"
  if "$cxx" -std=c++17 -fsyntax-only -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Werror \
        -DANDROID -DVAYU_HAS_AAUDIO=1 -DVAYU_HAS_GLES3=1 \
        -I"$root/engine/include" -I"$root/samples/showcase" \
        -isystem "$here" -isystem "$root/tools/gl_stub" "$root/$source"; then
    echo ok
  else
    status=1
  fi
done
exit $status
