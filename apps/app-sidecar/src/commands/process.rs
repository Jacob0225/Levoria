use crate::args;
use crate::dispatcher::DispatchError;
use serde_json::Value;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "process_get_all" => {
            let res = process::get_all().await?;
            Ok(serde_json::to_value(res)?)
        }
        "process_get_by_profile_path" => {
            let path: String = args::get(&args, "path")?;
            let res = process::get_by_profile_path(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "process_kill" => {
            let uuid: uuid::Uuid = args::get(&args, "uuid")?;
            process::kill(uuid).await?;
            Ok(Value::Null)
        }
        "process_wait_for" => {
            let uuid: uuid::Uuid = args::get(&args, "uuid")?;
            process::wait_for(uuid).await?;
            Ok(Value::Null)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:process|{name}"
        ))),
    }
}
