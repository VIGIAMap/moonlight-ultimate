<p align="center">
  <img src="app/res/moonlight.svg" width="96" alt="Luar Play Logo" />
</p>

<h1 align="center">Luar Play</h1>

<p align="center">
  <strong>Aplicação unificada, 100% gratuita e open-source (GPLv3) de game streaming e acesso remoto de baixa latência — Host + Cliente.</strong><br/>
  Construída sobre os motores open-source <a href="https://moonlight-stream.org">Moonlight</a> e <a href="https://github.com/LizardByte/Sunshine">Sunshine</a>.
</p>

<p align="center">
  <a href="https://github.com/VIGIAMap/moonlight-ultimate/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/VIGIAMap/moonlight-ultimate/build.yml?branch=master&label=Desktop%20Build" alt="Desktop Build" /></a>
  <a href="https://github.com/VIGIAMap/moonlight-ultimate/actions/workflows/build-android.yml"><img src="https://img.shields.io/github/actions/workflow/status/VIGIAMap/moonlight-ultimate/build-android.yml?branch=master&label=Android%20APK" alt="Android Build" /></a>
  <a href="https://github.com/VIGIAMap/moonlight-ultimate/actions/workflows/build-web.yml"><img src="https://img.shields.io/github/actions/workflow/status/VIGIAMap/moonlight-ultimate/build-web.yml?branch=master&label=Web%20(Experimental)" alt="Web Build" /></a>
  <a href="https://github.com/VIGIAMap/moonlight-ultimate/releases"><img src="https://img.shields.io/github/v/release/VIGIAMap/moonlight-ultimate?label=Release" alt="Latest Release" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPLv3-E52535" alt="GPLv3 License" /></a>
</p>

---

## Screenshots

<p align="center">
  <img src="docs/images/launcher-home.png" width="49%" alt="Luar Play Desktop — Início (tema Crimson, layout 2 colunas)" />
  <img src="docs/images/launcher-graphics.png" width="49%" alt="Luar Play Desktop — Gráficos e Streaming (coluna única, stepper de FPS e switches)" />
</p>

<p align="center">
  <sub><strong>Esquerda:</strong> Início (<code>v6.2.0-ultimate.25</code>) — layout moderno frameless <strong>Luar Sunset</strong>, Hero Banner <em>PRONTO A JOGAR</em>, navegação em cápsula e botão <code>▶ JOGAR</code>.<br/>
  <strong>Direita:</strong> Gráficos e Streaming — botões segmentados, switches modernos, perfis rápidos e <em>Opções Avançadas</em> expansíveis.</sub>
</p>

---

## Transferências / Downloads

