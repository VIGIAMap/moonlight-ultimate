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
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPLv3-35D6E8" alt="GPLv3 License" /></a>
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

### Luar Play Desktop (Windows · Linux · macOS)
- **Host + Cliente num só launcher:** gere o [Sunshine](https://github.com/LizardByte/Sunshine) local como *sidecar* (iniciar/parar, IPs LAN e Tailscale, API local `127.0.0.1:47990`).
- **Pareamento 1-Clique estilo Parsec (`luar://pair`):** gera link de uso único e **QR Code offline ISO/IEC 18004** (sem dependências externas) para ligar outro PC ou telemóvel em 1 toque, com credenciais cifradas via **Windows DPAPI**.
- **Biblioteca Local com capas reais (`Steam`, `Epic` & `GOG`):** grelha de posters e vista de lista, cartões visuais das Lojas instaladas (`Steam Big Picture`, `Steam`, `Epic Games`, `GOG Galaxy`) e sincronização de **capas PNG** para o Sunshine (visíveis também no APK Android).
- **Overlay Local sem injeção (`Ctrl + Shift + O`):** CPU %, RAM GB, Hz e cronómetro da sessão sem injetar DLLs em jogos com anti-cheat.
- **Otimizador PC & Modo Jogo Seguro:** deteta automaticamente o hardware de **qualquer PC da comunidade** (OS, CPU, RAM, GPU NVIDIA/AMD/Intel + encoder, Desktop vs. Portátil/Bateria, plano de energia, Ethernet/Wi-Fi, Game Mode, Game DVR, HAGS e `%TEMP%`), oferece benchmark DNS nativo e **zero executáveis de terceiros**.
- **Design System unificado (14 tokens):** 4 temas ao vivo (*Luar Cyan*, *Obsidian*, *Ember*, *Paper*), indicador *Stream Fit*, *What's New* e diagnóstico seguro sem expor palavras-passe ou tokens.
- **Auto-atualizador via GitHub Releases:** separa automaticamente releases Desktop (`v6.2.0-ultimate.*`) e Android (`android-12.2-ultimate.*`).
- **Motor de streaming Moonlight completo:** descodificação acelerada por hardware (H.264, HEVC, AV1), YUV 4:4:4, HDR, som surround 7.1, multitouch e suporte até 16 comandos.

### Luar Play Android (`Luar-Play.apk`)
- Novo ícone oficial **Luar Play** (launcher, adaptive icon e banner Android TV).
- Emparelhamento 1-clique via links e **QR Code `luar://pair`** do Desktop.
- 4 temas unificados, Menu Rápido nos controlos virtuais, pesquisa de jogos, Wake-on-LAN direto, diagnóstico TCP e atualizador in-app com verificação **SHA-256** (`per_page=50`).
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
