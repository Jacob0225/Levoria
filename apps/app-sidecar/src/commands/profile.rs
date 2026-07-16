//! `plugin:profile|*` — Minecraft instance/profile management.
//!
//! This is the largest plugin (31 commands). All commands are pure data
//! wrappers around `theseus::profile::*` except `profile_run` which also
//! applies syncing and spawns a Minecraft process.
use crate::args;
use crate::dispatcher::DispatchError;
use path_util::SafeRelativeUtf8UnixPathBuf;
use serde::{Deserialize, Serialize};
use serde_json::Value;
use std::collections::HashMap;
use std::path::PathBuf;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "profile_remove" => {
            let path: String = args::get(&args, "path")?;
            profile::remove(&path).await?;
            Ok(Value::Null)
        }
        "profile_get" => {
            let path: String = args::get(&args, "path")?;
            let res = profile::get(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_many" => {
            let paths: Vec<String> = args::get(&args, "paths")?;
            let ids: Vec<&str> = paths.iter().map(String::as_str).collect();
            let res = profile::get_many(&ids).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_projects" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                cache_behaviour: Option<CacheBehaviour>,
            }
            let a: A = args::all(args)?;
            let res = profile::get_projects(&a.path, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_installed_project_ids" => {
            let path: String = args::get(&args, "path")?;
            let res = profile::get_installed_project_ids(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_content_items" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                cache_behaviour: Option<CacheBehaviour>,
            }
            let a: A = args::all(args)?;
            let res =
                profile::get_content_items(&a.path, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_dependencies_as_content_items" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                dependencies: Vec<Dependency>,
                cache_behaviour: Option<CacheBehaviour>,
            }
            let a: A = args::all(args)?;
            let res = profile::get_dependencies_as_content_items(
                a.dependencies,
                a.cache_behaviour,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_linked_modpack_info" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                cache_behaviour: Option<CacheBehaviour>,
            }
            let a: A = args::all(args)?;
            let res =
                profile::get_linked_modpack_info(&a.path, a.cache_behaviour)
                    .await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_linked_modpack_content" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                cache_behaviour: Option<CacheBehaviour>,
            }
            let a: A = args::all(args)?;
            let res =
                profile::get_linked_modpack_content(&a.path, a.cache_behaviour)
                    .await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_full_path" => {
            let path: String = args::get(&args, "path")?;
            let res = profile::get_full_path(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_mod_full_path" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                project_path: String,
            }
            let a: A = args::all(args)?;
            let res =
                profile::get_mod_full_path(&a.path, &a.project_path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_get_optimal_jre_key" => {
            let path: String = args::get(&args, "path")?;
            let res = profile::get_optimal_jre_key(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_list" => {
            let res = profile::list().await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_check_installed" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                project_id: String,
            }
            let a: A = args::all(args)?;
            if let Ok(projects) = profile::get_projects(&a.path, None).await {
                let found = projects.into_iter().any(|(_, project)| {
                    project
                        .metadata
                        .as_ref()
                        .is_some_and(|m| m.project_id == a.project_id)
                });
                Ok(serde_json::to_value(found)?)
            } else {
                Ok(serde_json::to_value(false)?)
            }
        }
        "profile_check_installed_batch" => {
            let project_id: String = args::get(&args, "project_id")?;
            let profiles = profile::list().await?;
            let mut result = HashMap::new();
            for p in profiles {
                let installed = if let Ok(projects) =
                    profile::get_projects(&p.path, None).await
                {
                    projects.into_iter().any(|(_, pf)| {
                        pf.metadata
                            .as_ref()
                            .is_some_and(|m| m.project_id == project_id)
                    })
                } else {
                    false
                };
                result.insert(p.path.clone(), installed);
            }
            Ok(serde_json::to_value(result)?)
        }
        "profile_install" => {
            #[derive(Deserialize)]
            struct A {
                path: String,
                force: bool,
            }
            let a: A = args::all(args)?;
            profile::install(&a.path, a.force).await?;
            Ok(Value::Null)
        }
        "profile_update_all" => {
            let path: String = args::get(&args, "path")?;
            let res = profile::update_all_projects(&path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_update_project" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                project_path: String,
            }
            let a: A = args::all(args)?;
            let res =
                profile::update_project(&a.path, &a.project_path, None).await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_add_project_from_version" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                version_id: String,
            }
            let a: A = args::all(args)?;
            let res = profile::add_project_from_version(&a.path, &a.version_id)
                .await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_add_project_from_path" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                project_path: PathBuf,
                project_type: Option<ProjectType>,
            }
            let a: A = args::all(args)?;
            let res = profile::add_project_from_path(
                &a.path,
                &a.project_path,
                a.project_type,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_toggle_disable_project" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                project_path: String,
            }
            let a: A = args::all(args)?;
            let res = profile::toggle_disable_project(&a.path, &a.project_path)
                .await?;
            Ok(serde_json::to_value(res)?)
        }
        "profile_remove_project" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                project_path: String,
            }
            let a: A = args::all(args)?;
            profile::remove_project(&a.path, &a.project_path).await?;
            Ok(Value::Null)
        }
        "profile_update_managed_modrinth_version" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                version_id: String,
            }
            let a: A = args::all(args)?;
            profile::update::update_managed_modrinth_version(
                &a.path,
                &a.version_id,
            )
            .await?;
            Ok(Value::Null)
        }
        "profile_repair_managed_modrinth" => {
            let path: String = args::get(&args, "path")?;
            profile::update::repair_managed_modrinth(&path).await?;
            Ok(Value::Null)
        }
        "profile_export_mrpack" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                export_location: PathBuf,
                included_overrides: Vec<String>,
                version_id: Option<String>,
                description: Option<String>,
                name: Option<String>,
            }
            let a: A = args::all(args)?;
            profile::export_mrpack(
                &a.path,
                a.export_location,
                a.included_overrides,
                a.version_id,
                a.description,
                a.name,
            )
            .await?;
            Ok(Value::Null)
        }
        "profile_get_pack_export_candidates" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                profile_path: String,
            }
            let a: A = args::all(args)?;
            let candidates =
                profile::get_pack_export_candidates(&a.profile_path).await?;
            Ok(serde_json::to_value(candidates)?)
        }
        "profile_run" => {
            let path: String = args::get(&args, "path")?;
            crate::commands::syncing::apply_syncing_to_profile(&path).await?;
            let process =
                profile::run(&path, theseus::profile::QuickPlayType::None)
                    .await?;
            Ok(serde_json::to_value(process)?)
        }
        "profile_kill" => {
            let path: String = args::get(&args, "path")?;
            profile::kill(&path).await?;
            Ok(Value::Null)
        }
        "profile_create_shortcut" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                destination: PathBuf,
            }
            let a: A = args::all(args)?;
            let profile = profile::get(&a.path).await?.ok_or_else(|| {
                theseus::ErrorKind::OtherError(format!(
                    "Tried to create a shortcut for a nonexistent profile at path {}!",
                    a.path
                ))
                .as_error()
            })?;
            let current_exe = std::env::current_exe()?;
            let icon_path =
                prepare_shortcut_icon(&a.path, profile.icon_path.as_deref())
                    .await;
            let shortcut_path =
                theseus::util::shortcut::create_profile_shortcut(
                    a.destination,
                    &format!("Launch {}", profile.name),
                    &current_exe,
                    &a.path,
                    icon_path.as_deref(),
                )?;
            Ok(serde_json::to_value(shortcut_path)?)
        }
        "profile_edit" => {
            let path: String = args::get(&args, "path")?;
            let edit_profile: EditProfile = args::get(&args, "edit_profile")?;
            profile::edit(&path, |prof| {
                if let Some(name) = edit_profile.name.clone() {
                    prof.name = name;
                }
                if let Some(game_version) = edit_profile.game_version.clone() {
                    if game_version != prof.game_version {
                        prof.protocol_version = None;
                    }
                    prof.game_version = game_version;
                }
                if let Some(loader) = edit_profile.loader {
                    prof.loader = loader;
                }
                if let Some(loader_version) =
                    edit_profile.loader_version.clone()
                {
                    prof.loader_version = loader_version;
                }
                if let Some(linked_data) = edit_profile.linked_data.clone() {
                    prof.linked_data = linked_data;
                }
                if let Some(groups) = edit_profile.groups.clone() {
                    prof.groups = groups;
                }
                if let Some(java_path) = edit_profile.java_path.clone() {
                    prof.java_path = java_path;
                }
                if let Some(memory) = edit_profile.memory {
                    prof.memory = memory;
                }
                if let Some(game_resolution) = edit_profile.game_resolution {
                    prof.game_resolution = game_resolution;
                }
                if let Some(force_fullscreen) = edit_profile.force_fullscreen {
                    prof.force_fullscreen = force_fullscreen;
                }
                if let Some(hooks) = edit_profile.hooks.clone() {
                    prof.hooks = hooks;
                }
                if let Some(sandbox) = edit_profile.sandbox {
                    prof.sandbox = sandbox;
                }
                prof.modified = chrono::Utc::now();
                if let Some(custom_env_vars) =
                    edit_profile.custom_env_vars.clone()
                {
                    prof.custom_env_vars = custom_env_vars;
                }
                if let Some(extra_launch_args) =
                    edit_profile.extra_launch_args.clone()
                {
                    prof.extra_launch_args = extra_launch_args;
                }
                async { Ok(()) }
            })
            .await?;
            Ok(Value::Null)
        }
        "profile_edit_icon" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: String,
                icon_path: Option<PathBuf>,
            }
            let a: A = args::all(args)?;
            profile::edit_icon(&a.path, a.icon_path.as_deref()).await?;
            Ok(Value::Null)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:profile|{name}"
        ))),
    }
}

