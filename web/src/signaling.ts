export interface LocationLike {
  protocol: string;
  host: string;
  port?: string;
}

/**
 * Picks the default WebSocket signaling URL for the WebRTC bridge.
 * When the web client is served directly by `luar-webrtc-bridge` (e.g. port 48000),
 * it connects back to the same origin's `/ws` endpoint automatically.
 */
export function defaultSignalingUrl(loc?: LocationLike): string {
  if (!loc || !loc.host || loc.protocol === "file:") {
    return "ws://127.0.0.1:48000/ws";
  }
  const port = loc.port ?? "";
  if (port === "5173" || port === "4173") {
    return "ws://127.0.0.1:48000/ws";
  }
  const wsProto = loc.protocol === "https:" ? "wss:" : "ws:";
  return `${wsProto}//${loc.host}/ws`;
}
