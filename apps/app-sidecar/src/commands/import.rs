//! `plugin:import|*` — third-party launcher / CurseForge import.
use crate::args;
use crate::dispatcher::DispatchError;
use serde::Deserialize;
use serde_json::Value;
use theseus::pack::import;
use theseus::pack::import::ImportLauncherType;
use theseus::pack::import::curseforge_profile::{
    fetch_curseforge_profile_metadata as fetch_cf_metadata,
    import_curseforge_profile as import_cf_profile,
    install_curseforge_project as install_cf_project,
};

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "get_importable_instances" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                launcher_type: ImportLauncherType,
                base_path: std::path::PathBuf,
            }
            let a: A = args::all(args)?;
            let res =
                import::get_importable_instances(a.launcher_type, a.base_path)
                    .await?;
            Ok(serde_json::to_value(res)?)
        }
        "import_instance" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                launcher_type: ImportLauncherType,
                base_path: std::path::PathBuf,
                instance_folder: String,
            }
            let a: A = args::all(args)?;
            import::import_instance(
                &a.profile_path,
                a.launcher_type,
                a.base_path,
                a.instance_folder,
            )
            .await?;
            Ok(Value::Null)
        }
        "is_valid_importable_instance" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                instance_folder: std::path::PathBuf,
                launcher_type: ImportLauncherType,
            }
            let a: A = args::all(args)?;
            let res = import::is_valid_importable_instance(
                a.instance_folder,
                a.launcher_type,
            )
            .await;
            Ok(serde_json::to_value(res)?)
        }
        "get_default_launcher_path" => {
            let launcher_type: ImportLauncherType =
                args::get(&args, "launcher_type")?;
            let res = import::get_default_launcher_path(launcher_type);
            Ok(serde_json::to_value(res)?)
        }
        "fetch_curseforge_profile_metadata" => {
            let profile_code: String = args::get(&args, "profile_code")?;
            let res = fetch_cf_metadata(&profile_code).await?;
            Ok(serde_json::to_value(res)?)
        }
        "import_curseforge_profile" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                profile_code: String,
            }
            let a: A = args::all(args)?;
            import_cf_profile(&a.profile_code, &a.profile_path).await?;
            Ok(Value::Null)
        }
        "install_curseforge_project" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
                project_id: u32,
                project_type: Option<String>,
                project_name: Option<String>,
                icon_url: Option<String>,
                use_profile_hints: Option<bool>,
            }
            let a: A = args::all(args)?;
            install_cf_project(
                &a.profile_path,
                a.project_id,
                a.project_type.as_deref(),
                a.project_name.as_deref(),
                a.icon_url.as_deref(),
                a.use_profile_hints.unwrap_or(true),
            )
            .await?;
            Ok(Value::Null)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:import|{name}"
        ))),
    }
}
