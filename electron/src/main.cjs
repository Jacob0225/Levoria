/**
 * Electron main process for Revoria.
 *
 * Responsibilities:
 *  - Spawn and manage the Rust sidecar (revoria-sidecar) via stdio JSON-RPC.
 *  - Create a BrowserWindow matching the Tauri config (frameless, 1280×800).
 *  - Bridge renderer ↔ sidecar:  invoke(command, args) → stdout → response.
 *  - Forward sidecar events to the renderer.
 *  - Handle OS operations natively: dialogs, openUrl/openPath, shell.showItemInFolder.
 *  - Register the `asset://` protocol for local file access (screenshots, icons).
 *  - Enforce single-instance.
 */

const { app, BrowserWindow, ipcMain, shell, dialog, protocol, net } = require('electron')
const { spawn } = require('child_process')
const path = require('path')
const { pathToFileURL } = require('url')
const fs = require('fs')
const os = require('os')
const http = require('http')
const StoreModule = require('electron-store')
const Store = StoreModule.default || StoreModule
const { autoUpdater } = require('electron-updater')

// ── Register the asset:// protocol as privileged ─────────────────────
// Must happen before app.whenReady(). This lets the renderer load local
// files via `asset://localhost/<path>` (Tauri's convertFileSrc contract)
// and treats them as secure, CORS-enabled, supporting streaming.
protocol.registerSchemesAsPrivileged([
	{
		scheme: 'asset',
		privileges: {
			standard: true,
			secure: true,
			supportFetchAPI: true,
			stream: true,
			bypassCSP: false,
		},
	},
])

// ── Single-instance lock ──────────────────────────────────────────────
const gotTheLock = app.requestSingleInstanceLock()
if (!gotTheLock) {
	app.quit()
} else {
	app.on('second-instance', (_e, argv) => {
		// Forward deep-link / file-open arguments from the second instance.
		const win = BrowserWindow.getAllWindows()[0]
		if (win && !win.isDestroyed()) {
			win.focus()
			// Extract modrinth:// deep links or .mrpack file paths from argv.
			for (const arg of argv) {
				if (arg.startsWith('modrinth://') || arg.endsWith('.mrpack')) {
					openingCommand = arg
					// Forward to the renderer which calls handle_command on the sidecar.
					win.webContents.send('sidecar:deep-link', arg)
				}
			}
		}
	})
}

// ── Locate the sidecar binary ──────────────────────────────────────────
function getSidecarPath() {
	// In development: look for target/debug/revoria-sidecar
	// In production: look next to the app executable
	const isDev = !app.isPackaged
	if (isDev) {
		// Walk up from electron/ to repo root, then into target/debug or target/release
		const repoRoot = path.resolve(__dirname, '..', '..')
		const binaryName = process.platform === 'win32' ? 'revoria-sidecar.exe' : 'revoria-sidecar'
		const devPath = path.join(repoRoot, 'target', 'debug', binaryName)
		if (fs.existsSync(devPath)) return devPath
		const releasePath = path.join(repoRoot, 'target', 'release', binaryName)
		if (fs.existsSync(releasePath)) return releasePath
		console.error('Sidecar binary not found. Run `cargo build -p revoria-sidecar` first.')
		process.exit(1)
	}
	// Packaged: sidecar is in resources/ or same directory as exe
	const exeDir = path.dirname(process.execPath)
	const binaryName = process.platform === 'win32' ? 'revoria-sidecar.exe' : 'revoria-sidecar'
	const candidates = [
		path.join(exeDir, binaryName),
		path.join(exeDir, '..', 'resources', binaryName),
		path.join(process.resourcesPath, binaryName),
	]
	for (const c of candidates) {
		if (fs.existsSync(c)) return c
	}
	console.error('Sidecar binary not found in packaged app.')
	process.exit(1)
}

// ── Sidecar process management ───────────────────────────────────────
let sidecar = null
let pendingRequests = new Map() // id -> { resolve, reject }
let nextRequestId = 1