// --- EditProfile struct (mirrors apps/app/src/api/profile.rs) ---

#[derive(Serialize, Deserialize, Debug, Clone)]
pub struct EditProfile {
    pub name: Option<String>,
    pub game_version: Option<String>,
    pub loader: Option<ModLoader>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub loader_version: Option<Option<String>>,
    pub groups: Option<Vec<String>>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub linked_data: Option<Option<LinkedData>>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub java_path: Option<Option<String>>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub extra_launch_args: Option<Option<Vec<String>>>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub custom_env_vars: Option<Option<Vec<(String, String)>>>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub memory: Option<Option<MemorySettings>>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub force_fullscreen: Option<Option<bool>>,
    #[serde(
        default,
        skip_serializing_if = "Option::is_none",
        with = "serde_with::rust::double_option"
    )]
    pub game_resolution: Option<Option<WindowSize>>,
    pub hooks: Option<Hooks>,
    pub sandbox: Option<bool>,
}

// --- Shortcut icon preparation (platform-specific) ---

#[cfg(target_os = "windows")]
async fn prepare_shortcut_icon(
    profile_path: &str,
    icon_path: Option<&str>,
) -> Option<PathBuf> {
    let icon_path = PathBuf::from(icon_path?);
    let icon_path = match std::fs::canonicalize(&icon_path) {
        Ok(path) => path,
        Err(err) => {
            tracing::warn!(
                "Failed to resolve instance icon for shortcut: {err}"
            );
            return None;
        }
    };
    if icon_path
        .extension()
        .and_then(|v| v.to_str())
        .is_some_and(|v| v.eq_ignore_ascii_case("ico"))
    {
        return Some(icon_path);
    }
    let state = theseus::State::get().await.ok()?;
    let safe_profile_path = profile_path
        .chars()
        .map(|ch| {
            if ch.is_ascii_alphanumeric() || matches!(ch, '-' | '_' | '.') {
                ch
            } else {
                '_'
            }
        })
        .collect::<String>();
    let icon_dir = state.directories.settings_dir.join("shortcut-icons");
    let ico_path = icon_dir.join(format!("{safe_profile_path}.ico"));
    if let Err(err) = tokio::fs::create_dir_all(&icon_dir).await {
        tracing::warn!("Failed to create shortcut icon directory: {err}");
        return None;
    }
    match image::open(&icon_path) {
        Ok(mut img) => {
            if img.width() > 256 || img.height() > 256 {
                img =
                    img.resize(256, 256, image::imageops::FilterType::Lanczos3);
            }
            let _ = tokio::fs::remove_file(&ico_path).await;
            if let Err(err) =
                img.save_with_format(&ico_path, image::ImageFormat::Ico)
            {
                tracing::warn!(
                    "Failed to create shortcut ico from instance icon: {err}"
                );
                let _ = tokio::fs::remove_file(&ico_path).await;
                None
            } else if std::fs::metadata(&ico_path)
                .map(|m| m.len() == 0)
                .unwrap_or(true)
            {
                tracing::warn!("Shortcut ico encoder created an empty file");
                let _ = tokio::fs::remove_file(&ico_path).await;
                None
            } else {
                Some(ico_path)
            }
        }
        Err(err) => {
            tracing::warn!("Failed to read instance icon for shortcut: {err}");
            None
        }
    }
}

#[cfg(not(target_os = "windows"))]
async fn prepare_shortcut_icon(
    _profile_path: &str,
    icon_path: Option<&str>,
) -> Option<PathBuf> {
    icon_path.map(PathBuf::from)
}
