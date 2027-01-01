import "./theme.css";
import "./shell.css";
import { parseInvite } from "./invite.ts";
import { evaluateStreamFit } from "./stream-fit.ts";
import { readConnectedGamepads } from "./gamepad.ts";
import {
  LuarWebRtcClient,
  defaultSignalingUrl,
  type WebRtcInfo,
  type WebRtcState,
  type WebRtcStats,
} from "./webrtc.ts";

type ThemeId = "sunset" | "luar" | "obsidian" | "ember" | "paper";
type ViewId = "connect" | "stream" | "themes" | "diagnostics";

const THEME_STORAGE_KEY = "luar-play-theme";
const THEMES: Array<{ id: ThemeId; name: string; desc: string; bg: string; surface: string; accent: string }> = [
  { id: "sunset", name: "Luar Sunset", desc: "Ameixa quente e pôr-do-sol âmbar", bg: "#120b0f", surface: "#21161c", accent: "#f5a64b" },
  { id: "luar", name: "Luar Cyan", desc: "Azul-marinho profundo e ciano", bg: "#0b1118", surface: "#12202e", accent: "#35d6e8" },
  { id: "obsidian", name: "Obsidian", desc: "Preto OLED de alto contraste", bg: "#0c0c0c", surface: "#1a1a1a", accent: "#e6edf3" },
  { id: "ember", name: "Ember", desc: "Roxo noturno com acento âmbar", bg: "#1b0d2a", surface: "#311847", accent: "#ffb64d" },
  { id: "paper", name: "Paper (Claro)", desc: "Visual claro e limpo para o dia", bg: "#f2f5f8", surface: "#e6ecf2", accent: "#0086a8" },
];

const app = document.querySelector<HTMLDivElement>("#app")!;
const rtc = new LuarWebRtcClient();

let activeView: ViewId = "connect";
let currentTheme: ThemeId = loadTheme();
let bitrateKbps = 15000;
let inviteInput = "";
let signalingUrl = defaultSignalingUrl(window.location);
let rtcState: WebRtcState = "idle";
let rtcMessage = "Pronto para ligar ao sidecar luar-webrtc-bridge (Fase 3.2).";
let rtcInfo: WebRtcInfo | null = null;
let rtcStats: WebRtcStats | null = null;
let activeStream: MediaStream | null = null;
let isMuted = true;
let diagCopied = false;
let gamepadTimer: number | null = null;

function loadTheme(): ThemeId {
  const saved = localStorage.getItem(THEME_STORAGE_KEY);
  if (saved === "luar" || saved === "obsidian" || saved === "ember" || saved === "paper") return saved;
  return "sunset";
}

function setTheme(id: ThemeId): void {
  currentTheme = id;
  document.documentElement.setAttribute("data-theme", id);
  localStorage.setItem(THEME_STORAGE_KEY, id);
  render();
}

function buildDiagnostics(): string {
  const pads = readConnectedGamepads();
  const fit = evaluateStreamFit(bitrateKbps);
  return [
    "Luar Play Web (Fase 3.2) — Diagnóstico",
    `Tema: ${currentTheme}`,
    `User-Agent: ${navigator.userAgent}`,
    `Sinalização padrão: ${signalingUrl}`,
    `WebRTC disponível: ${typeof RTCPeerConnection === "function" ? "sim" : "não"}`,
    `WebCodecs disponível: ${"VideoDecoder" in window ? "sim" : "não"}`,
    `Comandos detetados: ${pads.length}`,
    `Stream Fit: ${fit.mbps} Mbps (${fit.label})`,
    `Estado WebRTC: ${rtcState}`,
    rtcInfo ? `Bridge: v${rtcInfo.version} (${rtcInfo.videoSource}, ${rtcInfo.width}x${rtcInfo.height}@${rtcInfo.fps}fps)` : "Bridge: não ligada",
    rtcStats ? `Stats: ${rtcStats.fps} FPS | ${(rtcStats.bitrateKbps / 1000).toFixed(2)} Mbps | Codec ${rtcStats.codec} | DC ${rtcStats.dataChannelOpen ? "ON" : "OFF"}` : "Stats: —",
  ].join("\n");
}

function esc(value: string): string {
  return value
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
}

