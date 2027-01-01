mod capture;
mod protocol;
mod rtc;

use std::collections::HashMap;
use std::fmt;
use std::net::{IpAddr, SocketAddr};
use std::path::PathBuf;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::{ConnectInfo, Query, State};
use axum::http::{header, HeaderMap, HeaderName, HeaderValue, Method, StatusCode};
use axum::response::{IntoResponse, Response};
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

const MIN_REMOTE_TOKEN_LEN: usize = 24;
const MAX_WS_MESSAGE_BYTES: usize = 64 * 1024;
const DEFAULT_MAX_SESSIONS: usize = 2;
const MAX_ALLOWED_SESSIONS: usize = 8;
const MAX_AUTH_FAILURES: u32 = 10;
const AUTH_WINDOW_SECS: u64 = 60;
const MAX_TRACKED_IPS: usize = 256;

#[derive(Parser)]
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

    /// Shared authentication token required on /health and /ws (falls back to LUAR_BRIDGE_AUTH_TOKEN env var).
    /// Mandatory (>= 24 chars) whenever --bind is not a loopback address.
    #[arg(long)]
    auth_token: Option<String>,

    /// Additional allowed Origin entries (e.g. http://192.168.1.10:5173). May be repeated.
    #[arg(long = "allowed-origin")]
    allowed_origins: Vec<String>,

    /// Maximum concurrent WebSocket/WebRTC sessions (1..=8)
    #[arg(long, default_value_t = DEFAULT_MAX_SESSIONS)]
    max_sessions: usize,
}

impl fmt::Debug for Args {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Args")
            .field("bind", &self.bind)
            .field("web_dir", &self.web_dir)
            .field("width", &self.width)
            .field("height", &self.height)
            .field("fps", &self.fps)
            .field("test_pattern", &self.test_pattern)
            .field(
                "auth_token",
                &self.auth_token.as_ref().map(|_| "<redacted>"),
            )
            .field("allowed_origins", &self.allowed_origins)
            .field("max_sessions", &self.max_sessions)
            .finish()
    }
}

#[derive(Debug, Clone)]
struct ValidatedSecurityConfig {
    auth_token: Option<Arc<String>>,
    allowed_origins: Arc<Vec<String>>,
}

struct AuthRateLimiter {
    window: Duration,
    max_failures: u32,
    entries: Mutex<HashMap<IpAddr, (u32, Instant)>>,
}

impl AuthRateLimiter {
    fn new(window: Duration, max_failures: u32) -> Self {
        Self {
            window,
            max_failures,
            entries: Mutex::new(HashMap::new()),
        }
    }

    fn is_blocked(&self, ip: IpAddr, now: Instant) -> bool {
        let mut map = self.entries.lock().unwrap_or_else(|e| e.into_inner());
        if let Some((count, started)) = map.get(&ip).copied() {
            if now.duration_since(started) >= self.window {
                map.remove(&ip);
                return false;
            }
            return count >= self.max_failures;
        }
        false
    }

    fn record_failure(&self, ip: IpAddr, now: Instant) {
        let mut map = self.entries.lock().unwrap_or_else(|e| e.into_inner());
        map.retain(|_, (_, started)| now.duration_since(*started) < self.window);
        if !map.contains_key(&ip) && map.len() >= MAX_TRACKED_IPS {
            if let Some(oldest_ip) = map
                .iter()
                .min_by_key(|(_, (_, started))| *started)
                .map(|(k, _)| *k)
            {
                map.remove(&oldest_ip);
            }
        }
        let entry = map.entry(ip).or_insert((0, now));
        if now.duration_since(entry.1) >= self.window {
            *entry = (1, now);
        } else {
            entry.0 = entry.0.saturating_add(1);
        }
    }

    fn record_success(&self, ip: IpAddr) {
        let mut map = self.entries.lock().unwrap_or_else(|e| e.into_inner());
        map.remove(&ip);
    }
}

struct SessionGuard {
    active_sessions: Arc<AtomicUsize>,
}

