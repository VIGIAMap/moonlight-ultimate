use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::{Duration, Instant};

use bytes::Bytes;
use openh264::encoder::Encoder;
use openh264::formats::YUVSlices;
use tokio::sync::{mpsc, Mutex};
use tracing::{debug, info, warn};
use webrtc::api::interceptor_registry::register_default_interceptors;
use webrtc::api::media_engine::{MediaEngine, MIME_TYPE_H264};
use webrtc::api::APIBuilder;
use webrtc::data_channel::data_channel_message::DataChannelMessage;
use webrtc::data_channel::RTCDataChannel;
use webrtc::ice_transport::ice_candidate::RTCIceCandidateInit;
use webrtc::interceptor::registry::Registry;
use webrtc::media::Sample;
use webrtc::peer_connection::configuration::RTCConfiguration;
use webrtc::peer_connection::peer_connection_state::RTCPeerConnectionState;
use webrtc::peer_connection::sdp::session_description::RTCSessionDescription;
use webrtc::peer_connection::RTCPeerConnection;
use webrtc::rtp_transceiver::rtp_codec::RTCRtpCodecCapability;
use webrtc::track::track_local::track_local_static_sample::TrackLocalStaticSample;
use webrtc::track::track_local::TrackLocal;

use crate::capture::{capture_frame, even_dim, rgb_to_yuv420};
use crate::protocol::{IceCandidatePayload, InputEvent, SignalMessage};

#[derive(Clone)]
pub struct SessionConfig {
    pub width: u32,
    pub height: u32,
    pub fps: u32,
    pub force_test_pattern: bool,
}

pub struct RtcSession {
    pub pc: Arc<RTCPeerConnection>,
    stop_flag: Arc<AtomicBool>,
    pending_candidates: Arc<Mutex<Vec<IceCandidatePayload>>>,
    remote_set: Arc<AtomicBool>,
    input_count: Arc<AtomicUsize>,
}

impl RtcSession {
    pub async fn create(
        cfg: SessionConfig,
        signal_tx: mpsc::UnboundedSender<SignalMessage>,
    ) -> Result<Self, String> {
        let mut media_engine = MediaEngine::default();
        media_engine
            .register_default_codecs()
            .map_err(|e| format!("register_default_codecs failed: {e}"))?;

        let mut registry = Registry::new();
        registry = register_default_interceptors(registry, &mut media_engine)
            .map_err(|e| format!("register_default_interceptors failed: {e}"))?;

        let api = APIBuilder::new()
            .with_media_engine(media_engine)
            .with_interceptor_registry(registry)
            .build();

        let pc = Arc::new(
            api.new_peer_connection(RTCConfiguration::default())
                .await
                .map_err(|e| format!("new_peer_connection failed: {e}"))?,
        );

        let video_track = Arc::new(TrackLocalStaticSample::new(
            RTCRtpCodecCapability {
                mime_type: MIME_TYPE_H264.to_owned(),
                clock_rate: 90000,
                channels: 0,
                sdp_fmtp_line:
                    "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f"
                        .to_owned(),
                rtcp_feedback: vec![],
            },
            "video".to_owned(),
            "luar-play".to_owned(),
        ));

        let rtp_sender = pc
            .add_track(Arc::clone(&video_track) as Arc<dyn TrackLocal + Send + Sync>)
            .await
            .map_err(|e| format!("add_track failed: {e}"))?;

        // Drain incoming RTCP feedback so the sender stays healthy.
        tokio::spawn(async move {
            let mut rtcp_buf = vec![0u8; 1500];
            while rtp_sender.read(&mut rtcp_buf).await.is_ok() {}
        });

        let stop_flag = Arc::new(AtomicBool::new(false));
        let input_count = Arc::new(AtomicUsize::new(0));

        // Relay local ICE candidates to the browser over WebSocket.
        let tx_ice = signal_tx.clone();
        pc.on_ice_candidate(Box::new(move |cand| {
            let tx_ice = tx_ice.clone();
            Box::pin(async move {
                if let Some(c) = cand {
                    if let Ok(json) = c.to_json() {
                        let _ = tx_ice.send(SignalMessage::Candidate {
                            candidate: IceCandidatePayload {
                                candidate: json.candidate,
                                sdp_mid: json.sdp_mid,
                                sdp_mline_index: json.sdp_mline_index,
                            },
                        });
                    }
                }
            })
        }));

        // Stop capture/encoding cleanly if the peer disconnects.
        let stop_state = Arc::clone(&stop_flag);
        pc.on_peer_connection_state_change(Box::new(move |state: RTCPeerConnectionState| {
            info!("WebRTC peer state: {state}");
            if matches!(
                state,
                RTCPeerConnectionState::Failed
                    | RTCPeerConnectionState::Closed
                    | RTCPeerConnectionState::Disconnected
            ) {
                stop_state.store(true, Ordering::Relaxed);
            }
            Box::pin(async {})
        }));

        // Handle browser input DataChannel (`luar-input`).
        let dc_counter = Arc::clone(&input_count);
        pc.on_data_channel(Box::new(move |dc: Arc<RTCDataChannel>| {
            let label = dc.label().to_owned();
            info!("DataChannel opened: {label}");
            let dc_for_msg = Arc::clone(&dc);
            let counter = Arc::clone(&dc_counter);
            dc.on_message(Box::new(move |msg: DataChannelMessage| {
                let dc_reply = Arc::clone(&dc_for_msg);
                let counter = Arc::clone(&counter);
                Box::pin(async move {
                    if let Ok(text) = std::str::from_utf8(&msg.data) {
                        if let Ok(ev) = serde_json::from_str::<InputEvent>(text) {
                            match ev {
                                InputEvent::Ping { ts } => {
                                    let pong = serde_json::to_string(&InputEvent::Pong { ts })
                                        .unwrap_or_default();
                                    let _ = dc_reply.send_text(pong).await;
                                }
                                other => {
                                    let n = counter.fetch_add(1, Ordering::Relaxed) + 1;
                                    if n == 1 || n % 120 == 0 {
                                        debug!("luar-input received #{n}: {other:?}");
                                    }
                                }
                            }
                        }
                    }
                })
            }));
            Box::pin(async {})
        }));

        // Start H.264 encoder thread + async WebRTC sample writer.
        spawn_video_pipeline(video_track, cfg, Arc::clone(&stop_flag));

        Ok(Self {
            pc,
            stop_flag,
            pending_candidates: Arc::new(Mutex::new(Vec::new())),
            remote_set: Arc::new(AtomicBool::new(false)),
            input_count,
        })
    }