function updateStatsInPlace(): void {
  const el = document.querySelector<HTMLDivElement>("#rtcStats");
  if (!el || !rtcStats) return;
  const video = document.querySelector<HTMLVideoElement>("#rtcVideo");
  const decodedDims = video && video.videoWidth > 0 ? `${video.videoWidth}×${video.videoHeight}` : "—";
  const rttLabel = rtcStats.dcRttMs !== null ? `${rtcStats.dcRttMs} ms` : rtcStats.rttMs !== null ? `${rtcStats.rttMs} ms` : "—";
  const srcLabel = rtcInfo ? `${rtcInfo.videoSource} · ${rtcInfo.width}×${rtcInfo.height}` : "—";
  el.innerHTML = `
    <span class="badge ${rtcStats.fps > 0 ? "ok" : ""}">${rtcStats.fps} FPS</span>
    <span class="badge">${(rtcStats.bitrateKbps / 1000).toFixed(2)} Mbps</span>
    <span class="badge">RTT: ${rttLabel}</span>
    <span class="badge">Codec: ${esc(rtcStats.codec)}</span>
    <span class="badge">Vídeo: ${decodedDims}</span>
    <span class="badge ${rtcStats.dataChannelOpen ? "ok" : "warn"}">DataChannel: ${rtcStats.dataChannelOpen ? "ON" : "OFF"}</span>
    <span class="badge">${esc(srcLabel)}</span>
  `;
}

function startGamepadForwarding(): void {
  if (gamepadTimer !== null) return;
  gamepadTimer = window.setInterval(() => {
    if (rtcState !== "connected") return;
    const pads = readConnectedGamepads();
    for (const p of pads) {
      rtc.sendInput({
        kind: "gamepad",
        index: p.index,
        buttons: p.pressedButtons,
        axes: p.axes,
      });
    }
  }, 33);
}

function stopGamepadForwarding(): void {
  if (gamepadTimer !== null) {
    window.clearInterval(gamepadTimer);
    gamepadTimer = null;
  }
}

function renderConnectView(): string {
  const parsed = inviteInput.trim() ? parseInvite(inviteInput) : null;
  const fit = evaluateStreamFit(bitrateKbps);
  const fitColor = fit.tier === "ok" ? "var(--ok)" : fit.tier === "accent" ? "var(--accent)" : "var(--warn)";

  return `
    <h1 class="page-title">Bem-vindo ao Luar Play Web</h1>
    <p class="page-sub">Cliente leve no browser (TypeScript + Vite) com ponte WebRTC H.264 (<code>luar-webrtc-bridge</code>) e os mesmos 14 design tokens do Desktop.</p>

    <div class="grid">
      <section class="card">
        <h2 class="card-title">Entrar por Convite (luar://pair)</h2>
        <p style="color:var(--fg-muted);font-size:13px;margin:0 0 12px">
          Cole um código de convite gerado no <strong>Luar Play Desktop</strong> para validar os endereços LAN/Tailscale e a porta de ligação.
        </p>
        <input id="inviteField" class="input" placeholder="luar://pair?lan=192.168.1.23&port=47995&token=…" value="${esc(inviteInput)}" />
        ${
          parsed
            ? parsed.valid
              ? `<div style="margin-top:12px">
                  <span class="badge ok">Convite válido</span>
                  <div class="row"><span>Host</span><strong>${esc(parsed.hostName)}</strong></div>
                  <div class="row"><span>LAN</span><code>${esc(parsed.lanIp || "—")}</code></div>
                  <div class="row"><span>Tailscale</span><code>${esc(parsed.tailscaleIp || "—")}</code></div>
                  <div class="row"><span>Porta</span><code>${parsed.port}</code></div>
                  <div class="btn-row">
                    <a class="btn btn-primary" href="${esc(inviteInput.trim())}">Abrir no Luar Play App</a>
                  </div>
                </div>`
              : `<div style="margin-top:12px"><span class="badge danger">${esc(parsed.error)}</span></div>`
            : ""
        }
      </section>

      <section class="card">
        <h2 class="card-title">Stream Fit (Bitrate & Rede)</h2>
        <div style="display:flex;justify-content:space-between;font-size:13px">
          <span style="color:var(--fg-muted)">Perfil recomendado</span>
          <strong style="color:${fitColor}">${fit.mbps.toFixed(1)} Mbps</strong>
        </div>
        <div class="fit-track">
          <div class="fit-bar" style="width:${fit.percent}%;background:${fitColor}"></div>
        </div>
        <div style="font-size:13px;font-weight:700;margin-bottom:14px">${fit.label}</div>
        <input id="bitrateSlider" type="range" min="4000" max="60000" step="1000" value="${bitrateKbps}" style="width:100%" />
        <p style="color:var(--fg-subtle);font-size:12px;margin:10px 0 0">
          Para testar o vídeo em tempo real no browser, vá a <strong>Vídeo & Comando</strong> com o <code>luar-webrtc-bridge</code> em execução.
        </p>
      </section>
    </div>
  `;
}

