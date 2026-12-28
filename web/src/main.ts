import "./theme.css";
import "./shell.css";
import { parseInvite } from "./invite.ts";
import { evaluateStreamFit } from "./stream-fit.ts";
import { readConnectedGamepads } from "./gamepad.ts";
import { LuarWebRtcClient, type WebRtcState } from "./webrtc.ts";

type ThemeId = "luar" | "obsidian" | "ember" | "paper";
type ViewId = "connect" | "stream" | "themes" | "diagnostics";

const THEME_STORAGE_KEY = "luar-play-theme";
const THEMES: Array<{ id: ThemeId; name: string; desc: string; bg: string; surface: string; accent: string }> = [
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
let signalingUrl = "ws://127.0.0.1:48000/ws";
let rtcState: WebRtcState = "idle";
let rtcMessage = "Pronto para ligar quando o sidecar webrtc-bridge (Fase 3) estiver ativo.";
let activeStream: MediaStream | null = null;
let diagCopied = false;

function loadTheme(): ThemeId {
  const saved = localStorage.getItem(THEME_STORAGE_KEY);
  if (saved === "obsidian" || saved === "ember" || saved === "paper") return saved;
  return "luar";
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
    "Luar Play Web (MVP) — Diagnóstico",
    `Tema: ${currentTheme}`,
    `User-Agent: ${navigator.userAgent}`,
    `WebRTC disponível: ${typeof RTCPeerConnection === "function" ? "sim" : "não"}`,
    `WebCodecs disponível: ${"VideoDecoder" in window ? "sim" : "não"}`,
    `Comandos detetados: ${pads.length}`,
    `Stream Fit: ${fit.mbps} Mbps (${fit.label})`,
    `Estado WebRTC: ${rtcState}`,
  ].join("\n");
}

function esc(value: string): string {
  return value
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
}

function renderConnectView(): string {
  const parsed = inviteInput.trim() ? parseInvite(inviteInput) : null;
  const fit = evaluateStreamFit(bitrateKbps);
  const fitColor = fit.tier === "ok" ? "var(--ok)" : fit.tier === "accent" ? "var(--accent)" : "var(--warn)";

  return `
    <h1 class="page-title">Bem-vindo ao Luar Play Web</h1>
    <p class="page-sub">Cliente leve no browser (TypeScript + Vite, zero frameworks pesados), partilhando os mesmos 14 design tokens do Desktop.</p>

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
          Dica: para acesso imediato com descodificação por hardware zero-copy hoje, use o <strong>Luar Play Desktop</strong> ou <strong>Android (Luar-Play.apk)</strong>.
        </p>
      </section>
    </div>
  `;
}

function renderStreamView(): string {
  const pads = readConnectedGamepads();
  return `
    <h1 class="page-title">Vídeo & Comando (WebRTC)</h1>
    <p class="page-sub">Camada cliente WebRTC + DataChannel + Gamepad API pronta para ligar ao sidecar <code>webrtc-bridge</code> (Fase 3).</p>

    <section class="card">
      <div class="video-stage">
        ${
          activeStream
            ? `<video id="rtcVideo" autoplay playsinline></video>`
            : `<span>Aguardando stream WebRTC…</span>`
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
        A arquitetura modular do launcher Web (TypeScript puro + 14 tokens CSS) foi inspirada nos padrões limpos do <code>vodka-continued</code>.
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
            <div class="brand-sub">WEB CLIENT MVP</div>
          </div>
        </div>
        <div class="nav-label">NAVEGAÇÃO</div>
        <button class="nav-btn ${activeView === "connect" ? "active" : ""}" data-view="connect">◎ Convite & Rede</button>
        <button class="nav-btn ${activeView === "stream" ? "active" : ""}" data-view="stream">▷ Vídeo & Comando</button>
        <button class="nav-btn ${activeView === "themes" ? "active" : ""}" data-view="themes">◈ Aparência / Temas</button>
        <button class="nav-btn ${activeView === "diagnostics" ? "active" : ""}" data-view="diagnostics">⌁ Diagnóstico</button>
        <div class="rail-spacer"></div>
        <div class="rail-foot">Open-Source GPLv3 · v0.1.0</div>
      </aside>

      <main class="page">${viewHtml}</main>

      <footer class="footer">
        <div class="footer-status">
          <span class="dot ${rtcState === "connected" ? "ok" : rtcState === "error" ? "warn" : ""}"></span>
          <span>${esc(rtcState === "connected" ? "WebRTC ativo" : "Modo preparação (Fase 3 bridge)")}</span>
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
    if (video && video.srcObject !== activeStream) {
      video.srcObject = activeStream;
    }
  }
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
    rtc.connect(signalingUrl, {
      onState: (state, msg) => {
        rtcState = state;
        rtcMessage = msg;
        render();
      },
      onStream: (stream) => {
        activeStream = stream;
        render();
      },
    });
  });

  document.querySelector("#btnRtcDisconnect")?.addEventListener("click", () => {
    rtc.disconnect();
    activeStream = null;
    rtcState = "idle";
    rtcMessage = "Desligado.";
    render();
  });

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

window.addEventListener("gamepadconnected", () => {
  if (activeView === "stream") render();
});
window.addEventListener("gamepaddisconnected", () => {
  if (activeView === "stream") render();
});

document.documentElement.setAttribute("data-theme", currentTheme);
render();
