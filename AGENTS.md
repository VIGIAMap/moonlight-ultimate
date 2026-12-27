# Guia do Repositório — Moonlight Ultimate (`VIGIAMap/moonlight-ultimate`)

Fork do **Moonlight Qt** (`moonlight-stream/moonlight-qt`) com cliente desktop (Windows/macOS/Linux/Steam Link) e cliente **Android** vendorizado em `android/` (APK de sideload distribuído como `Luar-Play.apk`).

Consulte `docs/development-status.md` e `android/ULTIMATE.md` para o estado atual; `ANALISE.md` é histórico (pré-PR #2).

## Fronteiras e responsabilidades

- **Desktop (`app/`, `moonlight-common-c/`, `qmdnsengine/`, `h264bitstream/`, `AntiHooking/`, `scripts/`):** Qt/QML + C++17 + qmake (`.pro`).
- **Android (`android/`):** cópia vendorizada de `moonlight-stream/moonlight-android` (`com.vigiamap.moonlightultimate`). Não misturar alterações de desktop e Android no mesmo PR sem necessidade.
- **CI/CD (`.github/workflows/`):**
  - `build.yml` — apenas desktop/Steam Link (ignora `android/**`, `docs/**`, `**/*.md` e tags `android-*`).
  - `build-android.yml` / `release-android.yml` — apenas Android (`Luar-Play.apk`).

## Regras inegociáveis

1. **Licença GPLv3:** preservar avisos de autoria, copyright e licença original em qualquer mudança de marca ou release (`README.md`, `android/ULTIMATE.md`, `LICENSE`).
2. **Assinatura estável Android:** nunca commitar keystores ou senhas. Os secrets (`ULTIMATE_KEYSTORE_BASE64`, `ULTIMATE_STORE_PASSWORD`, `ULTIMATE_KEY_ALIAS`, `ULTIMATE_KEY_PASSWORD`) ficam apenas no GitHub Actions; nunca imprimir valores de secrets em logs.
3. **Sem regressão de compatibilidade:** manter suporte a Qt 5.14.1 (Steam Link) e Qt 6.x (Windows/macOS) — usar guards `QT_VERSION` quando usar APIs novas.
4. **Atualização automática Windows:** `AutoUpdateChecker` + `scripts/update-windows.ps1` exigem HTTPS e verificação SHA-256.
5. **Fluxo de entrega:** não fazer push direto em `master`; usar branch isolada e abrir PR para revisão e validação no CI.

## Verificação

- **Android:** `cd android && ./gradlew :app:testNonRootDebugUnitTest :app:assembleNonRootDebug`
- **Desktop:** validar via workflow `Build` (Windows x64/ARM64, macOS, AppImage e Steam Link) ou `qmake` local com submodules inicializados.
- **Sincronização upstream:** acompanhar divergência contra `moonlight-stream/moonlight-qt:master` para evitar acúmulo de conflitos em `session.cpp`, `ffmpeg.cpp`, `autoupdatechecker.*` e workflows.

## Idioma

Responda ao mantenedor em **português** claro e objetivo.
