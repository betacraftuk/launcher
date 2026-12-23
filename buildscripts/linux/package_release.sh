#!/bin/sh

qt_path="$1"
linuxdeploy_path="$2"
version="$3"
build_path='build/Release-linux-x86_64'
appdir_path='build/AppDir'
appimage_path="build/Betacraft-$version-linux-amd64.AppImage"
generated_appimage_path='Betacraft-x86_64.AppImage'

rm -rf "$appdir_path"
mkdir -p "$appdir_path/usr/bin" "$appdir_path/usr/share/applications" "$appdir_path/usr/share/icons/hicolor/256x256/apps"

cp "$build_path/ui-qt6/Betacraft" "$appdir_path/usr/bin/"
cp 'ui-qt6/assets/linux/betacraft-launcher.desktop' "$appdir_path/usr/share/applications/"
cp 'ui-qt6/assets/linux/betacraft-launcher.png' "$appdir_path/usr/share/icons/hicolor/256x256/apps/"

rm -f "$appimage_path" "$generated_appimage_path"
export QMAKE="$qt_path/bin/qmake"
export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP=1
export PATCHELF="$PWD/buildscripts/linux/patchelf_noop.sh"

system_library_patterns=$({ find "$qt_path/lib" "$qt_path/plugins" -type f -name '*.so*' -print 2>/dev/null; printf '%s\n' "$appdir_path/usr/bin/Betacraft"; } | while IFS= read -r elf_file; do
    ldd "$elf_file" 2>/dev/null || true
done | awk '/=> \/[^ ]+/ { print $3 } /^[[:space:]]*\/[^ ]+\.so/ { print $1 }' | while IFS= read -r library_path; do
    case "$library_path" in
        /lib/*|/lib64/*|/usr/lib/*|/usr/lib64/*) basename "$library_path" ;;
    esac
done | sort -u | paste -sd ';' -)
export LINUXDEPLOY_EXCLUDED_LIBRARIES="$system_library_patterns"
if ! "$linuxdeploy_path" --appdir "$appdir_path" --custom-apprun 'buildscripts/linux/app_run.sh' --executable "$appdir_path/usr/bin/Betacraft" --desktop-file "$appdir_path/usr/share/applications/betacraft-launcher.desktop" --icon-file 'ui-qt6/assets/linux/betacraft-launcher.png' --plugin qt --output appimage; then
    printf 'Failed to create AppImage\n'
    exit 1
fi

if [ ! -e "$generated_appimage_path" ]; then
    printf 'linuxdeploy did not create an AppImage\n'
    exit 1
fi
mv "$generated_appimage_path" "$appimage_path"
