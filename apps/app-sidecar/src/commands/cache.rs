//! `plugin:cache|*` — Modrinth API response cache lookups.
use crate::args;
use crate::dispatcher::DispatchError;
use serde::Deserialize;
use serde_json::Value;
use theseus::prelude::*;

#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct OneArgs {
    id: String,
    #[serde(default)]
    cache_behaviour: Option<CacheBehaviour>,
}

#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct ManyArgs {
    ids: Vec<String>,
    #[serde(default)]
    cache_behaviour: Option<CacheBehaviour>,
}

fn borrow_ids(ids: &[String]) -> Vec<&str> {
    ids.iter().map(String::as_str).collect()
}

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "get_project" => {
            let a: OneArgs = args::all(args)?;
            let res =
                theseus::cache::get_project(&a.id, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_project_many" => {
            let a: ManyArgs = args::all(args)?;
            let ids = borrow_ids(&a.ids);
            let res = theseus::cache::get_project_many(&ids, a.cache_behaviour)
                .await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_version" => {
            let a: OneArgs = args::all(args)?;
            let res =
                theseus::cache::get_version(&a.id, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_version_many" => {
            let a: ManyArgs = args::all(args)?;
            let ids = borrow_ids(&a.ids);
            let res = theseus::cache::get_version_many(&ids, a.cache_behaviour)
                .await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_user" => {
            let a: OneArgs = args::all(args)?;
            let res =
                theseus::cache::get_user(&a.id, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_user_many" => {
            let a: ManyArgs = args::all(args)?;
            let ids = borrow_ids(&a.ids);
            let res =
                theseus::cache::get_user_many(&ids, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_team" => {
            let a: OneArgs = args::all(args)?;
            let res =
                theseus::cache::get_team(&a.id, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_team_many" => {
            let a: ManyArgs = args::all(args)?;
            let ids = borrow_ids(&a.ids);
            let res =
                theseus::cache::get_team_many(&ids, a.cache_behaviour).await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_organization" => {
            let a: OneArgs = args::all(args)?;
            let res =
                theseus::cache::get_organization(&a.id, a.cache_behaviour)
                    .await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_organization_many" => {
            let a: ManyArgs = args::all(args)?;
            let ids = borrow_ids(&a.ids);
            let res =
                theseus::cache::get_organization_many(&ids, a.cache_behaviour)
                    .await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_search_results" => {
            let a: OneArgs = args::all(args)?;
            let res =
                theseus::cache::get_search_results(&a.id, a.cache_behaviour)
                    .await?;
            Ok(serde_json::to_value(res)?)
        }
        "get_search_results_many" => {
            let a: ManyArgs = args::all(args)?;
            let ids = borrow_ids(&a.ids);
            let res = theseus::cache::get_search_results_many(
                &ids,
                a.cache_behaviour,
            )
            .await?;
            Ok(serde_json::to_value(res)?)
        }
        "purge_cache_types" => {
            let cache_types: Vec<CacheValueType> =
                args::get(&args, "cache_types")?;
            theseus::cache::purge_cache_types(&cache_types).await?;
            Ok(Value::Null)
        }
        _ => Err(DispatchError::UnknownCommand(format!(
            "plugin:cache|{name}"
        ))),
    }
}
