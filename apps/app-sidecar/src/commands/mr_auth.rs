//! `plugin:mr-auth|*` — Modrinth account authentication.
//!
//! The interactive `modrinth_login` is split into `modrinth_login_begin` +
//! `modrinth_login_finish` so that Electron can open a browser window for the
//! OAuth redirect between the two calls. The rest are pure data operations.

use crate::dispatcher::DispatchError;
use serde_json::{Value, json};
use theseus::prelude::*;

pub async fn dispatch(
    name: &str,
    _args: Value,
) -> Result<Value, DispatchError> {
    match name {
        // ── Modrinth OAuth split ─────────────────────────────────────────
        // Electron calls `modrinth_login_begin` to get the login URL, opens
        // a local HTTP server + system browser, waits for the callback code,
        // then calls `modrinth_login_finish` with that code.
        "modrinth_login_begin" => {
            let url = mr_auth::authenticate_begin_flow().to_string();
            Ok(json!(url))
        }
        "modrinth_login_finish" => {
            let code: String = serde_json::from_value(
                _args.get("code").cloned().unwrap_or(Value::Null),
            )
            .unwrap_or_default();
            let creds = mr_auth::authenticate_finish_flow(&code).await?;
            Ok(serde_json::to_value(creds)?)
        }
        // The original `modrinth_login` is kept as a fallback — Electron
        // intercepts it natively before reaching the sidecar.
        "modrinth_login" => Ok(json!(null)),
        "logout" => {
            theseus::mr_auth::logout().await?;
            Ok(Value::Null)
        }
        "get" => {
            let res = theseus::mr_auth::get_credentials().await?;
            Ok(serde_json::to_value(res)?)
        }
        "cancel_modrinth_login" => {
            // No-op; Electron's browser-window flow cleans up on its own.
            Ok(Value::Null)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:mr_auth|{name}"
        ))),
    }
}
