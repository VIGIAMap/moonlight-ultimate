# Análise — `VIGIAMap/moonlight-ultimate`

> **Data:** 2026-12-21 · **Branch local:** `arena/09fe2f6e-moonlight-ultimate` (= `master` @ `460d52d`)
> **Âmbito:** estado do repositório, arquitetura, build, divergência face ao upstream e trabalho “Ultimate” existente no GitHub. Nenhum código foi alterado.

---

## 1. Resumo executivo

| Pergunta | Resposta |
|---|---|
| O que é isto? | Fork (`VIGIAMap/moonlight-ultimate`, criado 2026-12-18) do **Moonlight PC / moonlight-qt** — cliente open-source de streaming para hosts NVIDIA GameStream / **Sunshine**. |
| Há código “Ultimate” neste checkout? | **Não.** Esta branch está byte-a-byte igual ao `master` @ `460d52d` (2026-12-15, `Revert "Don't zip single files"`). `ahead_by = 0`. |
| Onde está o trabalho Ultimate? | No GitHub, na branch remota `ultimate/audit-and-baseline` → **PR #1 (Draft, “WIP”)**, ainda não trazido para aqui nem validado por CI. |
| Está atualizado face ao upstream? | **Não: 119 commits atrás** de `moonlight-stream/moonlight-qt:master` (HEAD upstream `55b2e2e`, 2026-12-21). |
| Versão | **6.2.0** (`app/version.txt`; upstream v6.2.0 publicado 2026-10-04) — é a versão atual lançada, mas o `master` upstream já avançou. |
| Compila aqui / agora? | **Não neste ambiente:** faltam Qt/qmake e os 3 submodules não estão inicializados. O PR #1 também não tem checks de CI. |
| Licença | **GPLv3** — qualquer distribuição do “Ultimate” tem de respeitar a GPL (código-fonte correspondente incluído). |

**Conclusão em uma frase:** a base é excelente e madura (é o Moonlight oficial), mas o projeto “Ultimate” ainda está na fase *baseline/hardening não validado* — o próximo passo correto não é escrever features novas, é **sincronizar o upstream e validar o PR #1 com um build real**.

---

## 2. Identidade e estado do repositório

- Remoto único: `origin → https://github.com/VIGIAMap/moonlight-ultimate.git` (fork de `moonlight-stream/moonlight-qt`).
- Clone local **shallow** (`.git` com 1 commit visível) — por isso o `git log` local só mostra `460d52d`; a história completa está no GitHub.
- Issues desativadas no fork; sem releases próprias; sem labels no PR #1.
- Árvore limpa (`nothing to commit`) antes desta análise.

### Divergência face ao upstream (verificado via API do GitHub)

```
compare moonlight-stream:master...HEAD  →  status: behind · behind_by: 119 · ahead_by: 0
```

Amostra do que já passou à frente (exemplos reais dos 119):

- Dependências: **SDL 3.4.x → 3.5.x** (+ sdl2-compat), envio de `SERVER_INFORMATION` inicializado antes de `LiStartConnection()`;
- Windows: *GameInput redistributable* (trigger rumble, >4 gamepads), **libusb** em Windows/macOS/AppImage, WiX Toolset 7.0.1, novo naming de payloads VCRedist;
- CI/manutenção: Renovate, `actions/checkout@v7`, `upload-artifact@v7`, remoção de schedules duplicados, *suppress ubuntu runner updates*;
- Vídeo: flags de fila Vulkan propagadas ao FFmpeg (FFmpeg 9+ / libplacebo v7.387+).

> Isto importa: cada semana de atraso aumenta os conflitos do PR #1, sobretudo em `session.cpp`, `ffmpeg.cpp`, `autoupdatechecker.*` e nos `.pro`/workflows — exatamente os ficheiros que o PR toca.

---

## 3. Arquitetura (o que faz cada parte)

Stack: **Qt 6 (compat. Qt 5.12+) · C++17 · qmake (`.pro`, sem CMake) · QML/Qt Quick Controls · SDL2 via camada `SDL_compat.h` (SDL3) · FFmpeg · OpenSSL · Opus · expat**.

297 ficheiros · ~41,5 mil linhas C++/C/header/QML no `app` (+ `h264bitstream` + `AntiHooking`):
63 `.cpp`, 61 `.h`, 19 `.qml`, 30 traduções (`.ts`/`.qm`), 8 `.pro`, shaders HLSL/EGL/Metal.

