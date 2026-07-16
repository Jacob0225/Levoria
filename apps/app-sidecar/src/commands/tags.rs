use crate::dispatcher::DispatchError;
use serde_json::{Value, json};
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "tags_get_categories" => {
            let res = theseus::tags::get_category_tags().await?;
            Ok(serde_json::to_value(res)?)
        }
        "tags_get_report_types" => {
            let res = theseus::tags::get_report_type_tags().await?;
            Ok(serde_json::to_value(res)?)
        }
        "tags_get_loaders" => {
            let res = theseus::tags::get_loader_tags().await?;
            Ok(serde_json::to_value(res)?)
        }
        "tags_get_game_versions" => {
            let res = theseus::tags::get_game_version_tags().await?;
            Ok(serde_json::to_value(res)?)
        }
        "tags_get_donation_platforms" => {
            let res = theseus::tags::get_donation_platform_tags().await?;
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!("plugin:tags|{name}"))),
    }
}
