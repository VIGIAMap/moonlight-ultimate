# Moonlight Ultimate — Estado de Desenvolvimento

> **Atualizado:** 27 de dezembro de 2026 (Luar Play / Android `12.2-ultimate.16`)
> **Repositório:** https://github.com/VIGIAMap/moonlight-ultimate
> Este documento atualiza o relatório de desenvolvimento original da branch
> `ultimate/audit-and-baseline` (21/12/2026) ao estado real após a integração
> na `master`. Ver também `ANALISE.md` (análise da integração) e
> `android/ULTIMATE.md` (proveniência/build Android).

## 1. Objetivo e decisões

O Moonlight Ultimate é um fork do Moonlight Qt que evolui a experiência de
streaming de jogos: launcher próprio, interface moderna, monitorização de
desempenho, configurações inteligentes e atualização automática.

- Edição: Ultimate · Plataforma inicial: Windows · Prioridade: Balanced
  (equilíbrio qualidade/latência/estabilidade/recursos)
- Interface Qt/QML, lógica/serviços em C++, motor de streaming original

## 2. Auditoria técnica (original, mantém-se)

Arquitetura analisada (motor, sessões, vídeo/áudio, input, QML, estatísticas,
configurações, build Windows) e registada em
`docs/architecture/ultimate-service-boundaries.md`.
Limitação conhecida: a janela Qt principal fica escondida durante o streaming
(o ciclo SDL pode bloquear o event loop do Qt), pelo que o dashboard em jogo
terá de ser overlay/interface separada.

## 3. Desktop — correções no motor de streaming (MERGED)

Integrado na `master` via PR #2 (merge `bfa5994`, 21/12/2026), sobre o
upstream `moonlight-stream/moonlight-qt@55b2e2e`:

- Cálculos de largura de banda, média (janela de buckets completos) e pico
  (exclui bucket em curso); intervalos de amostragem; storage limitado
- Proteção contra overflow dos contadores, divisões por zero e NaN/Inf
  nas estatísticas (FPS/percentagens/tempos)
- Bitrate por defeito endurecido (dimensões/FPS inválidos, aritmética 64-bit,
  clamp ao máximo de `int`)
- Telemetria exposta à UI: bitrate médio/pico (Mbps), disponibilidade e
  sinal de atualização (`Session`, snapshot thread-safe a 4 Hz via
  `BandwidthTracker`); decoders sem suporte reportam `available=false`

**Pendente (runtime):** confirmar a atualização das estatísticas *durante* o
streaming (interação loop SDL ↔ event loop Qt) num host real.

## 4. Interface e launcher (MERGED)

Tema escuro com destaques ciano, navegação lateral, dashboard com contagem de
computadores ligada ao modelo, cartões com estado real do host
(a verificar/pronto/pairing/offline), capas com carregamento assíncrono,
badge de jogo em execução, painel de perfil (resolução/FPS/codec/bitrate das
preferências existentes) e foco visível de teclado/gamepad.

**Mockup aprovado** (`docs/mockups/launcher-desktop.png`, escolhido pelo
utilizador): pesquisa no header a filtrar PCs/jogos por nome, avatar circular
Ultimate na sidebar e botão real de toggle do overlay no painel de perfil.
O ecrã único PCs+jogos do conceito fica como follow-up (exige dados por host
antes da ligação).

**Pendente:** biblioteca completa de jogos, páginas adicionais e revisão
visual em runtime.

## 5. Sistema de atualização automática (código MERGED, validação pendente)

Baseado em GitHub Releases (`AutoUpdateChecker` + `scripts/update-windows.ps1`):
procura última release estável (ignora draft/prerelease), download assíncrono
com verificação SHA-256, URLs HTTPS, limite de 1 GB, seleção x64/ARM64;
instalador valida hash, aguarda o fim do processo (timeout 120 s), valida
layout/`payload`/executável, limita extração a 2 GB, rejeita paths inseguros,
faz backup, copia, reinicia e faz rollback se o arranque falhar.