```
moonlight-qt.pro            # subdirs: moonlight-common-c → qmdnsengine → app → h264bitstream (+AntiHooking no Windows)
├── app/
│   ├── main.cpp (1 117 ln)         # arranque Qt/SDL, logger (com redação de rikey/clientcert!), CLI vs GUI
│   ├── backend/                    # lógica de rede/hosts (sem UI)
│   │   ├── nvhttp.*                # API HTTP/HTTPS ao host: serverinfo, apps, streaming start/stop, pinning de certificado
│   │   ├── nvpairingmanager.*      # pairing PIN + certificado de cliente (IdentityManager)
│   │   ├── computermanager/seeker  # descoberta mDNS + polling, estado dos PCs
│   │   ├── computer/app models…    # nvcomputer, nvapp, boxartmanager, richpresencemanager (Discord RPC)
│   │   └── autoupdatechecker.*     # verificação de atualizações
│   ├── streaming/
│   │   ├── session.cpp (2 411 ln)  # ★ coração: ciclo de vida da sessão LiStart/LiStopConnection, input+audio+video
│   │   ├── video/ffmpeg.cpp (2 253 ln) # descodificação FFmpeg + overlay de telemetria/perf
│   │   │   └── ffmpeg-renderers/   # um por plataforma: d3d11va, dxva2 (Win) · vaapi/vdpau/drm/egl/vulkan-plvk (Linux) · VideoToolbox/Metal (macOS) · mmal (Pi) · cuda (desativado) · sdlvid (software)
│   │   ├── input/                  # gamepad (até 16, force feedback/motion), teclado (atalhos do sistema), rato, touch absoluto/relativo
│   │   └── audio/renderers/sdl*    # renderização SDL/Opus, surround 7.1
│   ├── gui/                        # QML: main/PcView/AppView/SettingsView (1 816 ln)/GamepadMapper + models C++
│   ├── cli/                        # modo headless: pair, startstream, quitstream, listapps
│   └── settings/                   # StreamingPreferences (QSettings), fetches de mapping/compat
├── moonlight-common-c/ (★ submodule) # protocolo de streaming (ENet, pairing crypto) — vazio neste checkout
├── qmdnsengine/        (★ submodule) # descoberta mDNS dos hosts — vazio neste checkout
├── app/SDL_GameControllerDB (★ submodule) # base de dados de comandos — vazio neste checkout
├── h264bitstream/                  # parsing/manipulação de bitstream H.264 (vendorizado)
└── AntiHooking/ (Windows)          # proteção anti-hooking da DLL de captura nos builds Windows
```

**Fluxo principal:** GUI/CLI → `backend` descobre e faz pairing (HTTPS com cert pinado, fallback HTTP pré-pairing) → `Session` abre a ligação do `moonlight-common-c` (`LiStartConnection`) → FFmpeg descodifica H.264/HEVC/AV1 (+YUV 4:4:4 no Sunshine, HDR) → renderer específico da plataforma apresenta; SDL trata input/áudio.

**Pontos fortes da arquitetura (herdados):** separação backend/streaming/gui/cli razoável; backends de vídeo intercambiáveis atrás de `decoder.h`/`renderer.h`; suporte multiplataforma real (Win/macOS/Linux/Steam Link/RPi/ARM/RISC-V); i18n completa (30 línguas, Weblate).

---

## 4. Build & CI

| Plataforma | Requisitos (resumo) | Estado |
|---|---|---|
| Windows | Qt 6.11+ MSVC (VS 2026), `setup-deps.ps1` descarrega prebuilts para `libs/` | Não testável aqui (sem Windows/Qt) |
| macOS | Qt 6.11+, Xcode 15+, `setup-deps.py` | Não testável aqui |
| Linux | Qt 6 + FFmpeg 4.0+ (6.1+ p/ Vulkan/libplacebo ≥7.349), SDL2, opus, va/vdpau/drm/wayland… via pkg-config | **Sem Qt/qmake neste sandbox** |
| Steam Link | SDK da Valve + `STEAMLINK_SDK_PATH`; limites 1080p60/40 Mbps, sem HDR | Script próprio (`scripts/build-steamlink-app.sh`) |

