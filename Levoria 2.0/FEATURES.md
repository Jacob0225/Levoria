# Feature parity audit

Baseline: supplied Prism development source (upstream version 12.0.0), Levoria V1, and Modrinth source. Modrinth's published changelog was checked September 11, 2026, through the 0.20.1 entries visible then.

## Implemented

| Area | Implementation |
| --- | --- |
| Native application | Prism C++/Qt project, launch pipeline, library/cache handling, and instance model |
| Layout | Modrinth-inspired navigation rail, searchable library, large/compact instance cards, sort controls, direct play controls and selected-instance action strip; Prism category/tab organization retained in instance settings |
| Levoria appearance | V1 native surface/text/accent palettes including Light, OLED, Retro and rose/cherry variants; rounded controls, supplied icon and separate identity |
| Instances/loaders | Existing Prism vanilla/Fabric/Quilt/Forge/NeoForge support |
| Content | Existing Prism Modrinth, CurseForge, FTB, ATLauncher, Technic, and packwiz integrations, subject to credentials and provider availability |
| Mods/packs/worlds | Existing Prism pages, version selection, enable/disable, update, export, worlds, and servers |
| Java/memory/hooks | Existing Prism management and global/per-instance settings |
| Accounts/skins | V1 public Microsoft ID with compatible device-code sign-in; optional custom Entra ID; complete account login unverified |
| Screenshots | New global gallery, search, viewer, crop, rotation, clipboard, and export-copy tools |
| Files | New tree browser, UTF-8 editor, external-change checks, atomic saves, and backups |
| Game settings | New stored-key/value editor, mod bindings, and potential duplicate-binding warnings |
| Sync | Selected-key merge, source selection, instance membership, bidirectional updates, conflicts, backups, and pre-launch synchronization |
| Shared local files | Opt-in copy sync for resources, shaders, configs, servers.dat, hotbar.nbt, and command_history.txt |
| Discord presence | Native optional IPC integration; no Electron process |
| V1 import | Read-only discovery, staged copies, reconstructed game/loader metadata, memory limits, preserved originals |
| Performance safeguards | Background sync/scans, on-selection image decoding capped at 32 megapixels, visible-card painting, cached local card metadata, bounded editor/log sizes, no webview runtime |
| Startup resilience | GameMode is not called when the session bus is unavailable |

## Partial equivalents and remaining work

| Area | Current limit |
| --- | --- |
| V1 visual customization | All 15 built-in theme choices and V1 JSON palette import/edit/export; web glass/gradient/animation effects are preserved as file fields but not rendered |
| Russian | Prism translation system retained; new tools lack complete Russian translations |
| V1 file linking | Backup-based copies; no shared symbolic/hard-link deduplication or live folder linking |
| Version-aware options | Raw stored values; Modrinth's version catalog, conversions, translated mod-jar labels, source-project attribution, and friendly controls remain unported |
| Resource-pack sync | Files and raw enable/order lists work; no per-pack Sync/Desync badges or Modrinth's pack-specific merge/recovery rules |
| Server sync | Whole servers.dat; no record-level merging or per-server overrides |
| Screenshots | Basic editing; no Modrinth screenshot grouping/tagging or full editor parity |
| Online shared instances | Native list, publish, install/update, invite links/direct invitations and member actions added; authenticated end-to-end validation, automatic background updates and full Modrinth role/diff UI remain outstanding |
| Friends/social | Browser sign-in, friends, requests and live status added; LAN tunneling/world joining, full profiles and blocking remain unimplemented; real account validation pending |
| Hosting | Modrinth Hosting dashboard, console, billing, and hosting file manager are not implemented |
| Cross-device preferences | No Modrinth account-backed appearance/behavior synchronization |
| Discovery additions | No complete port of newer disclosure/exclusion filters, user pages, and managed-content refinements |
| V1 migration fidelity | Accounts, hooks/environment, themes, icons, playtime, groups, linked pack relationships, and online attachments are not migrated |
| Release delivery | AppImage, Flatpak and Windows NSIS packaging plus CI added; signing identity, public distribution/update service and macOS delivery remain outstanding |

Online features use separate Modrinth services and launcher-internal authenticated endpoints/socket protocols in the supplied source. Native client integration is present for the features above; authenticated end-to-end testing remains outstanding. Website shortcuts are not counted as implemented launcher features.

## References

- [Modrinth App changelog](https://modrinth.com/news/changelog?filter=app)
- [Modrinth 0.20.0](https://modrinth.com/news/changelog/app/0.20.0)
- [Sync settings across instances](https://modrinth.com/news/article/sync-settings/)
- [Prism release history](https://prismlauncher.org/news/)

Source references: `Levoria V1/apps/app-frontend/src`, `Levoria V1/packages/app-lib/src`, `Modrinth Launcher/packages/app-lib/src/api/instance/shared`, `synced_options`, `synced_packs`, `synced_servers`, and `Modrinth Launcher/packages/app-lib/src/state/friends.rs`.

## Interface revision — September 12, 2026

The main library follows the supplied Modrinth app’s rail/card structure in C++/Qt. It is not a pixel-for-pixel port of every Modrinth screen: discovery, captures, file tools, sync, game options and themes are embedded pages, and the online feature gaps above remain. Discover preserves its provider browser and form across navigation; library instance creation and installation progress retain Prism's dialogs. Instance settings intentionally retain Prism’s category list and tabs.

## Embedded pages and groups

Screenshots and Sync have individual left-rail tabs, while Options and Themes remain in Settings. Screenshots use a responsive thumbnail gallery with search, sorting and grouping. Sync uses five focused switches for game options, multiplayer servers, resource packs, command history and saved creative hotbars. The old Files and Shared routes were removed. Closing checks unsaved options/sync/theme changes. Groups can be created empty, assigned through the Change Group action, renamed and deleted; empty groups persist. Retired toolbars are isolated under a hidden parent and their old window state is no longer restored. Crash analysis and the cat option were removed at the user’s request. New-profile defaults are Amethyst and Simple Colored icons.

## Horizon integration (October 2026)

Levoria embeds the real official Horizon launcher window. Linux X11 uses dynamic `WM_CLASS` and `_NET_WM_PID` discovery plus X11 reparenting; Windows uses process-validated Win32 window enumeration and child-window hosting. Resizing and focus are forwarded, destroyed windows are detected, and replacement windows are rediscovered after an updater restart. Levoria detaches Horizon instead of terminating it when Levoria closes. Wayland reports that native external-window embedding is unsupported. When Horizon is absent, Levoria installs the official release archive once after checking GitHub's SHA-256; Horizon's own updater handles subsequent updates. No Horizon source or replacement UI is shipped.