    pub async fn handle_offer(&self, sdp: String) -> Result<String, String> {
        let offer = RTCSessionDescription::offer(sdp)
            .map_err(|e| format!("invalid offer SDP: {e}"))?;
        self.pc
            .set_remote_description(offer)
            .await
            .map_err(|e| format!("set_remote_description failed: {e}"))?;
        self.remote_set.store(true, Ordering::Release);

        // Flush any ICE candidates received before the offer finished applying.
        let buffered = {
            let mut lock = self.pending_candidates.lock().await;
            std::mem::take(&mut *lock)
        };
        for cand in buffered {
            self.apply_candidate_now(cand).await;
        }

        let answer = self
            .pc
            .create_answer(None)
            .await
            .map_err(|e| format!("create_answer failed: {e}"))?;
        let answer_sdp = answer.sdp.clone();
        self.pc
            .set_local_description(answer)
            .await
            .map_err(|e| format!("set_local_description failed: {e}"))?;
        Ok(answer_sdp)
    }

    pub async fn add_remote_candidate(&self, cand: IceCandidatePayload) {
        if !self.remote_set.load(Ordering::Acquire) {
            self.pending_candidates.lock().await.push(cand);
            return;
        }
        self.apply_candidate_now(cand).await;
    }

    async fn apply_candidate_now(&self, cand: IceCandidatePayload) {
        if cand.candidate.trim().is_empty() {
            return;
        }
        let init = RTCIceCandidateInit {
            candidate: cand.candidate,
            sdp_mid: cand.sdp_mid,
            sdp_mline_index: cand.sdp_mline_index,
            username_fragment: None,
        };
        if let Err(e) = self.pc.add_ice_candidate(init).await {
            warn!("add_ice_candidate ignored: {e}");
        }
    }

    pub async fn close(&self) {
        self.stop_flag.store(true, Ordering::Relaxed);
        let inputs = self.input_count.load(Ordering::Relaxed);
        info!("Closing WebRTC session (input events processed: {inputs})");
        let _ = self.pc.close().await;
    }
}

fn spawn_video_pipeline(
    video_track: Arc<TrackLocalStaticSample>,
    cfg: SessionConfig,
    stop_flag: Arc<AtomicBool>,
) {
    let w = even_dim(cfg.width);
    let h = even_dim(cfg.height);
    let fps = cfg.fps.clamp(5, 60);
    let frame_duration = Duration::from_secs_f64(1.0 / (fps as f64));
    let (frame_tx, mut frame_rx) = mpsc::channel::<Bytes>(2);

    // Software H.264 encoder thread (OpenH264, Annex-B output)
    std::thread::spawn(move || {
        let mut encoder = match Encoder::new() {
            Ok(enc) => enc,
            Err(e) => {
                warn!("Failed to initialize OpenH264 encoder: {e}");
                return;
            }
        };

        let mut frame_idx: u64 = 0;
        let y_len = w * h;
        let uv_len = (w / 2) * (h / 2);

        while !stop_flag.load(Ordering::Relaxed) {
            let started = Instant::now();
            let (frame, _src) = capture_frame(w, h, frame_idx, cfg.force_test_pattern);
            let yuv = rgb_to_yuv420(&frame.rgb, w, h);

            if frame_idx == 0 || frame_idx % (fps as u64 * 2) == 0 {
                encoder.force_intra_frame();
            }

            let yuv_slices = YUVSlices::new(
                (
                    &yuv[..y_len],
                    &yuv[y_len..y_len + uv_len],
                    &yuv[y_len + uv_len..],
                ),
                (w, h),
                (w, w / 2, w / 2),
            );

            match encoder.encode(&yuv_slices) {
                Ok(bitstream) => {
                    let bytes = bitstream.to_vec();
                    if !bytes.is_empty() {
                        let _ = frame_tx.try_send(Bytes::from(bytes));
                    }
                }
                Err(e) => {
                    warn!("OpenH264 encode error on frame {frame_idx}: {e}");
                }
            }

            frame_idx += 1;
            let elapsed = started.elapsed();
            if elapsed < frame_duration {
                std::thread::sleep(frame_duration - elapsed);
            }
        }
    });

    // Async WebRTC RTP sample writer
    tokio::spawn(async move {
        while let Some(data) = frame_rx.recv().await {
            if let Err(e) = video_track
                .write_sample(&Sample {
                    data,
                    duration: frame_duration,
                    ..Default::default()
                })
                .await
            {
                debug!("Video track write ended: {e}");
                break;
            }
        }
    });
}