function spawnSidecar() {
	const binary = getSidecarPath()
	const env = { ...process.env, RUST_LOG: process.env.RUST_LOG || 'info' }
	sidecar = spawn(binary, [], {
		stdio: ['pipe', 'pipe', 'pipe'],
		env,
	})

	sidecar.on('error', (err) => {
		console.error('Sidecar spawn error:', err)
	})

	sidecar.on('close', (code) => {
		console.log(`Sidecar exited with code ${code}`)
		sidecar = null
	})

	// Read stdout line-by-line (JSON messages).
	let buffer = ''
	sidecar.stdout.on('data', (chunk) => {
		buffer += chunk.toString()
		let idx
		while ((idx = buffer.indexOf('\n')) !== -1) {
			const line = buffer.substring(0, idx).trim()
			buffer = buffer.substring(idx + 1)
			if (!line) continue
			try {
				const msg = JSON.parse(line)
				handleMessage(msg)
			} catch (e) {
				console.error('Failed to parse sidecar line:', line, e.message)
			}
		}
	})

	sidecar.stderr.on('data', (chunk) => {
		// Relay Rust logging to our console
		process.stderr.write(chunk)
	})

	console.log('Sidecar spawned:', binary)
}

function sendToSidecar(command, args) {
	return new Promise((resolve, reject) => {
		if (!sidecar) {
			reject(new Error('Sidecar is not running'))
			return
		}
		const id = nextRequestId++
		const message = JSON.stringify({
			id,
			command,
			args: args ?? null,
		})
		pendingRequests.set(id, { resolve, reject })
		sidecar.stdin.write(message + '\n')

		// Timeout after 2 minutes for safety.
		setTimeout(() => {
			if (pendingRequests.has(id)) {
				pendingRequests.delete(id)
				reject(new Error(`Sidecar request timed out: ${command}`))
			}
		}, 120_000)
	})
}

function handleMessage(msg) {
	switch (msg.type) {
		case 'response': {
			const pending = pendingRequests.get(msg.id)
			if (pending) {
				pendingRequests.delete(msg.id)
				pending.resolve(msg.result)
			}
			break
		}
		case 'error_response': {
			const pending = pendingRequests.get(msg.id)
			if (pending) {
				pendingRequests.delete(msg.id)
				// Convert to a Tauri-like error shape the frontend expects.
				const err = new Error(msg.error?.message || 'Unknown error')
				err.field_name = msg.error?.field_name
				err.isSidecarError = true
				pending.reject(err)
			}
			break
		}
		case 'event': {
			// Forward sidecar events to all renderer windows.
			for (const win of BrowserWindow.getAllWindows()) {
				if (!win.isDestroyed()) {
					win.webContents.send('sidecar:event', msg.event, msg.payload)
				}
			}
			break
		}
		case 'ready': {
			console.log('Sidecar is ready.')
			break
		}
		case 'log': {
			console.log(`[sidecar:${msg.level}] ${msg.message}`)
			break
		}
		default:
			console.warn('Unknown sidecar message type:', msg.type)
	}
}

// ── Persistent settings (window state, etc.) ────────────────────────────
const store = new Store({
	name: 'window-state',
	defaults: {
		x: undefined,
		y: undefined,
		width: 1280,
		height: 800,
		isMaximized: false,
	},
})

// ── Window creation ────────────────────────────────────────────────────
let mainWindow = null
let openingCommand = null

