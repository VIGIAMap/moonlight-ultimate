export type WebRtcState = "idle" | "connecting" | "connected" | "error";

export interface WebRtcInfo {
  version: string;
  videoSource: string;
  width: number;
  height: number;
  fps: number;
}

export interface WebRtcStats {
  fps: number;
  bitrateKbps: number;
  rttMs: number | null;
  packetsLost: number;
  codec: string;
  dataChannelOpen: boolean;
  dcRttMs: number | null;
}

export interface WebRtcCallbacks {
  onState: (state: WebRtcState, message: string) => void;
  onStream: (stream: MediaStream) => void;
  onInfo?: (info: WebRtcInfo) => void;
  onStats?: (stats: WebRtcStats) => void;
}

export { defaultSignalingUrl } from "./signaling.ts";

/**
 * Browser-side WebRTC + trickle-ICE + DataChannel client for the
 * Luar Play `luar-webrtc-bridge` sidecar (Phase 3.2).
 */
export class LuarWebRtcClient {
  private pc: RTCPeerConnection | null = null;
  private ws: WebSocket | null = null;
  private inputChannel: RTCDataChannel | null = null;
  private statsTimer: number | null = null;
  private prevBytes = 0;
  private prevStatsAt = 0;
  private dcOpen = false;
  private dcRttMs: number | null = null;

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
    this.prevBytes = 0;
    this.prevStatsAt = 0;
    this.dcOpen = false;
    this.dcRttMs = null;

    pc.ontrack = (event) => {
      const [stream] = event.streams;
      if (stream) {
        cb.onStream(stream);
      } else {
        const fallback = new MediaStream([event.track]);
        cb.onStream(fallback);
      }
    };

    pc.onicecandidate = (event) => {
      if (event.candidate && ws.readyState === WebSocket.OPEN) {
        ws.send(
          JSON.stringify({
            type: "candidate",
            candidate: event.candidate.toJSON(),
          }),
        );
      }
    };

    pc.onconnectionstatechange = () => {
      if (pc.connectionState === "connected") {
        cb.onState("connected", "Ligado via WebRTC (baixa latência).");
      } else if (pc.connectionState === "failed" || pc.connectionState === "disconnected") {
        cb.onState("error", `Ligação WebRTC: ${pc.connectionState}`);
      }
    };

    const dc = pc.createDataChannel("luar-input", { ordered: false, maxRetransmits: 0 });
    this.inputChannel = dc;
    dc.onopen = () => {
      this.dcOpen = true;
      this.sendPing();
    };
    dc.onclose = () => {
      this.dcOpen = false;
    };
    dc.onmessage = (event) => {
      try {
        const msg = JSON.parse(String(event.data));
        if (msg.kind === "pong" && typeof msg.ts === "number") {
          this.dcRttMs = Math.max(0, Math.round(performance.now() - msg.ts));
        }
      } catch {
        // Ignore malformed DataChannel packets
      }
    };

    const ws = new WebSocket(trimmed);
    this.ws = ws;

    ws.onmessage = async (event) => {
      try {
        const msg = JSON.parse(String(event.data));
        if (msg.type === "answer" && msg.sdp) {
          await pc.setRemoteDescription({ type: "answer", sdp: msg.sdp });
        } else if (msg.type === "candidate" && msg.candidate) {
          await pc.addIceCandidate(msg.candidate);
        } else if (msg.type === "info") {
          cb.onInfo?.({
            version: String(msg.version ?? ""),
            videoSource: String(msg.video_source ?? "unknown"),
            width: Number(msg.width ?? 0),
            height: Number(msg.height ?? 0),
            fps: Number(msg.fps ?? 0),
          });
        } else if (msg.type === "error") {
          cb.onState("error", String(msg.message ?? "Erro na bridge WebRTC."));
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
      this.startStatsLoop(pc, cb);
    };

    ws.onerror = () => {
      cb.onState(
        "error",
        "Bridge WebRTC offline neste endereço. Inicie luar-webrtc-bridge ou use o Luar Play Desktop/Android.",
      );
    };
  }

  private sendPing(): void {
    if (this.inputChannel && this.inputChannel.readyState === "open") {
      this.inputChannel.send(JSON.stringify({ kind: "ping", ts: Math.round(performance.now()) }));
    }
  }

  private startStatsLoop(pc: RTCPeerConnection, cb: WebRtcCallbacks): void {
    if (this.statsTimer !== null) {
      window.clearInterval(this.statsTimer);
    }
    this.statsTimer = window.setInterval(async () => {
      if (this.pc !== pc) return;
      this.sendPing();
      if (!cb.onStats) return;

      try {
        const report = await pc.getStats();
        let fps = 0;
        let bytesReceived = 0;
        let packetsLost = 0;
        let codecId = "";
        let codec = "—";
        let rttMs: number | null = null;
        const codecs = new Map<string, string>();

        report.forEach((stat) => {
          if (stat.type === "codec" && stat.mimeType) {
            codecs.set(stat.id, String(stat.mimeType).replace("video/", ""));
          } else if (stat.type === "inbound-rtp" && stat.kind === "video") {
            fps = Math.round(Number(stat.framesPerSecond ?? 0));
            bytesReceived = Number(stat.bytesReceived ?? 0);
            packetsLost = Number(stat.packetsLost ?? 0);
            codecId = String(stat.codecId ?? "");
          } else if (stat.type === "candidate-pair" && stat.state === "succeeded" && stat.nominated) {
            if (typeof stat.currentRoundTripTime === "number") {
              rttMs = Math.round(stat.currentRoundTripTime * 1000);
            }
          }
        });

        if (codecId && codecs.has(codecId)) {
          codec = codecs.get(codecId)!;
        }

        const now = performance.now();
        let bitrateKbps = 0;
        if (this.prevStatsAt > 0 && now > this.prevStatsAt && bytesReceived >= this.prevBytes) {
          const dtSec = (now - this.prevStatsAt) / 1000;
          bitrateKbps = Math.round(((bytesReceived - this.prevBytes) * 8) / 1000 / dtSec);
        }
        this.prevBytes = bytesReceived;
        this.prevStatsAt = now;

        cb.onStats({
          fps,
          bitrateKbps,
          rttMs,
          packetsLost,
          codec,
          dataChannelOpen: this.dcOpen,
          dcRttMs: this.dcRttMs,
        });
      } catch {
        // Ignore transient getStats failures during teardown
      }
    }, 1000);
  }

  sendInput(payload: Record<string, unknown>): void {
    if (this.inputChannel && this.inputChannel.readyState === "open") {
      this.inputChannel.send(JSON.stringify(payload));
    }
  }

  disconnect(): void {
    if (this.statsTimer !== null) {
      window.clearInterval(this.statsTimer);
      this.statsTimer = null;
    }
    this.dcOpen = false;
    this.dcRttMs = null;
    this.inputChannel?.close();
    this.inputChannel = null;
    this.ws?.close();
    this.ws = null;
    this.pc?.close();
    this.pc = null;
  }
}
