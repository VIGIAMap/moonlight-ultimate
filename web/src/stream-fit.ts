export type StreamTier = "ok" | "accent" | "warn";

export interface StreamFitResult {
  mbps: number;
  label: string;
  tier: StreamTier;
  percent: number;
}

export function evaluateStreamFit(bitrateKbps: number): StreamFitResult {
  const safeKbps = Number.isFinite(bitrateKbps) ? Math.max(1000, bitrateKbps) : 10000;
  const mbps = Math.round((safeKbps / 1000) * 10) / 10;
  const percent = Math.max(12, Math.min(100, Math.round((mbps / 60) * 100)));

  if (mbps <= 10) {
    return { mbps, label: "Leve · 4G / Wi-Fi", tier: "ok", percent };
  }
  if (mbps <= 30) {
    return { mbps, label: "Equilibrado · LAN / Tailscale", tier: "accent", percent };
  }
  return { mbps, label: "Ultra · LAN Cabo", tier: "warn", percent };
}
