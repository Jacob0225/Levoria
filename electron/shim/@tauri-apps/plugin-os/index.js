/**
 * Shim for @tauri-apps/plugin-os
 *
 * Exposes `platform`, `type`, `version`, `arch`, `family`. The frontend uses
 * `type()` (returns 'macos'/'windows'/'linux') and `version()`.
 */

const bridge = () => window.__REVORIA_ELECTRON__

/**
 * Returns the OS family type: 'windows' | 'macos' | 'linux'.
 */
export async function type() {
  const platform = await bridge().os.platform()
  // Normalize Electron's process.platform ('win32'/'darwin'/'linux')
  // to Tauri's OS type names.
  if (platform === 'windows') return 'windows'
  if (platform === 'macos') return 'macos'
  return 'linux'
}

/**
 * Alias for `type()` — Tauri exposes both `platform` and `type`.
 */
export async function platform() {
  return type()
}

/**
 * Returns the OS version string.
 */
export async function version() {
  return bridge().os.version()
}

/**
 * Returns the CPU architecture.
 */
export async function arch() {
  return bridge().os.arch()
}

/**
 * Returns 'unix' on all desktop platforms.
 */
export async function family() {
  return 'unix'
}

// Synchronous variants (Tauri also exports these).
export const Version = {
  Semantic: (major, minor, patch) => ({ major, minor, patch }),
}