Todas as versões oficiais do **Luar Play** estão em **[GitHub Releases](https://github.com/VIGIAMap/moonlight-ultimate/releases)**:

| Plataforma | Ficheiro | Estado |
|---|---|---|
| **Windows (Instalador x64)** | `LuarPlaySetup-*.exe` | Estável |
| **Windows (Portátil x64 / ARM64)** | `LuarPlay-win-x64.zip` · `LuarPlay-win-arm64.zip` | Estável |
| **Linux (AppImage x86_64)** | `LuarPlay-*-x86_64.AppImage` | Estável |
| **Android (`sideload`)** | `Luar-Play.apk` (`android-12.2-ultimate.*`) | Estável |
| **Web + WebRTC Bridge** | `web/` + `webrtc-bridge/` (Rust) | Experimental (MVP) |

> **Nota sobre compatibilidade de dados:** para não quebrar emparelhamentos nem definições existentes dos utilizadores, os identificadores internos de configuração do sistema (`Moonlight Game Streaming Project`) são preservados.

---

## Funcionalidades / Features

### Luar Play Desktop (Windows · Linux · macOS) — `v6.2.0-ultimate.25`
- **Design frameless Luar Sunset & 6 temas + modo automático:** janela sem borda nativa (botões integrados no topo), navegação em cápsula, Hero Banner *PRONTO A JOGAR*, painel **Gráficos e Streaming** em 2 colunas com medidor de bitrate e inspetor contextual, separador **Sistema** (hardware, integridade, Benchmark DNS e manutenção segura) e **6 temas ao vivo** (*Sunset* padrão, *Crimson*, *Luar Cyan*, *Obsidian*, *Ember*, *Paper* + *Auto*).
- **Telemetria real & Perfis de qualidade (Fases 6–7):** nova sub-aba **Desempenho & Rede** em *Sistema*, telemetria em tempo real no **Overlay** (`LocalOverlayWindow.qml`) e cartão **Telemetria em Tempo Real** em *Configurações* (`FPS real`, `Bitrate atual/pico`, `RTT`, `Jitter`, `Packet Loss`, `Descodificação`, `Renderização`, codec e resolução), exibindo sempre **`Indisponível`** quando não há amostra (nunca zeros fictícios). Perfis rápidos: *Baixa Latência*, *Equilibrado*, *Alta Qualidade*, *Telemóvel* e *Personalizado*, com recomendação consultiva via `LuarStreamAdvisor` (respeitando a limitação do protocolo Moonlight/Sunshine sem ABR *in-band*).
- **Host + Cliente num só launcher & Segurança:** gere o [Sunshine](https://github.com/LizardByte/Sunshine) local como *sidecar*, firewall Windows isolado (`profile=private`), pareamento 1-clique multi-endereço (`luar://pair` com **QR Code offline** para **LAN**, **Tailscale**, **VPN** e IP público/DDNS opcional com filtro de origem `403`), **IDE Companion v2** com **TLS 1.2+ fail-closed**, PBKDF2-HMAC-SHA256 e 14 IDEs suportadas, e credenciais cifradas via **Windows DPAPI**.
- **Biblioteca Local, Overlay v2 & Auto-atualizador:** jogos `Steam`, `Epic` & `GOG` com capas reais/personalizadas sincronizadas com o Sunshine, Overlay global sem injeção (`Ctrl + Shift + O` / `Ctrl + Shift + M`), backup/restauro JSON seguro (exclui credenciais), instalador Windows + auto-atualizador com allowlist HTTPS GitHub e verificação **SHA-256**.
- **Motor de streaming Moonlight completo:** descodificação acelerada por hardware (H.264, HEVC, AV1), YUV 4:4:4, HDR, som surround 7.1, multitouch e suporte até 16 comandos.

### Luar Play Android (`Luar-Play.apk`) — `android-12.2-ultimate.38`
- **Visual Luar Sunset (Telemóvel, Tablet & TV Box):** Hero Card pôr do sol, navegação em cápsula na paisagem/TV Box, anéis de foco D-Pad de alto contraste e **6 temas + modo automático** sincronizados com o Desktop.
- **Deteção real de hardware & Perfis automáticos (Fases 1–5):** `LuarHardwareProbe` (CPU/ABI, RAM disponível, resolução/refresh rate, HDR10/HDR10+/DV/HLG, `MediaCodecList` AVC/HEVC/AV1 HW/SW e térmico API 29+), classificação `LOW_END` / `MID_RANGE` / `HIGH_END` (`LuarDeviceProfile`) e aplicação em memória via `LuarSessionConfigResolver` preservando preferências explícitas do utilizador, além de suporte **AV1 HW** no modo `AUTO`.
- **Segurança & IDE Companion v2:** `LuarIdeSecureStore` com 6 níveis honestos de proteção (`KEYSTORE_HARDWARE_UNKNOWN` sem falsos positivos TEE), protocolo v2 TLS fail-closed com confirmação de fingerprint na primeira ligação, 14 IDEs suportadas e `network_security_config.xml` HTTPS estrito.
- **Leitor de QR Code offline & extras:** convites multi-endereço (`lan`, `ts`, `vpn`, `wan`/DDNS), Menu Rápido nos controlos virtuais, pesquisa, Wake-on-LAN direto, diagnóstico seguro, `AndroidAudioRenderer` resiliente e atualizador in-app com verificação **SHA-256**.
- Documentação dedicada: [android/README.md](android/README.md) · [android/ULTIMATE.md](android/ULTIMATE.md) · [docs/COMPATIBILITY_AND_TESTING.md](docs/COMPATIBILITY_AND_TESTING.md) · [docs/IDE_COMPANION_SECURITY.md](docs/IDE_COMPANION_SECURITY.md).

### Luar Play Web & WebRTC Bridge *(Experimental — MVP)*
- Cliente browser leve em TypeScript + Vite (`web/`) partilhando o design system e tema **Sunset** padrão.
- Sidecar em Rust (`webrtc-bridge/`) com `axum`, `webrtc-rs`, `openh264`, captura desktop Windows GDI e DataChannel `luar-input`, reforçado na **Fase 8** com autenticação obrigatória fail-closed fora de `localhost` (≥ 24 chars, `LUAR_BRIDGE_AUTH_TOKEN`), `--allowed-origin`, CORS restrito, rate limit `429`, `SessionGuard`, limites WS/SDP/ICE e zero logs de teclas.
- *Para uso diário com baixa latência, recomendamos **Luar Play Desktop** e **Luar Play Android**.*

Consulte o roadmap técnico em [docs/architecture/unified-host-client-roadmap.md](docs/architecture/unified-host-client-roadmap.md).

---

## Compilação / Building

### Windows
- Qt 6.11 SDK ou posterior (toolchain **MSVC**; MinGW não suportado)
- Visual Studio com ferramentas C++
- [7-Zip](https://www.7-zip.org/) (para empacotamento)
- Execute `powershell .\setup-deps.ps1`, depois `scripts\build-arch.bat` e `scripts\generate-bundle.bat`.

### macOS
- Qt 6.11 SDK ou posterior e Xcode 15+
- Execute `python3 setup-deps.py` e `scripts/generate-dmg.sh`.

### Linux / Unix
- Qt 6 recomendado (compatível com Qt 5.12+), GCC/Clang, FFmpeg 4.0+, SDL2, SDL2_ttf, Opus, OpenSSL, Expat.
- `qmake6 moonlight-qt.pro && make release` (binário em `app/moonlight`).

### Steam Link
- [Steam Link SDK](https://github.com/ValveSoftware/steamlink-sdk) com `STEAMLINK_SDK_PATH` definido (Qt 5.14.1) e `scripts/build-steamlink-app.sh`.

### Android (`Luar-Play.apk`)
- Consulte [android/ULTIMATE.md](android/ULTIMATE.md) (Android Studio / Gradle + NDK).

### Web (Experimental)
```bash
cd web && npm install && npm test && npm run build
```

---

## Licença, Autoria e Créditos Upstream (GPLv3)

O **Luar Play** é distribuído sob a licença **GNU General Public License v3.0 (GPLv3)** — consulte [LICENSE](LICENSE), [android/LICENSE.txt](android/LICENSE.txt) e [moonlight-common-c/LICENSE](moonlight-common-c/LICENSE).

Todos os direitos autorais e créditos dos projetos upstream permanecem integralmente preservados:

- **[Moonlight](https://moonlight-stream.org)** ([`moonlight-qt`](https://github.com/moonlight-stream/moonlight-qt), [`moonlight-android`](https://github.com/moonlight-stream/moonlight-android), [`moonlight-common-c`](https://github.com/moonlight-stream/moonlight-common-c)) — criado por Cameron Gutman, Diego Waxemberg, Aaron Neyer, Andrew Hennessy e colaboradores (GPLv3).
- **[Sunshine](https://github.com/LizardByte/Sunshine)** (LizardByte) — servidor host open-source compatível (GPLv3).
- **[OpenH264](https://github.com/cisco/openh264)** (Cisco, BSD-2-Clause) e **[webrtc-rs](https://github.com/webrtc-rs/webrtc)** (MIT/Apache-2.0) — usados no módulo experimental `webrtc-bridge/`.
- **Luar Play** é um fork comunitário independente e não oficial; não substitui nem representa os projetos oficiais Moonlight ou Sunshine.
