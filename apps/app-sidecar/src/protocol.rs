//! JSON-RPC-ish line protocol between Electron (main process) and this sidecar.
//!
//! Each line is a single JSON object. Three message kinds travel over stdout:
//!   - `Response` (success or error) for an `Invoke`
//!   - `Event`     (forwarded theseus emissions, e.g. "loading", "process")
//! Requests arrive as `Invoke` objects on stdin.
//!
//! The shape deliberately mirrors Tauri's `invoke()` contract so the frontend
//! shim can stay a near no-op: `plugin:profile|profile_get` + `{ path }`.

use serde::{Deserialize, Serialize};
use serde_json::Value;

/// A request arriving from Electron. One per stdin line.
#[derive(Debug, Clone, Deserialize, Serialize)]
pub struct Invoke {
    /// Monotonically increasing id chosen by the caller. Echoed in the response.
    pub id: u64,
    /// Fully-qualified command, e.g. `plugin:profile|profile_get` or `initialize_state`.
    pub command: String,
    /// The arguments object exactly as `invoke(cmd, args)` received it.
    /// May be `null`/omitted for no-arg commands.
    #[serde(default)]
    pub args: Value,
    /// Optional correlation marker; currently used to carry the callback id.
    #[serde(default)]
    pub callback: Option<String>,
}

/// What we write to stdout.
#[derive(Debug, Clone, Serialize)]
#[serde(tag = "type")]
pub enum Outbound {
    /// Successful result for `Invoke { id }`.
    #[serde(rename = "response")]
    Response {
        id: u64,
        #[serde(skip_serializing_if = "Option::is_none")]
        result: Option<Value>,
    },
    /// Error result for `Invoke { id }`. Serialized the same way Tauri would.
    #[serde(rename = "error_response")]
    ErrorResponse {
        id: u64,
        /// `{ field_name, message }` matching `TheseusSerializableError`.
        error: Value,
    },
    /// Forwarded theseus event (`loading`, `process`, `profile`, …).
    #[serde(rename = "event")]
    Event { event: String, payload: Value },
    /// One-time signal sent once the runtime is initialized and ready.
    #[serde(rename = "ready")]
    Ready,
    /// Human-readable log line for diagnostics; Electron may ignore.
    #[serde(rename = "log")]
    Log { level: String, message: String },
}

impl Outbound {
    pub fn to_line(&self) -> String {
        // unwrap: all variants are serde-serializable by construction.
        serde_json::to_string(self).unwrap()
    }
}
