use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct IceCandidatePayload {
    pub candidate: String,
    #[serde(rename = "sdpMid", skip_serializing_if = "Option::is_none")]
    pub sdp_mid: Option<String>,
    #[serde(rename = "sdpMLineIndex", skip_serializing_if = "Option::is_none")]
    pub sdp_mline_index: Option<u16>,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(tag = "type", rename_all = "lowercase")]
pub enum SignalMessage {
    Offer {
        sdp: String,
    },
    Answer {
        sdp: String,
    },
    Candidate {
        candidate: IceCandidatePayload,
    },
    Info {
        version: String,
        video_source: String,
        width: u32,
        height: u32,
        fps: u32,
    },
    Error {
        message: String,
    },
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "lowercase")]
pub enum InputEvent {
    Ping {
        ts: u64,
    },
    Pong {
        ts: u64,
    },
    MouseMove {
        #[serde(default)]
        dx: f64,
        #[serde(default)]
        dy: f64,
        #[serde(default)]
        x: f64,
        #[serde(default)]
        y: f64,
    },
    MouseButton {
        button: u8,
        down: bool,
    },
    Key {
        code: String,
        down: bool,
    },
    Gamepad {
        index: u32,
        #[serde(default)]
        buttons: Vec<u32>,
        #[serde(default)]
        axes: Vec<f64>,
    },
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn signal_offer_round_trip() {
        let msg = SignalMessage::Offer {
            sdp: "v=0\r\n".to_string(),
        };
        let json = serde_json::to_string(&msg).expect("serialize offer");
        assert!(json.contains("\"type\":\"offer\""));
        let decoded: SignalMessage = serde_json::from_str(&json).expect("deserialize offer");
        assert_eq!(msg, decoded);
    }

    #[test]
    fn signal_candidate_round_trip() {
        let msg = SignalMessage::Candidate {
            candidate: IceCandidatePayload {
                candidate: "candidate:1 1 udp 2130706431 127.0.0.1 50000 typ host".to_string(),
                sdp_mid: Some("0".to_string()),
                sdp_mline_index: Some(0),
            },
        };
        let json = serde_json::to_string(&msg).expect("serialize candidate");
        assert!(json.contains("\"sdpMid\":\"0\""));
        assert!(json.contains("\"sdpMLineIndex\":0"));
        let decoded: SignalMessage = serde_json::from_str(&json).expect("deserialize candidate");
        assert_eq!(msg, decoded);
    }

    #[test]
    fn input_events_round_trip() {
        let ping = InputEvent::Ping { ts: 123456 };
        let ping_json = serde_json::to_string(&ping).expect("serialize ping");
        assert_eq!(
            serde_json::from_str::<InputEvent>(&ping_json).expect("deserialize ping"),
            ping
        );

        let key = InputEvent::Key {
            code: "KeyW".to_string(),
            down: true,
        };
        let key_json = serde_json::to_string(&key).expect("serialize key");
        assert!(key_json.contains("\"kind\":\"key\""));
        assert_eq!(
            serde_json::from_str::<InputEvent>(&key_json).expect("deserialize key"),
            key
        );

        let pad = InputEvent::Gamepad {
            index: 0,
            buttons: vec![0, 1],
            axes: vec![0.25, -0.5],
        };
        let pad_json = serde_json::to_string(&pad).expect("serialize gamepad");
        assert_eq!(
            serde_json::from_str::<InputEvent>(&pad_json).expect("deserialize gamepad"),
            pad
        );
    }
}
