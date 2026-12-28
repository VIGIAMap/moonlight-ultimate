# Arquitetura Unificada (Host + Cliente) & Roadmap Comunitário

> **Licença:** GPLv3 — 100% gratuito, open-source e construído sobre [Moonlight](https://github.com/moonlight-stream) e [Sunshine](https://github.com/LizardByte/Sunshine), preservando integralmente a autoria e avisos originais.
> **Sustentabilidade:** sem planos pagos nem funcionalidades bloqueadas; apenas apoio comunitário opcional no repositório/menu *Sobre* e *Partilhar PC (Host)*.

## 1. Visão "Tudo-em-Um" (inspirada no Parsec)

Reunir numa única experiência moderna as duas metades do ecossistema:
- **Receber (Cliente):** Desktop (Windows/Linux/macOS) e **Android nativo (Luar Play)**.
- **Enviar (Host):** Desktop (Windows/Linux) controlando o **Sunshine** em segundo plano.
- **Browser sem instalação (Fase 3):** cliente web leve usando ponte WebRTC + WebCodecs no Host.

## 2. Decisão de Stack

| Plataforma | Stack | Motivo |
|---|---|---|
| **Desktop (Windows/Linux/macOS)** | **Qt 6 (C++ / QML)** + SDL2/FFmpeg (`moonlight-qt`) | Mantém descodificação *zero-copy* por hardware (`D3D11`, `NVDEC`, `VAAPI`), suporte a Steam Link (Qt 5.14.1) e maturidade de input/gamepad. |
| **Android** | **Nativo (Java + NDK `moonlight-common-c`) — Luar Play** | Já usa `MediaCodec` + `SurfaceView`, Quick HUD, pesquisa, Wake-on-LAN direto e atualizador in-app com SHA-256. |
| **Web (Fase 3)** | **TypeScript / React (Vite)** + WebRTC / WebCodecs | Não sacrifica latência no Desktop/Android; foca o browser apenas onde ele é forte (acesso instantâneo sem instalação). |

> **Por que não reescrever tudo em Flutter + Dart FFI?** Para botões e listas Flutter é rápido, mas em game streaming a baixa latência o desafio real é vídeo *zero-copy* a 60–120 FPS, *raw mouse input* e feedback háptico — exigindo código nativo pesado em cada plataforma e introduzindo regressões face à base madura atual.

## 3. Estratégia de Integração dos Motores: Sidecar Gerido

O **Sunshine** corre como **processo/serviço sidecar gerido** em segundo plano, nunca num binário monolítico:
- **Privilégios no Windows:** o serviço `SunshineService` corre como `SYSTEM` para capturar ecrã de login, UAC e jogos como Administrador; a UI corre como utilizador normal.
- **Isolamento e recuperação:** se a UI fechar ou crashar, o Host continua ativo; se o encoder falhar, é reiniciado sem derrubar o launcher.
- **Atualizações limpas do upstream:** acompanhar releases de `LizardByte/Sunshine` sem conflitos gigantes de CMake/FFmpeg/OpenSSL.
- **Licença limpa:** fronteira clara entre o cliente Moonlight e o servidor Sunshine (ambos GPLv3).

## 4. Roadmap por Fases

- **Fase 1 — MVP Desktop Host Manager (entregue neste PR):**
  - `SunshineHostManager` (C++ backend) deteta instalação do Sunshine, verifica portas locais `47989`/`47990`, inicia/para o serviço de forma não bloqueante e lista IPs **LAN** e **Tailscale** (`100.64.0.0/10`).
  - `HostView.qml` integrada na sidebar do launcher Ultimate (**Partilhar PC (Host)**) com cópia de IP em 1 toque, atalho para o painel de PIN/Apps e secção de comunidade GPLv3.
- **Fase 2 — Rede descomplicada & Sincronização com Android (Luar Play):**
  - ✅ **2.1 (entregue):** integração direta com a API local do Sunshine (`https://127.0.0.1:47990/api/pin` e `/api/apps`) dentro de `HostView.qml` (aceitar PIN e listar apps sem abrir browser, com TLS autoassinado permitido estritamente em `127.0.0.1` e credenciais apenas em memória).
  - ✅ **2.2 (entregue):** workflow `.github/workflows/release-desktop.yml` para publicar pacotes Windows x64/ARM64, Linux AppImage e (opcionalmente) macOS DMG nas GitHub Releases com `SHA256SUMS.txt`.
  - ✅ **2.3 (entregue):** **Pareamento 1-Clique estilo Parsec** (`luar://pair?...` com servidor temporário de uso único em `47995`, pop-up global **Aceitar Ligação / Recusar**, sem digitar PIN), **credenciais seguras locais** (cifradas com **Windows DPAPI**; apenas em RAM noutras plataformas), **branding Luar Play Desktop** e **atualizações automáticas corrigidas** (filtrando tags `android-*`, suporte a sufixo `-ultimate.N`/`-luar.N` e diálogo de atualização visível).
  - ✅ **2.4 (entregue):** **QR Code offline em `HostView.qml`** (`QrCodeImageProvider`, ISO/IEC 18004 zero dependências) para emparelhar o **Luar Play Android** (`12.2-ultimate.18`/`.19`, com deep link `luar://pair` e 4 temas unificados) em 1 toque.
  - ✅ **Desktop `v6.2.0-ultimate.4`–`.6`:** Biblioteca Local (Steam/Epic/GOG) + Sync Sunshine, Overlay Local sem injeção (`Ctrl + Shift + O`), **Otimizador PC & Modo Jogo Seguro** com deteção automática de hardware para a comunidade e correção definitiva do loop de atualizações (`version.txt` + `ultimate_version.txt`).
- **Fase 3 — Cliente Web (Browser sem instalação — Experimental):**
  - ✅ **3.1 (entregue — Experimental):** MVP da UI Web em `web/` (TypeScript puro + Vite, zero frameworks pesados, mesmos **14 tokens** e **4 temas** do Desktop, parser `luar://pair`, indicador **Stream Fit**, Gamepad API ao vivo e cliente `LuarWebRtcClient` pronto para sinalização WebSocket).
  - 🧪 **3.2 (MVP funcional — Experimental):** sidecar `webrtc-bridge/` em **Rust** (`axum` + `webrtc-rs` + `openh264`, captura desktop Windows GDI com *fallback* animado em Linux/CI, `/health`, servidor estático de `web/dist/` e DataChannel `luar-input` com `ping`/`pong`) + cliente `web/` atualizado com trickle ICE, estatísticas em tempo real (FPS/Mbps/RTT/Codec/DataChannel), Ecrã Inteiro, Pointer Lock e encaminhamento de input. *Para uso diário com baixa latência, recomendamos **Luar Play Desktop** e **Android**.*

## 5. Principais Riscos Técnicos e Mitigações

1. **Custo de servidores TURN relay:** num projeto 100% gratuito, hospedar relay de vídeo é insustentável. Mitigação: **P2P direto (LAN, IPv6, UPnP) + Tailscale/ZeroTier/WireGuard** (zero custo mensal para o projeto).
2. **Descodificação por hardware sem cópias extra:** manter sempre caminhos nativos (`SurfaceView`/`MediaCodec` no Android; `D3D11`/`VAAPI`/`VideoToolbox` no Desktop).
3. **Limitações do Browser (Fase 3):** *Pointer Lock* sai com `ESC`, `Alt+Tab` e `Win` são bloqueados pelo sistema, e suporte a HEVC/AV1 varia entre browsers (garantir fallback H.264).
4. **Segurança local:** a gestão da API do Sunshine deve permanecer vinculada a `127.0.0.1`, nunca exposta diretamente na rede pública.
