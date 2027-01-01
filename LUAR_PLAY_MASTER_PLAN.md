# Luar Play Ultimate — Master Plan

**Repositório:** https://github.com/VIGIAMap/moonlight-ultimate  
**PR de consolidação:** https://github.com/VIGIAMap/moonlight-ultimate/pull/75  
**Branch:** `feat/android-hardware-profile-pipeline`  
**Base:** `master`  
**Base SHA:** `5566bf548cce1fe288cf4b8ab776b86900f5a013`  
**PR HEAD observado:** `c90ea84c9deadb7c0ffe1f7dd15ad2170d4e4242`  
**Estado do PR na última verificação:** aberto, não integrado.  
**Última verificação:** 2027-01-01 12:40 UTC.

> Este documento descreve o estado observado no PR #75. Não confundir builds ainda em execução com validações concluídas, nem validação CI com testes físicos em dispositivos.

## Resumo executivo

O PR #75 consolida as alterações das Fases 1–10 em 32 ficheiros, com 3.601 adições e 330 remoções. Inclui deteção real de capacidades Android, perfis de hardware e resolução da configuração de sessão, telemetria Desktop, interface QML, reforço de segurança do WebRTC Bridge e melhorias CI/CD.

## Estado das fases

| Fase | Âmbito | Estado observado |
|---|---|---|
| 1 | Auditoria Android | Concluída como base de implementação; ver alterações e testes do PR |
| 2 | Deteção de hardware Android | Implementada em `LuarHardwareProbe`; testes adicionados |
| 3 | Perfis LOW_END / MID_RANGE / HIGH_END | Implementados e cobertos por testes |
| 4 | Integração dos perfis na configuração de sessão | Integrada em `Game.java` e `LuarSessionConfigResolver` |
| 5 | Testes e APK Android | Build Android e verificação de integridade concluídas com sucesso no run 53139658825 |
| 6 | Telemetria e aconselhamento Desktop | Alterações integradas em `LuarStreamAdvisor` e Session |
| 7 | Interface Desktop QML | Painéis e métricas ligados à telemetria real; testes Desktop passaram |
| 8 | Segurança WebRTC | Autenticação remota, validação de origem/CORS, rate limiting e testes incluídos |
| 9 | CI/CD e integridade de artefactos | Workflows atualizados; validação global ainda pendente de conclusão de todos os jobs |
| 10 | Auditoria e documentação final | Este documento regista o estado observado; requer atualização após conclusão CI e testes físicos |

## Alterações e commits do PR #75

1. `d226d44aa8e539b5c1180f2f53e76348dde392f9` — deteção real de capacidades de hardware Android.
2. `924c4fb99b14f7eb35793bf01d33c5099e53c253` — perfis de dispositivos e fallbacks.
3. `5ab75951bb8c000e593f0e9b7c984d9cb0a5677e` — integração de perfis e fallbacks nas sessões Android.
4. `7b1d4f77c999f8ace15042b0d60e125311bd01ab` — integração do LuarStreamAdvisor com telemetria real.
5. `3205d3e2901b644a7d34e9d05c7097b710e1e182` — correção de macros Windows.h em std::min/std::max.
6. `f891390c8094200c8383ac44c334cef6408b086f` — telemetria, painel de rede e perfis QML.
7. `b507843e5f23bfd434923ebbe8480d96723720ac` — autenticação remota e reforço de segurança WebRTC.
8. `2b63c677c5d8d99e70dc64d87785ae8884bd0a58` — correção do cálculo de comprimento em bytes no teste SDP oversized.
9. `ce737bf2a6c9df0e2e601c7eb8c02f0dcf0d9b15` — hardening CI, SHA-256, validação YAML e guardas de release.
10. `c90ea84c9deadb7c0ffe1f7dd15ad2170d4e4242` — atualização da documentação de compatibilidade, segurança e CI.

## Testes e builds observados

### Android

- Workflow: Build Android (Ultimate).
- Run: https://github.com/VIGIAMap/moonlight-ultimate/actions/runs/53139658825
- Commit: `c90ea84c9deadb7c0ffe1f7dd15ad2170d4e4242`.
- Job `Build Android APK (nonRoot debug)`: sucesso.
- Testes unitários e compilação APK executados pelo workflow.
- Verificação de integridade ZIP e geração/verificação SHA-256: sucesso.
- Artefacto: `MoonlightUltimate-Android-nonRoot-debug`.
- Tamanho reportado: 13.881.538 bytes.
- O artefacto inclui o APK e `SHA256SUMS.txt`.
- Trata-se de APK nonRoot debug, não de uma release assinada para Play Store.

