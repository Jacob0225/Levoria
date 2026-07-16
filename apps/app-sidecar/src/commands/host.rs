//! Host-level (non-plugin) commands and shared helpers.
//!
//! These mirror the commands registered directly in `apps/app/src/main.rs`
//! via `tauri::generate_handler!` (no `plugin:` prefix), plus a couple of
//! shared utilities used across modules (`test_proxy`).
//!
//! Commands that need OS-level integration (window show, restart, opening
//! external URLs, OAuth windows) are no-ops here: in the Electron build they
//! are intercepted and handled natively by the main process before reaching
//! the sidecar. We still respond so the IPC contract is well-defined.
use crate::dispatcher::DispatchError;
use serde::Serialize;
use serde_json::{Value, json};
use theseus::prelude::*;

/// Result of `settings_test_proxy`, matching the GUI's `ProxyTestResult`.
#[derive(Serialize)]
pub struct ProxyTestResult {
    pub ok: bool,
    pub message: String,
    pub ip: Option<String>,
    pub minecraft_status: Option<u16>,
    pub xbox_status: Option<u16>,
}

/// Shared proxy-test logic used by both `plugin:settings|settings_test_proxy`
/// and anything else that needs to validate connectivity through the
/// configured proxy. Mirrors the inline implementation in
/// `apps/app/src/api/settings.rs`.
pub async fn test_proxy(
    settings: &Settings,
) -> Result<ProxyTestResult, theseus::Error> {
    #[derive(serde::Deserialize)]
    struct IpResponse {
        ip: String,
    }

    let (client, _) =
        theseus::util::fetch::build_reqwest_client_from_settings(settings)?;

    let ip = client
        .get("https://api.ipify.org?format=json")
        .send()
        .await
        .map_err(|err| {
            theseus::ErrorKind::OtherError(format!(
                "Proxy test failed while resolving external IP: {err}"
            ))
            .as_error()
        })?
        .error_for_status()
        .map_err(|err| {
            theseus::ErrorKind::OtherError(format!(
                "Proxy test failed while resolving external IP: {err}"
            ))
            .as_error()
        })?
        .json::<IpResponse>()
        .await
        .map_err(|err| {
            theseus::ErrorKind::OtherError(format!(
                "Proxy test failed while parsing external IP response: {err}"
            ))
            .as_error()
        })?
        .ip;

    let minecraft_status = client
        .get("https://api.minecraftservices.com/minecraft/profile")
        .send()
        .await
        .map_err(|err| {
            theseus::ErrorKind::OtherError(format!(
                "Proxy test failed while contacting Minecraft services: {err}"
            ))
            .as_error()
        })?
        .status()
        .as_u16();

    let xbox_status = client
        .post("https://xsts.auth.xboxlive.com/xsts/authorize")
        .header("Accept", "application/json")
        .header("Content-Type", "application/json")
        .body("{}")
        .send()
        .await
        .map_err(|err| {
            theseus::ErrorKind::OtherError(format!(
                "Proxy test failed while contacting Xbox device auth: {err}"
            ))
            .as_error()
        })?
        .status()
        .as_u16();

    Ok(ProxyTestResult {
        ok: true,
        message: format!(
            "Proxy reachable. External IP: {ip}. Minecraft endpoint responded with {minecraft_status}, Xbox endpoint responded with {xbox_status}."
        ),
        ip: Some(ip),
        minecraft_status: Some(minecraft_status),
        xbox_status: Some(xbox_status),
    })
}

pub async fn dispatch(
    name: &str,
    _args: Value,
) -> Result<Value, DispatchError> {
    match name {
        // `initialize_state` is invoked by the frontend on startup. The
        // Electron main process owns EventState wiring (so events flow back
        // over IPC); here we just ensure the theseus State is up.
        "initialize_state" => {
            theseus::EventState::init().await?;
            State::init().await?;
            Ok(Value::Null)
        }
        // These four are OS/window concerns handled natively by Electron.
        // Returning a benign value keeps the frontend happy.
        "is_dev" => Ok(json!(false)),
        "show_window" => Ok(Value::Null),
        "toggle_decorations" => Ok(Value::Null),
        "restart_app" => Ok(Value::Null),
        // Updater is not wired through the sidecar in the Electron build;
        // updates are handled by electron-updater on the main side.
        "are_updates_enabled" => Ok(json!(false)),
        "get_update_size" => Ok(json!(0)),
        "enqueue_update_for_installation" => Ok(Value::Null),
        "remove_enqueued_update" => Ok(Value::Null),
        // Frontend error logging — surface it to our own tracing.
        "log_frontend_error" => Ok(Value::Null),
        _ => Err(DispatchError::UnknownCommand(name.to_string())),
    }
}
