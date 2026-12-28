---
name: luar-playtest
description: "Safely download, launch, and visually verify a Luar Play Desktop build on Windows without disrupting user pairings or sessions."
---

# Testar build real do Luar Play Desktop

1. Nunca altere ou apague definições/PCs pareados do utilizador (`organizationName` = `"Moonlight Game Streaming Project"`, `applicationName` = `"Moonlight"`).
2. Baixe o artifact Windows x64 para uma pasta temporária fora do repositório (ex.: `c:\Users\danie\01\test-desktop-x64`).
3. Pare apenas o processo antigo da pasta de teste (se estiver a correr) e inicie o novo `Moonlight.exe` como processo persistente.
4. Verifique:
   - Título da janela = `Luar Play`, zero sobreposições e tema **Luar Cyan** legível.
   - Modal **Novidades** (quando a versão muda) fecha ao clicar em **Entendido**.
   - Seção **Partilhar PC (Host)**: deteta `SunshineService`, gera convite `luar://pair?...` abrindo porta `47995`.
   - Envie `POST http://127.0.0.1:47995/pair-request` com o token gerado e confirme que a porta fecha (uso único) e surge o pop-up global **Pedido de Ligação (Luar Play)**.
5. Guarde screenshots fora do repositório (pasta scratch) e clique em **Recusar** no fim para deixar a app limpa.
