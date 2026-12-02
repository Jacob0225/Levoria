# Release packaging

Levoria uses native C++/Qt builds. Packaging does not imply complete Modrinth feature parity or authenticated service certification; see VALIDATION.md and FEATURES.md for the tested scope.

## Automated builds

The **Levoria release packages** GitHub Actions workflow builds Linux x86_64 AppImage/Flatpak and a Windows x86_64 installer. Run it manually, or push a `levoria-v*` tag. It uploads build artifacts without publishing a public release. It works with this project at repository root or in a `Levoria 2.0` subdirectory. The workspace root also includes the workflow for the latter arrangement.

The old Prism publishing/signing workflows are archived under `.github/upstream-workflows`. Levoria does not use Prism's signing identity, Winget identifier, updater repository or release names.

Linux CI uses Ubuntu 24.04, Qt 6.8.3, JDK 17 and system development dependencies. Windows CI uses Visual Studio 2022, Qt 6.8.3, JDK 17, vcpkg and NSIS. Qt modules include NetworkAuth, WebSockets and ImageFormats.

## Local Linux packages

Build and test the Release configuration first. Supply the matching Qt installation and dependency prefix:

```sh
cmake --build build-release --parallel 6
QT_QPA_PLATFORM=offscreen ctest --test-dir build-release --output-on-failure
python3 scripts/package-levoria-linux.py --build build-release --qt /path/to/qt/gcc_64 --dependencies /path/to/dependencies/usr --output dist/Levoria-2.0-linux-x86_64
python3 scripts/package-appimage.py --bundle dist/Levoria-2.0-linux-x86_64 --appimagetool /path/to/appimagetool --output dist/Levoria-2.0.0-x86_64.AppImage
python3 scripts/package-flatpak.py --bundle dist/Levoria-2.0-linux-x86_64 --output dist/Levoria-2.0.0-x86_64.flatpak
```

The packagers refuse to overwrite an existing output. Preserve or move previous builds before rebuilding. They emit SHA-256 sidecars. The AppImage tool version and checksum are pinned in the workflow. AppImage is built on Ubuntu 24.04 and is not promised to run on older glibc distributions. It can run without FUSE using `--appimage-extract-and-run`.

The AppImage delegates menu integration to managers such as Gear Lever and does not create shortcuts automatically. Its named PNG icon and explicit version metadata survive Gear Lever import; the extensionless `.DirIcon` alias is excluded because Gear Lever copies that alias without a file extension. For manual integration without a manager, use `./Levoria-2.0.0-x86_64.AppImage --install-desktop`.

Flatpak packaging requires the Freedesktop Platform and SDK 25.08 already installed. The resulting bundle uses `io.levoria.Levoria`, includes its own Qt, and grants networking/loopback sign-in, graphics, audio and desktop portals. It does not grant the entire home directory or host command execution. Minecraft/Java downloads run inside the sandbox; existing host instance directories require file-portal access or an explicit user override. The Java downloader is enabled. A local `.flatpak` file is not a Flathub listing and has no automatic update feed.

Install with `flatpak install --user ./dist/Levoria-2.0.0-x86_64.flatpak`. Launch with `flatpak run io.levoria.Levoria`.

## Windows installer

On a Windows build machine, run:

```powershell
./scripts/package-windows.ps1 -Build release-build -Qt C:/Qt/6.8.3/msvc2022_64 -Output dist
```

The installer includes Qt plugins, SQLite support, launch JARs and the Visual C++ runtime DLLs. It installs per user, creates shortcuts and an Apps & Features uninstall entry. Uninstallation removes only shipped files and leaves user-created files and launcher profiles alone. It supports `/S` for unattended installation. Installation and uninstallation stop with exit code 2 if the launcher executable is in use or cannot be opened for replacement.

For Authenticode signing, supply `-SignCertificate` and `-SignPassword` from a protected local environment. The script signs executables/DLLs before assembling and signs the installer afterward. No signing credentials are included. Unconfigured builds are unsigned; do not label them signed or SmartScreen-trusted.

The optional Linux cross-build uses `packaging/cmake/mingw-linux.cmake`, matching Windows and Linux Qt versions, and a MinGW dependency prefix. Set `LEVORIA_MINGW_ROOT`, `LEVORIA_WINDOWS_PREFIX`, `LEVORIA_WINDOWS_QT`, and CMake's `QT_HOST_PATH`. Cross-built packages still need testing on a real Windows machine.

For a completed MinGW build, `scripts/package-windows-cross.py` accepts `--build`, `--qt`, `--dependencies`, `--dependency-sources`, `--toolchain` and `--output`. The toolchain prefix must contain `bin/x86_64-w64-mingw32-objdump`, `bin/makensis` and `share/nsis`. It checks executable and plugin imports recursively and refuses to package unresolved dependencies. The dependency sources directory holds one folder per library, with its extracted version directory inside, so license notices can accompany the package.

Create the corresponding project source archive with `python3 scripts/package-source.py --output dist/Levoria-2.0.0-source.tar.gz`. It includes the build scripts and vendored libraries while excluding build output and local profiles.

## Distribution checklist

- Run all automated tests and the native startup/UI smoke check.
- Test install, upgrade, uninstall, Java download and Minecraft launch on clean Windows and Linux systems.
- Test real Microsoft and Modrinth sign-in, friends, shared-instance publish/install/update and revoked access with consenting test accounts.
- Ship the corresponding source, license notices and SHA-256 checksums with the binaries.
- Sign Windows releases with Levoria's own certificate before describing them as signed production releases.

No public publishing, Flathub submission, Microsoft signing identity or automatic updater is configured by these local packaging changes.
