/**
 * Shim for @tauri-apps/plugin-dialog
 *
 * Exposes `open`, `save`, `message`, `ask`, `confirm`. The frontend currently
 * uses `open` and `save`. All route through the Electron main process which
 * uses native dialogs.
 */

const bridge = () => window.__REVORIA_ELECTRON__

/**
 * Open a file/folder picker.
 * @param {object} options - { multiple, directory, defaultPath, filters }
 * @returns {Promise<string|string[]|null>}
 */
export async function open(options = {}) {
  return bridge().dialog.open(options)
}

/**
 * Open a save dialog.
 * @param {object} options - { defaultPath, filters }
 * @returns {Promise<string|null>}
 */
export async function save(options = {}) {
  return bridge().dialog.save(options)
}

export async function message(message, options) {
  return bridge().dialog.message(message, options)
}

export async function ask(message, options) {
  return bridge().dialog.ask(message, options)
}

export async function confirm(message, options) {
  return bridge().dialog.confirm(message, options)
}
