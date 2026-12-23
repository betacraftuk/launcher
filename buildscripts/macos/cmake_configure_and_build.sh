#!/bin/sh

qt_path="$1"
cmake_path="$2"
osx_target="$3"
osx_arch="$4"
os_arch="$5"
version="$6"

build_path="build/Release-macos-$osx_target-$os_arch"
osx_sdk_path=$(xcrun --sdk macosx --show-sdk-path)

qt_path="$(cd "$qt_path" && pwd -P)"
build_jobs="$(sysctl -n hw.ncpu)"

if ! "$cmake_path" --log-level=WARNING -DCMAKE_OSX_SYSROOT="$osx_sdk_path" -DCMAKE_BUILD_TYPE=Release -DCMAKE_MODULE_PATH="$qt_path/lib/cmake" -DCMAKE_PREFIX_PATH="$qt_path" -DQt6_DIR="$qt_path/lib/cmake/Qt6" -DCMAKE_OSX_DEPLOYMENT_TARGET="$osx_target" -DCMAKE_OSX_ARCHITECTURES="$osx_arch" -DBETACRAFT_VERSION="$version" -S. -B"$build_path" -G Ninja; then
    printf 'Failed to configure\n'
    exit 1
fi
if ! "$cmake_path" --build "$build_path" --config Release --target betacraft-launcher --parallel "$build_jobs"; then
    printf 'Failed to build\n'
    exit 1
fi

app_path="$build_path/ui-qt6/Betacraft.app"
if ! "$qt_path/bin/macdeployqt" "$app_path"; then
    printf 'Failed to deploy\n'
    exit 1
fi

xattr -cr "$app_path"

if ! codesign --force --deep --sign - "$app_path"; then
    printf 'Failed to sign\n'
    exit 1
fi
if ! codesign --verify "$app_path"; then
    printf 'Failed to verify signature\n'
    exit 1
fi
