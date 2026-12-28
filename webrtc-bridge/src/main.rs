mod capture;
mod protocol;
mod rtc;

use std::net::SocketAddr;
use std::path::PathBuf;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::Duration;

use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::State;
use axum::response::IntoResponse;
use axum::routing::get;
use axum::{Json, Router};
use clap::Parser;
use futures_util::{SinkExt, StreamExt};
use serde::Serialize;
use tokio::net::TcpStream;
use tokio::sync::mpsc;
use tower_http::cors::CorsLayer;
use tower_http::services::ServeDir;
use tracing::{info, warn};

use crate::capture::{describe_video_source, even_dim};
use crate::protocol::SignalMessage;
use crate::rtc::{RtcSession, SessionConfig};

#[derive(Parser, Debug)]
#[command(
    name = "luar-webrtc-bridge",
    about = "Sidecar WebRTC + H.264 bridge for Luar Play Web Client (Phase 3.2)"
)]
struct Args {
    /// Local address and port to listen on (localhost by default for safety)
    #[arg(long, default_value = "127.0.0.1:48000")]
    bind: String,

    /// Optional path to the built `web/dist` directory to serve on `/`
    #[arg(long, default_value = "../web/dist")]
    web_dir: PathBuf,

    /// Target video width (rounded down to even)
    #[arg(long, default_value_t = 960)]
    width: u32,

    /// Target video height (rounded down to even)
    #[arg(long, default_value_t = 540)]
    height: u32,

    /// Target encoding frame rate
    #[arg(long, default_value_t = 24)]
    fps: u32,

    /// Force animated test pattern instead of Windows desktop capture
    #[arg(long, default_value_t = false)]
    test_pattern: bool,
}

#[derive(Clone)]
struct AppState {
    bind: String,
    session_cfg: SessionConfig,
    active_sessions: Arc<AtomicUsize>,
}

#[derive(Serialize)]
struct HealthResponse {
    status: &'static str,
    version: &'static str,
    video_source: &'static str,
    width: usize,
    height: usize,
    fps: u32,
    sunshine_reachable: bool,
    active_sessions: usize,
    bind: String,
}

#[tokio::main]
async fn main() {
    tracing_subscriber::fmt()
        .with_env_filter(
            tracing_subscriber::EnvFilter::try_from_default_env()
                .unwrap_or_else(|_| "luar_webrtc_bridge=info".into()),
        )
        .init();

    let args = Args::parse();
    let bind_addr: SocketAddr = args
        .bind
        .parse()
        .expect("invalid --bind address (expected host:port)");

    let state = AppState {
        bind: args.bind.clone(),
        session_cfg: SessionConfig {
            width: even_dim(args.width) as u32,
            height: even_dim(args.height) as u32,
            fps: args.fps.clamp(5, 60),
            force_test_pattern: args.test_pattern,
        },
        active_sessions: Arc::new(AtomicUsize::new(0)),
    };

    let mut app = Router::new()
        .route("/health", get(health_handler))
        .route("/ws", get(ws_handler))
        .layer(CorsLayer::permissive())
        .with_state(state);

    if args.web_dir.is_dir() {
        info!("Serving Luar Play Web UI from {}", args.web_dir.display());
        app = app.fallback_service(ServeDir::new(args.web_dir));
    } else {
        info!(
            "web-dir {} not found; running signaling + /health API only",
            args.web_dir.display()
        );
        app = app.route("/", get(root_info_handler));
    }

    let listener = tokio::net::TcpListener::bind(bind_addr)
        .await
        .expect("failed to bind TCP listener");
    info!(
        "luar-webrtc-bridge listening on http://{} (WebSocket: ws://{}/ws, video: {})",
        bind_addr,
        bind_addr,
        describe_video_source(args.test_pattern)
    );

    axum::serve(listener, app)
        .with_graceful_shutdown(shutdown_signal())
        .await
        .expect("server error");
}