- Entrada: `qmake6 moonlight-qt.pro && make debug|release` → `app/moonlight`. releases via `scripts/build-arch.bat`, `generate-bundle.bat` (WiX), `generate-dmg.sh`, AppImage.
- CI (`.github/workflows/`, `permissions: contents: read`): `build.yml` orquestra 3 reusables — `build-appimage.yml` (180 ln), `build-win-mac.yml` (126 ln), `build-steamlink.yml` (41 ln). Dispara em `push` e em PRs para `master`. Inclui step de versão CI = primeiros 6 chars do SHA.
- **Sem suite de testes automatizados:** só `config.tests/{EGL,SL}` (compile-tests do qmake). Não há testes unitários de `BandwidthTracker`, preferences, pairing, etc. — lacuna relevante para um fork que quer “hardening”.

---

## 5. O trabalho “Ultimate” já existente — PR #1

**`[WIP] Moonlight Ultimate Balanced — hardening baseline`** · Draft · branch `ultimate/audit-and-baseline` @ `b660f82` · **22 ficheiros, +1 384 linhas** · `statusCheckRollup: []` (sem qualquer check executado).

Ficheiros principais:

| Área | Ficheiros | O que muda (segundo o próprio PR) |
|---|---|---|
| Telemetria/bitrate | `streaming/bandwidth.{cpp,h}`, `session.{cpp,h}`, `video/decoder.h`, `video/ffmpeg.{cpp,h}`, `settings/streamingpreferences.cpp` | Endurecer ring-buffer/buckets do BandwidthTracker (overflow, buckets incompletos, saturação), clamp do bitrate default, guards contra divisão por zero; nova interface de telemetria do decoder expondo **média/pico Mbps** como propriedades QML read-only na Session (decoders sem suporte, ex. SLVideo, reportam `available=false`) |
| UI | `gui/main.qml` (+428), `PcView.qml`, `AppView.qml`, `NavigableItemDelegate.qml`, `SettingsView.qml`, `qml.qrc` | Tema Material escuro + acento ciano, toolbar mais escura, dashboard com contagem de hosts ligada ao `ComputerModel`, estados reais do host (a verificar/pronto/pairing/offline), artwork async com mipmap, foco visível de teclado/gamepad |
| Atualizações | `backend/autoupdatechecker.{cpp,h}`, `scripts/update-windows.ps1` (novo, 155 ln), workflows | Reescrita do checker (264+/178−) + script PowerShell de update no Windows |
| Docs | `docs/architecture/ultimate-service-boundaries.md` (novo), `docs/updates/github-release-updates.md` (novo) | Fronteiras de serviço pretendidas e política de updates via GitHub Releases |
| Build | `.github/workflows/build{,-win-mac}.yml`, `scripts/build-arch.bat` | Pequenos ajustes de pipeline Windows/macOS |

**O PR é honesto sobre o estado:** declara que os smoke-tests C++17 do BandwidthTracker foram isolados e não foram relançados sobre o HEAD final; que **não houve** build Qt/MSVC, lint QML nem teste com host Sunshine real; e lista 5 passos em falta (snapshot sincronizado de telemetria FPS/RTT/jitter/drops, testes determinísticos, build Windows x64 verde, teste end-to-end). Manter *Draft* até lá é a decisão certa.

---

## 6. Riscos e dívidas técnicas (priorizados)

### Críticos para o “Ultimate”
1. **Desfasamento de 119 commits** — o custo de sincronizar cresce; o PR vai conflitar (SDL 3.5, WiX 7, actions v7 já mudaram ficheiros que o PR toca).
2. **PR #1 sem CI verde** — sem build, qualquer merge é fé. O workflow já existe; falta fazê-lo correr e passar sobre a branch.
3. **Telemetria thread-unsafe por desenho (ainda)** — FPS/RTT/jitter/drops são escritos por threads de decoder/pacer; expor a QML sem snapshot atómico é corrida de dados. O PR reconhece isto e bem.
4. **Zero testes automatizados** no projeto base — o hardening de `bandwidth` precisa de testes versionados, não smoke-tests locais desaparecidos.