function createWindow() {
	const savedWidth = store.get('width', 1280)
	const savedHeight = store.get('height', 800)

	mainWindow = new BrowserWindow({
		width: savedWidth,
		height: savedHeight,
		minWidth: 1100,
		minHeight: 700,
		frame: false, // frameless — custom titlebar lives in Vue
		title: 'Levoria',
		icon: path.join(__dirname, '..', 'build', 'icon.png'),
		show: false, // shown after Vue mounts (like Tauri)
		// macOS: hiddenInset titlebar with traffic lights (matching Tauri)
		...(process.platform === 'darwin'
			? {
					titleBarStyle: 'hiddenInset',
					trafficLightPosition: { x: 16, y: 18 },
				}
			: {}),
		webPreferences: {
			preload: path.join(__dirname, 'preload.cjs'),
			contextIsolation: true,
			nodeIntegration: false,
			sandbox: false, // needed for shell.openPath in preload
			spellcheck: false,
		},
	})

	// Restore saved position if within visible bounds
	const savedX = store.get('x')
	const savedY = store.get('y')
	if (savedX !== undefined && savedY !== undefined) {
		const { screen } = require('electron')
		const display = screen.getDisplayMatching({
			x: savedX,
			y: savedY,
			width: savedWidth,
			height: savedHeight,
		})
		if (
			savedX >= display.bounds.x &&
			savedY >= display.bounds.y &&
			savedX + savedWidth <= display.bounds.x + display.bounds.width &&
			savedY + savedHeight <= display.bounds.y + display.bounds.height
		) {
			mainWindow.setPosition(savedX, savedY)
		}
	}

	// Restore maximized state
	if (store.get('isMaximized', false)) {
		mainWindow.maximize()
	}

	// Save window state on changes
	let saveStateTimer = null
	const persistWindowState = () => {
		if (!mainWindow || mainWindow.isDestroyed()) return
		if (!mainWindow.isMaximized() && !mainWindow.isMinimized()) {
			const [x, y] = mainWindow.getPosition()
			const [w, h] = mainWindow.getSize()
			store.set('x', x)
			store.set('y', y)
			store.set('width', w)
			store.set('height', h)
		}
		store.set('isMaximized', mainWindow.isMaximized())
	}
	const saveState = () => {
		if (saveStateTimer) clearTimeout(saveStateTimer)
		saveStateTimer = setTimeout(persistWindowState, 180)
	}
	mainWindow.on('resize', saveState)
	mainWindow.on('resize', () => {
		if (!mainWindow.isDestroyed()) {
			mainWindow.webContents.send('window:resized', mainWindow.isMaximized())
		}
	})
	mainWindow.on('move', saveState)
	mainWindow.on('maximize', () => store.set('isMaximized', true))
	mainWindow.on('unmaximize', () => store.set('isMaximized', false))
	mainWindow.on('close', persistWindowState)

	// Load the Vite-built frontend
	const isDev = !app.isPackaged
	if (isDev) {
		mainWindow.loadURL('http://127.0.0.1:1420')
		mainWindow.webContents.openDevTools({ mode: 'detach' })
	} else {
		mainWindow.loadFile(path.join(__dirname, '..', 'dist', 'index.html'))
	}

	// Shadow on non-Linux (matching Tauri tauri.conf.json)
	// Note: Electron handles this differently; setBackgroundMaterial for Win/Mac

	mainWindow.on('closed', () => {
		if (saveStateTimer) clearTimeout(saveStateTimer)
		mainWindow = null
	})
}

// ── IPC handlers for renderer ←→ sidecar bridging ──────────────────────
// The preload exposes `invoke` which the renderer uses identically to Tauri.

ipcMain.handle('sidecar:invoke', async (_e, command, args) => {
	// Some commands are handled natively by Electron (OS operations).
	return handleNativeCommand(command, args) ?? sendToSidecar(command, args)
})

