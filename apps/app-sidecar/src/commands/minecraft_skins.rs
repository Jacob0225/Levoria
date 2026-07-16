//! `plugin:minecraft-skins|*` — Minecraft skin/cape management.
use crate::args;
use crate::dispatcher::DispatchError;
use serde::Deserialize;
use serde_json::Value;
use theseus::minecraft_skins::{
    self, Bytes, Cape, MinecraftSkinVariant, Skin, UrlOrBlob,
};

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "get_available_capes" => {
            let res = minecraft_skins::get_available_capes().await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_available_skins" => {
            let res = minecraft_skins::get_available_skins().await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_skin_history" => {
            let res = minecraft_skins::get_skin_history().await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_skin_by_username" => {
            let username: String = args::get(&args, "username")?;
            let res = minecraft_skins::get_skin_by_username(username).await?;
            Ok(serde_json::to_value(res)?)
        }
        "add_and_equip_custom_skin" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                texture_blob: Bytes,
                variant: MinecraftSkinVariant,
                cape_override: Option<Cape>,
            }
            let a: A = args::all(args)?;
            minecraft_skins::add_and_equip_custom_skin(
                a.texture_blob,
                a.variant,
                a.cape_override,
            )
            .await?;
            Ok(Value::Null)
        }
        "set_default_cape" => {
            let cape: Option<Cape> = args::get(&args, "cape")?;
            minecraft_skins::set_default_cape(cape).await?;
            Ok(Value::Null)
        }
        "equip_skin" => {
            let skin: Skin = args::get(&args, "skin")?;
            minecraft_skins::equip_skin(skin).await?;
            Ok(Value::Null)
        }
        "remove_custom_skin" => {
            let skin: Skin = args::get(&args, "skin")?;
            minecraft_skins::remove_custom_skin(skin).await?;
            Ok(Value::Null)
        }
        "unequip_skin" => {
            minecraft_skins::unequip_skin().await?;
            Ok(Value::Null)
        }
        "normalize_skin_texture" => {
            let texture: UrlOrBlob = args::get(&args, "texture")?;
            let res = minecraft_skins::normalize_skin_texture(&texture).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_dragged_skin_data" => {
            let path: String = args::get(&args, "path")?;
            let res = minecraft_skins::get_dragged_skin_data(
                std::path::Path::new(&path),
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:minecraft-skins|{name}"
        ))),
    }
}
