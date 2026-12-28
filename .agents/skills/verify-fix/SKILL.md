---
name: verify-fix
description: "Verify a Luar Play bug fix independently against its baseline, including a negative control and the actual user path."
---

# Provar uma correção (Luar Play)

1. Leia o sintoma reportado e a referência em `docs/development/architecture.md` antes de editar.
2. Reproduza o erro antes da correção e identifique o caso vizinho que deve continuar intacto (controlo negativo).
3. Para mudanças no **Desktop**: confirme compilação em **Windows (`windows-2025`, Qt 6)**, **Linux (`appimage`)** e **Steam Link (Qt 5.14.1)**. Nunca assuma que código Qt 6 compila em Qt 5.14.1.
4. Para mudanças no **Android**: execute `.\gradlew.bat :app:testNonRootDebugUnitTest :app:assembleNonRootDebug` mantendo zero dependências AndroidX.
5. Para mudanças na **Web (`web/`)**: execute `npm run build` e `npm test`.
6. Para UI: verifique o executável real (screenshot) e garanta zero sobreposições ou erros QML.
7. Nunca esconda limitações ou hardware não testado no relatório final.
