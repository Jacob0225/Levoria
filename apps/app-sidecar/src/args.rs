//! Argument extraction helpers.
//!
//! The frontend calls `invoke('plugin:foo|bar', { camelCaseKey: value })`.
//! Tauri matches these keys to Rust function parameters, performing a
//! camelCase -> snake_case conversion implicitly. We replicate that here so
//! the sidecar handlers can deserialize individual named arguments from the
//! args object, exactly the way Tauri would have bound them.

use serde::de::DeserializeOwned;
use serde_json::Value;

use crate::dispatcher::DispatchError;

/// Extract a single typed argument by its snake_case parameter name.
///
/// Looks up `snake_name` first, then the camelCase equivalent, so both
/// `invoke(c, { path })` and `invoke(c, { profilePath })` resolve to a Rust
/// parameter named `path` / `profile_path`.
pub fn get<T: DeserializeOwned>(
    args: &Value,
    snake_name: &str,
) -> Result<T, DispatchError> {
    let value = lookup(args, snake_name).ok_or_else(|| {
        DispatchError::BadArgs(format!(
            "missing required argument `{snake_name}`"
        ))
    })?;
    Ok(serde_json::from_value(value.clone())?)
}

/// Like [`get`], but returns `Ok(default)` when the argument is absent.
pub fn get_or_default<T: DeserializeOwned + Default>(
    args: &Value,
    snake_name: &str,
) -> Result<T, DispatchError> {
    match lookup(args, snake_name) {
        Some(value) => Ok(serde_json::from_value(value.clone())?),
        None => Ok(T::default()),
    }
}

/// Like [`get`], but returns `None` when the argument is absent.
pub fn get_opt<T: DeserializeOwned>(
    args: &Value,
    snake_name: &str,
) -> Result<Option<T>, DispatchError> {
    match lookup(args, snake_name) {
        Some(value) => {
            if value.is_null() {
                Ok(None)
            } else {
                Ok(Some(serde_json::from_value(value.clone())?))
            }
        }
        None => Ok(None),
    }
}

/// Deserialize the entire args object into a single struct (for multi-arg
/// commands whose fields use snake_case names directly).
pub fn all<T: DeserializeOwned>(args: Value) -> Result<T, DispatchError> {
    Ok(serde_json::from_value(args)?)
}

/// Resolve a field by snake_case name, falling back to its camelCase form.
fn lookup<'a>(args: &'a Value, snake_name: &str) -> Option<&'a Value> {
    let obj = args.as_object()?;

    if let Some(v) = obj.get(snake_name) {
        return Some(v);
    }

    let camel = snake_to_camel(snake_name);
    obj.get(&camel)
}

/// Convert `profile_path` -> `profilePath`.
fn snake_to_camel(snake: &str) -> String {
    let mut out = String::with_capacity(snake.len());
    let mut upper = false;
    for ch in snake.chars() {
        if ch == '_' {
            upper = true;
        } else if upper {
            out.push(ch.to_ascii_uppercase());
            upper = false;
        } else {
            out.push(ch);
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn snake_camel_roundtrip() {
        assert_eq!(snake_to_camel("profile_path"), "profilePath");
        assert_eq!(snake_to_camel("path"), "path");
        assert_eq!(snake_to_camel("version_id"), "versionId");
    }

    #[test]
    fn lookup_prefers_exact_then_camel() {
        let v: Value = serde_json::json!({ "profilePath": "x" });
        assert_eq!(
            lookup(&v, "profile_path").and_then(|x| x.as_str()),
            Some("x")
        );

        let v: Value = serde_json::json!({ "path": "y" });
        assert_eq!(lookup(&v, "path").and_then(|x| x.as_str()), Some("y"));
    }
}
