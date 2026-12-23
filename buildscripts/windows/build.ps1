param (
	[switch]$help = $false,
	[switch]$verbose = $false,
	
	[ValidateSet('6.8.3/mingw', '6.8.3/msvc2022')][string]$x86_64 = '',
	[ValidateSet('6.8.3/mingw', '6.8.3/msvc2022')][string]$aarch64 = '',
	
	[string]$version = "2.0.0-dev.$(Get-Date -AsUTC -Format 'yyyyMMdd')",
	
	[int]$discordToken = 0,
	[string]$microsoftToken = '',
	
	[string]$qtDir = 'C:/Qt',
	[string]$cmake = "$qtDir/Tools/CMake_64/bin/cmake.exe"
)

. .\buildscripts\windows\util.ps1

# Constants
$cmake_build_script_path = 'buildscripts/windows/cmake_configure_and_build'
$package_release_script_path = 'buildscripts/windows/package_release'

# ----------------------
# Test for Qt directory
# ----------------------

if (!(Test-Path -PathType Container -Path $qtDir)) {
	if ($PSBoundParameters.ContainsKey("qtDir")) {
		Write-Error "Could not find specified Qt directory: '$qtDir'"
		exit 1
	} else {
		Write-Error "Could not find default Qt directory. Pass it to the script using option '-qtDir X:/path/to/Qt'"
		exit 1
	}
}

if ($verbose) {
	Write-Output "Path to Qt directory: $qtDir"
}

# ---------------
# Test for CMake
# ---------------

if (!($PSBoundParameters.ContainsKey("cmake"))) {
	if (!(Test-Path -PathType Leaf -Path $cmake)) {
		$win_shell_cmake_path = (Get-Command -ErrorAction 'SilentlyContinue' 'cmake').Path
		if (!($win_shell_cmake_path)) {
			Write-Error "Could not find cmake. Install it with Qt Maintenance Tool, or pass it to the script using option '-cmake [X:/path/to/cmake.exe]'"
			exit 1
		} else {
			Write-Warning "Warning: Qt CMake is not installed. Consider installing it through Qt Maintenance Tool for best support."
			$cmake = $win_shell_cmake_path
		}
	}
} else {
	if (!(Test-Path -PathType Leaf -Path $cmake)) {
		Write-Error "Could not find cmake at given path: '$cmake'"
		exit 1
	}
}

if ($verbose) {
	Write-Output "Path to CMake: $cmake"
}

# ---------------------
# Test for Qt versions
# ---------------------

if ($aarch64) {
	$qt_ver, $toolchain = $aarch64.split('/')
	$qt_folder_prefix = "$qt_ver/$toolchain"

	$qt_aarch64_folder = "$qtDir/" + $qt_folder_prefix + '_arm64'
	if (!(Test-Path -PathType Container -Path $qt_aarch64_folder)) {
		Write-Error "Unable to build; no Qt '$qt_aarch64_folder' installed."
		exit 1
	}
	
	if (GetNativeArch -eq 'x86_64') {
		$qt_host_folder = "$qtDir/" + $qt_folder_prefix + '_64'
		if (!(Test-Path -PathType Container -Path $qt_host_folder)) {
			Write-Error "Unable to build; no Qt '$qt_host_folder' installed."
			exit 1
		}
	}
}

if ($x86_64) {
	$qt_ver, $toolchain = $x86_64.split('/')
	$qt_folder_prefix = "$qt_ver/$toolchain"

	$qt_x86_64_folder = "$qtDir/" + $qt_folder_prefix + '_64'
	$qt_host_folder = $qt_x86_64_folder
	if (!(Test-Path -PathType Container -Path $qt_x86_64_folder)) {
		Write-Error "Unable to build; no Qt '$qt_x86_64_folder' installed."
		exit 1
	}
}

if ($verbose) {
	Write-Output "Qt specified and found for arch aarch64: $qt_aarch64_folder"
	Write-Output "Qt specified and found for arch x86_64: $qt_x86_64_folder"
}

# ----------------
# Find toolchains
# ----------------

if ($aarch64) {
	$aarch64_toolchain_data = GetToolchainPathForQtVer $aarch64 $qtDir
	$aarch64_toolchain, $aarch64_toolchain_path = $aarch64_toolchain_data.split(':', 2)
}

if ($x86_64) {
	$x86_64_toolchain_data = GetToolchainPathForQtVer $x86_64 $qtDir
	$x86_64_toolchain, $x86_64_toolchain_path = $x86_64_toolchain_data.split(':', 2)
}

# ------
# Build
# ------

Function BuildLauncher{
	param ([string]$qt_path, [string]$qt_host, [string]$cmake, [string]$target_arch, [string]$toolchain, [string]$toolchain_path, [string]$launcher_version)
	
	if ($target_arch -eq 'aarch64') {
		$vs_target_arch = 'arm64'
	} elseif ($target_arch -eq 'x86_64') {
		$vs_target_arch = 'x64'
	}
	
	$build_start_time = $(get-date)
	
	& $cmake_build_script_path $qt_path $qt_host $cmake $target_arch $vs_target_arch $toolchain $toolchain_path $launcher_version
	
	if (!($LastExitCode -eq 0)) {
		Write-Error 'CMake failed. Exiting'
		exit 1
	}
	
	& $package_release_script_path $toolchain $toolchain_path $target_arch $launcher_version
	
	if (!($LastExitCode -eq 0)) {
		Write-Error 'Packaging release zip failed. Exiting'
		exit 1
	}
	
	Remove-Item -Path 'build\temp' -Recurse -Force
	
	$build_elapsed_time = $(get-date) - $build_start_time
	$build_elapsed_readable = "{0:HH:mm:ss}" -f ([datetime]$build_elapsed_time.Ticks)
	Write-Output "Build time for Windows 10 build 1809 $toolchain $target_arch is: $build_elapsed_readable"
}

if ($aarch64) {
	BuildLauncher $qt_aarch64_folder $qt_host_folder $cmake 'aarch64' $aarch64_toolchain $aarch64_toolchain_path $version
}

if ($x86_64) {
	BuildLauncher $qt_x86_64_folder $qt_host_folder $cmake 'x86_64' $x86_64_toolchain $x86_64_toolchain_path $version
}
