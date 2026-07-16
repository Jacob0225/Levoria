//! `plugin:utils|*` — OS utilities, file ops, proxy, clipboard, downloads.
//!
//! Commands that touch the OS UI (open_path, highlight_in_folder,
//! set_theme_window_icon, show_launcher_logs_folder, get_opening_command)
//! are handled by Electron and return a stub error here. All other commands
//! are fully functional in the sidecar.
use crate::args;
use crate::dispatcher::DispatchError;
use arboard::{Clipboard, ImageData};
use dashmap::DashMap;
use reqwest::{Client, Proxy};
use serde::{Deserialize, Serialize};
use serde_json::Value;
use std::borrow::Cow;
use std::path::Path;
use theseus::prelude::*;
use tokio::fs;
use tokio::io::AsyncWriteExt;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "init_authlib_patching" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                minecraft_version: String,
                is_mojang: bool,
            }
            let a: A = args::all(args)?;
            let res = theseus::util::utils::init_authlib_patching(
                &a.minecraft_version,
                a.is_mojang,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "apply_migration_fix" => {
            let _eol: String = args::get(&args, "eol")?;
            let res = theseus::repair_migration_state_from_disk().await?;
            Ok(serde_json::to_value(res)?)
        }
        "init_update_launcher" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                download_url: String,
                filename: String,
                os_type: String,
                auto_update_supported: bool,
            }
            let a: A = args::all(args)?;
            let _ = theseus::util::utils::init_update_launcher(
                &a.download_url,
                &a.filename,
                &a.os_type,
                a.auto_update_supported,
            )
            .await;
            Ok(Value::Null)
        }
        "get_os" => {
            #[derive(Serialize)]
            #[serde(rename_all = "PascalCase")]
            enum OS {
                Windows,
                Linux,
                MacOS,
            }
            let os = cfg!(target_os = "windows");
            let os = if os { OS::Windows } else { OS::Linux };
            #[cfg(target_os = "macos")]
            let os = OS::MacOS;
            Ok(serde_json::to_value(os)?)
        }
        "is_network_metered" => {
            let res = theseus::prelude::is_network_metered().await?;
            Ok(serde_json::to_value(res)?)
        }
        "should_disable_mouseover" => {
            let result = if cfg!(target_os = "macos") {
                // Check macOS version >= 12.3
                let version_str =
                    std::env::var("SYSTEM_VERSION") // fallback
                        .unwrap_or_else(|_| "0.0.0".into());
                let parts: Vec<u32> = version_str
                    .split('.')
                    .filter_map(|s| s.parse().ok())
                    .collect();
                let (major, minor) = match (parts.first(), parts.get(1)) {
                    (Some(&m), Some(&n)) => (m, n),
                    _ => (0, 0),
                };
                !(major >= 12 && minor >= 3)
            } else {
                false
            };
            Ok(serde_json::to_value(result)?)
        }
        "download_url_to_temp" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                url: String,
                filename: Option<String>,
                profile_path: Option<String>,
            }
            let a: A = args::all(args)?;
            let file_name =
                a.filename.unwrap_or_else(|| "download.bin".to_string());
            let loading_bar = theseus::init_loading(
                theseus::LoadingBarType::PackFileDownload {
                    profile_path: a.profile_path.unwrap_or_default(),
                    pack_name: file_name.clone(),
                    icon: None,
                    pack_version: String::new(),
                },
                100.0,
                "Downloading file",
            )
            .await?;
            let response = build_proxy_aware_client()
                .await?
                .get(&a.url)
                .send()
                .await
                .map_err(|e| {
                    theseus::Error::from(std::io::Error::new(
                        std::io::ErrorKind::Other,
                        e.to_string(),
                    ))
                })?;
            if !response.status().is_success() {
                return Err(theseus::Error::from(std::io::Error::new(
                    std::io::ErrorKind::Other,
                    format!(
                        "Download failed with status: {}",
                        response.status()
                    ),
                ))
                .into());
            }
            let mut bytes = Vec::new();
            let mut last_progress = 0.0;
            if let Some(total_size) = response.content_length() {
                use futures_util::StreamExt;
                let mut stream = response.bytes_stream();
                let mut downloaded = 0u64;
                while let Some(item) = stream.next().await {
                    let chunk = item.map_err(|e| {
                        theseus::Error::from(std::io::Error::new(
                            std::io::ErrorKind::Other,
                            e.to_string(),
                        ))
                    })?;
                    downloaded = downloaded.saturating_add(chunk.len() as u64);
                    bytes.extend_from_slice(&chunk);
                    let progress = ((downloaded as f64 / total_size as f64)
                        * 100.0)
                        .min(100.0);
                    let increment = (progress - last_progress).max(0.0);
                    if increment > 0.0 {
                        let _ = theseus::emit_loading(
                            &loading_bar,
                            increment,
                            None,
                        );
                        last_progress = progress;
                    }
                }
            } else {
                let body = response.bytes().await.map_err(|e| {
                    theseus::Error::from(std::io::Error::new(
                        std::io::ErrorKind::Other,
                        e.to_string(),
                    ))
                })?;
                bytes.extend_from_slice(&body);
                let _ = theseus::emit_loading(&loading_bar, 100.0, None);
            }
            let _ = theseus::emit_loading(
                &loading_bar,
                0.0,
                Some("Downloaded file"),
            );
            let mut out_path = std::env::temp_dir();
            out_path.push("revoria");
            fs::create_dir_all(&out_path).await?;
            out_path.push(file_name);
            let mut file = fs::File::create(&out_path).await?;
            file.write_all(&bytes).await?;
            file.flush().await?;
            Ok(serde_json::to_value(
                out_path.to_string_lossy().to_string(),
            )?)
        }
        "progress_bars_list" => {
            let res = theseus::EventState::list_progress_bars().await?;
            Ok(serde_json::to_value(res)?)
        }
        "cancel_progress_bar" => {
            let loader_uuid: String = args::get(&args, "loader_uuid")?;
            let uuid = uuid::Uuid::parse_str(&loader_uuid).map_err(|err| {
                theseus::Error::from(theseus::ErrorKind::InputError(format!(
                    "Invalid loading bar id: {err}"
                )))
            })?;
            theseus::cancel_loading_bar(uuid)?;
            Ok(Value::Null)
        }
        "list_dir_files" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                extensions: Option<Vec<String>>,
            }
            let a: A = args::all(args)?;
            let dir = std::path::PathBuf::from(&a.path);
            if !dir.exists() || !dir.is_dir() {
                return Ok(serde_json::to_value(Vec::<DirFileEntry>::new())?);
            }
            let mut entries = Vec::new();
            let mut read_dir = fs::read_dir(&dir).await?;
            while let Some(entry) = read_dir.next_entry().await? {
                let metadata = entry.metadata().await?;
                if !metadata.is_file() {
                    continue;
                }
                let name = entry.file_name().to_string_lossy().to_string();
                if let Some(ref exts) = a.extensions {
                    let lower = name.to_lowercase();
                    if !exts.iter().any(|ext| lower.ends_with(ext)) {
                        continue;
                    }
                }
                entries.push(DirFileEntry {
                    name,
                    path: entry.path().to_string_lossy().to_string(),
                    size: metadata.len(),
                });
            }
            entries.sort_by(|a, b| b.name.cmp(&a.name));
            Ok(serde_json::to_value(entries)?)
        }
        "list_dir_entries" => {
            let path: String = args::get(&args, "path")?;
            let dir = std::path::PathBuf::from(&path);
            if !dir.exists() || !dir.is_dir() {
                return Ok(serde_json::to_value(Vec::<DirEntry>::new())?);
            }
            let mut entries = Vec::new();
            let mut read_dir = fs::read_dir(&dir).await?;
            while let Some(entry) = read_dir.next_entry().await? {
                let metadata = entry.metadata().await?;
                let modified = metadata.modified().ok().and_then(|v| {
                    v.duration_since(std::time::UNIX_EPOCH)
                        .ok()
                        .map(|v| v.as_secs() as i64)
                });
                entries.push(DirEntry {
                    name: entry.file_name().to_string_lossy().to_string(),
                    path: entry.path().to_string_lossy().to_string(),
                    is_dir: metadata.is_dir(),
                    size: if metadata.is_file() {
                        Some(metadata.len())
                    } else {
                        None
                    },
                    modified,
                });
            }
            entries.sort_by(|a, b| match (a.is_dir, b.is_dir) {
                (true, false) => std::cmp::Ordering::Less,
                (false, true) => std::cmp::Ordering::Greater,
                _ => a.name.to_lowercase().cmp(&b.name.to_lowercase()),
            });
            Ok(serde_json::to_value(entries)?)
        }
        "get_dir_size" => {
            let path: String = args::get(&args, "path")?;
            let dir = std::path::PathBuf::from(&path);
            let size = if !dir.exists() {
                0
            } else {
                path_size(dir).await?
            };
            Ok(serde_json::to_value(size)?)
        }
        "delete_paths" => {
            let paths: Vec<String> = args::get(&args, "paths")?;
            let mut deleted = 0u64;
            for raw in paths {
                let path = std::path::PathBuf::from(&raw);
                if !path.exists() {
                    continue;
                }
                let size = path_size(path.clone()).await.unwrap_or(0);
                if path.is_dir() {
                    let _ = fs::remove_dir_all(&path).await;
                } else {
                    let _ = fs::remove_file(&path).await;
                }
                deleted = deleted.saturating_add(size);
            }
            Ok(serde_json::to_value(deleted)?)
        }
        "create_path" => {
            #[derive(Deserialize)]
            struct A {
                path: String,
                kind: String,
            }
            let a: A = args::all(args)?;
            match a.kind.as_str() {
                "directory" => {
                    fs::create_dir_all(a.path).await?;
                }
                _ => {
                    if let Some(parent) = Path::new(&a.path).parent() {
                        fs::create_dir_all(parent).await?;
                    }
                    fs::write(a.path, []).await?;
                }
            }
            Ok(Value::Null)
        }
        "rename_path" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                new_name: String,
            }
            let a: A = args::all(args)?;
            let source = std::path::PathBuf::from(&a.path);
            let parent = source
                .parent()
                .ok_or_else(|| std::io::Error::other("Path has no parent"))?;
            let destination = parent.join(a.new_name);
            fs::rename(source, destination).await?;
            Ok(Value::Null)
        }
        "move_path" => {
            #[derive(Deserialize)]
            struct A {
                source: String,
                destination: String,
            }
            let a: A = args::all(args)?;
            let dest = std::path::PathBuf::from(&a.destination);
            if let Some(parent) = dest.parent() {
                fs::create_dir_all(parent).await?;
            }
            fs::rename(a.source, dest).await?;
            Ok(Value::Null)
        }
        "read_text_file" => {
            let path: String = args::get(&args, "path")?;
            let content = fs::read_to_string(path).await?;
            Ok(serde_json::to_value(content)?)
        }
        "read_binary_file" => {
            let path: String = args::get(&args, "path")?;
            let content = fs::read(path).await?;
            Ok(serde_json::to_value(content)?)
        }
        "write_text_file" => {
            #[derive(Deserialize)]
            struct A {
                path: String,
                content: String,
            }
            let a: A = args::all(args)?;
            if let Some(parent) = Path::new(&a.path).parent() {
                fs::create_dir_all(parent).await?;
            }
            fs::write(a.path, a.content).await?;
            Ok(Value::Null)
        }
        "write_binary_file" => {
            #[derive(Deserialize)]
            struct A {
                path: String,
                content: Vec<u8>,
            }
            let a: A = args::all(args)?;
            if let Some(parent) = Path::new(&a.path).parent() {
                fs::create_dir_all(parent).await?;
            }
            fs::write(a.path, a.content).await?;
            Ok(Value::Null)
        }
        "proxy_get_json" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                url: String,
                headers: Option<std::collections::HashMap<String, String>>,
            }
            let a: A = args::all(args)?;
            let client = build_proxy_aware_client().await?;
            let mut request = client.get(&a.url);
            if let Some(headers) = a.headers {
                for (key, value) in headers {
                    request = request.header(key, value);
                }
            }
            let response = request
                .send()
                .await
                .map_err(|e| std::io::Error::other(e.to_string()))?;
            let response = response
                .error_for_status()
                .map_err(|e| std::io::Error::other(e.to_string()))?;
            let value = response
                .json::<Value>()
                .await
                .map_err(|e| std::io::Error::other(e.to_string()))?;
            Ok(serde_json::to_value(value)?)
        }
        "copy_image_to_clipboard" => {
            let path: String = args::get(&args, "path")?;
            let path_for_decode = path.clone();
            tokio::task::spawn_blocking(
                move || -> Result<(), theseus::Error> {
                    let img = image::open(path_for_decode).map_err(|e| {
                        theseus::Error::from(std::io::Error::other(
                            e.to_string(),
                        ))
                    })?;
                    let rgba = img.to_rgba8();
                    let (width, height) = rgba.dimensions();
                    let mut clipboard = Clipboard::new().map_err(|e| {
                        theseus::Error::from(std::io::Error::other(
                            e.to_string(),
                        ))
                    })?;
                    clipboard
                        .set_image(ImageData {
                            width: width as usize,
                            height: height as usize,
                            bytes: Cow::Owned(rgba.into_raw()),
                        })
                        .map_err(|e| {
                            theseus::Error::from(std::io::Error::other(
                                e.to_string(),
                            ))
                        })?;
                    Ok(())
                },
            )
            .await
            .map_err(|e| {
                theseus::Error::from(std::io::Error::other(e.to_string()))
            })??;
            Ok(Value::Null)
        }
        "set_discord_rpc_language" => {
            let language: String = args::get(&args, "language")?;
            theseus::set_rpc_language(&language);
            if theseus::State::initialized() {
                if let Ok(state) = theseus::State::get().await {
                    let _ = state.discord_rpc.clear_to_default(true).await;
                }
            }
            Ok(Value::Null)
        }
        "ollama_chat" => {
            #[derive(Deserialize)]
            struct A {
                endpoint: String,
                model: String,
                api_key: Option<String>,
                prompt: String,
            }
            let a: A = args::all(args)?;
            let client = build_proxy_aware_client().await?;
            let mut request = client
                .post(&a.endpoint)
                .header("Content-Type", "application/json")
                .json(&serde_json::json!({
                    "model": a.model,
                    "messages": [
                        { "role": "system", "content": "You analyze Minecraft crash logs." },
                        { "role": "user", "content": a.prompt }
                    ],
                    "stream": false
                }));
            if let Some(token) = a.api_key.filter(|key| !key.is_empty()) {
                request = request.bearer_auth(token);
            }
            let response = request.send().await.map_err(|e| {
                std::io::Error::new(std::io::ErrorKind::Other, e.to_string())
            })?;
            let status = response.status();
            let body = response.text().await.map_err(|e| {
                std::io::Error::new(std::io::ErrorKind::Other, e.to_string())
            })?;
            if !status.is_success() {
                return Err(theseus::Error::from(std::io::Error::new(
                    std::io::ErrorKind::Other,
                    format!(
                        "Ollama request failed with status {status}: {body}"
                    ),
                ))
                .into());
            }
            Ok(serde_json::to_value(body)?)
        }
        // --- OS/window operations handled by Electron ---
        "highlight_in_folder"
        | "open_path"
        | "show_launcher_logs_folder"
        | "set_theme_window_icon"
        | "get_opening_command" => {
            // These are intercepted by Electron's main process before
            // reaching the sidecar. If they do arrive, return a stub.
            Err(DispatchError::Theseus(
                theseus::ErrorKind::OtherError("Handled by Electron".into())
                    .into(),
            ))
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:utils|{name}"
        ))),
    }
}