function renderStreamView(): string {
  const pads = readConnectedGamepads();
  return `
    <h1 class="page-title">Vídeo & Comando (WebRTC)</h1>
    <p class="page-sub">Streaming WebRTC H.264 + DataChannel <code>luar-input</code> + Gamepad API ligado ao sidecar <code>luar-webrtc-bridge</code> (Fase 3.2).</p>

    <section class="card">
      <div class="video-stage">
        ${
          activeStream
            ? `<video id="rtcVideo" autoplay playsinline ${isMuted ? "muted" : ""}></video>`
            : `<span>Aguardando stream WebRTC…</span>`
        }
      </div>
      <div id="rtcStats" style="display:flex;flex-wrap:wrap;gap:8px;margin-top:12px">
        ${
          rtcStats
            ? ""
            : `<span class="badge">Aguardando estatísticas…</span>`
        }
      </div>
      <div class="row" style="margin-top:12px">
        <span style="font-size:13px;color:var(--fg-muted)">Sinalização WebSocket</span>
        <span class="badge ${rtcState === "connected" ? "ok" : rtcState === "error" ? "warn" : ""}">${esc(rtcState.toUpperCase())}</span>
      </div>
      <input id="wsField" class="input" value="${esc(signalingUrl)}" placeholder="ws://127.0.0.1:48000/ws" />
      <p style="font-size:12px;color:var(--fg-muted);margin:10px 0 0">${esc(rtcMessage)}</p>
      <div class="btn-row">
        <button id="btnRtcConnect" class="btn btn-primary">Ligar WebRTC</button>
        <button id="btnRtcDisconnect" class="btn">Desligar</button>
        <button id="btnFullscreen" class="btn" ${activeStream ? "" : "disabled"}>Ecrã Inteiro</button>
        <button id="btnPointerLock" class="btn" ${activeStream ? "" : "disabled"}>Capturar Rato</button>
        <button id="btnMute" class="btn" ${activeStream ? "" : "disabled"}>${isMuted ? "Ativar Som" : "Silenciar"}</button>
      </div>
    </section>

    <section class="card">
      <h2 class="card-title">Gamepad API (Live)</h2>
      ${
        pads.length === 0
          ? `<p style="color:var(--fg-muted);font-size:13px;margin:0">Nenhum comando físico detetado. Ligue um comando USB/Bluetooth e prima um botão.</p>`
          : pads
              .map(
                (p) => `<div class="row">
                  <span><strong>${esc(p.id)}</strong></span>
                  <code>Botões: ${p.pressedButtons.join(", ") || "—"}</code>
                </div>`,
              )
              .join("")
      }
      <div class="btn-row">
        <button id="btnRefreshPads" class="btn">Atualizar Comandos</button>
      </div>
    </section>
  `;
}

function renderThemesView(): string {
  return `
    <h1 class="page-title">Aparência & Temas (14 Tokens)</h1>
    <p class="page-sub">Os mesmos 4 temas semânticos do <strong>Luar Play Desktop</strong>, guardados localmente neste browser.</p>

    <section class="card">
      <div class="swatch-grid">
        ${THEMES.map(
          (t) => `
          <button class="swatch-card ${currentTheme === t.id ? "active" : ""}" data-theme-id="${t.id}">
            <span class="swatches">
              <span class="swatch-chip" style="background:${t.bg}"></span>
              <span class="swatch-chip" style="background:${t.surface}"></span>
              <span class="swatch-chip" style="background:${t.accent}"></span>
            </span>
            <span>
              <strong style="display:block;font-size:13px">${t.name}</strong>
              <span style="font-size:11px;color:var(--fg-muted)">${t.desc}</span>
            </span>
          </button>`,
        ).join("")}
      </div>
    </section>
  `;
}

