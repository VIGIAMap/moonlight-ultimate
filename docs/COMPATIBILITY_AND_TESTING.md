# Compatibilidade, Segurança e Guia de Testes — Luar Play Ultimate

Este documento descreve a arquitetura real, plataformas suportadas, requisitos mínimos, segurança, streaming, diagnóstico e o plano de validação em hardware real do **Luar Play Ultimate** (`VIGIAMap/moonlight-ultimate`).

---

## 1. Arquitetura Multiplataforma

- **Desktop (`app/`):** Qt 6 (Qt 5.14 apenas no target legado Steam Link), C++17, QML (`import QtQuick 2.9` para compatibilidade cruzada), `moonlight-common-c`, `FFmpegVideoDecoder`, SDL3 / `sdl2-compat`, `SunshineHostManager`, `IdeCompanion` (TLS fail-closed), `LocalGameOverlay`, `SystemOptimizer`, `AutoUpdateChecker`, `BandwidthTracker` e `LuarStreamAdvisor`.
- **Android (`android/`):** Java zero-AndroidX (API 21–36, flavors `nonRoot` e `root` maxSdk 25), NDK `30.0.16248370`, `moonlight-common-c` (*vendored*), `MediaCodecHelper`/`MediaCodecDecoderRenderer`, `AndroidAudioRenderer`, `ControllerHandler`, `VirtualController`, `LuarDeviceProfile`, `LuarTheme` (6 temas + `auto`), `LuarIdeClient`, `LuarIdeSecureStore` e `UltimateUpdateChecker`.
- **Web + WebRTC Bridge (`web/`, `webrtc-bridge/`):** Experimental / MVP — SPA TypeScript + Vite e sidecar Rust (`axum` + `webrtc` + `openh264`, captura GDI no Windows, padrão de teste no Linux, sem áudio e sem integração Sunshine).

---

## 2. Plataformas Efetivamente Suportadas e Requisitos Mínimos

| Plataforma | Arquitetura / API | Requisitos Mínimos | Estado Real |
|---|---|---|---|
| **Windows Desktop** | x64 e ARM64 | Windows 10/11 (x64 ou ARM64), GPU compatível com D3D11/DXVA2/Vulkan | Produção (`windows-2025` CI; ARM64 *cross-compiled*) |
| **Linux Desktop** | x86_64 (AppImage) | Kernel/glibc modernos, X11 ou Wayland, Vulkan/VA-API/VDPAU ou software | Produção (`ubuntu-22.04` CI; `libva` DRM/Wayland ativados) |
| **macOS Desktop** | Universal (Intel + Apple Silicon) | macOS suportado pelo Qt 6.11+, Metal / VideoToolbox | Produção (`macos-15` CI; ativado via `include_macos: true` nas releases) |
| **Steam Link** | ARMv7 | SDK Valve Steam Link (Qt 5.14 / OpenSSL 1.0.2) | Produção (*cross-compiled* em `ubuntu-22.04`) |
| **Android (Telemóvel / Tablet / TV Box)** | `arm64-v8a`, `armeabi-v7a`, `x86`, `x86_64` | Android 5.0 (API 21+) até API 36 | Produção (APK sideload `nonRootDebug`, testes JVM em CI) |
| **Web + WebRTC Bridge** | Browser moderno + Win/Linux x64 | Navegador com WebRTC + sidecar local `luar-webrtc-bridge` | **Experimental / MVP** |
| **iOS / iPadOS & Linux ARM64 AppImage** | — | — | Não suportado |

---

## 3. Instalação, Configuração e Atualizações

- **Desktop Windows:** usar `LuarPlaySetup-*.exe` ou `LuarPlay-win-x64.zip` / `LuarPlay-win-arm64.zip`. As atualizações usam `AutoUpdateChecker` (allowlist HTTPS GitHub + verificação SHA-256 + rollback em `scripts/update-windows.ps1`).
- **Desktop Linux:** executar o `.AppImage` (tornar executável com `chmod +x`).
- **Desktop macOS:** abrir o `.dmg` e copiar para `/Applications`.
- **Android:** instalar `Luar-Play.apk` (API 21+). O `UltimateUpdateChecker` valida origem HTTPS e SHA-256 antes de abrir o instalador do sistema.
- **Preservação de definições:** atualizações *in-place* preservam `QSettings` (Desktop) e `SharedPreferences` / base de hosts (Android).

---

## 4. Streaming, Diagnóstico e Limitações Conhecidas

- **Codecs suportados (protocolo Moonlight/Sunshine):** H.264, HEVC/H.265 e AV1 (8/10-bit, HDR e 4:4:4 quando suportados por host **e** cliente). **VP9 não faz parte do protocolo Moonlight/Sunshine.**
- **Telemetria real:** `Session` reutiliza `BandwidthTracker` (`averageVideoBitrateMbps`, `peakVideoBitrateMbps`) e expõe agora snapshot seguro de `VIDEO_STATS` (`renderedFps`, `estimatedRttMs`, `estimatedRttVarianceMs`, `packetLossPercent`, `averageDecodeTimeMs`, `averageRenderTimeMs`). Valores estimados (ENet RTT) nunca são apresentados como medições exatas.
- **Limitação do protocolo:** `Limelight.h` fixa bitrate/resolução/FPS no início da sessão (`LiStartConnection`) e não envia CPU/GPU/VRAM/temperatura do host (apenas `hostProcessingLatency` via RTP). O ajuste adaptativo (`LuarStreamAdvisor` / `LuarDeviceProfile`) atua com histerese, limites seguros e *circuit-breaker* de codecs sem criar loops infinitos.

