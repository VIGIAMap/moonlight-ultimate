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
  <sub><strong>Esquerda:</strong> Início (<code>v6.2.0-ultimate.17</code>) — layout 2 colunas, tema padrão <strong>Crimson</strong>, Hero Banner <em>PRONTO A JOGAR</em>, prompts dinâmicos e botão <code>▶ JOGAR</code>.<br/>
  <strong>Direita:</strong> Gráficos e Streaming — botões segmentados, switches modernos, stepper de FPS (<code>30 | 60 | − FPS + | 120</code>) e <em>Opções Avançadas</em> expansíveis.</sub>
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

### Luar Play Desktop (Windows · Linux · macOS) — `v6.2.0-ultimate.17`
- **Novo Launcher de 2 colunas & Design System (14 tokens / 5 temas):** sidebar limpa sem barra superior, Hero Banner *PRONTO A JOGAR* com degradê escuro, painel **Gráficos e Streaming** em coluna única com botões segmentados, switches e stepper de FPS (`30 | 60 | − FPS + | 120`), barra fixa `▶ JOGAR` e **5 temas ao vivo** (*Crimson* padrão, *Luar Cyan*, *Obsidian*, *Ember*, *Paper*).
- **Host + Cliente num só launcher:** gere o [Sunshine](https://github.com/LizardByte/Sunshine) local como *sidecar* (iniciar/parar, Checklist do Host `4/4`, API local `127.0.0.1:47990`).
- **Pareamento 1-Clique multi-endereço (`luar://pair`):** gera link de uso único e **QR Code offline ISO/IEC 18004** suportando **LAN**, **Tailscale**, **VPN secundária (ZeroTier/WireGuard)** e (opcional/opt-in) **IP público da operadora ou DDNS** com aviso sobre portas/CGNAT; credenciais cifradas via **Windows DPAPI**.
- **4 Presets Rápidos & Prompts dinâmicos SDL:** *Telemóvel (720p60)*, *Portátil/Deck (1080p60)*, *TV 4K HDR (2160p60)* e *Competitivo (1080p120)*, mais deteção automática de comandos **Xbox / PlayStation / Steam Deck / Nintendo / PC**.
- **Biblioteca Local com capas reais e capas personalizadas:** grelha/lista de jogos `Steam`, `Epic` & `GOG`, seleção manual de capa PNG e sincronização live para o Sunshine (visível também no APK Android).
- **Overlay Local v2 sem injeção (`Ctrl + Shift + O` / Menu rápido `Ctrl + Shift + M`):** CPU %, RAM GB, Hz, cronómetro, modo compacto/completo, opacidade ajustável e 4 temas sem injetar DLLs.
- **Backup/Restauro JSON seguro** (exclui credenciais), **Otimizador PC & Modo Jogo Seguro** para qualquer hardware da comunidade e **Instalador Windows MSI/WiX + auto-atualizador com UAC**.
- **Motor de streaming Moonlight completo:** descodificação acelerada por hardware (H.264, HEVC, AV1), YUV 4:4:4, HDR, som surround 7.1, multitouch e suporte até 16 comandos.

### Luar Play Android (`Luar-Play.apk`) — `android-12.2-ultimate.27`
- **Novo visual alinhado com o Desktop:** Hero Card *PRONTO A JOGAR* com degradê carmesim → grafite, specs ao vivo, marcadores de acento nas secções e abas em pílula nas Definições sincronizadas com os **5 temas** (*Crimson* padrão, *Luar Cyan*, *Obsidian*, *Ember*, *Paper*).
- **Leitor de QR Code offline integrado** no diálogo `CONVITE` (permissão de câmara pedida apenas ao usar, lanterna e compatibilidade com Android TV) + suporte completo a **convites multi-endereço (`lan`, `ts`, `vpn`, `wan`/DDNS)** testados em paralelo.
- **4 Presets Rápidos de 1 toque** + **prompts dinâmicos Bluetooth/USB** (*Xbox / PlayStation / Switch / Toque*) com deteção hot-plug em tempo real.
- Novo ícone oficial **Luar Play** (launcher, adaptive icon e banner Android TV), sincronização ao vivo de jogos e capas placeholder (`Sinc.`), Menu Rápido nos controlos virtuais, pesquisa, Wake-on-LAN direto, diagnóstico TCP e atualizador in-app com verificação **SHA-256**.
- Documentação dedicada: [android/README.md](android/README.md) · [android/ULTIMATE.md](android/ULTIMATE.md).

### Luar Play Web & WebRTC Bridge *(Experimental — MVP)*
- Cliente browser leve em TypeScript + Vite (`web/`) partilhando os mesmos 14 tokens e 4 temas do Desktop.
- Sidecar em Rust (`webrtc-bridge/`) com `axum`, `webrtc-rs`, `openh264`, captura desktop Windows GDI e DataChannel `luar-input`.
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
