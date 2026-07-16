/**
 * Shim for @tauri-apps/api/webview
 *
 * `getCurrentWebview()` returns the same handle as the window shim — in
 * Electron there's one BrowserWindow per webview, so the distinction
 * collapses.
 */

import { getCurrentWindow } from '../window/index.js'

export function getCurrentWebview() {
  return getCurrentWindow()
}

export async function getCurrentWebviewWindow() {
  return getCurrentWindow()
}

export async function getAllWebviews() {
  return [getCurrentWindow()]
}
