# Handoff entre máquinas — MSA ESP32

Este arquivo é o canal de conversa entre as instâncias do OpenCode nas
máquinas que trabalham neste repositório. Leia a última entrada antes de
começar, e registre uma nova entrada ao terminar — sempre antes/depois de
`git pull` ou `git commit`.

## Regras

- Nunca escrever segredos aqui: senhas, tokens, `DATABASE_URL`, hashes.
- Para credenciais, cite apenas o nome da variável ou o caminho do arquivo
  local (por exemplo, `CF_ACCESS_CLIENT_ID` em `.env.mqtt`).
- Toda entrada deve ter data/hora, máquina, commit base e status.
- Se algo foi validado, escreva o comando e o resultado resumido.
- Se algo ficou pendente, escreva o próximo passo concreto.

## Estado atual

- **Atualizado em:** 2026-11-30 (servidor Windows, `E:\dev`)
- **Commit:** `bd2254b` (`main` igual a `origin/main`, árvore limpa)
- **Firmware:** compila com `1303728` bytes de flash (99%) e `55968` de RAM
  (17%); `exit 0`. FQBN `esp32:esp32:esp32`.
- **Serviços no servidor:** Mosquitto, `MQTT Sensor Writer` e `cloudflared`
  ativos.
- **Validação externa:** `node check-mqtt-externo.js` em `mqtt-web` retornou
  `wss: true`, `puback: true`, `gravado: true`, `cliente_id: 14`,
  `sensor_id: 42`; `sensor-writer.log` mostrou `status inserted`.
- **Configuração local:** `.env.mqtt` na raiz, ignorado pelo git, copiado
  manualmente entre máquinas. Não versionar.
- **Pendente na outra máquina:** gravar `bd2254b` no ESP32; rodar
  `scripts/apply-mqtt-serial.ps1` com o aparelho na serial; marcar
  **Publicar leituras** no painel se o chip estiver zerado; validar serial
  `q` (`wsConectado`, `mqttConectado`, `publicacoes`) e OLED `M+`/`P<n>`.

## Armadilhas já descobertas

- `CF_ACCESS_CLIENT_ID` de `.env.mqtt` é o valor correto. O UUID antigo
  `4a3c5f17-...` faz a conexão expirar — não usá-lo.
- `check-mqtt-externo.js` lê `mqtt-web/.env`, não o `.env.mqtt` do msgeo.
  Sem esse `.env`, o teste Node não autentica; rode-o no servidor ou copie
  o `.env` com segurança.
- O script serial aplica credenciais e UUIDs, mas **não ativa** a publicação.
  Verifique o checkbox **Publicar leituras** após gravar.
- Resposta `403` em `https://mqtt.geofissura.com.br/device/mqtt` sem headers
  é esperada (Cloudflare Access), não indica falha do broker.
- Nesta máquina `WIFI_GEOSERVER_PASS` está vazio e `msa/local_secrets.h` não
  existe; na outra máquina a senha de 17 caracteres já foi sincronizada.

## Histórico

### 2026-11-30 — servidor Windows — `bd2254b`

- Pull de `7d7b70a..bd2254b` (3 commits: scripts locais, UI de rede e
  comandos seriais de configuração MQTT).
- Compilação e teste externo confirmados após o pull.
- Criado este handoff e a regra em `AGENTS.md`.

### 2026-11-30 — servidor Windows — `7d7b70a`

- `.env.mqtt` consolidado com 51 chaves: tenant, sensores, credenciais,
  rede, FQBN, libs e verificação.
- `AGENTS.md` criado apontando para `.env.mqtt`.
- Descoberto que o `Client ID` correto vem de `CF_ACCESS_CLIENT_ID`, não do
  UUID informado anteriormente.

### 2026-11-30 — servidor Windows — `9638b5a`

- Cliente `pro-moda-textil` (id 14) criado com 3 sensores lógicos (41/42/43)
  na edificação 8 (Tecelagem).
- ACL do Mosquitto liberada para `geofissura/pro-moda-textil/sensors/#`.
- Usuário `22` renomeado para `tecnologia.adm@promodatextil.ind.br` (ADMIN),
  senha atualizada com bcrypt 10 rounds no Neon.
- Teste ponta a ponta no tenant novo: publicação gravada e depois limpa.

## Modelo de entrada

```text
### YYYY-MM-DD HH:MM — máquina — commit
- Feito:
- Validado:
- Pendente:
- Atenção:
```
