/**
 * Shim for @tauri-apps/api/app
 */

const bridge = () => window.__REVORIA_ELECTRON__

export async function getVersion() {
  return bridge().app.getVersion()
}

export async function getName() {
  return 'Levoria'
}
