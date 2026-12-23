#!/bin/sh

cmake_build_script_path='buildscripts/linux/cmake_configure_and_build.sh'
package_release_script_path='buildscripts/linux/package_release.sh'
qt_version='6.8.3'
linuxdeploy_url='https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage'
linuxdeploy_sha256='c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d'
linuxdeploy_qt_plugin_url='https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage'
linuxdeploy_qt_plugin_sha256='cfc1055b2b9dbc08412b579f20990b7b41a17b61beaa5847dc9477c96c9e9617'
appimage_runtime_url='https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64'
appimage_runtime_sha256='2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d'

usage='Betacraft v2 Linux build script
-h, --help

    Displays this help page.

--verbose

    Enables verbose mode, printing additional information.

-v, --version

    Sets the version to package the AppImage as.

-q, --qt-dir /path/to/Qt

    Specifies a custom path to Qt. Either the Qt root containing
    6.8.3/gcc_64 or the 6.8.3/gcc_64 directory may be passed.

-c, --cmake /path/to/cmake

    Specifies a custom path to the cmake executable.

-l, --linuxdeploy /path/to/linuxdeploy

    Specifies a custom path to the linuxdeploy AppImage. Its Qt plugin must
    be alongside it as linuxdeploy-plugin-qt-x86_64.AppImage.
'

verify_sha256() {
    [ "$(sha256sum "$1" | cut -d ' ' -f 1)" = "$2" ]
}

fetch_tool() {
    if [ -f "$1" ] && verify_sha256 "$1" "$3"; then
        return 0
    fi
    curl --fail --location --retry 3 --output "$1.part" "$2" || return 1
    if ! verify_sha256 "$1.part" "$3"; then
        printf >&2 'SHA-256 mismatch for %s\nExpected: %s\nActual:   %s\n' "$2" "$3" "$(sha256sum "$1.part" | cut -d ' ' -f 1)"
        rm -f "$1.part"
        return 1
    fi
    mv -f "$1.part" "$1"
}

user_version="v2-$(date '+%Y-%m-%d')"
user_verbose=false

if [ $# = 0 ]; then
    printf '%s\n' "$usage"
    exit 0
fi

while [ $# -ne 0 ]; do
    case "$1" in
        --) shift; break ;;
        -h|--help) printf '%s\n' "$usage"; exit 0 ;;
        --verbose) user_verbose=true ;;
        -v|--version) shift; user_version="$1" ;;
        -v=*|--version=*) user_version="${1#*=}" ;;
        -q|--qt-dir) shift; user_qt_dir="$1" ;;
        -q=*|--qt-dir=*) user_qt_dir="${1#*=}" ;;
        -c|--cmake) shift; user_cmake_path="$1" ;;
        -c=*|--cmake=*) user_cmake_path="${1#*=}" ;;
        -l|--linuxdeploy) shift; user_linuxdeploy_path="$1" ;;
        -l=*|--linuxdeploy=*) user_linuxdeploy_path="${1#*=}" ;;
        -*) printf >&2 "Unknown option '%s'\n" "$1"; exit 2 ;;
        *) break ;;
    esac
    shift
done

: "${user_qt_dir:=$HOME/Qt}"
if [ -d "$user_qt_dir/lib/cmake" ]; then
    qt_path="$user_qt_dir"
elif [ -d "$user_qt_dir/gcc_64/lib/cmake" ]; then
    qt_path="$user_qt_dir/gcc_64"
elif [ -d "$user_qt_dir/$qt_version/gcc_64/lib/cmake" ]; then
    qt_path="$user_qt_dir/$qt_version/gcc_64"
else
    printf >&2 'Unable to find Qt %s for Linux. Pass it with --qt-dir /path/to/Qt.\n' "$qt_version"
    exit 1
fi

: "${user_cmake_path:=$(command -v cmake)}"
if [ -z "$user_cmake_path" ] || [ ! -x "$user_cmake_path" ]; then
    printf >&2 'Could not find cmake. Pass it with --cmake /path/to/cmake.\n'
    exit 1
fi

mkdir -p 'build/tools'
appimage_runtime_path="$PWD/build/tools/runtime-x86_64"
fetch_tool "$appimage_runtime_path" "$appimage_runtime_url" "$appimage_runtime_sha256" || exit 1
export LDAI_RUNTIME_FILE="$appimage_runtime_path"

if [ -n "$user_linuxdeploy_path" ]; then
    linuxdeploy_path="$user_linuxdeploy_path"
else
    linuxdeploy_path='build/tools/linuxdeploy-x86_64.AppImage'
    linuxdeploy_qt_plugin_path='build/tools/linuxdeploy-plugin-qt-x86_64.AppImage'
    fetch_tool "$linuxdeploy_path" "$linuxdeploy_url" "$linuxdeploy_sha256" || exit 1
    fetch_tool "$linuxdeploy_qt_plugin_path" "$linuxdeploy_qt_plugin_url" "$linuxdeploy_qt_plugin_sha256" || exit 1
    chmod +x "$linuxdeploy_path" "$linuxdeploy_qt_plugin_path"
fi
if [ ! -x "$linuxdeploy_path" ]; then
    printf >&2 'Could not find linuxdeploy. Pass it with --linuxdeploy /path/to/linuxdeploy.\n'
    exit 1
fi

if [ "$user_verbose" = true ]; then
    printf 'Qt path: %s\n' "$qt_path"
    printf 'CMake path: %s\n' "$user_cmake_path"
    printf 'linuxdeploy path: %s\n' "$linuxdeploy_path"
    printf 'Target: Linux x86_64\n'
fi

total_build_start_time=$(date +%s)
"$cmake_build_script_path" "$qt_path" "$user_cmake_path" "$user_version" || exit 1
"$package_release_script_path" "$qt_path" "$linuxdeploy_path" "$user_version" || exit 1
total_build_end_time=$(date +%s)
printf 'Total build time: %ss\n' "$((total_build_end_time - total_build_start_time))"