impl Drop for SessionGuard {
    fn drop(&mut self) {
        self.active_sessions.fetch_sub(1, Ordering::Relaxed);
    }
}

fn try_acquire_session(active: &Arc<AtomicUsize>, max_sessions: usize) -> Option<SessionGuard> {
    let mut current = active.load(Ordering::Relaxed);
    loop {
        if current >= max_sessions {
            return None;
        }
        match active.compare_exchange_weak(
            current,
            current + 1,
            Ordering::AcqRel,
            Ordering::Relaxed,
        ) {
            Ok(_) => {
                return Some(SessionGuard {
                    active_sessions: Arc::clone(active),
                });
            }
            Err(observed) => current = observed,
        }
    }
}

#[derive(Clone)]
struct AppState {
    bind: String,
    session_cfg: SessionConfig,
    active_sessions: Arc<AtomicUsize>,
    max_sessions: usize,
    auth_token: Option<Arc<String>>,
    allowed_origins: Arc<Vec<String>>,
    rate_limiter: Arc<AuthRateLimiter>,
}

#[derive(Deserialize, Default)]
struct TokenQuery {
    token: Option<String>,
}

fn parse_scheme_and_authority(raw: &str) -> Result<(&'static str, String, Option<u16>), String> {
    let trimmed = raw.trim();
    if trimmed.is_empty() || trimmed.chars().any(|c| c.is_control() || c.is_whitespace()) {
        return Err("origin must be non-empty without whitespace or control characters".to_string());
    }
    let lower = trimmed.to_ascii_lowercase();
    let (scheme, rest) = if let Some(r) = lower.strip_prefix("http://") {
        ("http", r)
    } else if let Some(r) = lower.strip_prefix("https://") {
        ("https", r)
    } else {
        return Err("origin must start with http:// or https://".to_string());
    };
    if rest.is_empty()
        || rest.contains('@')
        || rest.contains('/')
        || rest.contains('?')
        || rest.contains('#')
        || rest.contains('*')
    {
        return Err("origin must contain only scheme, host, and optional port".to_string());
    }

    let (host, port_opt) = if rest.starts_with('[') {
        let Some(close_idx) = rest.find(']') else {
            return Err("invalid bracketed IPv6 origin".to_string());
        };
        let host_part = &rest[..=close_idx];
        let inner = &rest[1..close_idx];
        if inner.parse::<std::net::Ipv6Addr>().is_err() {
            return Err("invalid IPv6 literal in origin".to_string());
        }
        let tail = &rest[close_idx + 1..];
        if tail.is_empty() {
            (host_part.to_string(), None)
        } else if let Some(p_str) = tail.strip_prefix(':') {
            let p = parse_valid_port(p_str)?;
            (host_part.to_string(), Some(p))
        } else {
            return Err("unexpected suffix after IPv6 origin".to_string());
        }
    } else if let Some((h, p_str)) = rest.split_once(':') {
        if !is_valid_host_token(h) {
            return Err("invalid host in origin".to_string());
        }
        let p = parse_valid_port(p_str)?;
        (h.to_string(), Some(p))
    } else {
        if !is_valid_host_token(rest) {
            return Err("invalid host in origin".to_string());
        }
        (rest.to_string(), None)
    };

    Ok((scheme, host, port_opt))
}

fn parse_valid_port(p_str: &str) -> Result<u16, String> {
    if p_str.is_empty() || !p_str.chars().all(|c| c.is_ascii_digit()) {
        return Err("invalid port in origin".to_string());
    }
    let port = p_str
        .parse::<u16>()
        .map_err(|_| "port out of range in origin".to_string())?;
    if port == 0 {
        return Err("port must be between 1 and 65535".to_string());
    }
    Ok(port)
}

fn is_valid_host_token(host: &str) -> bool {
    !host.is_empty()
        && host
            .chars()
            .all(|c| c.is_ascii_alphanumeric() || c == '.' || c == '-')
        && !host.starts_with('.')
        && !host.ends_with('.')
        && !host.contains("..")
}

