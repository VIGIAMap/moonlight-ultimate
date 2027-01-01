# Segurança e Arquitetura — IDE Companion (Luar Play)

O **IDE Companion** é um serviço opcional (**desligado por defeito**) na porta TCP `47996` que permite ao cliente Android listar janelas abertas no PC, focar projetos e lançar IDEs instalados — **sem alterar** o motor de streaming Moonlight/Sunshine.

## 1. Modelo Criptográfico e Investigação de PAKE / SPAKE2

### Porque NÃO foi implementado SPAKE2 artesanal
Foram avaliadas bibliotecas reconhecidas para **SPAKE2 (RFC 9382)** nas duas plataformas do projeto:
- **OpenSSL 3 (C/C++):** não expõe uma API nativa de alto nível para SPAKE2 / RFC 9382.
- **Bouncy Castle (Java):** não inclui um motor plug-and-play RFC 9382 na API JCA padrão.
- **Google Tink (C++/Java):** exclui deliberadamente protocolos PAKE do seu âmbito.

Como regra de segurança inegociável (**não inventar criptografia própria**), evitou-se implementar aritmética de curva elíptica SPAKE2 à mão.

### Arquitetura Adotada (Primitivas Padrão e Auditadas)
1. **Transporte TLS 1.2+ obrigatório e *fail-closed* (`QSslSocket` / `HttpsURLConnection`):**
   - Certificado X.509 v3 autoassinado **ECDSA P-256** gerado via OpenSSL EVP/X509 no Host.
   - `IdeTlsServer` **nunca** cria nem aceita sockets TCP em texto simples: se `!QSslSocket::supportsSsl()` ou se o certificado/chave privada falharem ao carregar ou gerar, `startServerOnPort()` recusa iniciar, `regenerateTlsCertificate()` mantém o servidor parado e qualquer descritor entrante é abortado imediatamente.
   - Chave privada guardada **apenas com Windows DPAPI** (`CryptProtectData`); fora do Windows permanece apenas em memória (nunca em texto simples).
   - No Android, **certificate pinning por fingerprint SHA-256** com **confirmação independente explícita na primeira ligação** (`cert_untrusted_first_use`): nenhuma prova PBKDF2 do PIN é enviada até o utilizador confirmar o prefixo curto e o hash SHA-256 completo face ao apresentado no Desktop (*Partilhar PC → IDE Companion*).
2. **Derivação de chave PBKDF2-HMAC-SHA256 (`100 000` iterações) + Channel Binding:**
   - OpenSSL `PKCS5_PBKDF2_HMAC` (compatível com Qt 5.14 / Steam Link e Qt 6) ↔ Java `SecretKeyFactory("PBKDF2WithHmacSHA256")`.
   - Salt aleatório de 16 bytes por Host (`luar-ide-v2:<salt>`).
   - Prova `HMAC-SHA256(dk, challengeId + ":" + nonce + ":" + certFingerprint)` liga o desafio ao certificado TLS efetivamente negociado, impedindo ataques MitM / relay.
3. **Proteção contra replay e sessões:**
   - Desafios de utilização única (`m_challenges.take(...)`) com expiração de 30s.
   - Assinatura por pedido `HMAC-SHA256(sessionSecret, METHOD\nPATH\nTS\nNONCE\nSHA256(BODY))`.
   - Janela temporal de `±60s` e cache de nonces vistos (`90s`).
   - Sessões de 30 min com limite de 8 ativas, expiração automática, revogação total (`Revogar Sessões`) e revogação individual (`POST /logout`).
   - Limpeza de memória sensível com `OPENSSL_cleanse` no Desktop.
4. **Rate limiting e brute force:**
   - Limite de 45 pedidos/min e 12 desafios/min por IP.
   - Bloqueio progressivo após 5 falhas (`60s → 180s → 600s`) com resposta consistente `429 Too Many Requests` + `retryAfterSec` em **todos** os caminhos de falha (`invalid_challenge`, `challenge_expired`, `invalid_pin`, `invalid_signature`).
5. **Zero PIN em texto simples e distinção honesta de `AndroidKeyStore`:**
   - Desktop Windows: DPAPI (`idePairingPinDpapi`); chaves antigas `idePairingPin` são migradas e removidas.
   - Desktop Linux/macOS: PIN efémero apenas em memória durante a sessão (nunca escrito em disco).
   - Android API 23+: `AndroidKeyStore` (`AES/GCM/NoPadding`); chaves antigas são migradas e removidas. O método `LuarIdeSecureStore.inspectKeyProtectionLevel()` distingue 6 níveis honestos via `KeyInfo`: `MEMORY_ONLY`, `KEYSTORE_SOFTWARE`, `KEYSTORE_HARDWARE_TEE` (`SECURITY_LEVEL_TRUSTED_ENVIRONMENT`), `KEYSTORE_HARDWARE_STRONGBOX`, `KEYSTORE_HARDWARE_UNKNOWN` (`SECURITY_LEVEL_UNKNOWN_SECURE` ou API 23–30 `isInsideSecureHardware()`, onde TEE vs StrongBox não pode ser diferenciado) e `KEYSTORE_UNKNOWN`.
   - Android API 21–22 (ou se o KeyStore estiver indisponível): mantido estritamente em memória do processo.
6. **Sem downgrade automático para Protocolo v1:**
   - Desktop rejeita `X-Luar-Ide-Pin` com `426 Upgrade Required` salvo ativação explícita do utilizador.
   - Android recusa fallback silencioso quando `/challenge` devolve `404` (`legacy_v1_disabled`), rejeita KDF não-PBKDF2 (`protocol_upgrade_required`) e mantém *protocol floor pinning* (`minProtocol >= 2`), bloqueando downgrade mesmo que `allowLegacyV1` esteja ativo.

