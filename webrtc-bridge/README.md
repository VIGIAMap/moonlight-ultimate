# Luar Play WebRTC Bridge (Fase 3.2 — Experimental)

> **Estado: Experimental (MVP).** Recomendamos **Luar Play Desktop** e **Luar Play Android** para jogar no dia a dia com aceleração por hardware e suporte completo a áudio/input.

Serviço *sidecar* leve em **Rust** (GPLv3) que permite ao **Luar Play Web (`web/`)** ligar-se diretamente ao PC Host pelo browser, sem instalar cliente nativo:

- **HTTP + Estáticos:** serve automaticamente `web/dist/` em `http://127.0.0.1:48000` (quando o diretório existe).
- **Saúde:** `GET /health` devolve estado, versão, fonte de vídeo (`windows-gdi` ou `test-pattern`), resolução/FPS, sessões ativas e disponibilidade local do Sunshine (`127.0.0.1:47989`).
- **Sinalização WebSocket:** `ws://127.0.0.1:48000/ws` com trickle ICE (`offer` / `answer` / `candidate` / `info`).
- **Vídeo WebRTC (H.264):** captura nativa do ecrã no Windows via GDI (com *fallback* automático para cartão de teste animado em Linux/CI/headless) codificada com `openh264`.
- **DataChannel `luar-input`:** eco de `ping`/`pong` para medição real de RTT e receção estruturada de rato, teclado e gamepad.

## Uso local

```powershell
# 1. Compilar o cliente Web
cd web
npm install
npm run build

# 2. Executar o sidecar (escuta apenas em 127.0.0.1 por segurança)
..\luar-webrtc-bridge.exe --bind 127.0.0.1:48000 --web-dir dist --width 960 --height 540 --fps 24
```

Abra `http://127.0.0.1:48000`, navegue para **Vídeo & Comando** e clique em **Ligar WebRTC**.

## Segurança (Fase 8)

- **Autenticação obrigatória fora de `localhost`:** se `--bind` não for loopback (`127.0.0.1`, `::1`), o arranque falha (`exit 2`) sem um token com pelo menos **24 caracteres**.
- **Configuração recomendada do token:** use a variável de ambiente `LUAR_BRIDGE_AUTH_TOKEN` (evita expor o segredo em listas de processos); `--auth-token` continua disponível e é sempre redigido no `Debug`.
- **Origens e CORS:** por defeito apenas `http(s)://localhost`, `127.0.0.1` e `[::1]` são aceites. Para LAN/Tailscale adicione `--allowed-origin http://IP:PORTA` (repetível; wildcards `*`, paths e userinfo são rejeitados).
- **Cabeçalhos suportados:** `Authorization: Bearer <token>`, `X-Luar-Token: <token>` ou fallback `?token=<token>` (compatibilidade com `new WebSocket(...)`). Cabeçalhos `Origin`, `Authorization` ou `X-Luar-Token` duplicados são rejeitados.
- **Proteções ativas:** rate limit por IP (10 falhas / 60s → `429`), limite de sessões concorrentes (`--max-sessions`, defeito `2`, máx. `8`), limites de tamanho em mensagens WS (`64 KiB`), SDP (`32 KiB`), candidatos ICE (`2 KiB` / fila máx. `64`), cabeçalhos `Cache-Control: no-store` e `X-Content-Type-Options: nosniff`, e remoção de códigos de teclas dos logs de debug.

```powershell
# Exemplo seguro em LAN/Tailscale (usar token forte >= 24 caracteres)
$env:LUAR_BRIDGE_AUTH_TOKEN = "troque-por-um-token-aleatorio-forte-32ch"
.\luar-webrtc-bridge.exe --bind 100.80.20.30:48000 --allowed-origin http://100.80.20.30:48000 --max-sessions 2
```
