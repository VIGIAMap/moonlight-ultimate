# Luar Play Android (`Luar-Play.apk`)

Cliente Android open-source (GPLv3) deste fork, construído sobre o [Moonlight for Android](https://github.com/moonlight-stream/moonlight-android) e compatível com [Sunshine](https://github.com/LizardByte/Sunshine) e **Luar Play Desktop**.

## Transferências / Downloads
- **APK (`Luar-Play.apk`):** [GitHub Releases](https://github.com/VIGIAMap/moonlight-ultimate/releases)
- **Guia de compilação e assinatura estável:** [ULTIMATE.md](ULTIMATE.md)

## Destaques do fork Luar Play (`android-12.2-ultimate.38`)
- Novo ícone oficial **Luar Play** (launcher, adaptive icon e banner Android TV).
- **Visual Luar Sunset (Telemóvel, Tablet & TV Box):** Hero Card pôr do sol, navegação em cápsula na paisagem/TV Box, foco D-Pad de alto contraste e **6 temas + modo automático** (*Sunset*, *Crimson*, *Luar Cyan*, *Obsidian*, *Ember*, *Paper*, *Auto*) alinhados com o Desktop.
- **Deteção real de hardware & Perfis automáticos:** `LuarHardwareProbe` (CPU/ABI, RAM disponível, resolução/refresh rate, HDR10/HDR10+/DV/HLG, `MediaCodecList` AVC/HEVC/AV1 HW/SW e térmico API 29+), perfis `LOW_END` / `MID_RANGE` / `HIGH_END` (`LuarDeviceProfile`) e `LuarSessionConfigResolver` integrado em `Game.java` (preserva preferências explícitas do utilizador e ativa **AV1 HW** no modo `AUTO`).
- **Segurança & IDE Companion v2:** `LuarIdeSecureStore` com 6 níveis honestos de proteção (`KEYSTORE_HARDWARE_UNKNOWN` sem falsos positivos TEE), protocolo v2 TLS fail-closed com confirmação de fingerprint na primeira ligação, 14 IDEs suportadas e `network_security_config.xml` HTTPS estrito.
- **Leitor de QR Code offline integrado** no diálogo `CONVITE` (permissão apenas ao usar, lanterna e compatibilidade com Android TV) + convites **multi-endereço** (`LAN`, `Tailscale`, `VPN` ZeroTier/WireGuard e `IP público / DDNS`) testados em paralelo.
- Sincronização ao vivo de jogos e capas placeholder (`Sinc.`), Menu Rápido nos controlos virtuais, pesquisa de jogos, Wake-on-LAN direto, `AndroidAudioRenderer` resiliente, diagnóstico seguro e atualizador in-app via GitHub com verificação SHA-256.

## Compilação / Building
- Instale o Android Studio e o Android NDK.
- As dependências nativas pré-compiladas são descarregadas automaticamente pelo Gradle durante o build.
- Consulte [ULTIMATE.md](ULTIMATE.md) para detalhes de assinatura e publicação.

## Autoria e Créditos Upstream (Moonlight Android — GPLv3)

Este projeto preserva integralmente a licença GPLv3 ([LICENSE.txt](LICENSE.txt)) e os créditos dos autores originais do [Moonlight for Android](https://github.com/moonlight-stream/moonlight-android):

- [Cameron Gutman](https://github.com/cgutman)
- [Diego Waxemberg](https://github.com/dwaxemberg)
- [Aaron Neyer](https://github.com/Aaronneyer)
- [Andrew Hennessy](https://github.com/yetanothername)

O Moonlight original foi criado por estudantes da [Case Western](http://case.edu) e iniciado num projeto no [MHacks](http://mhacks.org).
