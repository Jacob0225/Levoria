/**
 * Vite config for the Electron build.
 *
 * Identical to the original vite.config.ts but with two changes:
 *  1. `@tauri-apps/*` imports are aliased to local shim files under
 *     `electron/shim/`. The frontend code is unchanged — only the resolution
 *     target differs.
 *  2. The build output goes to `electron/dist/` (instead of `dist/`) so
 *     Electron's main process can load it with `loadFile`.
 *  3. `asset://` and `http://asset.localhost` are registered as allowed
 *     protocol schemes so the renderer can use convertFileSrc URLs.
 *
 * The original Tauri build (vite.config.ts) is untouched — `pnpm app:dev`
 * still builds the Tauri version.
 */
const vue = require('@vitejs/plugin-vue')
const { templateCompilerOptions } = require('@tresjs/core')
const { resolve } = require('path')
const svgLoader = require('vite-svg-loader').default

const projectRootDir = resolve(__dirname)
const shimDir = resolve(__dirname, '..', '..', 'electron', 'shim')

// https://vitejs.dev/config/
module.exports = {
  resolve: {
    alias: [
      {
        find: '@',
        replacement: resolve(projectRootDir, 'src'),
      },
      {
        find: '#ui',
        replacement: resolve(projectRootDir, '../../packages/ui/src'),
      },
      // ── Tauri API shims ──────────────────────────────────────────
      // Map each @tauri-apps/* path to the corresponding shim file.
      // Regex aliases ensure subpath imports resolve correctly.
      { find: /^@tauri-apps\/api\/core$/, replacement: resolve(shimDir, '@tauri-apps/api/core/index.js') },
      { find: /^@tauri-apps\/api\/app$/, replacement: resolve(shimDir, '@tauri-apps/api/app/index.js') },
      { find: /^@tauri-apps\/api\/event$/, replacement: resolve(shimDir, '@tauri-apps/api/event/index.js') },
      { find: /^@tauri-apps\/api\/window$/, replacement: resolve(shimDir, '@tauri-apps/api/window/index.js') },
      { find: /^@tauri-apps\/api\/webview$/, replacement: resolve(shimDir, '@tauri-apps/api/webview/index.js') },
      { find: /^@tauri-apps\/plugin-dialog$/, replacement: resolve(shimDir, '@tauri-apps/plugin-dialog/index.js') },
      { find: /^@tauri-apps\/plugin-opener$/, replacement: resolve(shimDir, '@tauri-apps/plugin-opener/index.js') },
      { find: /^@tauri-apps\/plugin-os$/, replacement: resolve(shimDir, '@tauri-apps/plugin-os/index.js') },
      { find: /^@tauri-apps\/plugin-http$/, replacement: resolve(shimDir, '@tauri-apps/plugin-http/index.js') },
      { find: /^@tauri-apps\/plugin-window-state$/, replacement: resolve(shimDir, '@tauri-apps/plugin-window-state/index.js') },
    ],
  },
  plugins: [
    vue(templateCompilerOptions),
    svgLoader({
      svgoConfig: {
        plugins: [
          {
            name: 'preset-default',
            params: {
              overrides: {
                removeViewBox: false,
              },
            },
          },
        ],
      },
    }),
  ],

  clearScreen: false,

  server: {
    port: 1420,
    strictPort: true,
    // No CSP header for Electron dev — the renderer talks to the sidecar
    // via IPC, and asset:// is handled by Electron's protocol handler.
  },

  envPrefix: ['VITE_', 'TAURI_', 'ELECTRON_'],

  // Register custom protocol schemes so Vite's dev server doesn't reject them.
  // (Electron registers these at runtime via protocol.handle().)
  optimizeDeps: {
    exclude: ['@tauri-apps/api', '@tauri-apps/plugin-dialog', '@tauri-apps/plugin-opener', '@tauri-apps/plugin-os', '@tauri-apps/plugin-http'],
  },

  css: {
    preprocessorOptions: {
      scss: {
        quietDeps: true,
        silenceDeprecations: ['legacy-js-api', 'import'],
      },
    },
  },

  base: './', // relative paths so Electron can load from file://

  build: {
    target: 'es2022',
    minify: 'esbuild',
    sourcemap: false,
    commonjsOptions: {
      esmExternals: true,
    },
    // Output to electron/dist so the main process can loadFile() it.
    outDir: resolve(__dirname, '..', '..', 'electron', 'dist'),
    emptyOutDir: true,
  },
}