### Estruturais (herdados do upstream)
5. **Monólitos:** `session.cpp` 2 411 ln, `ffmpeg.cpp` 2 253, `drm.cpp` 2 120, `SettingsView.qml` 1 816 — alto risco de regressão ao mexer.
6. **~40 TODO/FIXME/HACK** assinalados; a maioria são hacks de plataforma documentados (Wayland vsync, macOS scroll, GNOME fractional scaling…) — dívida conhecida, não alarmante, mas convém não adicionar mais.
7. **Build qmake + dependências externas por plataforma** (`libs/` descarregado por scripts, submodules obrigatórios) — reprodutibilidade fraca fora do CI; Docker de packaging existe upstream (`cgutman/moonlight-packaging`) e devia ser a referência.
8. **Superfície de segurança:** pairing por PIN, `rikey`/`clientcert` trafegam nos URLs de `nvhttp` (o logger em `main.cpp` já os redige — verificar que nenhum caminho novo do fork regista URLs/token), cert pinning por host, e `AntiHooking` só no Windows. Antes de distribuir, rever logs e o novo `update-windows.ps1` (code-signing/integridade do download).

### Legais / de distribuição
9. **GPLv3:** manter avisos de copyright (Cameron Gutman e contribuidores), publicar o código-fonte correspondente de qualquer binário “Ultimate”, e não reutilizar marcas/assets de forma a sugerir endosso oficial do Moonlight.

---

## 7. Recomendação — caminho proposto

### P0 — ordem certa das operações
1. **Sincronizar com o upstream** (`moonlight-stream/moonlight-qt:master` atual) para uma branch de trabalho nova; resolver conflitos do PR #1 por cima — nesta fase o PR é pequeno (22 ficheiros) e ainda barato de rebasear.
2. **Trazer o PR #1 para esta sessão/branch** (cherry-pick ou checkout de `ultimate/audit-and-baseline`), inicializar submodules (`git submodule update --init --recursive`) e **correr o workflow Windows x64** (e AppImage) até ficar verde; corrigir warnings QML/compilador.
3. Só então **testar contra um host Sunshine real**: discovery, pairing, streaming, reconnect, overlay de performance, recuperação do decoder.

### P1 — tornar o hardening fiável
4. Transformar os smoke-tests do `BandwidthTracker` em **testes versionados** (mesmo que simples, executados no CI).
5. Desenhar o **snapshot de telemetria sincronizado** (estruturas atómicas/`QMutex` curto no limite decoder→Session→QML) antes de expor FPS/RTT/jitter.
6. Rever `autoupdatechecker` + `scripts/update-windows.ps1` quanto a assinatura/validação de checksums dos binários.

### P2 — produto
7. Decidir o âmbito “Ultimate” (Windows-first, como o PR sugere?) e registar em `docs/architecture/` usando a base que o PR já criou.
8. Processo de releases próprio (tags `v6.2.0-ultimate.N`, notas de release, artefactos assinados) e rotina de sync semanal com o upstream (há 119 commits de diferença — automatizar com Renovate como o upstream fez).

### O que evitar
- Novas dependências de UI (Electron/web) ou pipelines de telemetria duplicados — o PR #1 acerta ao ficar no Qt Quick nativo; não regredir nisso.
- Mergear o PR #1 (nem que seja “só a UI”) sem build verde — a UI toca `main.qml`/`PcView.qml`, que o upstream também mexe.

---

## 8. Veredicto

**Base: muito boa. Estado do “Ultimate”: protótipo promissor, não validado.** O valor do fork nos próximos dias não está em mais linhas de código, está em três gestos: *sincronizar upstream → build verde → teste com Sunshine*. Feito isso, o hardening de bandwidth/telemetria e o refresh de UI do PR #1 são uma fundação sólida e de baixo risco para o resto do produto.

---

