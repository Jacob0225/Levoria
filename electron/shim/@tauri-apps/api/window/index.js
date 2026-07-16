/**
 * Shim for @tauri-apps/api/window
 *
 * `getCurrentWindow()` returns a window handle whose methods are forwarded
 * to the Electron main process. The Vue App.vue titlebar code uses:
 *   .show(), .setFocus(), .minimize(), .toggleMaximize(), .close(),
 *   .isMaximized(), .setDecorations(), .onResized()
 */

const bridge = () => window.__REVORIA_ELECTRON__

function currentWindow() {
  const w = bridge().window
  return {
    async show() {
      return w.show()
    },
    async setFocus() {
      // Electron focuses on show(); no-op here.
    },
    async close() {
      return w.close()
    },
    async minimize() {
      return w.minimize()
    },
    async toggleMaximize() {
      return w.toggleMaximize()
    },
    async maximize() {
      return w.maximize()
    },
    async isMaximized() {
      return w.isMaximized()
    },
    async setDecorations(flag) {
      return w.setDecorations(flag)
    },
    async onResized(handler) {
      return w.onResized(handler)
    },
    async onDragDropEvent(handler) {
      return w.onDragDropEvent(handler)
    },
    async setIcon(icon) {
      // The window icon is set via main process; no-op here.
    },
    label: 'main',
  }
}

export function getCurrentWindow() {
  return currentWindow()
}

export async function getCurrentWebviewWindow() {
  return currentWindow()
}

export async function getAllWindows() {
  return [currentWindow()]
}
