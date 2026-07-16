#![cfg_attr(
    all(not(debug_assertions), target_os = "windows"),
    windows_subsystem = "windows"
)]

mod args;
mod commands;
mod dispatcher;
mod protocol;

use protocol::{Invoke, Outbound};
use tokio::io::{AsyncBufReadExt, AsyncWriteExt, BufReader};
use tokio::sync::mpsc;

fn main() {
    let _log_guard = theseus::start_logger();
    tracing::info!("Revoria sidecar starting");

    // We need a tokio runtime for the async handlers.
    let rt = tokio::runtime::Builder::new_multi_thread()
        .enable_all()
        .build()
        .expect("failed to create tokio runtime");

    rt.block_on(run())
}

async fn run() {
    let stdin = tokio::io::stdin();
    let stdout = tokio::io::stdout();
    let reader = BufReader::new(stdin);
    let mut lines = reader.lines();

    // Initialize theseus EventState so the broadcast channel exists for
    // event emission. We do this before sending Ready so emit_* calls during
    // State::init() have somewhere to send.
    let event_sender = match theseus::EventState::init().await {
        Ok(state) => Some(state.sender.subscribe()),
        Err(e) => {
            tracing::error!("Failed to init EventState for event relay: {e}");
            None
        }
    };

    // Single serialization point for stdout. All writes (responses, events,
    // logs, ready) go through this channel so two concurrent tasks can never
    // interleave a half-written JSON line.
    let (tx, mut rx) = mpsc::unbounded_channel::<Outbound>();
    let mut stdout = stdout;

    // Writer task: owns stdout, drains the channel, one line per message.
    let writer_handle = tokio::spawn(async move {
        while let Some(msg) = rx.recv().await {
            let mut buf = msg.to_line();
            buf.push('\n');
            if let Err(e) = stdout.write_all(buf.as_bytes()).await {
                tracing::error!("Failed to write to stdout: {e}");
                break;
            }
            if let Err(e) = stdout.flush().await {
                tracing::error!("Failed to flush stdout: {e}");
                break;
            }
        }
    });

    // Spawn a task that drains the broadcast channel (theseus events) and
    // forwards each as an Outbound::Event on the shared stdout channel.
    if let Some(mut broadcast_rx) = event_sender {
        let tx_events = tx.clone();
        tokio::spawn(async move {
            while let Ok((event, payload)) = broadcast_rx.recv().await {
                if tx_events.send(Outbound::Event { event, payload }).is_err() {
                    break; // writer gone — exit
                }
            }
        });
    }

    // Signal readiness to Electron.
    let _ = tx.send(Outbound::Ready);

    let mut next_id: u64 = 0;

    while let Ok(Some(line)) = lines.next_line().await {
        let line = line.trim().to_string();
        if line.is_empty() {
            continue;
        }

        // Best-effort parse — if it's not an Invoke, skip.
        let invoke: Invoke = match serde_json::from_str(&line) {
            Ok(i) => i,
            Err(e) => {
                tracing::warn!("Skipping malformed stdin line: {e}");
                let _ = tx.send(Outbound::Log {
                    level: "warn".into(),
                    message: format!("skipped malformed line: {e}"),
                });
                continue;
            }
        };

        let id = invoke.id;
        let command = invoke.command.clone();
        let args = invoke.args;

        tracing::debug!(id, %command, "handling invoke");

        match dispatcher::dispatch(&command, args).await {
            Ok(result) => {
                let _ = tx.send(Outbound::Response {
                    id,
                    result: Some(result),
                });
            }
            Err(e) => {
                let error_json = e.into_json();
                tracing::error!(id, %command, %error_json, "invoke error");
                let _ = tx.send(Outbound::ErrorResponse {
                    id,
                    error: error_json,
                });
            }
        }

        next_id = next_id.max(id) + 1;
    }

    tracing::info!("Sidecar stdin closed; exiting.");

    // Drop the sender so the writer task drains and exits.
    drop(tx);
    let _ = writer_handle.await;
}