// ── Microsoft OAuth flow (embedded BrowserWindow) ────────────────────────
// Matches the Tauri UX: open a webview to Microsoft's login, poll for the
// redirect containing the authorization code, then exchange it in the sidecar.
async function handleMicrosoftLogin(_args) {
	// 1) Ask the sidecar to begin the flow — returns auth_request_uri + PKCE flow.
	const flow = await sendToSidecar('plugin:auth|login_begin', null)
	if (!flow || !flow.auth_request_uri) {
		throw new Error('Failed to begin Microsoft login: no auth URL returned')
	}

	// 2) Open a child BrowserWindow pointing at the auth URL.
	const authWin = new BrowserWindow({
		width: 600,
		height: 750,
		title: 'Sign in with Microsoft',
		parent: BrowserWindow.getFocusedWindow() || undefined,
		modal: true,
		webPreferences: {
			nodeIntegration: false,
			contextIsolation: true,
		},
	})
	authWin.loadURL(flow.auth_request_uri)

	// 3) Poll for the redirect to https://login.live.com/oauth20_desktop.srf?code=...
	try {
		const code = await new Promise((resolve, reject) => {
			const interval = setInterval(() => {
				if (authWin.isDestroyed()) {
					clearInterval(interval)
					reject(new Error('Login window was closed'))
					return
				}
				const currentUrl = authWin.webContents.getURL()
				if (
					currentUrl.startsWith('https://login.live.com/oauth20_desktop.srf') &&
					currentUrl.includes('code=')
				) {
					clearInterval(interval)
					const url = new URL(currentUrl)
					resolve(url.searchParams.get('code'))
					authWin.close()
				}
			}, 200)

			authWin.on('closed', () => {
				clearInterval(interval)
				reject(new Error('Login canceled'))
			})
		})

		// 4) Ask the sidecar to exchange the code for credentials.
		const creds = await sendToSidecar('plugin:auth|login_finish', {
			code,
			flow,
		})
		return creds
	} catch (e) {
		if (!authWin.isDestroyed()) authWin.close()
		throw e
	}
}

// ── Modrinth OAuth flow (system browser + local loopback server) ─────────
// Matches the Tauri UX: start a temp HTTP server on a random port, open the
// Modrinth sign-in page in the system browser, wait for the callback, then
// exchange the code for credentials.
async function handleModrinthLogin(_args) {
	// 1) Ask the sidecar for the base login URL.
	const loginUrl = await sendToSidecar('plugin:mr-auth|modrinth_login_begin', null)

	// 2) Create a temporary HTTP server on a random loopback port.
	const codePromise = new Promise((resolve, reject) => {
		const server = http.createServer((req, res) => {
			const url = new URL(req.url || '/', `http://localhost:${server.address().port}`)
			const code = url.searchParams.get('code')
			if (code) {
				res.writeHead(200, { 'Content-Type': 'text/html' })
				res.end(
					'<html><body style="display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif">' +
						'<h2>You have successfully signed in! You can close this page now.</h2>' +
						'</body></html>',
				)
				server.close()
				resolve(code)
			} else {
				res.writeHead(400)
				res.end('Missing code parameter')
			}
		})

		server.listen(0, '127.0.0.1', () => {
			const port = server.address().port
			// Append launcher=true&port to the login URL
			const fullUrl = `${loginUrl}?launcher=true&ipver=4&port=${port}`
			shell.openExternal(fullUrl)
		})

		// Reject if server errors
		server.on('error', (e) => reject(e))
	})

	try {
		const code = await codePromise
		// 3) Ask the sidecar to exchange the code for credentials.
		const creds = await sendToSidecar('plugin:mr-auth|modrinth_login_finish', { code })
		return creds
	} catch (e) {
		throw e
	}
}

