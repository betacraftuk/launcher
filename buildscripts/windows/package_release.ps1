$iteration = 0

Function GetVersion {
    if ($script:iteration -eq 0) {
        return "$version"
    } else {
        return "$version-" + $script:iteration
    }
}

Function DefineZipPath {
    $zip_path = "build\Betacraft-$(GetVersion)-windows-$release_arch.zip"
    if (Test-Path -Path $zip_path) {
        $script:iteration++
        DefineZipPath
    } else {
		$zip_path
	}
}

$toolchain = $args[0]
$toolchain_path = $args[1]
$os_arch = $args[2]
$version = $args[3]
$release_arch = if ($os_arch -eq 'x86_64') { 'amd64' } else { $os_arch }

$build_path = "build/Release-windows-$toolchain-$os_arch"

if ($toolchain.Contains('mingw')) {
	$app_path = "$build_path/ui-qt6/Betacraft.exe"
} elseif ($toolchain.Contains('msvc')) {
	$app_path = "$build_path/ui-qt6/Release/Betacraft.exe"
}

Copy-Item -Path $app_path -Destination 'build\temp'

$zlib_dlls = Get-ChildItem -Path "build\zlib-windows-$toolchain-$os_arch\bin" -Filter '*.dll' -ErrorAction SilentlyContinue
if ($zlib_dlls) {
	Copy-Item -Path $zlib_dlls.FullName -Destination 'build\temp'
}

if ($toolchain -ceq 'mingw') {
	Copy-Item -Path "$build_path\*" -Destination 'build\temp' -Include *.dll
} elseif ($toolchain.Contains('msvc')) {
	Copy-Item -Path "$build_path\ui-qt6\Release\*" -Destination 'build\temp' -Include *.dll
}

$zip_path = $(DefineZipPath)
Compress-Archive -Force build\temp\* "$zip_path"
