//! `plugin:profile-create|*` — new profile creation and duplication.
use crate::args;
use crate::dispatcher::DispatchError;
use serde::Deserialize;
use serde_json::Value;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "profile_create" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                name: String,
                game_version: String,
                modloader: ModLoader,
                loader_version: Option<String>,
                icon: Option<String>,
                skip_install: Option<bool>,
            }
            let a: A = args::all(args)?;
            let res = profile::create::profile_create(
                a.name,
                a.game_version,
                a.modloader,
                a.loader_version,
                a.icon,
                None,
                a.skip_install,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_duplicate" => {
            let path: String = args::get(&args, "path")?;
            let res =
                profile::create::profile_create_from_duplicate(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:profile-create|{name}"
        ))),
    }
}