// Commands that need OS-level operations are intercepted here.
function handleNativeCommand(command, args) {
	switch (command) {
		case 'show_window': {
			const win = BrowserWindow.getAllWindows()[0]
			if (win) {
				win.show()
				win.focus()
			}
			return Promise.resolve(null)
		}
		case 'toggle_decorations': {
			// Electron cannot change BrowserWindow.frame after construction.
			// The Vue titlebar remains responsible for the frameless window UI.
			return Promise.resolve(null)
		}
		case 'restart_app': {
			app.relaunch()
			app.quit()
			return Promise.resolve(null)
		}
		// ── OAuth login flows (handled natively by Electron) ────────────────
		case 'plugin:auth|login':
			return handleMicrosoftLogin(args)
		case 'plugin:mr-auth|modrinth_login':
			return handleModrinthLogin(args)
		case 'is_dev':
			return Promise.resolve(!app.isPackaged)
		case 'initialize_state':
			// State init runs in sidecar; we also set up the asset protocol scope.
			return sendToSidecar(command, args).then(async (result) => {
				setupAssetProtocol()
				await refreshAllowedAssetPaths()
				return result
			})
		// plugin:utils|highlight_in_folder
		case 'plugin:utils|highlight_in_folder':
			return shell.showItemInFolder(args.path).then(() => null)
		// plugin:utils|open_path
		case 'plugin:utils|open_path':
			return shell.openPath(args.path).then(() => null)
		case 'plugin:utils|set_theme_window_icon':
			// Theme icon URLs live in the renderer bundle. Keeping the packaged
			// application icon is the safe cross-platform behavior in Electron.
			return Promise.resolve(null)
		case 'plugin:utils|get_opening_command': {
			const command = openingCommand
			openingCommand = null
			return Promise.resolve(command)
		}
		// plugin:utils|show_launcher_logs_folder
		case 'plugin:utils|show_launcher_logs_folder': {
			return shell.openPath(app.getPath('logs')).then(() => null)
		}
		// plugin:opener|open_url (called from @tauri-apps/plugin-opener)
		case 'plugin:opener|open_url':
			return shell.openExternal(args.url || args[0]).then(() => null)
		case 'plugin:opener|open_path':
			return shell.openPath(args.path || args[0]).then(() => null)
		// plugin:dialog|open
		case 'plugin:dialog|open': {
			const opts = {
				title: args.title || 'Open',
				defaultPath: args.defaultPath,
				filters: args.filters || [],
				properties: args.directory
					? args.multiple
						? ['openDirectory', 'multiSelections']
						: ['openDirectory']
					: args.multiple
						? ['openFile', 'multiSelections']
						: ['openFile'],
			}
			return dialog.showOpenDialog(BrowserWindow.getFocusedWindow(), opts).then((result) => {
				if (args.multiple) return result.filePaths
				return result.canceled ? null : result.filePaths[0]
			})
		}
		// plugin:dialog|save
		case 'plugin:dialog|save': {
			const opts = {
				title: args.title || 'Save',
				defaultPath: args.defaultPath,
				filters: args.filters || [],
			}
			return dialog.showSaveDialog(BrowserWindow.getFocusedWindow(), opts).then((result) => {
				return result.canceled ? null : result.filePath
			})
		}
		// plugin:dialog|message
		case 'plugin:dialog|message': {
			const win = BrowserWindow.getFocusedWindow()
			if (args.kind === 'warning') {
				return Promise.resolve(
					dialog.showMessageBoxSync(win, {
						type: 'warning',
						message: args.message,
						title: args.title || '',
					}),
				)
			}
			return Promise.resolve(
				dialog.showMessageBoxSync(win, {
					type: 'info',
					message: args.message,
					title: args.title || '',
				}),
			)
		}
		// plugin:dialog|ask
		case 'plugin:dialog|ask': {
			const win = BrowserWindow.getFocusedWindow()
			return dialog
				.showMessageBox(win, {
					type: 'question',
					message: args.message || '',
					title: args.title || '',
					buttons: args.buttons || ['Yes', 'No'],
				})
				.then((result) => result.response === 0)
		}
		// plugin:dialog|confirm
		case 'plugin:dialog|confirm': {
			const win = BrowserWindow.getFocusedWindow()
			return dialog
				.showMessageBox(win, {
					type: 'question',
					message: args.message || args.title || 'Confirm',
					buttons: ['OK', 'Cancel'],
				})
				.then((result) => result.response === 0)
		}
		// plugin:window-state — wired to electron-store
		case 'plugin:window-state|save': {
			// Save is handled automatically on resize/move/maximize events.
			return Promise.resolve(null)
		}
		case 'plugin:window-state|restore':
			return Promise.resolve(store.store)
		case 'plugin:window-state|load':
			return Promise.resolve(store.store)
		// OS type (via @tauri-apps/plugin-os)
		case 'plugin:os|platform':
			return Promise.resolve(
				process.platform === 'win32'
					? 'windows'
					: process.platform === 'darwin'
						? 'macos'
						: 'linux',
			)
		case 'plugin:os|version':
			return Promise.resolve(os.release())
		case 'plugin:os|arch':
			return Promise.resolve(process.arch)
		case 'plugin:os|family':
			return Promise.resolve(
				process.platform === 'win32' ? 'unix' : process.platform === 'darwin' ? 'unix' : 'unix',
			)

		default:
			// Not handled natively — let the sidecar handle it.
			return undefined
	}
}