**Pendente:** assinatura Authenticode; publicação automática dos pacotes
Windows nas Releases (hoje vão apenas como artefactos de CI); teste real de
instalação/rollback.

## 6. Builds (VALIDADOS no CI)

✅ **Compilação validada em CI** (runs
[50754098996](https://github.com/VIGIAMap/moonlight-ultimate/actions/runs/50754098996) e
[50756690780](https://github.com/VIGIAMap/moonlight-ultimate/actions/runs/50756690780)):
Windows x64+ARM64 (Qt 6.12.1/MSVC, pacote WiX, ZIPs de update nos artefactos),
macOS, Linux/AppImage e Steam Link. Correções necessárias encontradas pelo CI:
literais `QLatin1Char('v')` e guard Qt ≥ 5.15 em `setTransferTimeout`
(Steam Link usa Qt 5.14.1).
⚠️ **Runtime Windows por testar** no hardware de destino (§10).

## 7. Android (NOVO — posterior ao relatório original)

- Fonte oficial `moonlight-stream/moonlight-android@10ce79f` vendorizada em
  `android/` (submodules incluídos; mesmo pin `moonlight-common-c@97dd7dd`
  do desktop), GPLv3 preservada — detalhes em `android/ULTIMATE.md`
- Branding Android: `applicationId` próprio
  (`com.vigiamap.moonlightultimate`), label e identidade na app **"Luar Play"**
  (desde `12.2-ultimate.16`, PR #15), tema escuro/ciano, GPLv3 e autoria upstream preservados
- **v1** (`12.2-ultimate.1`): só label/versão/fundo — visualmente quase
  idêntico ao oficial (confirmado em teste)
- **v2** (`12.2-ultimate.2`): branding visível — wordmark ciano nos ecrãs de
  PC, cartões com contorno ciano no foco, título de apps ciano, fundo do
  ícone `#0D1721` (promovida à `master` via PR #3, merged)
- **v3** (`12.2-ultimate.3`): overlay em jogo Ultimate — header
  "MOONLIGHT ULTIMATE" + estatísticas em ciano sobre painel navy (#0D1721)
  com contorno ciano, igualando a identidade do overlay desktop da Fase 5
- **v4** (`12.2-ultimate.4`): header do launcher do mockup aprovado — marca
  de lua crescente ciano + wordmark + tagline "STREAM YOUR PC GAMES
  ANYWHERE" (retrato/paisagem) e nomes dos PCs em branco bold
- **v5** (`12.2-ultimate.5`): layout do mockup corrigido por feedback — cartões
  de PC largos/horizontais com estado em direto (Online/Pareamento/Offline),
  grelha de jogos a 3 colunas e barra inferior HOME/GAMES/SETTINGS/ADD PC
  com ações reais nas telas de PCs e de jogos
- **v6** (`12.2-ultimate.6`): layout combinado aprovado — ecrã principal
  único com COMPUTERS + GAMES (grelha alimentada pela cache real do primeiro
  PC pareado) e ecrã Add PC redesenhado (passos Address→Pair→PIN, campo
  Ultimate, botão CONNECT)
- **v7** (`12.2-ultimate.7`, PRs #6/#7): suporte a assinatura estável via
  GitHub Secrets (`ULTIMATE_*`, PKCS12) com fallback debug; a build `.7`
  confirmou no log que os secrets ainda não estavam configurados no repo
  (utilizador tem de os criar como *Repository secrets*)
- **v8** (`12.2-ultimate.8`): polimento do menu principal Android do mockup
  `docs/mockups/menu-android-home-v3.png` (opção 1) — header empilhado
  (lua + wordmark bicolor + tagline) sem botões duplicados, pill ciano no
  HOME da barra inferior, título GAMES em branco; o utilizador confirmou
  manter o ecrã combinado em vez do fluxo oficial só-PCs
- **v16** (`12.2-ultimate.16`, PRs #14, #15 e #16):
  - **PR #14:** cabeçalho escuro com botão de voltar e resumos dinâmicos nas Definições (`StreamSettings`) sem recarregamento brusco; modo paisagem do Launcher unificado com secção de Jogos sem duplicar botões laterais; abertura direta de jogos na Home e carregamento automático da cache quando online; teste de vibração e tema escuro em `UltimateToolsActivity`; traduções PT-BR.
  - **PR #15:** nome da app (`app_label`), cabeçalho/wordmark e overlay in-stream atualizados para **Luar Play** (mantendo `applicationId` e licença GPLv3).
  - **PR #16:** Menu Rápido (Quick HUD) nos controlos digitais com teclado, atalhos `ESC`/`ALT+TAB`/`Win`, overlay FPS, mover/redimensionar/opacidade/reset, desconectar e auto-ocultar com comando físico; barra de pesquisa em `AppView`; botão direto **LIGAR PC / WAKE PC** nos cards offline; seletor de PC na Home; teste real de alcance TCP (ms) aos PCs guardados; poupança automática de dados móveis (8 Mbps); verificador de atualizações Android no GitHub Releases (`UltimateUpdateChecker` + testes unitários); secção *Atualizações e Ajuda* e lista escura em `StreamSettings`.
- **v15** (`12.2-ultimate.15`, PRs #12 e #13): refresh visual neon do gamepad
  virtual (bordas coloridas ABXY em repouso, botões L/R em pílula, brilho
  radial nos analógicos e respeito à opacidade) + rotação da chave de
  assinatura de teste (`SHA-256` atualizado no workflow de release).
- **v14** (`12.2-ultimate.14`): correção visual após feedback do screenshot —
  ABXY mostram as cores mesmo em repouso e o D-pad passa a cruz compacta com
  setas; input/hitboxes mantidos.
- **v13** (`12.2-ultimate.13`): refresh visual do gamepad virtual aprovado
  no mockup — navy translúcido, contornos ciano, feedback ativo e ABXY coloridos;
  mantém hitboxes, lógica de input, editor e opacidade. Requer teste visual em jogo.
- **v12** (`12.2-ultimate.12`): follow-up às settings — preset Máxima usa
  uma combinação real de resolução/FPS, H.264 limpa HDR incompatível e o teste
  de comandos atualiza a lista em ligações/desligações enquanto está aberto;
  testes unitários puros para seleção de modos.
- **v11** (`12.2-ultimate.11`): ferramentas práticas nas Settings — estado
  da rede reportado pelo Android e teste local de comandos (botões/sticks);
  sem declarar latência/alcance ao PC que não foi medido.
- **v10** (`12.2-ultimate.10`): Settings com predefinições de qualidade
  (Máxima/Equilibrado/Rápido), dependência HDR/formato, overlay de desempenho
  em Streaming e textos/resumos novos em PT-PT. Resolução/FPS automáticos
  continuam adiados para uma fase com teste em dispositivo.
- **v9** (`12.2-ultimate.9`): correção de insets — a barra inferior do
  menu ficava por baixo dos botões digitais/gesto do telemóvel
  (edge-to-edge do targetSdk 36); `PcView`/`AppView` passam padding
  inferior igual ao inset da barra do sistema
- Releases de teste publicadas no GitHub com APK debug-assinado (sideload):
  `android-12.2-ultimate.1` … `.15`, via workflow
  `release-android.yml` (criar a prerelease `android-*` anexa o `Luar-Play.apk`).
  Próxima release pronta: `android-12.2-ultimate.16`.

**Pendente:** teste em dispositivo real das novidades `v16` (pareamento/streaming/Quick HUD/WOL/alcance TCP).

## 8. Estado no GitHub (27/12/2026)

| Item | Estado |
|---|---|
| `master` | `763ee0d5` (pré-bump `.16`) — PRs #12–#16 mergeados |
| PR #1 (`ultimate/audit-and-baseline`) | **MERGED** (via PR #2) |
| PR #2 (`arena/09fe2f6e-moonlight-ultimate`) | **MERGED** 21/12/2026 |
| PR #3 (`arena/09fe2f6e-moonlight-ultimate`) | **MERGED** 21/12/2026 |
| PR #4 (`arena/09fe2f6e-moonlight-ultimate`) | **MERGED** (Overlay Ultimate + launcher mockup + Android ultimate.4) |
| PR #12 (`feat/android-virtual-gamepad-neon`) | **MERGED** (Android gamepad neon `ultimate.15`) |
| PR #13 (`release/android-12.2-ultimate.15`) | **MERGED** 27/12/2026 (bump `.15` + SHA-256) |
| PR #14 (`feat/android-settings-launcher-polish`) | **MERGED** 27/12/2026 (Definições + Launcher unificado + PT-BR) |
| PR #15 (`feat/android-luar-play-branding`) | **MERGED** 27/12/2026 (branding **Luar Play**) |
| PR #16 (`feat/android-ultimate-ux-suite`) | **MERGED** 27/12/2026 (Quick HUD + pesquisa + WOL + TCP + dados móveis + update checker) |
| Builds na master | Android ✅ verde em todos os PRs #12–#16 |
| Releases | `android-12.2-ultimate.1` … `.15` (`.16` pronta para publicar) |

## 9. Funcionalidades — estado atual

| Funcionalidade | Estado |
|---|---|
| Identidade visual Ultimate (desktop) | Implementada (merged) |
| Estrutura do launcher / cartões / perfil (desktop) | Implementada (merged), revisão runtime pendente |
| Correções de estatísticas/bitrate | Implementadas (merged) + smoke-test isolado do `BandwidthTracker` ✅ |
| Builds Windows/macOS/Linux/SteamLink | ✅ Validados no CI |
| Sistema de atualização (desktop) | Implementado (merged); publicação Windows + Authenticode + teste E2E pendentes |
| Android **Luar Play** (`12.2-ultimate.16`) | ✅ Branding, Definições escuras com resumos dinâmicos, Launcher retrato/paisagem unificado, pesquisa de jogos, botão Wake-on-LAN direto e seletor de PC mergeados; teste em dispositivo pendente |
| Quick HUD / controlos digitais (Android) | ✅ Menu Rápido (teclado, atalhos PC, overlay FPS, mover/redimensionar/opacidade/reset, desconectar) e auto-ocultar com comando físico mergeados |
| Diagnóstico, dados móveis e updates (Android) | ✅ Teste TCP/ms aos PCs guardados, vibração, limite 8 Mbps em dados móveis e `UltimateUpdateChecker` (+ testes unitários) mergeados |
| Monitorização durante streaming / overlay em jogo | Código implementado (desktop + Android **Luar Play**); runtime por validar |
| Biblioteca completa de jogos / perfis por jogo / otimização inteligente | Por desenvolver |

## 10. Próximas etapas

- **Fase 1 (build):** ✅ compilação x64/ARM64 validada — falta arrancar e
  usar no PC de destino (i7-8700 / RTX 3070 / 16 GB)
- **Fase 2 (atualizador):** publicação automática nas Releases (Windows),
  hashes, teste download/instalação/rollback, Authenticode
- **Fase 3 (monitorização):** validar telemetria durante streaming e
  concorrência decoder/pacer/UI
- **Fase 4 (biblioteca):** deteção de jogos, capas, favoritos, histórico
- **Fase 5 (em jogo):** ✅ código do overlay Ultimate (desktop + Android v3)
  — falta validar em runtime (Sunshine real / dispositivo) e decidir controlos
  rápidos adicionais para lá dos atalhos existentes
- **Fase 6 (otimização/testes):** Sunshine real no hardware acima, prioridade
  Balanced (qualidade/latência/estabilidade/recursos)

## 11. Avaliação

A base técnica e visual está integrada e **compila em todas as plataformas
no CI**, com APK Android de teste publicado. Continua **não recomendada a
distribuição pública** até: (1) teste runtime Windows + Sunshine no hardware
de destino, (2) teste do APK em dispositivo, (3) validação ponta-a-ponta do
atualizador. O próximo grande objetivo mantém-se: validar essas três frentes
e só depois promover a distribuição.
