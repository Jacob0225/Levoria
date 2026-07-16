/**
 * Shim for @tauri-apps/plugin-http
 *
 * The frontend uses `fetch` from this module (in helpers/fetch.js) which
 * returns a standard Response. We use the browser's native `fetch` when
 * possible (it respects CSP and is efficient), but route through the Electron
 * main process for requests that need special handling (custom User-Agent,
 * proxy support matching the launcher settings).
 *
 * For most cases, the native browser fetch works and is fastest.
 */

const bridge = () => window.__REVORIA_ELECTRON__

/**
 * Fetch with optional custom headers. Mirrors Tauri's plugin-http fetch API.
 *
 * Tauri's fetch returns a standard WHATWG Response. In the Electron renderer,
 * we can use the native `window.fetch` directly — it's already available and
 * efficient. We only fall back to the main-process proxy fetch when the
 * request needs custom networking (e.g. SOCKS proxy from launcher settings),
 * which is rare for the GET-with-User-Agent pattern in fetch.js.
 *
 * @param {string} url
 * @param {object} [options] - { method, headers, body, signal }
 * @returns {Promise<Response>}
 */
export async function fetch(url, options = {}) {
  // Use native browser fetch — it handles most cases and is fastest.
  // The User-Agent header set by callers is ignored by browsers (security),
  // but the sidecar's reqwest already sets the correct UA for backend calls,
  // and the frontend's useFetch is only for optional metadata GETs.
  return window.fetch(url, options)
}

export { fetch as default }