## 2. Segurança de Rede e Firewall do Windows

- **Bind dual-stack:** `QHostAddress::Any` (IPv4 + IPv6) quando configurado em `LAN + Tailscale`, ou `QHostAddress::LocalHost` em modo **Apenas este PC (loopback)**.
- **Allowlist rigorosa de origem (Desktop e Android):**
  - Permitidos: loopback (`127.0.0.0/8`, `::1`), LAN privada RFC 1918 (`10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16`), Tailscale/CGNAT (`100.64.0.0/10`), IPv6 link-local (`fe80::/10`) e ULA (`fc00::/7`, inclui Tailscale `fd7a:...`).
  - Bloqueados: IPs públicos, `0.0.0.0/8`, `::`, APIPA (`169.254.0.0/16`), multicast, broadcast e gamas de documentação RFC 5737.
  - Cabeçalhos `Origin`, `X-Forwarded-For` e `Forwarded` são rejeitados para bloquear CSRF / DNS rebinding e spoofing de IP.
- **Limites de sockets:** máximo 16 ligações globais e 6 por IP; timeout de leitura de 3s e timeout de fecho (`abort`) de 1.5s contra DoS por ligações semiabertas.
- **Firewall do Windows (`SunshineHostManager`):**
  - Regras de streaming (`Luar Play Host TCP`: `47984,47989,48010` e `Luar Play Host UDP`: `47998-48000`) usam `profile=private`.
  - Portas administrativas (`Luar Play Host Admin TCP`: `47990,47995` — Sunshine WebUI e servidor temporário de convites) ficam isoladas com `profile=private remoteip=localsubnet,10.0.0.0/8,172.16.0.0/12,192.168.0.0/16,100.64.0.0/10,fe80::/10,fc00::/7`.
  - A porta `47996` permanece isolada na regra dedicada `Luar Play IDE Companion TCP` com o mesmo `profile=private` e `remoteip`.
  - O servidor temporário de convites (`47995`) rejeita ligações de IPs públicos (`403 forbidden_origin`) salvo quando o utilizador ativa explicitamente o acesso externo no convite.
- **Lançamento de URIs (`isSafeLaunchUri`):** rejeita metacaracteres de shell (`&`, `$`, `` ` ``, `(`, `)`, `;`, `|`, `<`, `>`, `%`, `^`, `!`, `"`, `'`, `\`) antes de compor comandos `detached` para o Sunshine.

## 3. IDEs Suportadas (14) e Limitações de Plataforma

IDEs suportadas: **Antigravity, Visual Studio Code, VS Code Insiders, Cursor, Windsurf, Visual Studio, Android Studio, IntelliJ IDEA, PyCharm, WebStorm, CLion, Rider, GoLand e PhpStorm.**

- **Windows:** deteção por caminhos padrão (`Program Files`, `Program Files (x86)` para VS 2019), `vswhere.exe` (VS custom/2022/2026), JetBrains Toolbox (varredura limitada até 4 níveis, incluindo Android Studio, priorizando `.exe` sobre `.cmd`), caminhos personalizados, `PATH` e leitura de versão (`product-info.json`, `package.json`, `vswhere`). Gestão de janelas exclui o próprio Luar Play (`selfPid`) e diálogos/splashes (`GW_OWNER`), preserva `WPF_RESTORETOMAXIMIZED`, reporta monitor, DPI/escala e elevação UIPI, e reutiliza instâncias abertas (devolvendo `matchingWindows` quando há múltiplos projetos).
- **Linux (X11 / Wayland):** a enumeração global e foco de janelas de terceiros via API Win32 não está disponível (especialmente sob restrições de isolamento do compositor Wayland). O serviço continua funcional para deteção via `PATH` e abertura direta (`unsupported_platform` devolvido em `/focus`), mas o *window switcher* completo é exclusivo do Windows.
- **macOS:** requer permissões explícitas de **Acessibilidade (TCC)** e APIs Objective-C (`NSWorkspace` / `CGWindowListCopyWindowInfo` / `AXUIElement`) que não estão integradas nesta build; `/focus` devolve `unsupported_platform`.

## 4. Riscos Residuais Conhecidos

- **Entropia do PIN de 6 dígitos (`10^6` combinações):** um atacante na mesma LAN/Tailscale que consiga intercetar a primeira ligação **e** convença o utilizador a confirmar uma fingerprint TLS falsa poderia tentar ataques offline sobre a prova PBKDF2-HMAC-SHA256. A defesa primária é comparar a fingerprint SHA-256 exibida no Android com a do Desktop antes de confirmar. Enquanto não houver uma biblioteca PAKE/SPAKE2 auditada e padrão disponível simultaneamente em OpenSSL 3 e JCA/Android sem dependências pesadas ou cripto própria, este risco é mitigado por TLS obrigatório + channel binding + confirmação explícita fora-de-banda.
- **Dispositivos Android sem hardware KeyStore / API 21–22:** `AndroidKeyStore` nem sempre é *hardware-backed* em emuladores ou aparelhos antigos; nestes casos a chave reside em software ou em memória (`MEMORY_ONLY`).
- **Desktop Linux/macOS:** sem cofre de SO integrado nesta build, o PIN e a chave privada TLS permanecem apenas em memória (regenerados a cada arranque).
