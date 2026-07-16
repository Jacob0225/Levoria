//! `plugin:jre|*` — Java runtime detection, installation, and validation.
use crate::args;
use crate::dispatcher::DispatchError;
use serde::Deserialize;
use serde_json::Value;
use theseus::prelude::*;

pub async fn dispatch(name: &str, args: Value) -> Result<Value, DispatchError> {
    match name {
        "get_java_versions" => {
            let res = jre::get_java_versions().await?;
            Ok(serde_json::to_value(res)?)
        }
        "set_java_version" => {
            let java_version: JavaVersion = args::get(&args, "java_version")?;
            jre::set_java_version(java_version).await?;
            Ok(Value::Null)
        }
        "jre_find_filtered_jres" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                version: Option<u32>,
            }
            let a: A = args::all(args)?;
            let res = jre::find_filtered_jres(a.version).await?;
            Ok(serde_json::to_value(res)?)
        }
        "jre_get_jre" => {
            let path: std::path::PathBuf = args::get(&args, "path")?;
            let res = jre::check_jre(path).await?;
            Ok(serde_json::to_value(res)?)
        }
        "jre_test_jre" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                path: std::path::PathBuf,
                major_version: u32,
            }
            let a: A = args::all(args)?;
            let res = jre::test_jre(a.path, a.major_version).await?;
            Ok(serde_json::to_value(res)?)
        }
        "jre_auto_install_java" => {
            #[derive(Deserialize)]
            #[serde(rename_all = "camelCase")]
            struct A {
                java_version: u32,
            }
            let a: A = args::all(args)?;
            let res = jre::auto_install_java(a.java_version).await?;
            Ok(serde_json::to_value(res)?)
        }
        "jre_get_max_memory" => {
            let res = jre::get_max_memory().await?;
            Ok(serde_json::to_value(res)?)
        }
        _ => Err(DispatchError::UnknownCommand(format!("plugin:jre|{name}"))),
    }
}
