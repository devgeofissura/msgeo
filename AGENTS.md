# MSA ESP32 — instruções locais

Antes de configurar, compilar ou gravar o firmware MSA, leia `HANDOFF.md` na
raiz do repositório — é o canal de conversa entre as máquinas — e `.env.mqtt`,
que é local (ignorado pelo git) e a fonte única da verdade para:

- tenant do cliente, slug e IDs dos sensores lógicos;
- host/porta/path MQTT e credenciais do Cloudflare Access/Mosquitto;
- AP de configuração, sequência de Wi-Fi e mDNS;
- FQBN, versões das bibliotecas e comandos de verificação.

## Regras

- Nunca imprimir, colar no chat ou versionar os segredos de `.env.mqtt`.
- Usar `CF_ACCESS_CLIENT_ID` de `.env.mqtt` como **Client ID** no painel do
  ESP32. Não usar UUIDs antigos de service token.
- Não alterar `SensorService`, `EnvironmentAdvisor`, `DisplayService`, os
  alertas ou o Wi-Fi existente ao "só adicionar MQTT".
- Após gravar, conferir com `node scripts/check-mqtt-externo.js` neste repo
  (sem dependências npm; lê o `.env.mqtt`) e com o log do writer antes de
  declarar concluído. A confirmação no Neon é opcional e usa `DATABASE_URL`
  do ambiente ou de `mqtt-web/.env` quando disponível.
- Antes de `git pull`, ler a última entrada de `HANDOFF.md`; depois do pull,
  registrar o que mudou. Antes de `git commit`, registrar no handoff o que
  foi feito, validado e o que ficou pendente, e incluir essa alteração no
  próprio commit.

## Sincronização automática

No início e no fim de **toda** tarefa neste repositório, sem esperar pedido:

1. Rodar `git fetch origin` e `git status --short --branch`.
2. Se estiver atrás de `origin/main`, fazer `git pull --ff-only origin main`
   e registrar a mudança no `HANDOFF.md`.
3. Se houver alterações locais próprias, atualizar o `HANDOFF.md` com
   **Feito / Validado / Pendente**, fazer `git add`, commit com mensagem
   convencional e `git push origin main`.
4. Nunca usar `--force`, nunca fazer rebase em `main` e nunca incluir
   `.env*`, `msa/local_secrets.h`, tokens ou senhas.
5. Se houver divergência entre local e remoto, parar e perguntar ao usuário
   em vez de descartar trabalho.
