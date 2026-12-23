#!/bin/sh

iteration=0

get_version()
{
    if [ $iteration = 0 ]; then
        echo "$version"
    else
        echo "$version-$iteration"
    fi
}

define_dmg_path()
{
    dmg_path="build/Betacraft-$(get_version)-macos-$os_arch.dmg"
    if [ -e "$dmg_path" ]; then
        $((iteration+=1))
        define_dmg_path
    fi
}

osx_target="$1"
os_arch="$2"
version="$3"

full_target="$osx_target-$os_arch"

build_path="build/Release-macos-$full_target/ui-qt6"
app_path='Betacraft.app'

if [ -e 'build/temp.dmg' ]; then
    rm 'build/temp.dmg'
fi

hdiutil create 'build/temp.dmg' -ov -volname "Betacraft" -fs APFS -size 100m
hdiutil attach 'build/temp.dmg' -nobrowse -noverify -noautoopen -mountpoint /Volumes/temp-betacraft

cp -R 'buildscripts/macos/app/' '/Volumes/temp-betacraft/'
cp -R "$build_path/$app_path/" '/Volumes/temp-betacraft/Betacraft.app'
ln -s '/Applications' '/Volumes/temp-betacraft/Applications'

mv '/Volumes/temp-betacraft/DS_Store' '/Volumes/temp-betacraft/.DS_Store'

SetFile -c icnC "/Volumes/temp-betacraft/.VolumeIcon.icns"
SetFile -a C "/Volumes/temp-betacraft"

hdiutil detach '/Volumes/temp-betacraft'

define_dmg_path
hdiutil convert 'build/temp.dmg' -ov -format ULFO -imagekey zlib-level=9 -o "$dmg_path"

rm 'build/temp.dmg'

zip_path="build/Betacraft-$(get_version)-macos-$os_arch.zip"
rm -f "$zip_path"
ditto -c -k --keepParent "$build_path/$app_path" "$zip_path"
