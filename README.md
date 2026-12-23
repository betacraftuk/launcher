# Betacraft Launcher
Betacraft is a Minecraft launcher covering every version, from the earliest legacy builds to the latest release.
It supports popular mod loaders out of the box and stays simple without sacrificing power user features.
<br> <br>
<p align="center">
  <img src=".github/img/screenshot.webp" width="640" />
</p>

---

## Downloads
- **[Latest release](https://github.com/betacraftuk/launcher/releases/latest)**: recommended for most people
- **Nightly**: development builds, which may be unstable
  - [Windows](https://github.com/betacraftuk/launcher/actions/workflows/windows.yml?query=branch%3Amain+is%3Asuccess)
  - [macOS](https://github.com/betacraftuk/launcher/actions/workflows/macos.yml?query=branch%3Amain+is%3Asuccess)
  - [Linux](https://github.com/betacraftuk/launcher/actions/workflows/linux.yml?query=branch%3Amain+is%3Asuccess)

To get a nightly, open the most recent run and download it from the **Artifacts** section. You need to be signed in to GitHub.

## Portable mode
Add `portable` anywhere in the name of the `.exe`, `.AppImage` or `.app` (case-insensitive).
This will store all launcher data in a `betacraft2` folder next to it.

## Supported systems
| System  | Version             | Architecture   |
| ------- | ------------------- | -------------- |
| Windows | 10 (1809) or newer  | amd64          |
| macOS   | 11 or newer         | amd64, aarch64 |
| Linux   | glibc 2.35 or newer | amd64          |

## Building
See [BUILDING.md](BUILDING.md).