// ── Asset protocol ────────────────────────────────────────────────────
// Replaces Tauri's `convertFileSrc` → serves local files via `asset://localhost/`
let assetProtocolReady = false
const allowedAssetFiles = new Set()
const allowedAssetRoots = []

function canonicalPath(filePath) {
	try {
		return fs.realpathSync(filePath)
	} catch {
		return path.resolve(filePath)
	}
}

function addAssetRoot(rootPath, kind) {
	if (!rootPath) return
	const root = canonicalPath(rootPath)
	if (!allowedAssetRoots.some((entry) => entry.root === root && entry.kind === kind)) {
		allowedAssetRoots.push({ root, kind })
	}
}

async function refreshAllowedAssetPaths() {
	const [settingsResult, profilesResult] = await Promise.allSettled([
		sendToSidecar('plugin:settings|settings_get', null),
		sendToSidecar('plugin:profile|profile_list', null),
	])

	if (settingsResult.status === 'fulfilled' && settingsResult.value?.custom_dir) {
		const appDataRoot = settingsResult.value.custom_dir
		addAssetRoot(path.join(appDataRoot, 'caches', 'icons'), 'icons')
		addAssetRoot(path.join(appDataRoot, 'profiles'), 'profiles')
	}

	if (profilesResult.status === 'fulfilled' && Array.isArray(profilesResult.value)) {
		for (const profile of profilesResult.value) {
			if (profile?.icon_path) allowedAssetFiles.add(canonicalPath(profile.icon_path))
		}
	}
}

function setupAssetProtocol() {
	if (assetProtocolReady) return
	protocol.handle('asset', (request) => {
		// asset://localhost/encoded_path
		const url = new URL(request.url)
		let filePath = decodeURIComponent(url.pathname)
		if (process.platform === 'win32' && /^\/[A-Za-z]:\//.test(filePath)) {
			filePath = filePath.slice(1)
		}
		// Security: only allow specific paths (mirroring Tauri CSP scope)
		const allowed = isAssetAllowed(filePath)
		if (!allowed) {
			return new Response('Forbidden', { status: 403 })
		}
		return net.fetch(pathToFileURL(filePath).toString())
	})
	assetProtocolReady = true
}

function isAssetAllowed(filePath) {
	const candidate = canonicalPath(filePath)
	if (allowedAssetFiles.has(candidate)) return true

	for (const { root, kind } of allowedAssetRoots) {
		const relative = path.relative(root, candidate)
		if (relative.startsWith('..') || path.isAbsolute(relative)) continue
		if (kind === 'icons') return true
		if (kind === 'profiles') {
			const parts = relative.split(path.sep)
			if (parts.includes('screenshots')) return true
			if (parts.includes('saves') && path.basename(candidate) === 'icon.png') return true
		}
	}
	return false
}

// ── Window IPC (minimize, maximize, close) ────────────────────────────
ipcMain.handle('window:minimize', () => {
	const win = BrowserWindow.getAllWindows()[0]
	if (win) win.minimize()
})

ipcMain.handle('window:maximize', () => {
	const win = BrowserWindow.getAllWindows()[0]
	if (win) {
		win.isMaximized() ? win.unmaximize() : win.maximize()
	}
})