*Método: inspeção do checkout (`460d52d`, shallow), `app.pro`/workflows/scripts, contagem de LOC e TODOs, e consulta à API do GitHub (fork, compare com upstream, PR #1 e branches remotos) em 2026-12-21. Nenhum build foi executado — o ambiente não tem Qt; essa é, precisamente, a primeira validação a fazer.*

---

## 9. Addendum — sync upstream + integração do PR #1 (executado em 2026-12-21)

**Branch:** `arena/09fe2f6e-moonlight-ultimate` (única branch tocada; `master` intacto).
**Commits:** `0fa1cd0` *Sync with upstream* (merge `--no-ff` de `moonlight-stream/moonlight-qt@55b2e2e`, 119 commits, 80 ficheiros — limpo) → `86a5fd1` *Merge Ultimate PR #1* (merge `--no-ff` de `ultimate/audit-and-baseline@b660f82`, 67 commits preservados como segundo parent; base comum `460d52d` confirmada nas três refs via deepen=300).

**Conflitos (apenas 4 ficheiros, de 12 sobrepostos) e resolução:**

| Ficheiro | Resolução |
|---|---|
| `app/streaming/session.h`, `session.cpp` | União dos dois lados: cleanup de terminação do upstream (`handleConnectionTerminated`, `dispatchDeferredCleanup`, `drainPendingSessionEvents`, `QSharedPointer<NvComputer>`) + telemetria do PR (`refreshVideoBandwidthStats`, timer 4 Hz, propriedades QML). Ordem de inicialização de membros verificada. |
| `app/backend/autoupdatechecker.h/.cpp` | Adotada a implementação do PR (GitHub Releases do fork + download com SHA-256 verificado + handoff para instalador Windows; substitui o fluxo legado `update.json`/`getPlatform` do upstream), **portando a melhoria do upstream**: parsing com `QVersionNumber` em vez do parser manual de quad do PR, mantendo a normalização de tags (`v` inicial, sufixos `-`/`+`). API QML↔C++ (`start/downloadPackage/installDownloadedPackage` + 6 sinais) confirmada consistente com `main.qml`. |

**Auditoria semântica dos auto-merges** (conflito textual =/= correção semântica): confirmado que as mudanças de API do upstream estão consistentemente aplicadas no QML do PR — `AppView.computerUuid` (era `computerIndex`), role `appCollectorGame` (era `isAppCollectorGame`), `deleteComputer/renameComputer(QString uuid)`, `NavigableToolButton.activate()` (era `.clicked()`), `SettingsView` → `slider.defaultBitrateKbps`; roles `online/paired/statusUnknown/running` do PR continuam a existir. Sem IDs QML duplicados; parênteses/braces equilibrados nos ficheiros tocados.

**Submodules:** inicializados nos pins novos do upstream (`moonlight-common-c@97dd7dd` + `enet`/`nanors`, `qmdnsengine@920c097`, `SDL_GameControllerDB@3fcd764`).

**Validação de build — resultado (2026-12-21):** compilação local impossível neste sandbox (sem Qt; repositórios Debian bloqueados — só `github.com`/`npm`/`pypi` acessíveis), pelo que a validação foi feita pelo **GitHub Actions no push** desta branch — **[run 50754098996: ✅ success em todos os jobs](https://github.com/VIGIAMap/moonlight-ultimate/actions/runs/50754098996)** (HEAD `d690bca`): AppImage/Linux, Steam Link (Qt 5.14.1), Windows x64+ARM64 (Qt 6.12.1/MSVC, pacote WiX, upload do ZIP de update) e macOS (Qt 6.11.3, DMG), com artefactos das 4 plataformas. O build de release Windows/macOS usa `qtquickcompiler`, pelo que os QML do PR também foram compilados.

O caminho até verde exigiu duas correções de compilação (ambas herdadas do código nunca compilado do PR):

| Commit | Correção | Origem |
|---|---|---|
| `4d263c7` | `QLatin1Char("v"/"-"/"+")` → `QLatin1Char('v'/'-'/'+')` (C2440 no MSVC) | Parser de versão do PR, copiado para o helper `parseVersionNumber` na resolução de conflitos |
| `d690bca` | Guard `QT_VERSION >= 5.15` em `setTransferTimeout` (2 sítios) | API do Qt 5.15 usada em build Steam Link com Qt 5.14.1 |

Adicionalmente, o `BandwidthTracker` merged foi compilado e testado isoladamente com `g++ -std=c++17` (só depende da STL): bucket de 125 000 bytes ⇒ média 0,400 Mbps / pico 4,000 Mbps exatos, bucket em curso excluído, saturação sem wrap e configs degeneradas (janela 0, intervalo 0, janela minúscula, janela enorme com buckets limitados a 4096) sem crash.

**O que continua por validar (não assinalar como validado sem isto):** execução/visual QML em runtime, pairing/discovery/streaming/reconnect/overlay contra um host Sunshine real, e o fluxo de update Windows (download → instalador) numa máquina Windows. O próximo passo natural é promover esta branch a PR (substituindo o Draft #1 da branch antiga) depois desse teste end-to-end.