function renderDiagnosticsView(): string {
  const diag = buildDiagnostics();
  return `
    <h1 class="page-title">Diagnóstico & Arquitetura</h1>
    <p class="page-sub">Informações locais seguras do browser (sem palavras-passe nem tokens).</p>

    <section class="card">
      <h2 class="card-title">Relatório Rápido</h2>
      <pre class="diag-pre">${esc(diag)}</pre>
      <div class="btn-row">
        <button id="btnCopyDiag" class="btn btn-primary">${diagCopied ? "Diagnóstico Copiado!" : "Copiar Diagnóstico"}</button>
      </div>
    </section>

    <section class="card">
      <h2 class="card-title">100% Gratuito, Open-Source (GPLv3)</h2>
      <p style="font-size:13px;color:var(--fg-muted);margin:0">
        Construído sobre os motores open-source <strong>Moonlight</strong> e <strong>Sunshine</strong>.
        A ponte WebRTC (<code>webrtc-bridge/</code>) usa Rust + <code>webrtc-rs</code> + <code>openh264</code> sem servidores intermediários pagos.
      </p>
    </section>
  `;
}

function render(): void {
  const viewHtml =
    activeView === "connect"
      ? renderConnectView()
      : activeView === "stream"
        ? renderStreamView()
        : activeView === "themes"
          ? renderThemesView()
          : renderDiagnosticsView();

  app.innerHTML = `
    <div class="shell">
      <aside class="rail">
        <div class="brand">
          <span class="brand-mark">L</span>
          <div>
            <div class="brand-name">LUAR PLAY</div>
            <div class="brand-sub">WEB EXPERIMENTAL</div>
          </div>
        </div>
        <div class="nav-label">NAVEGAÇÃO</div>
        <button class="nav-btn ${activeView === "connect" ? "active" : ""}" data-view="connect">◎ Convite & Rede</button>
        <button class="nav-btn ${activeView === "stream" ? "active" : ""}" data-view="stream">▷ Vídeo & Comando</button>
        <button class="nav-btn ${activeView === "themes" ? "active" : ""}" data-view="themes">◈ Aparência / Temas</button>
        <button class="nav-btn ${activeView === "diagnostics" ? "active" : ""}" data-view="diagnostics">⌁ Diagnóstico</button>
        <div class="rail-spacer"></div>
        <div class="rail-foot">Open-Source GPLv3 · v0.2.0</div>
      </aside>

      <main class="page">${viewHtml}</main>

      <footer class="footer">
        <div class="footer-status">
          <span class="dot ${rtcState === "connected" ? "ok" : rtcState === "error" ? "warn" : ""}"></span>
          <span>${esc(rtcState === "connected" ? "WebRTC ativo (H.264)" : "WebRTC Experimental (Fase 3)")}</span>
        </div>
        <div style="display:flex;gap:10px">
          <button id="footerThemeBtn" class="btn">Tema: ${currentTheme}</button>
          <button id="footerActionBtn" class="btn btn-primary">
            ${activeView === "stream" ? "Ligar WebRTC" : "Ir para Vídeo"}
          </button>
        </div>
      </footer>
    </div>
  `;

  bindEvents();

  if (activeStream) {
    const video = document.querySelector<HTMLVideoElement>("#rtcVideo");
    if (video) {
      video.muted = isMuted;
      if (video.srcObject !== activeStream) {
        video.srcObject = activeStream;
      }
      video.play().catch(() => {});
    }
  }
  updateStatsInPlace();
}

