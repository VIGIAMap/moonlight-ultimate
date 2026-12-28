export interface ParsedInvite {
  valid: boolean;
  lanIp: string;
  tailscaleIp: string;
  port: number;
  token: string;
  hostName: string;
  error: string;
}

const TOKEN_RE = /^[A-Fa-f0-9]{16,64}$/;
const IPV4_RE = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/;
const IPV6_RE = /^[0-9A-Fa-f:]{2,45}$/;

export function isValidIpLiteral(value: string): boolean {
  if (!value) return false;
  const candidate =
    value.startsWith("[") && value.endsWith("]") && value.length > 2
      ? value.slice(1, -1)
      : value;
  const v4 = IPV4_RE.exec(candidate);
  if (v4) {
    return v4.slice(1).every((part) => {
      const n = Number(part);
      return Number.isInteger(n) && n >= 0 && n <= 255;
    });
  }
  return candidate.includes(":") && IPV6_RE.test(candidate) && !candidate.includes(":::");
}

export function sanitizeDeviceName(raw: string, fallback = "PC Host"): string {
  const cleaned = raw
    .split("")
    .filter((ch) => {
      const code = ch.charCodeAt(0);
      return code >= 0x20 && code !== 0x7f;
    })
    .join("")
    .trim()
    .slice(0, 48);
  return cleaned || fallback;
}

export function parseInvite(rawInput: string): ParsedInvite {
  const empty: ParsedInvite = {
    valid: false,
    lanIp: "",
    tailscaleIp: "",
    port: 0,
    token: "",
    hostName: "",
    error: "",
  };

  const trimmed = (rawInput || "").trim();
  if (!trimmed.toLowerCase().startsWith("luar://pair")) {
    return { ...empty, error: "O convite deve começar por luar://pair?…" };
  }

  let parsed: URL;
  try {
    parsed = new URL(trimmed);
  } catch {
    return { ...empty, error: "Sintaxe de convite inválida." };
  }

  if (parsed.protocol !== "luar:" || parsed.hostname.toLowerCase() !== "pair") {
    return { ...empty, error: "O convite deve começar por luar://pair?…" };
  }

  const token = (parsed.searchParams.get("token") || "").trim();
  if (!TOKEN_RE.test(token)) {
    return { ...empty, error: "Token de segurança inválido." };
  }

  const port = Number(parsed.searchParams.get("port"));
  if (!Number.isInteger(port) || port < 1 || port > 65535) {
    return { ...empty, error: "Porta de convite inválida." };
  }

  const lan = (parsed.searchParams.get("lan") || "").trim();
  const ts = (parsed.searchParams.get("ts") || "").trim();
  const lanOk = isValidIpLiteral(lan);
  const tsOk = isValidIpLiteral(ts);
  if (!lanOk && !tsOk) {
    return { ...empty, error: "O convite não contém nenhum IP válido." };
  }

  return {
    valid: true,
    lanIp: lanOk ? lan : "",
    tailscaleIp: tsOk ? ts : "",
    port,
    token: token.toLowerCase(),
    hostName: sanitizeDeviceName(parsed.searchParams.get("name") || ""),
    error: "",
  };
}
