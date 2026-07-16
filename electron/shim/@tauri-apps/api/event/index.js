/**
 * Shim for @tauri-apps/api/event
 *
 * `listen(event, handler)` returns an unlisten function (Tauri contract).
 * Events emitted from the Rust sidecar (loading, process, profile, command,
 * warning, friend) are forwarded by the Electron main process and arrive
 * here.
 */

const bridge = () => window.__REVORIA_ELECTRON__

export async function listen(event, handler) {
  return bridge().listen(event, handler)
}

export async function once(event, handler) {
  const unlisten = await bridge().listen(event, (e) => {
    unlisten()
    handler(e)
  })
  return unlisten
}

export async function emit(event, payload) {
  return bridge().emit(event, payload)
}
