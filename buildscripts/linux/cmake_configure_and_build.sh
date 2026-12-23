#!/bin/sh

qt_path="$1"
cmake_path="$2"
version="$3"
build_path='build/Release-linux-x86_64'

qt_path="$(cd "$qt_path" && pwd -P)"
build_jobs="$(nproc 2>/dev/null || echo 1)"
printf 'Build jobs: %s\n' "$build_jobs"

if ! "$cmake_path" --log-level=WARNING -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt_path" -DQt6_DIR="$qt_path/lib/cmake/Qt6" -DBETACRAFT_VERSION="$version" -S. -B"$build_path" -G Ninja; then
    printf 'Failed to configure\n'
    exit 1
fi
if ! "$cmake_path" --build "$build_path" --target betacraft-launcher --parallel "$build_jobs"; then
    printf 'Failed to build\n'
    exit 1
fi
