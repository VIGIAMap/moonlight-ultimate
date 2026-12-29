# Luar Play Android (`Luar-Play.apk`)

Cliente Android open-source (GPLv3) deste fork, construído sobre o [Moonlight for Android](https://github.com/moonlight-stream/moonlight-android) e compatível com [Sunshine](https://github.com/LizardByte/Sunshine) e **Luar Play Desktop**.

## Transferências / Downloads
- **APK (`Luar-Play.apk`):** [GitHub Releases](https://github.com/VIGIAMap/moonlight-ultimate/releases)
- **Guia de compilação e assinatura estável:** [ULTIMATE.md](ULTIMATE.md)

## Destaques do fork Luar Play (`android-12.2-ultimate.27`)
- Novo ícone oficial **Luar Play** (launcher, adaptive icon e banner Android TV).
- **Hero Card *PRONTO A JOGAR*** com degradê escuro, specs ao vivo e marcadores de acento nas secções.
- **Leitor de QR Code offline integrado** no diálogo `CONVITE` (permissão apenas ao usar, lanterna e compatibilidade com Android TV) + convites **multi-endereço** (`LAN`, `Tailscale`, `VPN` ZeroTier/WireGuard e `IP público / DDNS`) testados em paralelo.
- **4 Presets Rápidos de 1 toque** alinhados com o Desktop (*Telemóvel 720p60*, *Wi-Fi 1080p60*, *TV 4K HDR*, *Competitivo 120 FPS*) e **prompts dinâmicos Bluetooth/USB** (*Xbox / PlayStation / Switch / Toque*).
- **5 temas unificados** (14 design tokens): *Crimson* (padrão), *Luar Cyan*, *Obsidian*, *Ember* e *Paper*, com abas em pílula nas Definições sincronizadas com o tema.
- Sincronização ao vivo de jogos e capas placeholder (`Sinc.`), Menu Rápido nos controlos virtuais, pesquisa de jogos, Wake-on-LAN direto, diagnóstico seguro e atualizador in-app via GitHub com verificação SHA-256.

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
