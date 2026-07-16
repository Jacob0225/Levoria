/**
 * Shim for @tauri-apps/api/core
 *
 * Replaces `invoke`, `convertFileSrc`, and `transformCallback` with
 * Electron-side equivalents.
 */

const bridge = () => window.__REVORIA_ELECTRON__

// Electron's context bridge only accepts structured-cloneable values. Vue
// exposes reactive state as Proxy objects, so normalize command arguments
// before they cross into the preload process.
function toIpcValue(value) {
  if (value == null || typeof value !== 'object') return value

  if (value instanceof Date) return value.toISOString()
  if (value instanceof ArrayBuffer) return Array.from(new Uint8Array(value))
  if (ArrayBuffer.isView(value)) {
    return Array.from(new Uint8Array(value.buffer, value.byteOffset, value.byteLength))
  }
  if (Array.isArray(value)) return value.map(toIpcValue)

  return Object.fromEntries(
    Object.entries(value).map(([key, item]) => [key, toIpcValue(item)]),
  )
}

/**
 * Invoke a command — identical API to Tauri's `invoke()`.
 * The Electron preload routes this to the sidecar via stdio JSON-RPC,
 * or handles it natively (dialogs, window ops, etc.).
 */
export async function invoke(cmd, args) {
  const result = await bridge().invoke(cmd, toIpcValue(args))
  return result
}

/**
 * Convert a local file path to a URL the renderer can use in <img src>.
 * Mirrors Tauri's `convertFileSrc`.
 */
export function convertFileSrc(filePath) {
  return bridge().convertFileSrc(filePath)
}

/**
 * Tauri's `transformCallback` — used to create callback IDs for
 * event listeners. Not needed in our Electron bridge, but exported
 * for API compatibility.
 */
export function transformCallback(callback, once = false) {
  // In Electron, we just pass the callback ID through IPC.
  // The Tauri frontend uses this to create cleanup handles.
  const id = Date.now().toString(36) + Math.random().toString(36).slice(2)
  return id
}
