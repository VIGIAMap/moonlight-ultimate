export type WebRtcState = "idle" | "connecting" | "connected" | "error";

export interface WebRtcCallbacks {
  onState: (state: WebRtcState, message: string) => void;
  onStream: (stream: MediaStream) => void;
}

/**
 * Browser-side WebRTC + DataChannel client scaffold for the upcoming
 * Phase 3 `webrtc-bridge` sidecar on Luar Play Desktop Hosts.
 */
export class LuarWebRtcClient {
  private pc: RTCPeerConnection | null = null;
  private ws: WebSocket | null = null;
  private inputChannel: RTCDataChannel | null = null;

  connect(signalingUrl: string, cb: WebRtcCallbacks): void {
    this.disconnect();
    const trimmed = signalingUrl.trim();
    if (!trimmed.startsWith("ws://") && !trimmed.startsWith("wss://")) {
      cb.onState("error", "O endereço de sinalização deve começar por ws:// ou wss://");
      return;
    }

    cb.onState("connecting", `A ligar à bridge WebRTC (${trimmed})…`);
    const pc = new RTCPeerConnection({ iceServers: [] });
    this.pc = pc;

    pc.ontrack = (event) => {
      const [stream] = event.streams;
      if (stream) cb.onStream(stream);
    };

    pc.onconnectionstatechange = () => {
      if (pc.connectionState === "connected") {
        cb.onState("connected", "Ligado via WebRTC (baixa latência).");
      } else if (pc.connectionState === "failed" || pc.connectionState === "disconnected") {
        cb.onState("error", `Ligação WebRTC: ${pc.connectionState}`);
      }
    };

    this.inputChannel = pc.createDataChannel("luar-input", { ordered: false, maxRetransmits: 0 });

    const ws = new WebSocket(trimmed);
    this.ws = ws;

    ws.onmessage = async (event) => {
      try {
        const msg = JSON.parse(String(event.data));
        if (msg.type === "answer" && msg.sdp) {
          await pc.setRemoteDescription({ type: "answer", sdp: msg.sdp });
        } else if (msg.type === "candidate" && msg.candidate) {
          await pc.addIceCandidate(msg.candidate);
        }
      } catch {
        cb.onState("error", "Mensagem de sinalização inválida.");
      }
    };

    ws.onopen = async () => {
      pc.addTransceiver("video", { direction: "recvonly" });
      pc.addTransceiver("audio", { direction: "recvonly" });
      const offer = await pc.createOffer();
      await pc.setLocalDescription(offer);
      ws.send(JSON.stringify({ type: "offer", sdp: offer.sdp }));
    };

    ws.onerror = () => {
      cb.onState(
        "error",
        "Bridge WebRTC offline neste endereço (Fase 3). Use o Luar Play Desktop ou Android para streaming direto hoje.",
      );
    };
  }

  sendInput(payload: Record<string, unknown>): void {
    if (this.inputChannel && this.inputChannel.readyState === "open") {
      this.inputChannel.send(JSON.stringify(payload));
    }
  }

  disconnect(): void {
    this.inputChannel?.close();
    this.inputChannel = null;
    this.ws?.close();
    this.ws = null;
    this.pc?.close();
    this.pc = null;
  }
}