fn normalize_allowed_origin(raw: &str) -> Result<String, String> {
    let (scheme, host, port_opt) = parse_scheme_and_authority(raw)?;
    Ok(match port_opt {
        Some(p) => format!("{scheme}://{host}:{p}"),
        None => format!("{scheme}://{host}"),
    })
}

fn is_loopback_origin_host(host: &str) -> bool {
    host == "localhost" || host == "127.0.0.1" || host == "[::1]"
}

fn is_origin_allowed(origin: &[u8], extra_origins: &[String]) -> bool {
    let Ok(s) = std::str::from_utf8(origin) else {
        return false;
    };
    let Ok(normalized) = normalize_allowed_origin(s) else {
        return false;
    };
    if let Ok((_, host, _)) = parse_scheme_and_authority(&normalized) {
        if is_loopback_origin_host(&host) {
            return true;
        }
    }
    extra_origins.iter().any(|allowed| allowed == &normalized)
}

fn validate_security_config(
    bind_addr: SocketAddr,
    raw_token: Option<String>,
    raw_origins: &[String],
) -> Result<ValidatedSecurityConfig, String> {
    let auth_token = match raw_token {
        Some(raw) => {
            if raw.chars().any(|c| c.is_control()) {
                return Err("authentication token must not contain control characters".to_string());
            }
            let trimmed = raw.trim().to_string();
            if trimmed.is_empty() {
                None
            } else {
                Some(trimmed)
            }
        }
        None => None,
    };

    if !bind_addr.ip().is_loopback() {
        match auth_token.as_deref() {
            None => {
                return Err(format!(
                    "refusing to bind non-loopback address {} without an auth token (set LUAR_BRIDGE_AUTH_TOKEN or --auth-token, min {} chars)",
                    bind_addr, MIN_REMOTE_TOKEN_LEN
                ));
            }
            Some(tok) if tok.len() < MIN_REMOTE_TOKEN_LEN => {
                return Err(format!(
                    "auth token for non-loopback bind {} must be at least {} characters long",
                    bind_addr, MIN_REMOTE_TOKEN_LEN
                ));
            }
            Some(_) => {}
        }
    }

    let mut allowed_origins = Vec::with_capacity(raw_origins.len());
    for raw in raw_origins {
        let norm = normalize_allowed_origin(raw)
            .map_err(|e| format!("invalid --allowed-origin '{}': {e}", raw))?;
        if !allowed_origins.contains(&norm) {
            allowed_origins.push(norm);
        }
    }

    Ok(ValidatedSecurityConfig {
        auth_token: auth_token.map(Arc::new),
        allowed_origins: Arc::new(allowed_origins),
    })
}

