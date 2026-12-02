# Levoria 2.0

A native C++/Qt launcher built directly from the supplied Prism Launcher source, with a Modrinth-inspired native interface and Levoria's palettes and branding. The navigation rail, searchable library, large/compact cards, direct play controls and selected-instance actions replace the old main toolbar layout. Prism's account system, download tasks and Minecraft launch engine remain the foundation. Instance settings retain Prism's category navigation and settings tabs, with new surfaces, spacing and typography.

**Status: release candidate. Native Modrinth social integration and release packaging have been added, but complete feature parity and authenticated end-to-end testing remain outstanding.** See [FEATURES.md](FEATURES.md) for implemented and outstanding features.

Levoria is independent of, and is not endorsed by, Prism Launcher, Modrinth, Microsoft, or Mojang. Upstream attribution and license notices are retained. The original README is [README.upstream.md](README.upstream.md).

## Run the Linux build

Run `Levoria.sh` inside `dist/Levoria-2.0-linux-x86_64`. A compressed copy and SHA-256 checksum are alongside that folder. The bundle includes Qt and was built and checked on Ubuntu 24.04 x86-64. Other Linux distributions have not been verified.

Java can be managed through Prism's automatic Java downloader. The app uses its own Levoria data directory and does not overwrite V1 or Prism settings.

Microsoft sign-in now defaults to the public application ID used in the supplied Levoria V1 source. Choose **Add Microsoft**, open Microsoft's verification page and enter the displayed code. V2 uses a compatible device-code flow, the corresponding Microsoft token endpoint and Xbox ticket format; custom Entra application IDs remain available in **Settings → Services**. Microsoft accepted the initial device-code request and pending token poll during verification; a complete account login and Minecraft launch have not been verified. Prism's CurseForge key remains unset; supply your own through Services or `Launcher_CURSEFORGE_API_KEY`. Public Modrinth browsing needs no key.

## Levoria tools

Use the separate **Screenshots** and **Sync** tabs in the left rail. **Themes** is under Settings. These pages stay inside the main window:

- **Files:** browse and edit UTF-8 text files up to 2 MiB. Atomic saves keep backups and reject files changed outside the editor.
- **Screenshots:** browse responsive image cards from every instance, search, sort, group by date or instance, rotate, crop, copy, and export edited PNG copies. Originals stay intact.
- **Sync:** choose participating instances, a starting instance, individual `options.txt` keys, and shared files/folders. Sync runs before a participating instance launches or when requested manually. Conflicts are reported and running instances are not modified.
  Successful saves become the baseline for the close warning: formatting refreshes and reverted edits no longer count as unsaved settings. Failed saves remain visibly marked as not saved and retain the close guard.
- **Import Levoria V1:** select V1's `app.db` and `profiles` folder and copy selected instances into new Prism-format instances. Worlds and game files are copied, loader metadata is reconstructed, and memory limits are retained. V1's database is read-only. Accounts and launch hooks are not imported. Linked folders must be materialized first.

Discord activity is optional and disabled by default. The default public Discord application ID comes from the supplied V1 source; override `DiscordClientID` in `levoria-tools.ini` if needed. Live Discord connectivity has not been verified.

**Themes** contains all 15 V1 built-in choices: Dark, Light, System, OLED, Retro, Sapphire, Amethyst, Sunset, Aurora, Nord, Cherry Cola, Slate, Rose Gold, Obsidian Gold and Cherry Blossom. System follows the operating system’s color scheme. Fresh profiles default to **Levoria Amethyst** and **Simple Colored** icons; both remain changeable, and existing saved selections are respected. Earlier Crimson/Graphite/Obsidian names remain as aliases.

The Themes page can import V1 theme JSON, edit the palette, save custom themes and export them. Background, sidebar, card, control, border, text, accent and selection colors map to Qt controls. Other V1 palette fields are preserved in the file for round-trip compatibility; web glass/gradient/animation effects are not rendered by this native color-theme port. Custom themes are saved in `levoria-themes` inside the launcher data directory. The background-cat option and crash-analysis feature have been removed.

Use **Discover** for Prism's Modrinth modpack browser inside the main window. Its provider pages, search, version selection and instance form remain available, and switching main tabs preserves your browsing state. Discover loads on first use; **Back to library** returns without clearing the form. **Create instance** in the library retains the existing creation dialog, and installation progress still uses Prism's task dialog. **Screenshots** and Sync are embedded pages too. Library search supports Ctrl+F; sorting and compact-card preferences persist. Right-click an instance for the full context menu. Use **Create group** to create an empty group, then an instance’s **Change Group** action to move it. Empty groups persist; right-click a group heading to rename or delete it. The play control is available on each card; instance settings are available in the action panel.

Open **Settings → Appearance → Library** to choose the instance action panel position or enable **Compact instance cards**. The right sidebar is the default for new preferences; existing saved choices are preserved. Both positions offer Launch, Kill, Edit, Change Group, Folder, Export, Copy, Delete and Create Shortcut, with the same menus and enabled states. The bottom bar arranges these actions in two rows to fit smaller windows. Preferences apply when settings are saved and persist across restarts. Card artwork fills its rounded image area, including small raster icons; wide or tall images are center-cropped without stretching.

