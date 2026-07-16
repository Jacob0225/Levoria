//! `plugin:pack|*` — `.mrpack` modpack installation.
use crate::args;
use crate::dispatcher::DispatchError;
use serde::Deserialize;
use serde_json::Value;
use theseus::pack::install_from::CreatePackLocation;
use theseus::pack::install_mrpack::install_zipped_mrpack;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "pack_install" => {
            #[derive(Deserialize)]
            struct A {
                location: CreatePackLocation,
                profile: String,
            }
            let a: A = args::all(args)?;
            let res = install_zipped_mrpack(a.location, a.profile).await?;
            Ok(serde_json::to_value(res)?)
        }
        "pack_get_profile_from_pack" => {
            let location: CreatePackLocation = args::get(&args, "location")?;
            let res = pack::install_from::get_profile_from_pack(location);
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!("plugin:pack|{name}"))),
    }
}