fn has_duplicate_header(headers: &HeaderMap, name: HeaderName) -> bool {
    headers.get_all(name).iter().count() > 1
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

fn extract_supplied_token<'a>(headers: &'a HeaderMap, query: &'a TokenQuery) -> Result<Option<&'a str>, ()> {
    let auth_count = headers.get_all(header::AUTHORIZATION).iter().count();
    let custom_name = HeaderName::from_static("x-luar-token");
    let custom_count = headers.get_all(&custom_name).iter().count();

    if auth_count > 1 || custom_count > 1 {
        return Err(());
    }

    if let Some(auth_val) = headers.get(header::AUTHORIZATION) {
        let Ok(s) = auth_val.to_str() else {
            return Err(());
        };
        let Some(rest) = s.strip_prefix("Bearer ").or_else(|| s.strip_prefix("bearer ")) else {
            return Err(());
        };
        let tok = rest.trim();
        if tok.is_empty() {
            return Err(());
        }
        return Ok(Some(tok));
    }

    if let Some(custom_val) = headers.get(&custom_name) {
        let Ok(s) = custom_val.to_str() else {
            return Err(());
        };
        let tok = s.trim();
        if tok.is_empty() {
            return Err(());
        }
        return Ok(Some(tok));
    }

    Ok(query.token.as_deref().map(str::trim).filter(|s| !s.is_empty()))
}

fn check_request_auth(state: &AppState, peer_ip: IpAddr, headers: &HeaderMap, query: &TokenQuery) -> Result<(), StatusCode> {
    let Some(expected) = state.auth_token.as_ref() else {
        return Ok(());
    };
    let now = Instant::now();
    if state.rate_limiter.is_blocked(peer_ip, now) {
        return Err(StatusCode::TOO_MANY_REQUESTS);
    }
    let supplied = match extract_supplied_token(headers, query) {
        Ok(tok) => tok,
        Err(()) => {
            state.rate_limiter.record_failure(peer_ip, now);
            return Err(StatusCode::UNAUTHORIZED);
        }
    };
    match supplied {
        Some(tok) if constant_time_eq(tok.as_bytes(), expected.as_bytes()) => {
            state.rate_limiter.record_success(peer_ip);
            Ok(())
        }
        _ => {
            state.rate_limiter.record_failure(peer_ip, now);
            Err(StatusCode::UNAUTHORIZED)
        }
    }
}

fn apply_security_headers(mut resp: Response) -> Response {
    let headers = resp.headers_mut();
    headers.insert(header::CACHE_CONTROL, HeaderValue::from_static("no-store"));
    headers.insert(
        header::X_CONTENT_TYPE_OPTIONS,
        HeaderValue::from_static("nosniff"),
    );
    resp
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

fn build_router(state: AppState, web_dir: Option<PathBuf>) -> Router {
    let cors_origins = Arc::clone(&state.allowed_origins);
    let cors = CorsLayer::new()
        .allow_origin(AllowOrigin::predicate(move |origin: &HeaderValue, _| {
            is_origin_allowed(origin.as_bytes(), &cors_origins)
        }))
        .allow_methods([Method::GET])
        .allow_headers([
            header::CONTENT_TYPE,
            header::AUTHORIZATION,
            HeaderName::from_static("x-luar-token"),
        ]);

    let mut app = Router::new()
        .route("/health", get(health_handler))
        .route("/ws", get(ws_handler))
        .layer(cors)
        .with_state(state);

    if let Some(dir) = web_dir.filter(|d| d.is_dir()) {
        info!("Serving Luar Play Web UI from {}", dir.display());
        app = app.fallback_service(ServeDir::new(dir));
    } else {
        app = app.route("/", get(root_info_handler));
    }

    app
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

    let raw_token = args
        .auth_token
        .or_else(|| std::env::var("LUAR_BRIDGE_AUTH_TOKEN").ok());

    let sec = match validate_security_config(bind_addr, raw_token, &args.allowed_origins) {
        Ok(cfg) => cfg,
        Err(err) => {
            eprintln!("Security configuration error: {err}");
            std::process::exit(2);
        }
    };

    let auth_enabled = sec.auth_token.is_some();
    let max_sessions = args.max_sessions.clamp(1, MAX_ALLOWED_SESSIONS);
    let extra_origins_count = sec.allowed_origins.len();

    let state = AppState {
        bind: args.bind.clone(),
        session_cfg: SessionConfig {
            width: even_dim(args.width) as u32,
            height: even_dim(args.height) as u32,
            fps: args.fps.clamp(5, 60),
            force_test_pattern: args.test_pattern,
        },
        active_sessions: Arc::new(AtomicUsize::new(0)),
        max_sessions,
        auth_token: sec.auth_token,
        allowed_origins: sec.allowed_origins,
        rate_limiter: Arc::new(AuthRateLimiter::new(
            Duration::from_secs(AUTH_WINDOW_SECS),
            MAX_AUTH_FAILURES,
        )),
    };

    let web_dir = if args.web_dir.is_dir() {
        Some(args.web_dir)
    } else {
        info!(
            "web-dir {} not found; running signaling + /health API only",
            args.web_dir.display()
        );
        None
    };

    let app = build_router(state, web_dir);

    let listener = tokio::net::TcpListener::bind(bind_addr)
        .await
        .expect("failed to bind TCP listener");
    info!(
        "luar-webrtc-bridge listening on http://{} (WebSocket: ws://{}/ws, video: {}, auth: {}, max_sessions: {}, extra_origins: {})",
        bind_addr,
        bind_addr,
        describe_video_source(args.test_pattern),
        if auth_enabled { "required" } else { "loopback-only-open" },
        max_sessions,
        extra_origins_count
    );

    axum::serve(
        listener,
        app.into_make_service_with_connect_info::<SocketAddr>(),
    )
    .with_graceful_shutdown(shutdown_signal())
    .await
    .expect("server error");
}

async fn root_info_handler() -> impl IntoResponse {
    apply_security_headers(
        Json(serde_json::json!({
            "service": "luar-webrtc-bridge",
            "health": "/health",
            "signaling": "/ws",
            "hint": "Build web/ with `npm run build` or pass --web-dir <path>"
        }))
        .into_response(),
    )
}

async fn health_handler(
    ConnectInfo(peer): ConnectInfo<SocketAddr>,
    State(state): State<AppState>,
    headers: HeaderMap,
    Query(query): Query<TokenQuery>,
) -> impl IntoResponse {
    if let Err(status) = check_request_auth(&state, peer.ip(), &headers, &query) {
        return apply_security_headers(status.into_response());
    }
    let sunshine_reachable = probe_sunshine_http().await;
    apply_security_headers(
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
        .into_response(),
    )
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
    ConnectInfo(peer): ConnectInfo<SocketAddr>,
    headers: HeaderMap,
    Query(query): Query<TokenQuery>,
    State(state): State<AppState>,
) -> impl IntoResponse {
    if has_duplicate_header(&headers, header::ORIGIN) {
        warn!("Rejected WebSocket upgrade with duplicate Origin header");
        return apply_security_headers(StatusCode::FORBIDDEN.into_response());
    }
    if let Some(origin) = headers.get(header::ORIGIN) {
        if !is_origin_allowed(origin.as_bytes(), &state.allowed_origins) {
            warn!("Rejected WebSocket upgrade with disallowed Origin");
            return apply_security_headers(StatusCode::FORBIDDEN.into_response());
        }
    }
    if let Err(status) = check_request_auth(&state, peer.ip(), &headers, &query) {
        warn!("Rejected WebSocket upgrade (status: {})", status.as_u16());
        return apply_security_headers(status.into_response());
    }

    let Some(guard) = try_acquire_session(&state.active_sessions, state.max_sessions) else {
        warn!("Rejected WebSocket upgrade: max concurrent sessions reached");
        return apply_security_headers(StatusCode::TOO_MANY_REQUESTS.into_response());
    };

    ws.max_message_size(MAX_WS_MESSAGE_BYTES)
        .max_frame_size(MAX_WS_MESSAGE_BYTES)
        .on_upgrade(move |socket| handle_ws_session(socket, state, guard))
        .into_response()
}

async fn handle_ws_session(socket: WebSocket, state: AppState, _guard: SessionGuard) {
    let count = state.active_sessions.load(Ordering::Relaxed);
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
            return;
        }
    };

    while let Some(Ok(frame)) = ws_receiver.next().await {
        match frame {
            Message::Text(text) => {
                if text.len() > MAX_WS_MESSAGE_BYTES {
                    warn!("Rejected oversized signaling message");
                    let _ = sig_tx.send(SignalMessage::Error {
                        message: "signaling message too large".to_string(),
                    });
                    continue;
                }
                match serde_json::from_str::<SignalMessage>(&text) {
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
                    Err(_) => {
                        warn!("Invalid signaling JSON received");
                    }
                }
            }
            Message::Close(_) => break,
            _ => {}
        }
    }

    session.close().await;
    drop(session);
    drop(sig_tx);
    writer_task.abort();
    let _ = writer_task.await;
    info!("WebSocket client disconnected");
}

