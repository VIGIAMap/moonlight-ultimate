use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::{Duration, Instant};

use bytes::Bytes;
use openh264::encoder::Encoder;
use openh264::formats::YUVSlices;
use tokio::sync::{mpsc, Mutex};
use tracing::{debug, info, warn};
use webrtc::api::interceptor_registry::register_default_interceptors;
use webrtc::api::media_engine::{MediaEngine, MIME_TYPE_H264, MIME_TYPE_OPUS};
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
use webrtc::rtp_transceiver::rtp_codec::{
    RTCRtpCodecCapability, RTCRtpCodecParameters, RTPCodecType,
};
use webrtc::rtp_transceiver::RTCPFeedback;
use webrtc::track::track_local::track_local_static_sample::TrackLocalStaticSample;
use webrtc::track::track_local::TrackLocal;

use crate::capture::{capture_frame, even_dim, mean_luma, rgb_to_yuv420};
use crate::protocol::{IceCandidatePayload, InputEvent, SignalMessage};

const MAX_OFFER_SDP_BYTES: usize = 32 * 1024;
const MAX_CANDIDATE_BYTES: usize = 2048;
const MAX_PENDING_CANDIDATES: usize = 64;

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

fn register_h264_only_codecs(media_engine: &mut MediaEngine) -> Result<(), String> {
    let video_rtcp_feedback = vec![
        RTCPFeedback {
            typ: "nack".to_owned(),
            parameter: "".to_owned(),
        },
        RTCPFeedback {
            typ: "nack".to_owned(),
            parameter: "pli".to_owned(),
        },
        RTCPFeedback {
            typ: "ccm".to_owned(),
            parameter: "fir".to_owned(),
        },
    ];

    // Register H.264 ONLY as video codec so the browser NEVER picks VP8/VP9/AV1
    // while OpenH264 emits H.264 Annex-B samples.
    media_engine
        .register_codec(
            RTCRtpCodecParameters {
                capability: RTCRtpCodecCapability {
                    mime_type: MIME_TYPE_H264.to_owned(),
                    clock_rate: 90000,
                    channels: 0,
                    sdp_fmtp_line:
                        "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f"
                            .to_owned(),
                    rtcp_feedback: video_rtcp_feedback.clone(),
                },
                payload_type: 102,
                ..Default::default()
            },
            RTPCodecType::Video,
        )
        .map_err(|e| format!("register H264 42e01f failed: {e}"))?;

    media_engine
        .register_codec(
            RTCRtpCodecParameters {
                capability: RTCRtpCodecCapability {
                    mime_type: MIME_TYPE_H264.to_owned(),
                    clock_rate: 90000,
                    channels: 0,
                    sdp_fmtp_line:
                        "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42001f"
                            .to_owned(),
                    rtcp_feedback: video_rtcp_feedback,
                },
                payload_type: 104,
                ..Default::default()
            },
            RTPCodecType::Video,
        )
        .map_err(|e| format!("register H264 42001f failed: {e}"))?;

    // Opus audio codec placeholder so recvonly audio transceivers negotiate cleanly.
    media_engine
        .register_codec(
            RTCRtpCodecParameters {
                capability: RTCRtpCodecCapability {
                    mime_type: MIME_TYPE_OPUS.to_owned(),
                    clock_rate: 48000,
                    channels: 2,
                    sdp_fmtp_line: "minptime=10;useinbandfec=1".to_owned(),
                    rtcp_feedback: vec![],
                },
                payload_type: 111,
                ..Default::default()
            },
            RTPCodecType::Audio,
        )
        .map_err(|e| format!("register Opus failed: {e}"))?;

    Ok(())
}

