# Mapa de Arquitetura — Luar Play

Comece pelo sintoma observável e siga do produtor até cada consumidor afetado.
Para **Desktop** e **Android**, mantenha os PRs separados (`android/` nunca misturado com `app/`).

| Sintoma / Área | Começar aqui | Verificar ao lado |
| --- | --- | --- |
| **Desktop: shell, temas (14 tokens), diálogos, Stream Fit, Novidades** | `app/gui/main.qml` (`luarTheme`, `themeDialog`, `whatsNewDialog`, `updateDialog`, `incomingPairDialog`, `joinInviteDialog`) | `app/gui/PcView.qml`, `app/gui/HostView.qml`, `app/backend/sunshinehostmanager.h` / `.cpp` |
| **Desktop: Host Sunshine & Pareamento 1-Clique (`luar://pair`)** | `app/backend/sunshinehostmanager.h` / `.cpp` (`createInvite`, `approvePendingPair`, `joinInvite`, DPAPI) | `app/app.pro` (`crypt32.lib`), `app/gui/HostView.qml`, `app/backend/computermanager.h` / `.cpp` |
| **Desktop: Atualizações automáticas (GitHub Releases)** | `app/backend/autoupdatechecker.h` / `.cpp` (filtra `android-*`, sufixo `-ultimate.N`/`-luar.N`, SHA-256) | `scripts/update-windows.ps1`, `.github/workflows/release-desktop.yml`, `updateDialog` em `app/gui/main.qml` |
| **Desktop: compatibilidade Qt 5.14.1 (Steam Link) vs Qt 6** | Guardas `#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)` para `errorOccurred` e `setTransferTimeout` | `import QtQuick 2.9` / `Controls 2.2`, sem `Connections { function on... }`, sem `headerPositioning` |
| **Android: Home, deep link `luar://pair`, navegação** | `android/app/src/main/java/com/limelight/PcView.java` | `AndroidManifest.xml`, `res/layout/activity_pc_view.xml`, `res/layout-land/activity_pc_view.xml`, `AddComputerManually.java` |
| **Android: Pareamento 1-Clique (`luar://pair`)** | `android/app/src/main/java/com/limelight/utils/LuarInviteParser.java` e `LuarInviteHelper.java` | `android/app/src/test/java/com/limelight/utils/LuarInviteParserTest.java`, `res/values*/strings.xml` |
| **Android: Atualizador in-app (SHA-256 + `REQUEST_INSTALL_PACKAGES`)** | `android/app/src/main/java/com/limelight/utils/UltimateUpdateChecker.java` e `UltimateUpdateHelper.java` | `UpdateApkProvider.java`, `UltimateUpdateCheckerTest.java`, `.github/workflows/release-android.yml` |
| **Android: Definições, insets, abas, HUD virtual** | `StreamSettings.java`, `VirtualController.java`, `Game.java`, `UltimateToolsActivity.java` | **Zero AndroidX** (`android/app/build.gradle`) |
| **Web: Cliente browser sem instalação (MVP)** | `web/src/main.ts`, `web/src/theme.css`, `web/src/shell.css` | `web/src/invite.ts`, `web/src/stream-fit.ts`, `web/src/gamepad.ts`, `web/src/webrtc.ts`, `.github/workflows/build-web.yml` |

## Regras rápidas
1. **Sem segredos no repositório ou nos logs:** nunca imprimir tokens de convite, PINs ou passwords.
2. **Licença GPLv3:** preservar atribuições originais do **Moonlight** e **Sunshine**.
3. **Sem frameworks pesados no Web:** `web/` usa TypeScript puro + Vite + os mesmos 14 tokens CSS do Desktop.
