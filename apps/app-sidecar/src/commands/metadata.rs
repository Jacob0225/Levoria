//! `plugin:metadata|*` — Minecraft version manifests.
use crate::args;
use crate::dispatcher::DispatchError;
use serde_json::Value;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "metadata_get_game_versions" => {
            let res = theseus::metadata::get_minecraft_versions().await?;
            Ok(serde_json::to_value(res)?)
        }
        "metadata_get_loader_versions" => {
            let loader: String = args::get(&args, "loader")?;
            let res = theseus::metadata::get_loader_versions(&loader).await?;
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:metadata|{name}"
        ))),
    }
}