async fn shutdown_signal() {
    let _ = tokio::signal::ctrl_c().await;
    info!("Shutdown signal received");
}

#[cfg(test)]
mod tests {
    use super::*;
    use tokio::io::{AsyncReadExt, AsyncWriteExt};

    const TEST_TOKEN: &str = "0123456789abcdef0123456789abcdef";

    fn test_state(token: Option<&str>, extra_origins: Vec<&str>, max_sessions: usize) -> AppState {
        AppState {
            bind: "127.0.0.1:0".to_string(),
            session_cfg: SessionConfig {
                width: 320,
                height: 240,
                fps: 15,
                force_test_pattern: true,
            },
            active_sessions: Arc::new(AtomicUsize::new(0)),
            max_sessions,
            auth_token: token.map(|t| Arc::new(t.to_string())),
            allowed_origins: Arc::new(
                extra_origins
                    .into_iter()
                    .map(|o| normalize_allowed_origin(o).unwrap())
                    .collect(),
            ),
            rate_limiter: Arc::new(AuthRateLimiter::new(
                Duration::from_secs(AUTH_WINDOW_SECS),
                MAX_AUTH_FAILURES,
            )),
        }
    }

    async fn spawn_test_server(state: AppState) -> SocketAddr {
        let app = build_router(state, None);
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0")
            .await
            .expect("bind ephemeral port");
        let addr = listener.local_addr().expect("local_addr");
        tokio::spawn(async move {
            let _ = axum::serve(
                listener,
                app.into_make_service_with_connect_info::<SocketAddr>(),
            )
            .await;
        });
        addr
    }

