/**
 * Preload script for the Revoria Electron shell.
 *
 * Exposes a `window.__REVORIA_ELECTRON__` API that the @tauri-apps/* shim
 * layer calls into. This is the only bridge between the renderer (sandboxed)
 * and the Electron main process (Node.js).
 *
 * The shim modules (@tauri-apps/api/core, plugin-dialog, plugin-opener, etc.)
 * are aliased at build time to local files that re-export from this bridge.
 */

const { contextBridge, ipcRenderer, webUtils } = require('electron')

contextBridge.exposeInMainWorld('__REVORIA_ELECTRON__', {
  // ── Core invoke (replaces @tauri-apps/api/core invoke) ───────────
  invoke: (command, args) => ipcRenderer.invoke('sidecar:invoke', command, args),

  // ── Events (replaces @tauri-apps/api/event listen/emit) ──────────
  // Sidecar events arrive via main→renderer; we also support app-internal events.
  listen: (event, handler) => {
    const fn = (_e, ...data) => handler({ payload: data[0], event })
    const genericFn = (_e, evtName, payload) => {
      if (evtName === event) {
        handler({ payload, event: evtName })
      }
    }
    ipcRenderer.on(`sidecar:event:${event}`, fn)
    ipcRenderer.on('sidecar:event', genericFn)
    // Return an unlisten function (Tauri API contract).
    return () => {
      ipcRenderer.removeListener(`sidecar:event:${event}`, fn)
      ipcRenderer.removeListener('sidecar:event', genericFn)
    }
  },

  emit: (event, payload) => {
    ipcRenderer.send('app:emit', event, payload)
  },

  // ── Window (replaces @tauri-apps/api/window getCurrentWindow) ─────
  window: {
    show: () => ipcRenderer.invoke('sidecar:invoke', 'show_window'),
    setFocus: () => {}, // Electron auto-focuses on click
    close: () => ipcRenderer.invoke('window:close'),
    minimize: () => ipcRenderer.invoke('window:minimize'),
    maximize: () => ipcRenderer.invoke('window:maximize'),
    toggleMaximize: () => ipcRenderer.invoke('window:maximize'),
    isMaximized: () => ipcRenderer.invoke('window:is_maximized'),
    setDecorations: (b) => ipcRenderer.invoke('sidecar:invoke', 'toggle_decorations', b),
    onResized: (handler) => {
      const fn = (_event, maximized) => handler({ payload: maximized })
      ipcRenderer.on('window:resized', fn)
      return () => ipcRenderer.removeListener('window:resized', fn)
    },
    onDragDropEvent: (handler) => {
      const emit = (type, event, paths = []) => {
        event.preventDefault()
        handler({ payload: { type, paths } })
      }
      const onEnter = (event) => emit('enter', event)
      const onOver = (event) => event.preventDefault()
      const onLeave = (event) => emit('leave', event)
      const onDrop = (event) => {
        const paths = Array.from(event.dataTransfer?.files ?? [], (file) =>
          webUtils.getPathForFile(file),
        ).filter(Boolean)
        emit('drop', event, paths)
      }

      window.addEventListener('dragenter', onEnter)
      window.addEventListener('dragover', onOver)
      window.addEventListener('dragleave', onLeave)
      window.addEventListener('drop', onDrop)

      return () => {
        window.removeEventListener('dragenter', onEnter)
        window.removeEventListener('dragover', onOver)
        window.removeEventListener('dragleave', onLeave)
        window.removeEventListener('drop', onDrop)
      }
    },
  },

  // ── App (replaces @tauri-apps/api/app) ─────────────────────────────
  app: {
    getVersion: () => ipcRenderer.invoke('sidecar:invoke', 'is_dev').then(() => '1.9.4'),
  },

  // ── Dialog (replaces @tauri-apps/plugin-dialog) ────────────────────
  dialog: {
    open: (options) => ipcRenderer.invoke('sidecar:invoke', 'plugin:dialog|open', options),
    save: (options) => ipcRenderer.invoke('sidecar:invoke', 'plugin:dialog|save', options),
    message: (message, options) => ipcRenderer.invoke('sidecar:invoke', 'plugin:dialog|message', { message, ...options }),
    ask: (message, options) => ipcRenderer.invoke('sidecar:invoke', 'plugin:dialog|ask', { message, ...options }),
    confirm: (message, options) => ipcRenderer.invoke('sidecar:invoke', 'plugin:dialog|confirm', { message, ...options }),
  },

  // ── Opener (replaces @tauri-apps/plugin-opener) ──────────────────
  opener: {
    openUrl: (url, opts) => ipcRenderer.invoke('sidecar:invoke', 'plugin:opener|open_url', { url, ...opts }),
    openPath: (path, opts) => ipcRenderer.invoke('sidecar:invoke', 'plugin:opener|open_path', { path, ...opts }),
    revealItemInDir: (path) => ipcRenderer.invoke('sidecar:invoke', 'plugin:utils|highlight_in_folder', { path }),
  },

  // ── OS (replaces @tauri-apps/plugin-os) ───────────────────────────
  os: {
    // Native Tauri-compatible commands pass through the shared invoke
    // channel so the main process can route them through handleNativeCommand.
    platform: () => ipcRenderer.invoke('sidecar:invoke', 'plugin:os|platform'),
    version: () => ipcRenderer.invoke('sidecar:invoke', 'plugin:os|version'),
    arch: () => ipcRenderer.invoke('sidecar:invoke', 'plugin:os|arch'),
    family: () => ipcRenderer.invoke('sidecar:invoke', 'plugin:os|family'),
  },

  // ── HTTP (replaces @tauri-apps/plugin-http fetch) ─────────────────
  fetch: (url, options) => ipcRenderer.invoke('proxy:fetch', url, options),

  // ── convertFileSrc (replaces @tauri-apps/api/core convertFileSrc) ─
  convertFileSrc: (filePath) => {
    // Same logic as Tauri: encode the path for a custom protocol URL.
    const normalized = filePath.replace(/\\/g, '/')
    const encoded = encodeURIComponent(normalized)
    return `asset://localhost/${encoded}`
  },

  // ── Misc ──────────────────────────────────────────────────────────
  isSidecarError: (err) => err && err.isSidecarError,
  getSidecarErrorField: (err) => err?.field_name,
  getSidecarErrorMessage: (err) => err?.message,

  // ── Deep links (modrinth:// URLs, .mrpack files) ────────────────
  onDeepLink: (handler) => {
    const fn = (_e, url) => handler(url)
    ipcRenderer.on('sidecar:deep-link', fn)
    return () => ipcRenderer.removeListener('sidecar:deep-link', fn)
  },

  // ── Updater events ────────────────────────────────────────────────
  onUpdateProgress: (handler) => {
    const fn = (_e, progress) => handler(progress)
    ipcRenderer.on('updater:progress', fn)
    return () => ipcRenderer.removeListener('updater:progress', fn)
  },
})