function bindEvents(): void {
  document.querySelectorAll<HTMLButtonElement>("[data-view]").forEach((btn) => {
    btn.addEventListener("click", () => {
      activeView = btn.dataset.view as ViewId;
      render();
    });
  });

  document.querySelectorAll<HTMLButtonElement>("[data-theme-id]").forEach((btn) => {
    btn.addEventListener("click", () => {
      setTheme(btn.dataset.themeId as ThemeId);
    });
  });

  document.querySelector<HTMLInputElement>("#inviteField")?.addEventListener("input", (e) => {
    inviteInput = (e.target as HTMLInputElement).value;
    render();
    const field = document.querySelector<HTMLInputElement>("#inviteField");
    if (field) {
      field.focus();
      field.setSelectionRange(inviteInput.length, inviteInput.length);
    }
  });

  document.querySelector<HTMLInputElement>("#bitrateSlider")?.addEventListener("input", (e) => {
    bitrateKbps = Number((e.target as HTMLInputElement).value);
    render();
  });

  document.querySelector<HTMLInputElement>("#wsField")?.addEventListener("input", (e) => {
    signalingUrl = (e.target as HTMLInputElement).value;
  });

  document.querySelector("#btnRtcConnect")?.addEventListener("click", () => {
    rtcInfo = null;
    rtcStats = null;
    rtc.connect(signalingUrl, {
      onState: (state, msg) => {
        rtcState = state;
        rtcMessage = msg;
        if (state === "connected") {
          startGamepadForwarding();
        } else if (state === "idle" || state === "error") {
          stopGamepadForwarding();
        }
        render();
      },
      onStream: (stream) => {
        activeStream = stream;
        render();
      },
      onInfo: (info) => {
        rtcInfo = info;
        updateStatsInPlace();
      },
      onStats: (stats) => {
        rtcStats = stats;
        updateStatsInPlace();
      },
    });
  });

  document.querySelector("#btnRtcDisconnect")?.addEventListener("click", () => {
    stopGamepadForwarding();
    rtc.disconnect();
    activeStream = null;
    rtcInfo = null;
    rtcStats = null;
    rtcState = "idle";
    rtcMessage = "Desligado.";
    render();
  });

  document.querySelector("#btnFullscreen")?.addEventListener("click", () => {
    const video = document.querySelector<HTMLVideoElement>("#rtcVideo");
    video?.requestFullscreen?.().catch(() => {});
  });

  document.querySelector("#btnPointerLock")?.addEventListener("click", () => {
    const video = document.querySelector<HTMLVideoElement>("#rtcVideo");
    video?.requestPointerLock?.();
  });

  document.querySelector("#btnMute")?.addEventListener("click", () => {
    isMuted = !isMuted;
    const video = document.querySelector<HTMLVideoElement>("#rtcVideo");
    if (video) video.muted = isMuted;
    render();
  });

  const videoEl = document.querySelector<HTMLVideoElement>("#rtcVideo");
  if (videoEl) {
    videoEl.addEventListener("mousemove", (e) => {
      if (rtcState !== "connected") return;
      rtc.sendInput({ kind: "mousemove", dx: e.movementX, dy: e.movementY, x: e.offsetX, y: e.offsetY });
    });
    videoEl.addEventListener("mousedown", (e) => {
      if (rtcState !== "connected") return;
      rtc.sendInput({ kind: "mousebutton", button: e.button, down: true });
    });
    videoEl.addEventListener("mouseup", (e) => {
      if (rtcState !== "connected") return;
      rtc.sendInput({ kind: "mousebutton", button: e.button, down: false });
    });
  }

  document.querySelector("#btnRefreshPads")?.addEventListener("click", render);

  document.querySelector("#btnCopyDiag")?.addEventListener("click", async () => {
    await navigator.clipboard?.writeText(buildDiagnostics());
    diagCopied = true;
    render();
    setTimeout(() => {
      diagCopied = false;
      render();
    }, 2000);
  });

  document.querySelector("#footerThemeBtn")?.addEventListener("click", () => {
    const order: ThemeId[] = ["luar", "obsidian", "ember", "paper"];
    const next = order[(order.indexOf(currentTheme) + 1) % order.length];
    setTheme(next);
  });

  document.querySelector("#footerActionBtn")?.addEventListener("click", () => {
    if (activeView === "stream") {
      document.querySelector<HTMLButtonElement>("#btnRtcConnect")?.click();
    } else {
      activeView = "stream";
      render();
    }
  });
}

window.addEventListener("keydown", (e) => {
  if (activeView !== "stream" || rtcState !== "connected") return;
  rtc.sendInput({ kind: "key", code: e.code, down: true });
});
window.addEventListener("keyup", (e) => {
  if (activeView !== "stream" || rtcState !== "connected") return;
  rtc.sendInput({ kind: "key", code: e.code, down: false });
});

window.addEventListener("gamepadconnected", () => {
  if (activeView === "stream") render();
});
window.addEventListener("gamepaddisconnected", () => {
  if (activeView === "stream") render();
});

document.documentElement.setAttribute("data-theme", currentTheme);
render();
