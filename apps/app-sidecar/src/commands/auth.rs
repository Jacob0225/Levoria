//! `plugin:auth|*` — Minecraft account authentication.
//!
//! Microsoft interactive login is split into `login_begin` + `login_finish`
//! so that Electron can open a BrowserWindow for the OAuth redirect between
//! the two calls. The rest are pure data operations handled entirely by the
//! sidecar.

use crate::args;
use crate::dispatcher::DispatchError;
use serde_json::{Value, json};
use theseus::MinecraftLoginFlow;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "offline_login" => {
            let name: String = args::get(&args, "name")?;
            let res = minecraft_auth::offline_auth(&name).await?;
            Ok(serde_json::to_value(res)?)
        }
        "elyby_login" => {
            let uuid: uuid::Uuid = args::get(&args, "uuid")?;
            let login: String = args::get(&args, "login")?;
            let access_token: String = args::get(&args, "access_token")?;
            let res =
                minecraft_auth::elyby_auth(uuid, &login, &access_token).await?;
            Ok(serde_json::to_value(res)?)
        }
        "elyby_auth_authenticate" => {
            let login: String = args::get(&args, "login")?;
            let password: String = args::get(&args, "password")?;
            let client_token: String = args::get(&args, "client_token")?;
            let client =
                crate::commands::utils::build_proxy_aware_client().await?;
            let auth_body = serde_json::json!({
                "username": login,
                "password": password,
                "clientToken": client_token,
            });
            let response = match client
                .post("https://authserver.ely.by/auth/authenticate")
                .header("Content-Type", "application/json")
                .json(&auth_body)
                .send()
                .await
            {
                Ok(resp) => resp,
                Err(e) => {
                    tracing::error!("[AR] Failed to send request: {}", e);
                    return Ok(json!(""));
                }
            };
            let text = match response.text().await {
                Ok(body) => body,
                Err(e) => {
                    tracing::error!("[AR] Failed to read response text: {}", e);
                    return Ok(json!(""));
                }
            };
            Ok(json!(text))
        }
        "check_reachable" => {
            minecraft_auth::check_reachable().await?;
            Ok(Value::Null)
        }
        // ── Microsoft OAuth split ────────────────────────────────────────
        // Electron calls `login_begin` to get the auth URL, opens a
        // BrowserWindow for the user to sign in, polls for the redirect
        // code, then calls `login_finish` with that code.
        "login_begin" => {
            let flow = minecraft_auth::begin_login().await?;
            Ok(serde_json::to_value(flow)?)
        }
        "login_finish" => {
            let code: String = args::get(&args, "code")?;
            let flow: MinecraftLoginFlow = args::get(&args, "flow")?;
            let creds = minecraft_auth::finish_login(&code, flow).await?;
            Ok(serde_json::to_value(creds)?)
        }
        // The original `login` command — Electron intercepts this natively
        // before reaching the sidecar. Returns null as a fallback.
        "login" => Ok(json!(null)),
        "remove_user" => {
            let user: uuid::Uuid = args::get(&args, "user")?;
            minecraft_auth::remove_user(user).await?;
            Ok(Value::Null)
        }
        "get_default_user" => {
            let res = minecraft_auth::get_default_user().await?;
            Ok(serde_json::to_value(res)?)
        }
        "set_default_user" => {
            let user: uuid::Uuid = args::get(&args, "user")?;
            minecraft_auth::set_default_user(user).await?;
            Ok(Value::Null)
        }
        "get_users" => {
            let res = minecraft_auth::users().await?;
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!("plugin:auth|{name}"))),
    }
}