async fn root_info_handler() -> impl IntoResponse {
    Json(serde_json::json!({
        "service": "luar-webrtc-bridge",
        "health": "/health",
        "signaling": "/ws",
        "hint": "Build web/ with `npm run build` or pass --web-dir <path>"
    }))
}

async fn health_handler(State(state): State<AppState>) -> Json<HealthResponse> {
    let sunshine_reachable = probe_sunshine_http().await;
    Json(HealthResponse {
        status: "ok",
        version: env!("CARGO_PKG_VERSION"),
        video_source: describe_video_source(state.session_cfg.force_test_pattern),
        width: state.session_cfg.width as usize,
        height: state.session_cfg.height as usize,
        fps: state.session_cfg.fps,
        sunshine_reachable,
        active_sessions: state.active_sessions.load(Ordering::Relaxed),
        bind: state.bind,
    })
}

async fn probe_sunshine_http() -> bool {
    let addr: SocketAddr = "127.0.0.1:47989".parse().unwrap();
    tokio::time::timeout(Duration::from_millis(250), TcpStream::connect(addr))
        .await
        .map(|r| r.is_ok())
        .unwrap_or(false)
}

async fn ws_handler(ws: WebSocketUpgrade, State(state): State<AppState>) -> impl IntoResponse {
    ws.on_upgrade(move |socket| handle_ws_session(socket, state))
}

async fn handle_ws_session(socket: WebSocket, state: AppState) {
    let count = state.active_sessions.fetch_add(1, Ordering::Relaxed) + 1;
    info!("WebSocket client connected (active sessions: {count})");

    let (mut ws_sender, mut ws_receiver) = socket.split();
    let (sig_tx, mut sig_rx) = mpsc::unbounded_channel::<SignalMessage>();

    let writer_task = tokio::spawn(async move {
        while let Some(msg) = sig_rx.recv().await {
            if let Ok(json) = serde_json::to_string(&msg) {
                if ws_sender.send(Message::Text(json)).await.is_err() {
                    break;
                }
            }
        }
    });

    let _ = sig_tx.send(SignalMessage::Info {
        version: env!("CARGO_PKG_VERSION").to_string(),
        video_source: describe_video_source(state.session_cfg.force_test_pattern).to_string(),
        width: state.session_cfg.width,
        height: state.session_cfg.height,
        fps: state.session_cfg.fps,
    });

    let session = match RtcSession::create(state.session_cfg.clone(), sig_tx.clone()).await {
        Ok(s) => s,
        Err(err) => {
            warn!("Failed to create WebRTC session: {err}");
            let _ = sig_tx.send(SignalMessage::Error { message: err });
            drop(sig_tx);
            let _ = writer_task.await;
            state.active_sessions.fetch_sub(1, Ordering::Relaxed);
            return;
        }
    };

    while let Some(Ok(frame)) = ws_receiver.next().await {
        match frame {
            Message::Text(text) => match serde_json::from_str::<SignalMessage>(&text) {
                Ok(SignalMessage::Offer { sdp }) => match session.handle_offer(sdp).await {
                    Ok(answer_sdp) => {
                        let _ = sig_tx.send(SignalMessage::Answer { sdp: answer_sdp });
                    }
                    Err(e) => {
                        warn!("Offer handling failed: {e}");
                        let _ = sig_tx.send(SignalMessage::Error { message: e });
                    }
                },
                Ok(SignalMessage::Candidate { candidate }) => {
                    session.add_remote_candidate(candidate).await;
                }
                Ok(_) => {}
                Err(e) => {
                    warn!("Invalid signaling JSON: {e}");
                }
            },
            Message::Close(_) => break,
            _ => {}
        }
    }

    session.close().await;
    drop(session);
    drop(sig_tx);
    writer_task.abort();
    let _ = writer_task.await;
    state.active_sessions.fetch_sub(1, Ordering::Relaxed);
    info!("WebSocket client disconnected");
}

async fn shutdown_signal() {
    let _ = tokio::signal::ctrl_c().await;
    info!("Shutdown signal received");
}