    async fn send_raw_http(addr: SocketAddr, request: &str) -> String {
        let mut stream = TcpStream::connect(addr).await.expect("connect");
        stream.write_all(request.as_bytes()).await.expect("write");
        let mut buf = Vec::new();
        let mut tmp = [0u8; 4096];
        loop {
            match tokio::time::timeout(Duration::from_secs(3), stream.read(&mut tmp)).await {
                Ok(Ok(0)) | Err(_) => break,
                Ok(Ok(n)) => {
                    buf.extend_from_slice(&tmp[..n]);
                    if let Some(pos) = buf.windows(4).position(|w| w == b"\r\n\r\n") {
                        let head = String::from_utf8_lossy(&buf[..pos]).to_ascii_lowercase();
                        let cl = head
                            .lines()
                            .find_map(|l| l.strip_prefix("content-length:"))
                            .and_then(|v| v.trim().parse::<usize>().ok());
                        if let Some(len) = cl {
                            if buf.len() >= pos + 4 + len {
                                break;
                            }
                        }
                    }
                }
                Ok(Err(e)) => panic!("read failed: {e}"),
            }
        }
        String::from_utf8_lossy(&buf).into_owned()
    }

    fn status_code_of(resp: &str) -> u16 {
        resp.lines()
            .next()
            .and_then(|line| line.split_whitespace().nth(1))
            .and_then(|code| code.parse::<u16>().ok())
            .expect("HTTP status code")
    }

    #[test]
    fn allowed_origin_accepts_loopback_and_explicit_allowlist_only() {
        let extra = vec!["http://192.168.1.50:5173".to_string()];

        assert!(is_origin_allowed(b"http://localhost", &extra));
        assert!(is_origin_allowed(b"http://localhost:5173", &extra));
        assert!(is_origin_allowed(b"https://127.0.0.1:48000", &extra));
        assert!(is_origin_allowed(b"http://[::1]:8080", &extra));
        assert!(is_origin_allowed(b"http://[::1]", &extra));
        assert!(is_origin_allowed(b"http://192.168.1.50:5173", &extra));
        assert!(is_origin_allowed(b"HTTP://192.168.1.50:5173", &extra));

        assert!(!is_origin_allowed(b"null", &extra));
        assert!(!is_origin_allowed(b"https://attacker.example", &extra));
        assert!(!is_origin_allowed(b"http://192.168.1.50:9999", &extra));
        assert!(!is_origin_allowed(b"http://localhost.evil.com", &extra));
        assert!(!is_origin_allowed(b"http://127.0.0.1.evil.com:48000", &extra));
        assert!(!is_origin_allowed(b"http://localhost@evil.com", &extra));
        assert!(!is_origin_allowed(b"http://localhost:notaport", &extra));
        assert!(!is_origin_allowed(b"ws://localhost:48000", &extra));
        assert!(!is_origin_allowed(b"http://localhost:48000/path", &extra));
        assert!(!is_origin_allowed(b"http://*", &extra));
    }

