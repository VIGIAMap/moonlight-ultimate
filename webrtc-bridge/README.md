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
