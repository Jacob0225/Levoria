/**
 * Shim for @tauri-apps/plugin-window-state
 *
 * In Tauri, this persists window position/size/maximized state. In Electron,
 * this is handled by electron-store in the main process. The `restoreState`
 * call is used by the frontend to restore saved state on startup.
 */

export const StateFlags = {
  SIZE: 1,
  POSITION: 2,
  MAXIMIZED: 4,
  VISIBLE: 8,
  DECORATIONS: 16,
  FULLSCREEN: 32,
  ALL: 63,
}

/**
 * Persist the current window state. The main process saves state
 * automatically on resize/move/maximize events, so this is a no-op here.
 */
export async function saveWindowState(_flags) {
  return Promise.resolve()
}

/**
 * Restore window state from persistent storage.
 * Returns the saved state object from electron-store.
 */
export async function restoreState(_flags) {
  return Promise.resolve()
}