## Sync behavior

Sync starts disabled. Choose compatible stored option values across Minecraft versions: this implementation does not include Modrinth's full version-aware catalog or automatic conversions. To share resource pack enabled states and order, select `resourcePacks` and `incompatibleResourcePacks`; add the `resourcepacks` folder separately to copy the packs.

First sync uses the starting instance's available values. Later edits in either direction propagate. Different edits to the same field/file produce a conflict and leave that field/file untouched. Removing an instance from the group keeps its files independent. Deletions are not propagated, so an absent file can be restored from another member. Limits: 10,000 files per group, 256 MiB per file, and 512 MiB combined working memory per shared file.

Config, state, and backups are under `levoria-sync` in the launcher data directory. Editor backups are in the instance's `.levoria-backups`. Backups are not automatically pruned.

## Build

Requires CMake 3.25+, a C++23 compiler, Qt 6.8+ (Core, Gui, Widgets, Network, NetworkAuth, WebSockets, Concurrent, OpenGL, Sql, Test, Xml, and DBus on Linux), ECM, cmark, libqrencode, libarchive, toml++, zlib, and GameMode on Linux. Use JDK 17 to build the helper JARs; JDK 25 no longer supports their Java 7 target.

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/gcc_64 \
  -DJava_JAVAC_EXECUTABLE=/path/to/jdk17/bin/javac \
  -DJava_JAVA_EXECUTABLE=/path/to/jdk17/bin/java \
  -DLauncher_ENABLE_JAVA_DOWNLOADER=ON
cmake --build build --parallel
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

The `libnbtplusplus` dependency is included. Windows CI uses the runner’s vcpkg installation and the pinned registry baseline. See [RELEASING.md](RELEASING.md) for AppImage, Flatpak and Windows installer builds.

Package Linux with `scripts/package-levoria-linux.py --build build --qt /path/to/qt --dependencies /path/to/dependency-prefix --output dist/Levoria-2.0-linux-x86_64`. The output directory must not already exist.

See [VALIDATION.md](VALIDATION.md) for results and limits and [previews](previews) for actual Qt interface captures.

## Horizon instances

Open the **Horizon** tab to use the real, unmodified official Horizon launcher inside Levoria. On Linux X11, Levoria discovers Horizon through `WM_CLASS` and `_NET_WM_PID`, reparents its native window, and returns it to the desktop when Levoria closes. On Windows, it validates the owning process, hosts the official top-level window as a Win32 child, and restores its original parent and styles when detaching. The launcher keeps its original UI, settings, accounts, instances, game processes and update mechanism. If Horizon is missing, Levoria downloads the official Linux x86-64 or Windows x64 archive once and verifies the release asset's SHA-256 before unpacking it. Later updates belong to Horizon itself.

Wayland cannot securely embed another application's native surface, so the Horizon page explains that an X11 session is required. Flatpak support depends on running Levoria with X11 access; a host process started outside the sandbox cannot be embedded reliably from every portal configuration.

The integration uses [Horizon's official release executable](https://github.com/horizon-rust/horizon/releases) without modifying or rebuilding Horizon. No Horizon Rust source is copied into Levoria. Its logo and MIT attribution are in `launcher/resources/horizon/`.

## Modrinth account, friends and shared instances

Use **Friends** or **Shared** in the left rail and choose **Sign in**. The browser opens Modrinth’s launcher login flow; return to Levoria to confirm the displayed account. Microsoft/Minecraft accounts remain separate. Sessions are stored in an owner-readable file in the launcher data directory and removed on sign-out. Session refresh and online-status reconnection are supported.

Friends supports listing, username lookup, requests, accepting/declining requests and live online/playing status. It does not implement Modrinth’s multiplayer tunnel or world joining.

Shared supports your account’s shared-instance list, invite links and direct invitations, publishing a stopped local instance, optional config sharing, version publishing, member listing/removal, creating invitation links, installation and updating a previously installed copy. Modrinth service access and account limits still apply. Downloads are handed to Prism’s modpack importer; updates use its confirmation and file-handling flow. Configuration sharing is opt-in and excludes accounts, worlds, logs and options.txt. Standard Modrinth-hosted files use their version IDs; other enabled content is uploaded. Unsafe paths, unexpected upload origins and archive links are rejected. Large files and archives have size limits.

These service integrations are implemented against the supplied Modrinth protocol, not certified by Modrinth. Real account sign-in, publishing, friend interaction and game launch require end-to-end validation. There is no automatic background shared-instance update, hosting dashboard or cloud preference sync.

The Sync page now follows V1’s card layout: summary cards, Add Target, Default Folders, Custom Folders and Custom Files. **Choose instances** expands membership and starting-instance controls. It retains V2’s copy/merge sync behavior and save-change detection, rather than replacing instance paths with V1-style links.
