Import-Module .\buildscripts\windows\util.ps1

$qt_path = $args[0]
$qt_host = $args[1]
$cmake_path = $args[2]
$os_arch = $args[3]
$win_os_arch = $args[4]
$toolchain = $args[5]
$toolchain_path = $args[6]
$version = $args[7]

$qt_path = $qt_path -replace '\\', '/'
$qt_host = $qt_host -replace '\\', '/'
$toolchain_path = $toolchain_path -replace '\\', '/'
$build_jobs = [Environment]::ProcessorCount
Write-Output "Build jobs: $build_jobs"

if (Test-Path -PathType Container -Path "build\temp") {
	Remove-Item -Recurse -Force "build\temp"
}

$cpr_patch_path = (Resolve-Path 'buildscripts/windows/patches/cpr-zlib-alias.patch').Path -replace '\\', '/'
git -C core/externals/cpr apply --check $cpr_patch_path 2>$null
if ($LastExitCode -eq 0) {
	git -C core/externals/cpr apply $cpr_patch_path
	if ($LastExitCode -ne 0) {
		exit $LastExitCode
	}
} else {
	git -C core/externals/cpr apply --reverse --check $cpr_patch_path 2>$null
	if ($LastExitCode -ne 0) {
		Write-Error 'cpr zlib patch failed'
		exit 1
	}
}

if ($toolchain.Contains('mingw')) {
	$c_compiler_path = "$toolchain_path/bin/gcc.exe"
	$cpp_compiler_path = "$toolchain_path/bin/g++.exe"
	$compiler_args = @(
		"-DCMAKE_C_COMPILER=$c_compiler_path",
		"-DCMAKE_CXX_COMPILER=$cpp_compiler_path"
	)

	$cmake_generator = @('-G', 'Ninja')
	$msvc_hack = @()
} elseif ($toolchain -ceq 'msvc2022') {
	$compiler_args = @()

	$cmake_generator = @('-G', 'Visual Studio 17 2022', '-A', $win_os_arch)

	# Compiling libarchive with MSVC fails without these because it fails to test for them for some reason
	$msvc_hack = @('-DHAVE_WCSCPY=ON', '-DHAVE_WCSCMP=ON', '-DHAVE_WCSLEN=ON')
}

$project_root = (Get-Location).Path -replace '\\', '/'
$zlib_src_path = "$project_root/build/zlib"
$zlib_build_path = "$zlib_src_path/build-windows-$toolchain-$os_arch"
$zlib_install_path = "$project_root/build/zlib-windows-$toolchain-$os_arch"

if (!(Test-Path -PathType Leaf -Path "$zlib_src_path/CMakeLists.txt")) {
	$null = New-Item -ItemType Directory -Path $zlib_src_path -Force
	Invoke-WebRequest -Uri 'https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz' -OutFile 'build/zlib-1.3.2.tar.gz' -ErrorAction Stop
	$zlib_sha256 = (Get-FileHash -Algorithm SHA256 -Path 'build/zlib-1.3.2.tar.gz' -ErrorAction Stop).Hash
	if ($zlib_sha256 -ne 'bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16') {
		Remove-Item -Path 'build/zlib-1.3.2.tar.gz'
		Write-Error "zlib SHA-256 mismatch: $zlib_sha256"
		exit 1
	}
	tar -xf 'build/zlib-1.3.2.tar.gz' --strip-components=1 -C $zlib_src_path
	Remove-Item -Path 'build/zlib-1.3.2.tar.gz'
}

if (!(Test-Path -PathType Leaf -Path "$zlib_install_path/include/zlib.h")) {
	$zlib_cmake_args = @(
		'-DBUILD_SHARED_LIBS=OFF',
		'-DBUILD_TESTING=OFF',
		'-DZLIB_BUILD_TESTING=OFF',
		'-DCMAKE_BUILD_TYPE=Release',
		"-DCMAKE_INSTALL_PREFIX=$zlib_install_path",
		"-S$zlib_src_path",
		"-B$zlib_build_path"
	) + $compiler_args + $cmake_generator

	& $cmake_path $zlib_cmake_args
	if (!($LastExitCode -eq 0)) {
		exit $LastExitCode
	}
	& $cmake_path @('--build', $zlib_build_path, '--parallel', $build_jobs, '--config', 'Release', '--target', 'install')
	if (!($LastExitCode -eq 0)) {
		exit $LastExitCode
	}
}

# Build the launcher
$build_path = "build/Release-windows-$toolchain-$os_arch"

$cmake_args = @(
	'-DBUILD_SHARED_LIBS=OFF',
	'-DCMAKE_BUILD_TYPE=Release',
	"-DCMAKE_MODULE_PATH=$qt_path/lib/cmake",
	"-DCMAKE_PREFIX_PATH=$qt_path",
	'-U', 'ZLIB_*',
	"-DZLIB_ROOT=$zlib_install_path",
	"-DBETACRAFT_VERSION=$version",
	"-DQT_HOST_PATH=$qt_host",
	'-S.',
	"-B$build_path"
) + $compiler_args + $cmake_generator + $msvc_hack

& $cmake_path $cmake_args
& $cmake_path @('--build', $build_path, '--parallel', $build_jobs, '--config', 'Release', '--target', 'betacraft-launcher')

if ($toolchain.Contains('mingw')) {
	$app_path = "$build_path/ui-qt6/Betacraft.exe"
} elseif ($toolchain.Contains('msvc')) {
	$app_path = "$build_path/ui-qt6/Release/Betacraft.exe"
}

$native_arch = GetNativeArch

if ($os_arch -eq 'x86_64') {
	$windeployqt_path = "$qt_path/bin/windeployqt"
} elseif ($os_arch -eq 'aarch64' -and $native_arch -eq 'x86_64') {
	if ($qt_path.Contains('msvc')) {
		$windeployqt_path = "$qt_path/../msvc2022_64/bin/windeployqt"
	} elseif ($qt_path.Contains('mingw')) {
		$windeployqt_path = "$qt_path/../mingw_64/bin/windeployqt"
	}
}

& $windeployqt_path @(
	$app_path,
	'--force',
	'--no-translations',
	'--dir',
	'build/temp',
	'--libdir',
	'build/temp',
	'--no-opengl-sw',
	'--no-system-d3d-compiler',
	'--no-system-dxc-compiler',
	'--skip-plugin-types',
	'generic,networkinformation,tls'
)
