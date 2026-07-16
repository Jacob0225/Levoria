//! `plugin:worlds|*` — Minecraft world and server management.
//!
//! The original Tauri code uses `adapt_world_icon` to convert file icon
//! paths to `asset://` URLs via the Tauri asset protocol. In the Electron
//! build, the frontend's `convertFileSrc` shim handles that, so the sidecar
//! returns raw icon paths unchanged. If a world icon is a `Left(Path)` we
//! leave it as-is; the frontend will call `convertFileSrc()` on it.
use crate::args;
use crate::dispatcher::DispatchError;
use enumset::EnumSet;
use serde::Deserialize;
use serde_json::Value;
use theseus::prelude::*;
use theseus::profile::QuickPlayType;
use theseus::server_address::ServerAddress;
use theseus::worlds::{
    DisplayStatus, ProtocolVersion, ServerPackStatus, ServerStatus, World,
    WorldType, WorldWithProfile,
};

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "get_recent_worlds" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                limit: usize,
                display_statuses: Option<EnumSet<DisplayStatus>>,
            }
            let a: A = args::all(args)?;
            let mut result = theseus::worlds::get_recent_worlds(
                a.limit,
                a.display_statuses.unwrap_or(EnumSet::all()),
            )
            .await?;
            // Don't convert icons — Electron frontend uses convertFileSrc
            Ok(serde_json::to_value(result)?)
        }
        "get_profile_worlds" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
            }
            let a: A = args::all(args)?;
            let result = theseus::worlds::get_profile_worlds(&a.path).await?;
            Ok(serde_json::to_value(result)?)
        }
        "get_singleplayer_world" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                instance: String,
                world: String,
            }
            let a: A = args::all(args)?;
            let world =
                theseus::worlds::get_singleplayer_world(&a.instance, &a.world)
                    .await?;
            Ok(serde_json::to_value(world)?)
        }
        "set_world_display_status" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                instance: String,
                world_type: WorldType,
                world_id: String,
                display_status: DisplayStatus,
            }
            let a: A = args::all(args)?;
            theseus::worlds::set_world_display_status(
                &a.instance,
                a.world_type,
                &a.world_id,
                a.display_status,
            )
            .await?;
            Ok(Value::Null)
        }
        "rename_world" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                instance: String,
                world: String,
                new_name: String,
            }
            let a: A = args::all(args)?;
            let instance = theseus::profile::get_full_path(&a.instance).await?;
            theseus::worlds::rename_world(&instance, &a.world, &a.new_name)
                .await?;
            Ok(Value::Null)
        }
        "reset_world_icon" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                instance: String,
                world: String,
            }
            let a: A = args::all(args)?;
            let instance = theseus::profile::get_full_path(&a.instance).await?;
            theseus::worlds::reset_world_icon(&instance, &a.world).await?;
            Ok(Value::Null)
        }
        "backup_world" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                instance: String,
                world: String,
            }
            let a: A = args::all(args)?;
            let instance = theseus::profile::get_full_path(&a.instance).await?;
            let size =
                theseus::worlds::backup_world(&instance, &a.world).await?;
            Ok(serde_json::to_value(size)?)
        }
        "delete_world" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                instance: String,
                world: String,
            }
            let a: A = args::all(args)?;
            let instance = theseus::profile::get_full_path(&a.instance).await?;
            theseus::worlds::delete_world(&instance, &a.world).await?;
            Ok(Value::Null)
        }
        "add_server_to_profile" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                name: String,
                address: String,
                pack_status: ServerPackStatus,
            }
            let a: A = args::all(args)?;
            let path = theseus::profile::get_full_path(&a.path).await?;
            let idx = theseus::worlds::add_server_to_profile(
                &path,
                a.name,
                a.address,
                a.pack_status,
            )
            .await?;
            Ok(serde_json::to_value(idx)?)
        }
        "edit_server_in_profile" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                index: usize,
                name: String,
                address: String,
                pack_status: ServerPackStatus,
            }
            let a: A = args::all(args)?;
            let path = theseus::profile::get_full_path(&a.path).await?;
            theseus::worlds::edit_server_in_profile(
                &path,
                a.index,
                a.name,
                a.address,
                a.pack_status,
            )
            .await?;
            Ok(Value::Null)
        }
        "remove_server_from_profile" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                index: usize,
            }
            let a: A = args::all(args)?;
            let path = theseus::profile::get_full_path(&a.path).await?;
            theseus::worlds::remove_server_from_profile(&path, a.index).await?;
            Ok(Value::Null)
        }
        "get_profile_protocol_version" => {
            let path: String = args::get(&args, "path")?;
            let res =
                theseus::worlds::get_profile_protocol_version(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_server_status" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                address: String,
                protocol_version: Option<ProtocolVersion>,
            }
            let a: A = args::all(args)?;
            let res = theseus::worlds::get_server_status(
                &a.address,
                a.protocol_version,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "start_join_singleplayer_world" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                world: String,
            }
            let a: A = args::all(args)?;
            crate::commands::syncing::apply_syncing_to_profile(&a.path).await?;
            let process =
                profile::run(&a.path, QuickPlayType::Singleplayer(a.world))
                    .await?;
            Ok(serde_json::to_value(process)?)
        }
        "start_join_server" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                address: String,
            }
            let a: A = args::all(args)?;
            crate::commands::syncing::apply_syncing_to_profile(&a.path).await?;
            let process = profile::run(
                &a.path,
                QuickPlayType::Server(ServerAddress::Unresolved(a.address)),
            )
            .await?;
            Ok(serde_json::to_value(process)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:worlds|{name}"
        ))),
    }
}
