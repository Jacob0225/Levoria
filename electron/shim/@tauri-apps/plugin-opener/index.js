/**
 * Shim for @tauri-apps/plugin-opener
 *
 * Exposes `openUrl`, `openPath`, `revealItemInDir`. The frontend currently
 * uses `openUrl`. All route through the Electron main process which uses
 * native shell operations.
 */

const bridge = () => window.__REVORIA_ELECTRON__

/**
 * Open a URL in the user's default browser.
 * @param {string} url
 * @param {object} [options]
 */
export async function openUrl(url, options) {
  return bridge().opener.openUrl(url, options)
}

/**
 * Open a file or directory with the OS default application.
 * @param {string} path
 * @param {object} [options]
 */
export async function openPath(path, options) {
  return bridge().opener.openPath(path, options)
}

/**
 * Reveal a file in the file manager (Finder/Explorer).
 * @param {string} path
 */
export async function revealItemInDir(path) {
  return bridge().opener.revealItemInDir(path)
}