### Desktop

- Workflow Desktop Tests, run 53139658875: sucesso.
- C++ unit tests: sucesso.
- IDE Companion TCP integration tests: sucesso.
- Verificação de sincronização de versões e integridade QML: sucesso.

### WebRTC Bridge

- Run: https://github.com/VIGIAMap/moonlight-ultimate/actions/runs/53139658908
- Os testes unitários Rust tinham passado nos jobs Windows e Ubuntu na última consulta.
- Builds release, geração/verificação SHA-256 e upload de artefactos ainda estavam em execução.
- Não declarar a build WebRTC concluída até o run terminar com sucesso.

### Builds Desktop

- Run: https://github.com/VIGIAMap/moonlight-ultimate/actions/runs/53139658870
- Jobs Linux AppImage, Steam Link e Windows estavam em execução.
- macOS estava em fila.
- Não declarar os artefactos Desktop concluídos até todos os jobs relevantes terminarem com sucesso.

## SHA-256 e artefactos

Os workflows atualizados geram manifests `SHA256SUMS.txt` e verificam os hashes antes do upload. No run Android 53139658825, a etapa de verificação SHA-256 passou e o manifest foi incluído no artefacto.

**Nota de rastreabilidade:** os valores hexadecimais completos dos hashes não estão transcritos neste documento porque a resposta de metadados do GitHub não expõe o conteúdo interno do artefacto. Para registar cada digest, descarregar o artefacto correspondente e copiar o conteúdo do respetivo `SHA256SUMS.txt`. Não inferir nem inventar valores.

## Limitações conhecidas

1. **Configuração de streaming:** a mensagem `STREAM CONFIGURATION` é enviada no início da sessão (`LiStartConnection`). Não existe ABR in-band nesta implementação; alterações de configuração não devem ser apresentadas como adaptação dinâmica sem reiniciar/reconfigurar a sessão através de um mecanismo suportado.
2. **Telemetria do host:** não existem métricas diretas de CPU, GPU, VRAM ou temperatura do host. A métrica disponível é `hostProcessingLatency`; não a interpretar como substituto dessas métricas.
3. **VP9:** não é suportado nesta implementação. Não anunciar VP9 como codec disponível.
4. **Aviso Rust:** `webrtc-bridge/src/capture.rs` mantém um aviso `dead_code` porque os campos `width` e `height` não são lidos. É um aviso menor pré-existente, mas pode ser limpo numa alteração separada.
5. **Validação física:** recomenda-se testar em dispositivos reais Android e em hosts Windows, Linux e macOS antes ou depois do merge e antes da próxima release. Os resultados de CI não substituem testes físicos.
6. **Manifesto Android:** foi identificada uma linha temporária referida como `tuc` em `android/app/src/main/AndroidManifest.xml`. Confirmar e remover/reverter essa linha antes do merge, verificando o diff e a validade XML. Não fazer uma substituição cega se a linha já tiver sido corrigida.

## Critérios antes do merge

- [ ] Todos os workflows relevantes do HEAD final do PR terminam com sucesso.
- [ ] Confirmar que os artefactos Desktop, Android e WebRTC foram publicados e correspondem ao HEAD final.
- [ ] Descarregar os artefactos e guardar os valores SHA-256 reais dos manifests.
- [ ] Rever/remover a linha temporária `tuc` do AndroidManifest, se ainda existir.
- [ ] Fazer testes físicos Android e Desktop, registando dispositivos, versões e resultados.
- [ ] Rever o diff final e confirmar que não existem alterações inesperadas.
- [ ] Só depois aprovar e integrar o PR #75.

## Próximas versões propostas

Após merge e validação final:

- Desktop: `v6.2.0-ultimate.25`
- Android: `android-12.2-ultimate.38`

Estas são tags propostas, não releases publicadas. Não criar tags nem anunciar downloads antes de confirmar o merge, os workflows de release e os artefactos finais.
