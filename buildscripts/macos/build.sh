#!/bin/sh

cmake_build_script_path='buildscripts/macos/cmake_configure_and_build.sh'
package_release_script_path='buildscripts/macos/package_release.sh'
qt_version='6.5.3'
osx_target='11.0'

usage='Betacraft v2 macOS build script
-h, --help

    Displays this help page.

--verbose

    Enables verbose mode, printing additional information.

-v, --version

    Sets the version to package the release archive as.

-q, --qt-dir /path/to/Qt

    Specifies custom path to Qt installation. Either the Qt root containing
    6.5.x/macos or the 6.5.x/macos directory may be passed.

-c, --cmake /path/to/cmake

    Specifies custom path to cmake executable.
'

user_version="v2-$(date '+%Y-%m-%d')"
user_verbose=false

if [ $# = 0 ]; then
    printf '%s\n' "$usage"
    exit 0
fi

while [ $# -ne 0 ]; do
    case "$1" in
        --)
            shift
            break
            ;;
        -h|--help)
            printf '%s\n' "$usage"
            exit 0
            ;;
        --verbose)
            user_verbose=true
            ;;
        -v|--version)
            shift
            user_version="$1"
            ;;
        -q|--qt-dir)
            shift
            user_qt_dir="$1"
            ;;
        -q=*|--qt-dir=*)
            user_qt_dir="${1#*=}"
            ;;
        -c|--cmake)
            shift
            user_cmake_path="$1"
            ;;
        -c=*|--cmake=*)
            user_cmake_path="${1#*=}"
            ;;
        -*)
            printf >&2 "Unknown option '%s'\n" "$1"
            exit 2
            ;;
        *)
            break
            ;;
    esac
    shift
done

if [ -z "$user_qt_dir" ]; then
    user_qt_dir="$HOME/Qt"
fi

if [ -d "$user_qt_dir/lib/cmake" ]; then
    qt_path="$user_qt_dir"
elif [ -d "$user_qt_dir/$qt_version/macos/lib/cmake" ]; then
    qt_path="$user_qt_dir/$qt_version/macos"
else
    printf >&2 'Unable to find Qt %s for macOS. Pass it with --qt-dir /path/to/Qt.\n' "$qt_version"
    exit 1
fi

if [ -z "$user_cmake_path" ]; then
    cmake_path="$(command -v cmake)"
else
    cmake_path="$user_cmake_path"
fi

if [ -z "$cmake_path" ] || [ ! -x "$cmake_path" ]; then
    printf >&2 "Could not find cmake. Pass it with --cmake /path/to/cmake.\n"
    exit 1
fi

if [ "$user_verbose" = true ]; then
    printf 'Qt path: %s\n' "$qt_path"
    printf 'CMake path: %s\n' "$cmake_path"
    printf 'Target: macOS %s universal\n' "$osx_target"
fi

total_build_start_time=$(date +%s)

if ! "$cmake_build_script_path" "$qt_path" "$cmake_path" "$osx_target" 'arm64;x86_64' 'universal' "$user_version"; then
    printf 'CMake failed. Exiting\n'
    exit 1
fi

if ! "$package_release_script_path" "$osx_target" 'universal' "$user_version"; then
    printf 'Packaging release dmg failed. Exiting\n'
    exit 1
fi

total_build_end_time=$(date +%s)
printf 'Total build time: %ss\n' "$(($total_build_end_time - $total_build_start_time))"
