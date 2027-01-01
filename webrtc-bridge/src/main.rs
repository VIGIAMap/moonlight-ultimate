mod capture;
mod protocol;
mod rtc;

use std::net::SocketAddr;
use std::path::PathBuf;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::Duration;

use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::{Query, State};
use axum::http::{header, HeaderMap, HeaderName, HeaderValue, Method, StatusCode};
use axum::response::IntoResponse;
use axum::routing::get;
use axum::{Json, Router};
use clap::Parser;
use futures_util::{SinkExt, StreamExt};
use serde::{Deserialize, Serialize};
use tokio::net::TcpStream;
use tokio::sync::mpsc;
use tower_http::cors::{AllowOrigin, CorsLayer};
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

    /// Optional shared authentication token required on /health and /ws
    #[arg(long)]
    auth_token: Option<String>,
}

#[derive(Clone)]
struct AppState {
    bind: String,
    session_cfg: SessionConfig,
    active_sessions: Arc<AtomicUsize>,
    auth_token: Option<Arc<String>>,
}

#[derive(Deserialize, Default)]
struct TokenQuery {
    token: Option<String>,
}

fn is_allowed_origin_bytes(origin: &[u8]) -> bool {
    let Ok(s) = std::str::from_utf8(origin) else {
        return false;
    };
    let rest = if let Some(r) = s.strip_prefix("http://") {
        r
    } else if let Some(r) = s.strip_prefix("https://") {
        r
    } else {
        return false;
    };
    if rest.is_empty() || rest.contains('@') || rest.contains('/') || rest.contains('?') || rest.contains('#') {
        return false;
    }
    let (host, port_opt) = if let Some(after_bracket) = rest.strip_prefix("[::1]") {
        if after_bracket.is_empty() {
            ("[::1]", None)
        } else if let Some(p) = after_bracket.strip_prefix(':') {
            ("[::1]", Some(p))
        } else {
            return false;
        }
    } else if let Some((h, p)) = rest.split_once(':') {
        (h, Some(p))
    } else {
        (rest, None)
    };
    if host != "localhost" && host != "127.0.0.1" && host != "[::1]" {
        return false;
    }
    if let Some(port) = port_opt {
        if port.is_empty() || port.parse::<u16>().is_err() {
            return false;
        }
    }
    true
}

fn constant_time_eq(a: &[u8], b: &[u8]) -> bool {
    if a.len() != b.len() {
        return false;
    }
    let mut diff = 0u8;
    for (x, y) in a.iter().zip(b.iter()) {
        diff |= x ^ y;
    }
    diff == 0
}

fn is_authorized(state: &AppState, headers: &HeaderMap, query: &TokenQuery) -> bool {
    let Some(expected) = state.auth_token.as_ref() else {
        return true;
    };
    let supplied = headers
        .get("x-luar-token")
        .and_then(|v| v.to_str().ok())
        .or(query.token.as_deref());
    match supplied {
        Some(tok) => constant_time_eq(tok.as_bytes(), expected.as_bytes()),
        None => false,
    }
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
    let bind_addr: SocketAddr = match args.bind.parse() {
        Ok(addr) => addr,
        Err(err) => {
            eprintln!("Invalid --bind address '{}': {err} (expected host:port)", args.bind);
            std::process::exit(2);
        }
    };

    let auth_token = args
        .auth_token
        .map(|t| t.trim().to_string())
        .filter(|t| !t.is_empty())
        .map(Arc::new);

    let state = AppState {
        bind: args.bind.clone(),
        session_cfg: SessionConfig {
            width: even_dim(args.width) as u32,
            height: even_dim(args.height) as u32,
            fps: args.fps.clamp(5, 60),
            force_test_pattern: args.test_pattern,
        },
        active_sessions: Arc::new(AtomicUsize::new(0)),
        auth_token,
    };

    let cors = CorsLayer::new()
        .allow_origin(AllowOrigin::predicate(|origin: &HeaderValue, _| {
            is_allowed_origin_bytes(origin.as_bytes())
        }))
        .allow_methods([Method::GET])
        .allow_headers([header::CONTENT_TYPE, HeaderName::from_static("x-luar-token")]);

    let mut app = Router::new()
        .route("/health", get(health_handler))
        .route("/ws", get(ws_handler))
        .layer(cors)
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

async fn health_handler(
    State(state): State<AppState>,
    headers: HeaderMap,
    Query(query): Query<TokenQuery>,
) -> impl IntoResponse {
    if !is_authorized(&state, &headers, &query) {
        return StatusCode::UNAUTHORIZED.into_response();
    }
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
    .into_response()
}

async fn probe_sunshine_http() -> bool {
    let addr: SocketAddr = "127.0.0.1:47989".parse().unwrap();
    tokio::time::timeout(Duration::from_millis(250), TcpStream::connect(addr))
        .await
        .map(|r| r.is_ok())
        .unwrap_or(false)
}

async fn ws_handler(
    ws: WebSocketUpgrade,
    headers: HeaderMap,
    Query(query): Query<TokenQuery>,
    State(state): State<AppState>,
) -> impl IntoResponse {
    if let Some(origin) = headers.get(header::ORIGIN) {
        if !is_allowed_origin_bytes(origin.as_bytes()) {
            warn!("Rejected WebSocket upgrade with disallowed Origin");
            return StatusCode::FORBIDDEN.into_response();
        }
    }
    if !is_authorized(&state, &headers, &query) {
        warn!("Rejected unauthorized WebSocket upgrade");
        return StatusCode::UNAUTHORIZED.into_response();
    }
    ws.on_upgrade(move |socket| handle_ws_session(socket, state))
        .into_response()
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

#[cfg(test)]
mod tests {
    use super::{constant_time_eq, is_allowed_origin_bytes};

    #[test]
    fn allowed_origin_accepts_only_exact_loopback_hosts() {
        assert!(is_allowed_origin_bytes(b"http://localhost"));
        assert!(is_allowed_origin_bytes(b"http://localhost:5173"));
        assert!(is_allowed_origin_bytes(b"https://127.0.0.1:48000"));
        assert!(is_allowed_origin_bytes(b"http://[::1]:8080"));
        assert!(is_allowed_origin_bytes(b"http://[::1]"));

        assert!(!is_allowed_origin_bytes(b"null"));
        assert!(!is_allowed_origin_bytes(b"https://attacker.example"));
        assert!(!is_allowed_origin_bytes(b"http://localhost.evil.com"));
        assert!(!is_allowed_origin_bytes(b"http://127.0.0.1.evil.com:48000"));
        assert!(!is_allowed_origin_bytes(b"http://localhost@evil.com"));
        assert!(!is_allowed_origin_bytes(b"http://localhost:notaport"));
        assert!(!is_allowed_origin_bytes(b"ws://localhost:48000"));
        assert!(!is_allowed_origin_bytes(b"http://localhost:48000/path"));
    }

    #[test]
    fn constant_time_token_comparison() {
        assert!(constant_time_eq(b"secret-token-123", b"secret-token-123"));
        assert!(!constant_time_eq(b"secret-token-123", b"secret-token-124"));
        assert!(!constant_time_eq(b"short", b"longer-token"));
    }
}