    #[test]
    fn validate_security_config_enforces_fail_closed_remote_auth() {
        let remote: SocketAddr = "0.0.0.0:48000".parse().unwrap();
        let lan: SocketAddr = "192.168.1.10:48000".parse().unwrap();
        let local: SocketAddr = "127.0.0.1:48000".parse().unwrap();

        assert!(validate_security_config(remote, None, &[]).is_err());
        assert!(validate_security_config(lan, Some("   ".to_string()), &[]).is_err());
        assert!(validate_security_config(remote, Some("short-token".to_string()), &[]).is_err());
        assert!(validate_security_config(remote, Some(TEST_TOKEN.to_string()), &[]).is_ok());

        assert!(validate_security_config(local, None, &[]).is_ok());
        assert!(validate_security_config(local, Some("dev-tok".to_string()), &[]).is_ok());
        assert!(validate_security_config(local, Some("bad\ntoken".to_string()), &[]).is_err());

        assert!(
            validate_security_config(local, None, &["https://evil.example/path".to_string()])
                .is_err()
        );
        assert!(validate_security_config(local, None, &["http://*".to_string()]).is_err());
        assert!(
            validate_security_config(local, None, &["http://100.80.10.5:48000".to_string()])
                .is_ok()
        );
    }

    #[test]
    fn args_debug_redacts_auth_token() {
        let args = Args {
            bind: "127.0.0.1:48000".to_string(),
            web_dir: PathBuf::from("../web/dist"),
            width: 960,
            height: 540,
            fps: 24,
            test_pattern: true,
            auth_token: Some("super-secret-value-1234567890".to_string()),
            allowed_origins: vec![],
            max_sessions: 2,
        };
        let rendered = format!("{args:?}");
        assert!(!rendered.contains("super-secret-value-1234567890"));
        assert!(rendered.contains("<redacted>"));
    }

    #[test]
    fn token_extraction_and_constant_time_comparison() {
        assert!(constant_time_eq(b"secret-token-123", b"secret-token-123"));
        assert!(!constant_time_eq(b"secret-token-123", b"secret-token-124"));
        assert!(!constant_time_eq(b"short", b"longer-token"));

        let mut h = HeaderMap::new();
        h.insert(
            header::AUTHORIZATION,
            HeaderValue::from_static("Bearer abc123"),
        );
        assert_eq!(
            extract_supplied_token(&h, &TokenQuery::default()),
            Ok(Some("abc123"))
        );

        h.append(
            header::AUTHORIZATION,
            HeaderValue::from_static("Bearer other"),
        );
        assert!(extract_supplied_token(&h, &TokenQuery::default()).is_err());

        let mut h2 = HeaderMap::new();
        h2.insert(
            HeaderName::from_static("x-luar-token"),
            HeaderValue::from_static("xyz789"),
        );
        assert_eq!(
            extract_supplied_token(&h2, &TokenQuery::default()),
            Ok(Some("xyz789"))
        );

        let q = TokenQuery {
            token: Some("query-tok".to_string()),
        };
        assert_eq!(
            extract_supplied_token(&HeaderMap::new(), &q),
            Ok(Some("query-tok"))
        );
    }

