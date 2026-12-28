---
name: luar-release
description: "Checklist for publishing separate Luar Play Desktop, Android, and Web releases with SHA-256 verification."
---

# Publicar releases do Luar Play

1. **Separar sempre PRs e releases:**
   - **Desktop:** tags `v6.2.0-ultimate.N` (`.github/workflows/release-desktop.yml`, inclui `SHA256SUMS.txt`).
   - **Android:** tags `android-12.2-ultimate.N` (`.github/workflows/release-android.yml`, asset `Luar-Play.apk`).
2. **Antes de lançar:**
   - Confirmar que o CI passou em todas as plataformas alvo.
   - No Android, confirmar incremento de `versionName` e `versionCode` em `android/app/build.gradle`.
   - Confirmar que nenhum segredo, keystore ou credencial entra no commit.
3. **Depois de lançar:**
   - Validar o URL e os hashes SHA-256 dos assets na GitHub Release.
   - Confirmar que o `AutoUpdateChecker` (Desktop) ignora tags `android-*` e o `UltimateUpdateChecker` (Android) lê apenas tags `android-*`.