// --- Shared helpers used by other modules too ---

pub(crate) async fn build_proxy_aware_client() -> Result<Client, theseus::Error>
{
    let settings = theseus::settings::get().await?;
    let mut builder =
        Client::builder().user_agent(theseus::LAUNCHER_USER_AGENT);
    if let Some(proxy_url) =
        theseus::util::fetch::proxy_url_from_settings(&settings)?
    {
        let proxy = Proxy::all(&proxy_url)
            .map_err(|err| std::io::Error::other(err.to_string()))?;
        builder = builder.proxy(proxy);
    }
    builder
        .build()
        .map_err(|err| std::io::Error::other(err.to_string()).into())
}

async fn path_size(path: std::path::PathBuf) -> Result<u64, theseus::Error> {
    let size = tokio::task::spawn_blocking(move || {
        fn walk(path: &Path) -> std::io::Result<u64> {
            let metadata = std::fs::metadata(path)?;
            if metadata.is_file() {
                return Ok(metadata.len());
            }
            let mut total = 0u64;
            for entry in std::fs::read_dir(path)? {
                let entry = entry?;
                total = total.saturating_add(walk(&entry.path())?);
            }
            Ok(total)
        }
        walk(&path)
    })
    .await
    .map_err(|e| std::io::Error::new(std::io::ErrorKind::Other, e))??;
    Ok(size)
}

// --- Data types returned to the frontend ---

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct DirFileEntry {
    pub name: String,
    pub path: String,
    pub size: u64,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct DirEntry {
    pub name: String,
    pub path: String,
    pub is_dir: bool,
    pub size: Option<u64>,
    pub modified: Option<i64>,
}