    #[test]
    fn rate_limiter_and_session_guard_enforce_limits() {
        let limiter = AuthRateLimiter::new(Duration::from_secs(60), 3);
        let ip: IpAddr = "127.0.0.1".parse().unwrap();
        let t0 = Instant::now();

        assert!(!limiter.is_blocked(ip, t0));
        limiter.record_failure(ip, t0);
        limiter.record_failure(ip, t0);
        assert!(!limiter.is_blocked(ip, t0));
        limiter.record_failure(ip, t0);
        assert!(limiter.is_blocked(ip, t0));
        limiter.record_success(ip);
        assert!(!limiter.is_blocked(ip, t0));

        let active = Arc::new(AtomicUsize::new(0));
        let g1 = try_acquire_session(&active, 2).expect("slot 1");
        let g2 = try_acquire_session(&active, 2).expect("slot 2");
        assert!(try_acquire_session(&active, 2).is_none());
        drop(g1);
        let _g3 = try_acquire_session(&active, 2).expect("slot reused after drop");
        drop(g2);
    }

    #[tokio::test]
    async fn http_endpoints_enforce_auth_headers_and_cors() {
        let addr = spawn_test_server(test_state(Some(TEST_TOKEN), vec!["http://100.64.0.9:5173"], 2)).await;

        let unauth = send_raw_http(
            addr,
            "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n",
        )
        .await;
        assert_eq!(status_code_of(&unauth), 401);

        let bearer_ok = send_raw_http(
            addr,
            &format!(
                "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer {TEST_TOKEN}\r\nOrigin: http://100.64.0.9:5173\r\nConnection: close\r\n\r\n"
            ),
        )
        .await;
        assert_eq!(status_code_of(&bearer_ok), 200);
        let lower = bearer_ok.to_ascii_lowercase();
        assert!(lower.contains("cache-control: no-store"));
        assert!(lower.contains("x-content-type-options: nosniff"));
        assert!(lower.contains("access-control-allow-origin: http://100.64.0.9:5173"));

        let custom_hdr_ok = send_raw_http(
            addr,
            &format!(
                "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Luar-Token: {TEST_TOKEN}\r\nOrigin: https://evil.example\r\nConnection: close\r\n\r\n"
            ),
        )
        .await;
        assert_eq!(status_code_of(&custom_hdr_ok), 200);
        assert!(!custom_hdr_ok
            .to_ascii_lowercase()
            .contains("access-control-allow-origin:"));
    }

    #[tokio::test]
    async fn ws_endpoint_rejects_bad_origin_duplicate_origin_and_missing_auth() {
        let addr = spawn_test_server(test_state(Some(TEST_TOKEN), vec![], 2)).await;

        let bad_origin = send_raw_http(
            addr,
            "GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: Upgrade, close\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nOrigin: https://evil.example\r\n\r\n",
        )
        .await;
        assert_eq!(status_code_of(&bad_origin), 403);

        let dup_origin = send_raw_http(
            addr,
            "GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: Upgrade, close\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nOrigin: http://localhost:5173\r\nOrigin: https://evil.example\r\n\r\n",
        )
        .await;
        assert_eq!(status_code_of(&dup_origin), 403);

        let missing_auth = send_raw_http(
            addr,
            "GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: Upgrade, close\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nOrigin: http://localhost:5173\r\n\r\n",
        )
        .await;
        assert_eq!(status_code_of(&missing_auth), 401);
    }

    #[tokio::test]
    async fn brute_force_auth_failures_trigger_429() {
        let addr = spawn_test_server(test_state(Some(TEST_TOKEN), vec![], 2)).await;

        for _ in 0..MAX_AUTH_FAILURES {
            let resp = send_raw_http(
                addr,
                "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Luar-Token: wrong-token\r\nConnection: close\r\n\r\n",
            )
            .await;
            assert_eq!(status_code_of(&resp), 401);
        }

        let blocked = send_raw_http(
            addr,
            &format!(
                "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Luar-Token: {TEST_TOKEN}\r\nConnection: close\r\n\r\n"
            ),
        )
        .await;
        assert_eq!(status_code_of(&blocked), 429);
    }
}
