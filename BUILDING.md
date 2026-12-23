# Building
These steps mirror the [CI workflows](.github/workflows), which produce the official builds.

| Platform | Architecture | Qt | Toolchain | CI runner |
| --- | --- | --- | --- | --- |
| [Windows](#windows) | amd64 | 6.8.3 | MinGW 13.1 | `windows-2022` |
| [macOS](#macos) | Universal (amd64 + aarch64) | 6.5.3 | Apple Clang | `macos-latest` |
| [Linux](#linux) | amd64 | 6.8.3 | GCC | `ubuntu-22.04` |

## Requirements
All platforms need:
- Git
- Ninja
- CMake 3.25+
- Python 3.13+

Clone the repo with its submodules:
```bash
git clone https://github.com/betacraftuk/launcher.git
cd launcher
git submodule update --init
```

Run all of the commands below from the root of the repository. Finished packages are placed in `build/`.

## Windows
Requires PowerShell 7.1 or newer. MinGW is installed together with Qt.

Install Qt:
```powershell
python -m venv build\venv
build\venv\Scripts\Activate.ps1
python -m pip install --require-hashes --only-binary :all: -r buildscripts/aqt-requirements.txt
python -m aqt install-qt windows desktop 6.8.3 win64_mingw --outputdir C:\Qt --archives qtbase qtsvg MinGW -m qtimageformats
python -m aqt install-tool windows desktop tools_mingw1310 qt.tools.win64_mingw1310 --outputdir C:\Qt
```

Build:
```powershell
.\buildscripts\windows\build.ps1 -x86_64 6.8.3/mingw -version dev
```

This creates `Betacraft-dev-windows-amd64.zip`.

## macOS
Requires Xcode Command Line Tools (`xcode-select --install`).

Install Qt:
```bash
python3 -m venv build/venv
source build/venv/bin/activate
python -m pip install --require-hashes --only-binary :all: -r buildscripts/aqt-requirements.txt
python -m aqt install-qt mac desktop 6.5.3 clang_64 --outputdir ~/Qt --archives qtbase qtsvg -m qtimageformats
```

Build:
```bash
buildscripts/macos/build.sh --version dev
```

This creates `Betacraft-dev-macos-universal.dmg` and `Betacraft-dev-macos-universal.zip`.

## Linux
The AppImage needs at least the glibc version of the system it was built on. Build on Ubuntu 22.04 to match the official builds.
The packaged CMake is too old, install a newer one separately.

Install the system packages:
```bash
sudo apt-get update
sudo apt-get install build-essential curl git ninja-build \
    libgl1-mesa-dev libxkbcommon-x11-0 libxcb-cursor0 libxcb-icccm4 \
    libxcb-image0 libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 \
    libxcb-shape0 libxcb-sync1 libxcb-xfixes0 libxcb-xkb1
```

Install Qt:
```bash
python3.13 -m venv build/venv
source build/venv/bin/activate
python -m pip install --require-hashes --only-binary :all: -r buildscripts/aqt-requirements.txt
python -m aqt install-qt linux desktop 6.8.3 linux_gcc_64 --outputdir ~/Qt --archives qtbase qtsvg qtwayland qttranslations icu -m qtimageformats
```

Build:
```bash
buildscripts/linux/build.sh --version dev
```

This creates `Betacraft-dev-linux-amd64.AppImage`.

## Build options
| | Windows | macOS and Linux |
| --- | --- | --- |
| Version embedded in the launcher and file name | `-version` | `--version` |
| Qt location (default: `C:/Qt` or `~/Qt`) | `-qtDir` | `--qt-dir` |
| CMake executable | `-cmake` | `--cmake` |
| Print more information | `-verbose` | `--verbose` |
