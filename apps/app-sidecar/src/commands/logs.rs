//! `plugin:logs|*` — Minecraft game log files.
use crate::args;
use crate::dispatcher::DispatchError;
use serde::Deserialize;
use serde_json::Value;
use theseus::logs::{self, LogType};

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "logs_get_logs" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                clear_contents: Option<bool>,
            }
            let a: A = args::all(args)?;
            let res = logs::get_logs(&a.profile_path, a.clear_contents).await?;
            Ok(serde_json::to_value(res)?)
        }
        "logs_get_logs_by_filename" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                log_type: LogType,
                filename: String,
            }
            let a: A = args::all(args)?;
            let res = logs::get_logs_by_filename(
                &a.profile_path,
                a.log_type,
                a.filename,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "logs_get_output_by_filename" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                log_type: LogType,
                filename: String,
            }
            let a: A = args::all(args)?;
            let res = logs::get_output_by_filename(
                &a.profile_path,
                a.log_type,
                &a.filename,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "logs_delete_logs" => {
            let profile_path: String = args::get(&args, "profile_path")?;
            logs::delete_logs(&profile_path).await?;
            Ok(Value::Null)
        }
        "logs_delete_logs_by_filename" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                log_type: LogType,
                filename: String,
            }
            let a: A = args::all(args)?;
            logs::delete_logs_by_filename(
                &a.profile_path,
                a.log_type,
                &a.filename,
            )
            .await?;
            Ok(Value::Null)
        }
        "logs_get_latest_log_cursor" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                cursor: u64,
            }
            let a: A = args::all(args)?;
            let res =
                logs::get_latest_log_cursor(&a.profile_path, a.cursor).await?;
            Ok(serde_json::to_value(res)?)
        }
        "logs_get_game_log_cursor" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                cursor: u64,
            }
            let a: A = args::all(args)?;
            let res =
                logs::get_game_log_cursor(&a.profile_path, a.cursor).await?;
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!("plugin:logs|{name}"))),
    }
}