---

## 5. Segurança

Consulte [IDE_COMPANION_SECURITY.md](IDE_COMPANION_SECURITY.md) para detalhes criptográficos completos. Resumo das proteções ativas:
- **Firewall Windows:** `Luar Play Host TCP` (`47984,47989,48010`) e `UDP` (`47998-48000`) em `profile=private`; portas administrativas `47990,47995` (`Luar Play Host Admin TCP`) e `47996` (`Luar Play IDE Companion TCP`) restritas a `profile=private` + `remoteip` LAN/Tailscale/IPv6 local.
- **Convites `luar://pair`:** rejeitam peers fora de loopback/LAN/Tailscale/IPv6 local com `403 forbidden_origin` quando o modo externo não está ativo.
- **URIs Sunshine:** `isSafeLaunchUri` bloqueia metacaracteres de shell (`&`, `$`, `` ` ``, `(`, `)`, `;`, `|`, `<`, `>`, `%`, `^`, `!`, `"`, `'`, `\`).
- **AndroidKeyStore (6 níveis honestos):** `SECURITY_LEVEL_UNKNOWN_SECURE` (`-1`) e `isInsideSecureHardware()` (API 23–30) são classificados como `KEYSTORE_HARDWARE_UNKNOWN`, nunca falsamente como `KEYSTORE_HARDWARE_TEE`.
- **Android `network_security_config.xml`:** bloqueia cleartext explicitamente para `github.com`, `githubusercontent.com`, `api.ipify.org` e `ifconfig.me`.
- **WebRTC Bridge:** `CorsLayer::permissive()` removido; aceita apenas origens `localhost`/`127.0.0.1`/`[::1]` exatas e suporta `--auth-token <TOKEN>` em `/health` e `/ws`.

---

## 6. Solução de Problemas (Troubleshooting)

- **Não encontra o PC na LAN / Tailscale:** confirmar que o Sunshine está ativo, verificar perfil de rede *Privada* no Windows e usar **Abrir Portas (1 Clique)**.
- **Ecrã preto ou falha de descodificação:** testar alternância de codec (`AV1 → HEVC → H.264`), desativar HDR temporariamente ou usar modo software para diagnosticar o driver GPU.
- **Queda de áudio Bluetooth/USB no Android:** `AndroidAudioRenderer` tolera falhas de escrita/limpeza sem encerrar o vídeo; reconectar os auscultadores ou reiniciar a sessão se necessário.
- **Janela cortada em portáteis pequenos/DPI alto:** a janela principal Desktop ajusta agora automaticamente tamanho/mínimo a `Screen.desktopAvailableWidth`/`Height` e reposiciona-se dentro do ecrã visível.

---

## 7. Plano de Validação em Hardware Real (NÃO executado em CI)

> **Transparência:** os checks do GitHub Actions validam compilação, testes unitários/integração em VM/JVM e *cross-compile*. Os cenários abaixo exigem validação manual em equipamento físico antes de declarar certificação universal.

- [ ] **Samsung Galaxy S24 Ultra (Android 14+, Snapdragon, 120 Hz, HDR, Wi-Fi 6E/7):** H.264/HEVC/AV1 HW, troca Wi-Fi↔5G, orientação vertical/horizontal, S Pen/toque, gamepad Bluetooth, `LuarIdeSecureStore` (`StrongBox`/`TEE`).
- [ ] **Android gama baixa / média (Xiaomi HyperOS, Motorola, OPPO/OnePlus, Unisoc/MediaTek/Exynos):** classificação `LOW_END`/`MID_RANGE`, fallback automático `AV1 → HEVC → H.264`, gestão de bateria OEM e memória.
- [ ] **Tablet Android + Android TV / Google TV:** navegação D-pad completa, foco visível e áudio 5.1/estéreo.
- [ ] **Windows 10/11 — NVIDIA (NVDEC/NVENC), AMD (AMF/VA), Intel integrada/Arc (QuickSync):** HDR, multi-monitor com Hz diferentes, escala DPI 125–150%, firewall `profile=private`, `LocalGameOverlay` e atualização in-place.
- [ ] **Windows ARM64 (nativo):** instalação `.zip`/`.exe`, descodificação HW e estabilidade.
- [ ] **Linux (Ubuntu/Fedora/Arch, X11 e Wayland):** AppImage com `libva` DRM/Wayland, PipeWire/PulseAudio e gamepads USB/Bluetooth.
- [ ] **macOS (Apple Silicon e Intel):** `.dmg`, VideoToolbox/Metal e deteção CPU/RAM via `sysctlbyname`.
