use crate::args;
use crate::dispatcher::DispatchError;
use serde_json::Value;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "friends" => {
            let res = theseus::friends::friends().await?;
            Ok(serde_json::to_value(res)?)
        }
        "friend_statuses" => {
            let res = theseus::friends::friend_statuses().await?;
            Ok(serde_json::to_value(res)?)
        }
        "add_friend" => {
            let user_id: String = args::get(&args, "user_id")?;
            theseus::friends::add_friend(&user_id).await?;
            Ok(Value::Null)
        }
        "remove_friend" => {
            let user_id: String = args::get(&args, "user_id")?;
            theseus::friends::remove_friend(&user_id).await?;
            Ok(Value::Null)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:friends|{name}"
        ))),
    }
}