impl RtcSession {
    pub async fn create(
        cfg: SessionConfig,
        signal_tx: mpsc::UnboundedSender<SignalMessage>,
    ) -> Result<Self, String> {
        let mut media_engine = MediaEngine::default();
        register_h264_only_codecs(&mut media_engine)?;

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

        let stop_flag = Arc::new(AtomicBool::new(false));
        let force_intra = Arc::new(AtomicBool::new(true));
        let input_count = Arc::new(AtomicUsize::new(0));

        // Drain incoming RTCP feedback (PLI/FIR/RR) and trigger an immediate IDR keyframe.
        let rtcp_force_intra = Arc::clone(&force_intra);
        tokio::spawn(async move {
            let mut rtcp_buf = vec![0u8; 1500];
            while let Ok((_n, _attr)) = rtp_sender.read(&mut rtcp_buf).await {
                rtcp_force_intra.store(true, Ordering::Relaxed);
            }
        });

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

        // Trigger immediate IDR on Connected; stop capture cleanly on disconnect/close.
        let stop_state = Arc::clone(&stop_flag);
        let state_force_intra = Arc::clone(&force_intra);
        pc.on_peer_connection_state_change(Box::new(move |state: RTCPeerConnectionState| {
            info!("WebRTC peer state: {state}");
            if state == RTCPeerConnectionState::Connected {
                state_force_intra.store(true, Ordering::Relaxed);
            } else if matches!(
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
                                    let _ = other;
                                    let n = counter.fetch_add(1, Ordering::Relaxed) + 1;
                                    if n == 1 || n % 120 == 0 {
                                        debug!("luar-input event #{n} processed");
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
        spawn_video_pipeline(video_track, cfg, Arc::clone(&stop_flag), force_intra);

        Ok(Self {
            pc,
            stop_flag,
            pending_candidates: Arc::new(Mutex::new(Vec::new())),
            remote_set: Arc::new(AtomicBool::new(false)),
            input_count,
        })
    }

    pub async fn handle_offer(&self, sdp: String) -> Result<String, String> {
        if sdp.len() > MAX_OFFER_SDP_BYTES {
            return Err("offer SDP exceeds maximum allowed size".to_string());
        }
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
        if cand.candidate.len() > MAX_CANDIDATE_BYTES {
            warn!("Ignored oversized ICE candidate");
            return;
        }
        if !self.remote_set.load(Ordering::Acquire) {
            let mut lock = self.pending_candidates.lock().await;
            if lock.len() < MAX_PENDING_CANDIDATES {
                lock.push(cand);
            } else {
                warn!("Ignored ICE candidate: pending queue limit reached");
            }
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
    force_intra: Arc<AtomicBool>,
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
            let (frame, src) = capture_frame(w, h, frame_idx, cfg.force_test_pattern);
            let luma = if frame_idx == 0 || frame_idx == fps as u64 {
                mean_luma(&frame.rgb)
            } else {
                0
            };
            let yuv = rgb_to_yuv420(&frame.rgb, w, h);

            if force_intra.swap(false, Ordering::Relaxed)
                || frame_idx == 0
                || frame_idx % (fps as u64) == 0
            {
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
                    if frame_idx == 0 || frame_idx == fps as u64 {
                        info!(
                            "Video frame #{frame_idx} encoded: source={src}, mean_luma={luma}, h264_bytes={}",
                            bytes.len()
                        );
                    }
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
        let mut logged_first = false;
        while let Some(data) = frame_rx.recv().await {
            let len = data.len();
            match video_track
                .write_sample(&Sample {
                    data,
                    duration: frame_duration,
                    ..Default::default()
                })
                .await
            {
                Ok(()) => {
                    if !logged_first {
                        info!("First H.264 sample written to WebRTC track ({len} bytes)");
                        logged_first = true;
                    }
                }
                Err(e) => {
                    warn!("Video track write_sample ended: {e}");
                    break;
                }
            }
        }
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::capture::generate_test_card_rgb;

    #[test]
    fn openh264_encodes_annex_b_keyframe() {
        let w = 64usize;
        let h = 48usize;
        let frame = generate_test_card_rgb(w, h, 0);
        let yuv = rgb_to_yuv420(&frame.rgb, w, h);
        let y_len = w * h;
        let uv_len = (w / 2) * (h / 2);

        let mut encoder = Encoder::new().expect("OpenH264 Encoder::new");
        encoder.force_intra_frame();
        let slices = YUVSlices::new(
            (
                &yuv[..y_len],
                &yuv[y_len..y_len + uv_len],
                &yuv[y_len + uv_len..],
            ),
            (w, h),
            (w, w / 2, w / 2),
        );
        let bs = encoder.encode(&slices).expect("OpenH264 encode");
        let bytes = bs.to_vec();
        assert!(!bytes.is_empty(), "encoded H.264 bitstream must not be empty");
        let has_start_code = bytes.windows(4).any(|win| win == [0, 0, 0, 1])
            || bytes.windows(3).any(|win| win == [0, 0, 1]);
        assert!(has_start_code, "encoded H.264 must contain Annex-B start code");
    }

    #[tokio::test]
    async fn handle_offer_rejects_oversized_sdp_and_caps_pending_candidates() {
        let (tx, _rx) = mpsc::unbounded_channel();
        let cfg = SessionConfig {
            width: 64,
            height: 48,
            fps: 15,
            force_test_pattern: true,
        };
        let session = RtcSession::create(cfg, tx).await.expect("RtcSession::create");

        let huge_sdp = "v=0\r\n".repeat((MAX_OFFER_SDP_BYTES / 6) + 10);
        let err = session
            .handle_offer(huge_sdp)
            .await
            .expect_err("oversized SDP must be rejected");
        assert!(err.contains("maximum allowed size"));

        let oversized_cand = IceCandidatePayload {
            candidate: "a".repeat(MAX_CANDIDATE_BYTES + 1),
            sdp_mid: Some("0".to_string()),
            sdp_mline_index: Some(0),
        };
        session.add_remote_candidate(oversized_cand).await;
        assert_eq!(session.pending_candidates.lock().await.len(), 0);

        for i in 0..(MAX_PENDING_CANDIDATES + 10) {
            session
                .add_remote_candidate(IceCandidatePayload {
                    candidate: format!("candidate:{i} 1 udp 2130706431 127.0.0.1 50000 typ host"),
                    sdp_mid: Some("0".to_string()),
                    sdp_mline_index: Some(0),
                })
                .await;
        }
        assert_eq!(
            session.pending_candidates.lock().await.len(),
            MAX_PENDING_CANDIDATES
        );
        session.close().await;
    }
}
