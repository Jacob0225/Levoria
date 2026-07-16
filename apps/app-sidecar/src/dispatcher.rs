//! Command dispatch.
//!
//! Mirrors the routing that Tauri's `generate_handler!` macro performs in
//! `apps/app`. The frontend calls `invoke('plugin:<name>|<command>', args)`;
//! Tauri strips the `plugin:<name>|` prefix and dispatches to the matching
//! `#[tauri::command]`. We do the same thing by hand here, forwarding to the
//! underlying `theseus::*` functions.
//!
//! Each handler is an async closure-like that takes `serde_json::Value` args
//! and returns `Result<serde_json::Value, theseus::Error>` (or an io error).
//! Argument parsing reuses serde on the same structs the GUI used, so types
//! stay identical.

use serde_json::{Value, json};
use theseus::prelude::*;

use crate::commands::{
    auth, cache, friends, host, import, jre, logs, metadata, minecraft_skins,
    mr_auth, pack, process, profile, profile_create, settings, syncing, tags,
    utils, worlds,
};

/// Errors that can occur while dispatching. All of these are serialized for
/// the frontend in the same `{ field_name, message }` shape Tauri produces.
pub enum DispatchError {
    Theseus(theseus::Error),
    /// Argument failed to deserialize from the JSON the frontend sent.
    BadArgs(String),
    /// The command name didn't match anything.
    UnknownCommand(String),
    /// I/O or other system error.
    Io(String),
}

impl From<theseus::Error> for DispatchError {
    fn from(e: theseus::Error) -> Self {
        DispatchError::Theseus(e)
    }
}

impl From<serde_json::Error> for DispatchError {
    fn from(e: serde_json::Error) -> Self {
        DispatchError::BadArgs(e.to_string())
    }
}

impl From<std::io::Error> for DispatchError {
    fn from(e: std::io::Error) -> Self {
        DispatchError::Io(e.to_string())
    }
}

impl DispatchError {
    /// Serialize into the `{ field_name, message }` shape the frontend expects.
    pub fn into_json(self) -> Value {
        match self {
            DispatchError::Theseus(e) => json!({
                "field_name": "Theseus",
                "message": e.to_string(),
            }),
            DispatchError::BadArgs(msg) => json!({
                "field_name": "BadArgs",
                "message": msg,
            }),
            DispatchError::UnknownCommand(cmd) => json!({
                "field_name": "UnknownCommand",
                "message": format!("Unknown command: {cmd}"),
            }),
            DispatchError::Io(msg) => json!({
                "field_name": "Io",
                "message": msg,
            }),
        }
    }
}

/// Entry point: route a fully-qualified command to its handler.
///
/// `command` is the raw string from the frontend, e.g.
/// `plugin:settings|settings_get`, `plugin:profile|profile_get`, or a bare
/// host-level command like `initialize_state`.
pub async fn dispatch(
    command: &str,
    args: Value,
) -> Result<Value, DispatchError> {
    // Strip the Tauri plugin prefix. `plugin:profile|profile_get` -> ("profile", "profile_get").
    // Bare commands (no `|`) are handled by the `host` module.
    let (plugin, name) = if let Some(rest) = command.strip_prefix("plugin:") {
        if let Some((p, n)) = rest.split_once('|') {
            (p, n)
        } else {
            // Malformed; treat the whole thing as a host command name.
            return host::dispatch(rest, args).await;
        }
    } else {
        return host::dispatch(command, args).await;
    };

    match plugin {
        "settings" => settings::dispatch(name, args).await,
        "tags" => tags::dispatch(name, args).await,
        "jre" => jre::dispatch(name, args).await,
        "metadata" => metadata::dispatch(name, args).await,
        "logs" => logs::dispatch(name, args).await,
        "auth" => auth::dispatch(name, args).await,
        "mr-auth" | "mr_auth" => mr_auth::dispatch(name, args).await,
        "import" => import::dispatch(name, args).await,
        "pack" => pack::dispatch(name, args).await,
        "process" => process::dispatch(name, args).await,
        "profile" => profile::dispatch(name, args).await,
        "profile-create" | "profile_create" => {
            profile_create::dispatch(name, args).await
        }
        "minecraft-skins" | "minecraft_skins" => {
            minecraft_skins::dispatch(name, args).await
        }
        "syncing" => syncing::dispatch(name, args).await,
        "utils" => utils::dispatch(name, args).await,
        "cache" => cache::dispatch(name, args).await,
        "friends" => friends::dispatch(name, args).await,
        "worlds" => worlds::dispatch(name, args).await,
        "host" => host::dispatch(name, args).await,
        other => Err(DispatchError::UnknownCommand(format!("plugin:{other}"))),
    }
}
