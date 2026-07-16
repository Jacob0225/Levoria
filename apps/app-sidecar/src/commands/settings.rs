//! `plugin:settings|*` — launcher settings.
use crate::args;
use crate::dispatcher::DispatchError;
use serde_json::Value;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "settings_get" => {
            let res = settings::get().await?;
            Ok(serde_json::to_value(res)?)
        }
        "settings_set" => {
            let s: Settings = args::get(&args, "settings")?;
            settings::set(s).await?;
            Ok(Value::Null)
        }
        "settings_test_proxy" => {
            let s: Settings = args::get(&args, "settings")?;
            let result = crate::commands::host::test_proxy(&s).await?;
            Ok(serde_json::to_value(result)?)
        }
        "cancel_directory_change" => {
            settings::cancel_directory_change().await?;
            Ok(Value::Null)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:settings|{name}"
        ))),
    }
}