ipcMain.handle('window:close', () => {
	const win = BrowserWindow.getAllWindows()[0]
	if (win) win.close()
})

ipcMain.handle('window:is_maximized', () => {
	const win = BrowserWindow.getAllWindows()[0]
	return win ? win.isMaximized() : false
})

ipcMain.handle('window:set_decorations', () => null)

ipcMain.handle('window:set_icon', (_e, dataUrl) => {
	const win = BrowserWindow.getAllWindows()[0]
	if (win) {
		// data:image/png;base64,... → nativeImage
		const { nativeImage } = require('electron')
		win.setIcon(nativeImage.createFromDataURL(dataUrl))
	}
})

// ── HTTP proxy fetch (replaces @tauri-apps/plugin-http) ───────────────
ipcMain.handle('proxy:fetch', async (_e, url, options) => {
	const fetch = require('node-fetch').default
	try {
		const resp = await fetch(url, options)
		const body = await resp.text()
		return { ok: true, status: resp.status, body }
	} catch (e) {
		return { ok: false, status: 0, body: null, error: e.message }
	}
})

// ── Auto-Updater (replaces tauri-plugin-updater) ────────────────────────
autoUpdater.autoDownload = false
autoUpdater.autoInstallOnAppQuit = true

autoUpdater.on('update-available', (info) => {
	const win = BrowserWindow.getFocusedWindow()
	if (win) {
		dialog
			.showMessageBox(win, {
				type: 'info',
				title: 'Update Available',
				message: `Levoria ${info.version} is available.`,
				detail: 'Would you like to download and install it now?',
				buttons: ['Download & Install', 'Later'],
			})
			.then((result) => {
				if (result.response === 0) {
					autoUpdater.downloadUpdate()
				}
			})
	}
})

autoUpdater.on('download-progress', (progress) => {
	// Forward progress to renderer so it can show a loading bar if desired.
	for (const win of BrowserWindow.getAllWindows()) {
		if (!win.isDestroyed()) {
			win.webContents.send('updater:progress', {
				percent: progress.percent,
				transferred: progress.transferred,
				total: progress.total,
				speed: progress.bytesPerSecond,
			})
		}
	}
})

autoUpdater.on('update-downloaded', () => {
	const win = BrowserWindow.getFocusedWindow()
	if (win) {
		dialog
			.showMessageBox(win, {
				type: 'info',
				title: 'Update Ready',
				message: 'The update has been downloaded. Restart now?',
				buttons: ['Restart', 'Later'],
			})
			.then((result) => {
				if (result.response === 0) {
					autoUpdater.quitAndInstall()
				}
			})
	}
})

autoUpdater.on('error', (err) => {
	console.error('Auto-updater error:', err.message)
})

// ── App lifecycle ─────────────────────────────────────────────────────
app.whenReady().then(() => {
	app.setAppLogsPath()
	setupAssetProtocol()
	createWindow()
	spawnSidecar()

	// Handle deep links from the first instance's argv (macOS).
	for (const arg of process.argv) {
		if (arg.startsWith('modrinth://') || arg.endsWith('.mrpack')) {
			openingCommand = arg
			const win = BrowserWindow.getAllWindows()[0]
			if (win && !win.isDestroyed()) {
				win.webContents.send('sidecar:deep-link', arg)
			}
		}
	}

	// Check for updates (only in packaged builds).
	if (app.isPackaged) {
		autoUpdater.checkForUpdates().catch((e) => {
			console.error('Failed to check for updates:', e.message)
		})
	}

	app.on('activate', () => {
		if (!mainWindow) createWindow()
	})
})

app.on('window-all-closed', () => {
	// Kill the sidecar
	if (sidecar) {
		sidecar.kill()
		sidecar = null
	}
	if (process.platform !== 'darwin') {
		app.quit()
	}
})

app.on('before-quit', () => {
	if (sidecar) {
		sidecar.kill('SIGTERM')
	}
})
