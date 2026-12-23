Function GetNativeArch {
	$arch_result = (Get-CimInstance Win32_operatingsystem).OSArchitecture
	if ($arch_result.Contains('ARM') -and $arch_result.Contains('64')) {
		$native_arch = 'aarch64'
	} elseif ($arch_result.Contains('64')) {
		$native_arch = 'x86_64'
	} elseif ($arch_result.Contains('32')) {
		$native_arch = 'x86'
		# NOTE: '32' can also return on Windows armv7, without indication of ARM
	}
	return "$native_arch"
}

Function GetToolchainPathForQtVer {
	param ($qt_variant, $qtDir='C:/Qt')
	$qt_ver, $toolchain = $qt_variant.split('/')
	if ($qt_ver -eq '6.8.3') {
		if ($toolchain -ceq 'mingw') {
			$toolchain_path = "$qtDir/Tools/mingw1310_64"
		} elseif ($toolchain -ceq 'msvc2022') {
			$toolchain_path = 'skip'
		}
	}
	
	return "$toolchain`:$toolchain_path"
}
