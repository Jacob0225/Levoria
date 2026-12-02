# Validation — September 27, 2026

This is a native release candidate, not a complete Levoria V1 or Modrinth feature-parity release. See FEATURES.md for the implementation audit.

## Verified

- Linux x86_64 Release build completed with GCC 13, Qt 6.8.3 and JDK 17 on Ubuntu 24.04.
- All 28 CTest suites passed (0 failures), including the original Prism tests and new sync, tools and V1 import tests.
- Native application startup smoke test passed using an isolated three-instance fixture. The new main window uses the Modrinth-inspired rail/card layout. Interaction checks cover search/no results, compact cards, small-window hit testing, disabled launch controls with no selection, card play signal routing without launching Minecraft, and instance settings navigation. Palette previews cover Light, OLED, Rose Gold and Sapphire. Version actions use a scrollable column so lower actions remain reachable. Screenshots are in previews/.
- Sync tests cover preservation of unrelated options, conflicts, running-instance exclusion, backups, invalid paths, symlinks and invalid UTF-8.
- Tools tests cover options editing, screenshot discovery, close guards and embedded-widget behavior.
- Sync UI regression checks cover viewing without any edits, font refreshes, saving, non-content change notifications, reverting edits, failed-save close guards, navigation, rebuilding the pages and reloading persisted preferences.
- Microsoft checks cover direct sign-in/cancellation using the bundled V1 ID, legacy versus Entra protocol selection, and both V1 and uppercase/non-v4 application ID entry through Services. The native launcher obtained a live Microsoft device code and cancelled before account sign-in. A separate anonymous token poll returned the expected authorization-pending response. These checks do not authenticate an account.
- Import tests cover source preservation, Minecraft files, Forge version normalization, memory settings, unique destination IDs, path protection and read-only SQLite discovery.

- Theme tests cover the named palettes, custom color mapping, V1 import/export, older-schema defaults and invalid/future theme rejection.
- The application smoke check exercises in-window navigation, draft preservation, group creation/membership/empty persistence/rename/delete and attempts to reshow the retired toolbars.
- Discover checks cover nonmodal embedding, Modrinth as the initial provider, preserved search/name fields across tab changes, refreshed group choices, Back to library, and creation-task handoff without downloading or installing a pack. Live discovery downloads remain unverified.

- Library Appearance checks cover the Right default, moving position and compact controls out of the library toolbar, applying and reloading preferences, identical nine-action lists in both positions, opening Launch/Export menus in both positions, and the small-window layout. Screenshots include `previews/appearance-library.png`, `previews/library-bottom-actions.png`, `previews/library-bottom-small.png`, `previews/library-right-actions.png` and `previews/library-right-small.png`.
- Card rendering tests cover enlarging a small raster image to fill normal/compact artwork, centered aspect-ratio cropping, rounded clipping and high-DPI rendering.

- Modrinth client tests cover restoring a session through a simulated transport, service-specific authorization headers, rejecting redirects, sign-out while a request is pending, path/origin validation, loader metadata validation and cancelling before download. No real account credentials are used by these tests.
- Sync UI checks cover the five focused toggle rows, saving/reloading them and no-edit close behavior. Screenshot checks load a real image into the thumbnail gallery. Startup smoke verifies that Screenshots and Sync are embedded and that the old Captures, Files and Shared routes are absent.
- Release workflow syntax passes actionlint. Packaging scripts pass Python syntax checks. AppImage and Flatpak packages were built, returned version 2.0.0, and reached native startup using isolated test profiles. The Flatpak was installed into a temporary test installation; its translation download also succeeded. The AppImage startup check ran with network access restricted.

- Windows x86_64 packages were cross-built with MinGW and Qt 6.8.3. Under Wine, 27 of 28 test suites passed. The remaining FileSystem suite reported seven failures in file-link operations with "Function not implemented". The sync symlink case was skipped because Wine could not create real symbolic links; it passes on Linux. GUI, V1 SQLite import, themes, account guards and Modrinth client suites passed with the packaged plugins.
- The unsigned NSIS installer installed successfully into an isolated Wine profile. The installed executable matched the packaged SHA-256 hash. The installed version command returned Levoria 2.0.0 and exit code 0 using a Windows batch file with QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES=1. Silent uninstall refused a deliberately locked executable with exit code 2. After the lock was released, uninstall removed shipped files and preserved a user-created file. This is compatibility testing, not a substitute for a real Windows clean-install/game-launch test.

## Limits

October 30, 2026 update: the current Linux source build passes all 28 CTest suites and the offscreen startup smoke check. A live Linux Mint X11 prototype embedded the official Horizon 0.2.29 GPUI window by process ID and `WM_CLASS`, rendered its original interface, resized it to a Qt host, focused it, and detached it back to the root window without terminating Horizon. A fresh-profile installer test downloaded the official Linux archive, verified GitHub's SHA-256, unpacked it, and successfully ran `horizon-launcher --version`. The integrated X11 component uses the same mechanism. Windows x64 has an equivalent Win32 implementation but has only been compiled as source in this Linux worktree; it still requires a native Windows build and desktop test. Horizon account sign-in, game launch, updater restart replacement, Wayland, and Flatpak embedding have not been validated. No Horizon source is included. The older Windows installer is in `dist/previous/`; rebuild it from current source before distribution.

No authenticated Minecraft login, game download or game launch was performed. The bundled V1 application ID enables the compatible Microsoft device-code route without entering an ID manually. Custom IDs still require compatible service access. Upstream Prism service credentials are not shipped under Levoria's identity.

Live Discord presence was not exercised. Crash analysis/Ollama was removed. The Windows x86_64 MinGW/Qt 6.8.3 cross-build completed, including all test binaries. Its packaged executable returned success for a version check under Wine. No real Windows/macOS desktop, signed release, automatic updater or performance comparison against V1 was validated. Linux UI checks used Qt's offscreen platform; normal desktop interaction still needs user testing.

Native Modrinth login, friend requests/status and shared-instance actions have been added. Authenticated sign-in, live friendship actions, shared publish/install/update and account eligibility have not been verified. Hosting, multiplayer tunneling and cloud preferences remain unimplemented. Sync uses explicit keys and paths rather than Modrinth's complete version-aware settings catalog. Import does not migrate accounts or every V1 metadata field. These gaps are detailed in FEATURES.md.

The Linux bundle includes Qt and selected dependencies; it still depends on compatible Linux system libraries. It is not a universal Linux installer.
