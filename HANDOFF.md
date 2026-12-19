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

- **Atualizado em:** 2026-12-01 (servidor Windows, `E:\dev`)
- **Commit:** `12b9eae` (`main` igual a `origin/main`, árvore limpa); firmware
  com publicacao MQTT por sensor, intervalos/delta configuraveis, pesca e
  Wi-Fi validados no PC da placa.
- **Firmware:** compila com `1314140` bytes de flash (41%) e `56040` de RAM
  (17%) usando `PartitionScheme=huge_app` (o FQBN `esp32:esp32:esp32` puro
  nao cabe mais).
- **Serviços no servidor:** Mosquitto, `MQTT Sensor Writer` e `cloudflared`
  ativos.
- **Validação externa:** `node check-mqtt-externo.js` em `mqtt-web` retornou
  `wss: true`, `puback: true`, `gravado: true`, `cliente_id: 14`,
  `sensor_id: 42`; `sensor-writer.log` mostrou `status inserted`.
- **Configuração local:** `.env.mqtt` na raiz, ignorado pelo git, copiado
  manualmente entre máquinas. Não versionar.
- **Outro PC (relatado):** firmware já compilado e gravado na `COM5`;
  `.env.mqtt` e `msa/local_secrets.h` presentes e não versionados. Ainda não
  aplicou a config MQTT pela serial nem validou `q`/OLED.

## Próximos passos na outra máquina

Executar em ordem e registrar o resultado ao final:

1. **Sincronizar:** `git fetch origin` e `git pull --ff-only origin main` —
   chegar em `db3fb1c` ou mais recente. `HANDOFF.md` só existe a partir de
   `c084a29`; se não aparecer, o PC está preso em `bd2254b`.
2. **Trazer a config local:** copiar `.env.mqtt` para a raiz do repo nesta
   máquina (o git não traz; não commitar).
3. **Wi-Fi `geoserver`:** com `WIFI_GEOSERVER_PASS` preenchido no `.env.mqtt`,
   rodar `powershell -ExecutionPolicy RemoteSigned -File
   scripts/sync-local-secrets.ps1` e conferir que `msa/local_secrets.h`
   existe. A senha tem 17 caracteres e nunca deve ser exibida.
4. **Compilar e gravar:** FQBN `esp32:esp32:esp32`, sketch `msa/msa.ino`,
   core `esp32:esp32@3.3.11` (versão validada aqui; o outro PC citou 3.3.12),
   libs ArduinoJson 6.21.5 / WebSockets 2.6.1 / AHTX0 2.0.6 / BMP280 3.0.0 /
   SSD1306 2.5.17 / GFX 1.13.0. Detectar a COM na hora. Se já gravou em
   `COM5`, pule esta etapa e registre a porta usada.
5. **Aplicar a config no ESP32:** com o aparelho na serial,
   `$env:MSA_SERIAL_PORT='COMx'; powershell -ExecutionPolicy RemoteSigned
   -File scripts/apply-mqtt-serial.ps1`. Esperar `CFG MQTT SALVA`.
6. **Ativar publicação:** marcar **Publicar leituras** no painel se o chip
   estiver zerado — o script serial não seta `ativo=1`.
7. **Validar no aparelho:** serial `q` com `wsConectado: true`,
   `mqttConectado: true` e `publicacoes` aumentando; serial `t` com Brasília
   e UTC; OLED com `M+` e `P<n>`.
8. **Validar no servidor:** rodar `node scripts/check-mqtt-externo.js` na
   raiz do `msgeo` (está no repo e não precisa de `npm install`) e conferir
   `sensor-writer.log` (`inserted` / `duplicate` / `skipped`). O script lê
   `.env.mqtt`; a checagem no Neon é opcional e usa `DATABASE_URL` do
   ambiente ou de `mqtt-web/.env` quando houver.
9. **Registrar aqui:** acrescentar entrada em Histórico com o que foi feito,
   validado e o que ficou pendente, e incluir no commit.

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

### 2026-11-30 — servidor Windows — teste no ESP32 e problema de rede

- Firmware gravado na COM5 a partir de `bd2254b` + debug WS (compile 1309396 bytes, 99% flash).
- ESP32 conecta no Wi-Fi configurado, tenta `geoserver`, cai para AP `msgeo` se falhar — sequência OK.
- **PROBLEMA DE REDE:** nesta máquina a rede `geoserver` nao fornece gateway nem DNS via DHCP
  (`WiFi.gatewayIP() == 0.0.0.0`, `WiFi.dnsIP() == 0.0.0.0`). Sem gateway, nao ha conectividade
  TCP para `mqtt.geofissura.com.br:443` e NTP nao sincroniza.
  - Teste de IP fixo `172.67.145.20`: TCP tambem falha (sem gateway).
  - Teste de `WiFi.config()` com IP fixo `10.16.217.100`/gw `10.16.217.1`: falha de associação Wi-Fi.
- Conclusao: o problema e de ambiente (rede sem gateway/internet), nao de firmware.
- No outro computador, a rede `geoserver` deve ter gateway e DNS para o MQTT funcionar.
- Validação do MQTT via `node scripts/check-mqtt-externo.js` funcionou neste ambiente:
  `wss: true, connack: true, puback: true`.

## Histórico

### 2026-12-01 — servidor Windows (`E:\dev`) — pull para `12b9eae`

- `git fetch origin` + `git status --short --branch`: local em `78b432d`,
  16 commits atrás de `origin/main`.
- `git pull --ff-only origin main`: `78b432d..12b9eae`, sem conflitos.
- Mudanças recebidas do PC da placa: `DEPLOY_OUTRO_PC.md` (guia completo de
  implantação), pesca com recomendação imediata, `/api/wifi` com estado real,
  retry Wi-Fi, publicação por sensor com intervalo/delta, watchdog MQTT e
  correções deCONNECT/reconexão.
- Nenhuma alteração local própria nesta máquina; segredos locais
  (`.env.mqtt`, `msa/local_secrets.h`) permanecem fora do git.
- Próximo passo: registrar o resultado final do ESP32 no handoff quando o PC
  da placa confirmar estabilidade após o deploy (`12c2215` ou mais recente).

### 2026-11-30 — servidor Windows — teste ESP32: Wi-Fi OK, MQTT em investigação

- Wi-Fi `geoserver` conectado com IP 10.16.217.51 (via DHCP).
- Gateway/DNS obtidos via DHCP após espera de 3s (gateway 10.16.217.93, DNS 10.16.217.93).
- NTP sincronizado com sucesso (hora do dispositivo OK).
- **WebSocket/MQTT:** handshake WSS conecta (recebe 101), MQTT CONNECT é enviado, mas o servidor fecha a conexão TCP imediatamente sem responder CONNACK.
  - O verificador Node.js (`check-mqtt-externo.js`) funciona com as mesmas credenciais.
  - Precisa investigar: possivelmente problema de protocolo WebSocket na biblioteca arduinoWebSockets, ou servidor fechando conexão após handshake.
  - Debug ativo: `WS: CONNECTED` / `WS: DISCONNECTED (desconectado)` / `WS: BIN len=...`.

### 2026-11-30 — servidor Windows — pull do handoff

- `git pull --ff-only origin main`: `bd2254b..01be69e`, traz `HANDOFF.md`,
  `scripts/check-mqtt-externo.js` e `AGENTS.md` atualizado (regras de
  sincronização automática). Árvore limpa, sem alterações locais.
- Nenhuma alteração de código feita nesta sessão; o firmware continua em
  `bd2254b` no histórico.
- Próximo passo concreto: a outra máquina executar o checklist de 9 etapas
  do `HANDOFF.md` (sincronizar, trazer `.env.mqtt`, gerar
  `msa/local_secrets.h`, compilar/gravar, aplicar config serial,
  ativar publicação, validar `q`/OLED, validar com
  `node scripts/check-mqtt-externo.js`, registrar aqui).

## Histórico

### 2026-11-30 — servidor Windows — verificador no repo

- `scripts/check-mqtt-externo.js` adicionado ao `msgeo`: sem dependências
  npm, lê `.env.mqtt`, faz handshake WSS com headers do Access, MQTT CONNECT,
  PUBLISH QoS 1 e espera PUBACK. Confirmação no Neon opcional.
- Teste aqui: `wss: true`, `connack: true`, `puback: true`,
  `gravado: { cliente_id: 14, sensor_id: 42 }`, `exit 0`.
- `AGENTS.md` e o passo 8 atualizados para usar o script do próprio repo.

### 2026-11-30 — alinhamento entre máquinas

- Outro PC informou estar em `bd2254b` e sem `HANDOFF.md`. Confirmação no
  remoto: `origin/main` está em `db3fb1c` e contém `HANDOFF.md` e a regra
  automática de sincronização; em `bd2254b` existe apenas `AGENTS.md`.
- Ação recomendada: `git fetch origin` + `git pull --ff-only origin main`.
- Outro PC: firmware gravado na `COM5`, segredos locais presentes; falta
  aplicar config serial e validar `q`/OLED.
- Divergência de core: validado aqui `esp32:esp32@3.3.11`, citado lá 3.3.12.

### 2026-11-30 — servidor Windows — automação

- `AGENTS.md` passou a exigir `fetch` + `status` no início e no fim de toda
  tarefa, `pull --ff-only` quando atrás e commit/push quando houver mudanças
  locais próprias, sempre com entrada no handoff.
- Verificação deste momento: `msgeo` e `geofissura` limpos e em sincronia com
  `origin/main`; nada a puxar ou commitar além desta regra.

### 2026-11-30 — servidor Windows — `c084a29`

- Handoff criado e regra de leitura/escrita adicionada ao `AGENTS.md`.
- Checklist completo das 9 etapas da outra máquina incluído acima.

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

### 2026-11-30 — servidor Windows — teste ESP32: Wi-Fi OK, pesca OK, MQTT bloqueado

- Wi-Fi `geoserver` conectado com IP 10.16.217.51 (via DHCP, gateway 10.16.217.93, DNS 10.16.217.93).
- NTP sincronizado com sucesso.
- Sensores AHT20 + BMP280 funcionando.
- Tendencia barometrica para pesca adicionada:
  - EnvironmentAdvisor::fishingAdvice() classifica pressao/tendencia (otimo/bom/dificil/ruim).
  - API /api/sensors expõe fishing.{trend,activity,recommendation}.
  - Web: card de pesca com atividade e recomendacao (cores: ok/warn/crit).
### 2026-12-01 — servidor Windows (PC com ESP32) — MQTT conectado novamente (M+)

- Firmware `52f1394` gravado na COM5: `1309856 bytes (99% flash)`, `exit 0`.
- `.env.mqtt` e `msa/local_secrets.h` (senha 17 chars) presentes.

**Resultado do teste:**
- Wi-Fi `geoserver` conectado: IP `10.16.217.51`.
- NTP sincronizado: OK.
- Sensores AHT20 + BMP280 OK.
- **MQTT WebSocket: CONECTADO.** OLED mostra `M+` (MQTT conectado) no canto superior direito.
- `saude` linha serial: `mqttConectado=1`, `mqttPublicacoes` aumentando.
- Comandos seriais: `q` mostra `wsConectado: true`, `mqttConectado: true`, `publicacoes` aumentando.

**Status:** MQTT está funcionando e publicando leituras. Monitorar se a conexão permanece estável ou cai após algum tempo (como visto anteriormente: 514 pub / 1512 acks antes de desconectar).

### 2026-12-01 — servidor Windows (PC com ESP32) — WebSocket conectado confirmado no painel web

- Painel web: WebSocket conectado confirmado (M+ no OLED também).
- Firmware `52f1394` estável na COM5: `1309856 bytes (99% flash)`, `exit 0`.
- `.env.mqtt` e `msa/local_secrets.h` (senha 17 chars) presentes.

**Resultado do teste:**
- Wi-Fi `geoserver` conectado: IP `10.16.217.51`.
- NTP sincronizado: OK.
- Sensores AHT20 + BMP280 OK.
- MQTT WebSocket: CONECTADO. OLED mostra `M+` (MQTT conectado) no canto superior direito.
- `saude` linha serial: `mqttConectado=1`, `mqttPublicacoes` aumentando.
- Comandos seriais: `q` mostra `wsConectado: true`, `mqttConectado: true`, `publicacoes` aumentando.
- Painel web: WebSocket conectado confirmado.

**Status:** MQTT está funcionando e publicando leituras. Monitorar se a conexão permanece estável ou cai após algum tempo (como visto anteriormente: 514 pub / 1512 acks antes de desconectar).

### 2026-12-01 — servidor Windows (PC com ESP32) — publicação por sensor (intervalo + delta) e comandos seriais `G`/`E`/`W`

**Feito**
- `MqttConfig` ganhou `pressaoIntervalMs`, `temperaturaIntervalMs`,
  `umidadeIntervalMs`, `pressaoDelta`, `temperaturaDelta`, `umidadeDelta`
  (padrões 60000 ms e 1.0 hPa / 1.0 °C / 2.0 %).
- `publishField()` aplica o gating por campo: só publica quando passou o
  intervalo **ou** a variação passou do delta. A primeira leitura após o
  CONNACK publica imediatamente. Guardas de sanidade: intervalo mínimo
  1000 ms e delta negativo tratado como 0.
- `configJson()`/`handleMqttPost()` passaram a serializar e aceitar os seis
  campos (o painel web relê o que foi salvo); valores limitados a
  1000–3600000 ms e delta 0–1000.
- Painel web: card “Publicacao por sensor” com intervalo e delta por sensor
  (`msa/web/index.html`, `msa/web/js/app.js` e `msa/WebAssets.h` regenerado
  por `msa/tools/generate_web_assets.ps1`). Corrigido o `for` do label de
  umidade (`mqtt-umid-interval`).
- Comandos seriais restaurados em `msa.ino`: `G` (forçar `geoserver` sem
  reiniciar), `E` (ativar MQTT e salvar na NVS) e `W` (persistir a config
  montada por `A/B/P/S/1/2/3`), com as linhas no help de boot.
- Watchdog de conexão em `MqttService::loop()`: sem nenhum pacote do broker
  por 90 s (PINGRESP/PUBACK) ou WebSocket aberto sem CONNACK por 30 s,
  reaplica a config e reconecta. `WS: DISCONNECTED` agora imprime uptime e
  `heap` para diagnosticar a queda periódica.

**Validado**
- Build `huge_app`: `1314140 bytes (41%)`, `56040` de RAM (17%); upload na
  `COM5` com `Hash of data verified`.
- `scripts/apply-mqtt-serial.ps1` → `CFG A/B/P/S/2/3 ok` + `CFG MQTT SALVA`.
- `POST /api/mqtt` com 15000 ms: `publicacoes` subiu 3 → 4 em 40 s e
  `acks` 9 → 12; restaurado para 60000 ms e `publicacoes` seguiu em ~1/min.
- `GET http://msa.local/api/mqtt` retorna `ativo/wsConectado/mqttConectado:
  true`, `erro: ""` e os seis campos de intervalo/delta com os valores
  salvos.
- Depois de regravar e reiniciar, `publicacoes` 1 → 3 em ~2 min (um ciclo
  por minuto), `acks` 3 → 9, sem erro.
- `node scripts/check-mqtt-externo.js`: `wss: true`, `connack: true`,
  `puback: true` (`gravado: null` porque o script não recebe `DATABASE_URL`
  nesta máquina — é o esperado).

**Pendente**
- Queda periódica do WebSocket/MQTT após muito tempo (já visto ~514 pubs /
  1512 acks). O watchdog cobre a recuperação; falta confirmar a causa com o
  log de `WS: DISCONNECTED ... uptime=... heap=...` (timeout do Cloudflare,
  heap ou broker).
- ESP32 ainda tenta primeiro o SSID salvo no NVS (`pmt-geral`) e só depois
  cai para `geoserver`; o comando `G` resolve em campo.
- Em AP `msgeo` (sem internet) `ntpSincronizado: false` é esperado.



## Mudanca Opção 3 — Desabilitar Cloudflare Access para /device/mqtt

### Problema
A biblioteca arduinoWebSockets do ESP32 nao consegue enviar headers HTTP personalizados (CF-Access-Client-Id / CF-Access-Client-Secret) exigidos pelo Cloudflare Access no handshake WebSocket. O Node.js consegue porque constrói o handshake manualmente; o ESP32 nao.

### Solução
Desabilitar o Cloudflare Access apenas no caminho `/device/mqtt`, mantendo a autenticacao nativa do Mosquitto (usuario `gf-device` + senha). O broker continua protegido por usuario/senha MQTT.

### O que fazer no Cloudflare (Zero Trust Dashboard)

1. Acesse: https://one.dash.cloudflare.com → Zero Trust → Access → Applications
2. Encontre a aplicacao que protege `mqtt.geofissura.com.br`
3. Clique em "Edit" na aplicacao
4. Na secao "Policies", adicione uma nova regra ANTES da regra existente:
   - Nome: `Allow MQTT device path`
   - Action: `Allow`
   - Criteria: `Path` = `device/mqtt` (ou `*device/mqtt*`)
   - Isso permite que qualquer requisicao para `wss://mqtt.geofissura.com.br/device/mqtt` passe sem autenticacao do Access
5. Salve as políticas
6. Aguarde propagacao (ate 2-3 minutos)

### O que ja esta no firmware (ja gravado na COM5)

O firmware ja esta configurado com:
- Host: `mqtt.geofissura.com.br`
- Porta: 443
- Path: `/device/mqtt`
- Usuario MQTT: `gf-device`
- Senha MQTT: salva via serial (nao versionada, em `msa/local_secrets.h` para WIFI_GEOSERVER_PASS e em NVS para MQTT_DEVICE_PASSWORD)
- Slug do cliente: `pro-moda-textil`
- UUIDs dos sensores: pressao `d94aff0c-...`, temperatura `f7c2b77d-...`, umidade `edf48201-...`
- `ativo = 1` (marcar "Publicar leituras" no painel se necessario)

O firmware tenta reconectar automaticamente. Basta reiniciar o ESP32 (comando serial `r`) apos a mudanca no Cloudflare.

### Como validar depois da mudanca

1. Reinicie o ESP32: comando serial `r`
2. Aguarde o NTP sincronizar (comando `t` mostra hora)
3. Rode o comando serial `q` — deve mostrar:
   ```json
   "wsConectado": true,
   "mqttConectado": true,
   "publicacoes": <numero aumentando>,
   "acks": <numero>,
   "erro": ""
   ```
4. No OLED: canto superior direito mostra `M+` e `P<n>` aumentando
5. Rode `node scripts/check-mqtt-externo.js` na raiz do `msgeo` — deve retornar:
   ```json
   { "wss": true, "connack": true, "puback": true, ... }
   ```
6. Confira o `sensor-writer.log` no servidor para ver `status inserted`

### Passos no outro computador

1. `git fetch origin` e `git pull --ff-only origin main` (chegar em `09ad3ac` ou mais recente)
2. Copiar `.env.mqtt` para a raiz do repo (nao versionado, nao commitar)
3. Rodar `powershell -ExecutionPolicy RemoteSigned -File scripts/sync-local-secrets.ps1` para gerar `msa/local_secrets.h`
4. Compilar e gravar `msa/msa.ino` na ESP32 (FQBN `esp32:esp32:esp32`, detectar porta COM)
5. Rodar `powershell -ExecutionPolicy RemoteSigned -File scripts/apply-mqtt-serial.ps1` para aplicar configuracao MQTT pela serial (espera `CFG MQTT SALVA`)
6. Marcar **Publicar leituras** no painel web do ESP32 (se o chip estiver zerado)
7. Fazer a mudanca no Cloudflare (desabilitar Access para `/device/mqtt`)
8. Reiniciar o ESP32 (comando serial `r`)
9. Validar: serial `q` com `wsConectado: true`, `mqttConectado: true`, `publicacoes` aumentando; OLED com `M+` e `P<n>`
10. Rodar `node scripts/check-mqtt-externo.js` e conferir `sensor-writer.log`
11. Registrar entrada neste HANDOFF.md com o resultado

### 2026-11-30 — servidor Windows — `9638b5a`

- Cliente `pro-moda-textil` (id 14) criado com 3 sensores lógicos (41/42/43)
  na edificação 8 (Tecelagem).
- ACL do Mosquitto liberada para `geofissura/pro-moda-textil/sensors/#`.
- Usuário `22` renomeado para `tecnologia.adm@promodatextil.ind.br` (ADMIN),
  senha atualizada com bcrypt 10 rounds no Neon.
- Teste ponta a ponta no tenant novo: publicação gravada e depois limpa.

### 2026-11-30 — servidor Windows (PC com ESP32) — pull e teste de gravacao

- `git fetch origin` + `git status --short --branch`: `main == origin/main == 78b432d`, ja sincronizado.
- `git log -1 --oneline`: `78b432d docs(handoff): documentar opcao 3 - desabilitar Cloudflare Access para /device/mqtt`.
- Firmware recompilado e gravado na COM5: `1310500 bytes (99% flash)`, `exit 0`.
- `.env.mqtt` e `msa/local_secrets.h` (senha 17 chars) presentes na raiz do repo.

**Resultado do teste apos gravacao:**
- Wi-Fi `geoserver` conectado: `Wi-Fi conectado (geoserver). IP: 10.16.217.51`.
- NTP sincronizado: `2026-11-30T16:48:33-03:00` (OK).
- **MQTT WebSocket: ainda NAO conecta.** Serial mostra apenas `WS: DISCONNECTED (desconectado)` repetidamente, sem `WS: CONNECTED` nem `CONNECTED`.
- O problema persiste: a biblioteca `arduinoWebSockets` do ESP32 nao consegue completar o handshake WSS com o Cloudflare Access, mesmo apos a suposta mudanca de bypass para `/device/mqtt`.

**Possiveis causas restantes:**
1. A mudanca no Cloudflare pode não ter propagado completamente (aguardar 2-3 minutos apos a edicao da policy).
2. A biblioteca arduinoWebSockets pode ter incompatibilidade com TLS/WSS do Cloudflare mesmo sem Access.
3. Pode ser necessario testar com uma biblioteca diferente ou bypass total do Access.

**Proximo passo concreto:** Aguardar propagacao do Cloudflare e testar novamente o comando serial `q` para verificar se `wsConectado` passa para `true`. Se continuar falando, considerar contornar o Cloudflare Access completamente (conectar direto no Mosquitto na porta interna) ou usar outra biblioteca MQTT.

```text
### YYYY-MM-DD HH:MM — máquina — commit
- Feito:
- Validado:
- Pendente:
- Atenção:
```

### 2026-12-01 — servidor Windows (PC com ESP32) — pesca: recomendação imediata baseada na pressão absoluta

**Feito**
- `EnvironmentAdvisor::fishingAdvice()` reescrito: quando não há histórico de tendência suficiente (`trendReady == false`), já recomenda com base na pressão absoluta atual (< 1000 hPa = ruim/tempestade; 1012-1018 hPa = bom/ideal; > 1018 hPa = regular/ruim). Antes só mostrava "sem dados / Aguardando pressao..." após ~31 min de histórico.
- Quando há tendência: regras refinadas (queda rápida < -1.0 hPa = otimo/frenesi pré-frente; queda lenta = otimo; estável 1012-1018 = bom; estável fora da faixa = regular; subida rápida > +1.0 = ruim; subida lenta = dificil; > 1030 hPa = ruim).
- `DisplayService::render()` agora mostra a recomendação de pescaria no OLED (linha de avisos, 57 px) quando não há alerta ativo e não há avisos de boot em exibição.
- `/api/wifi` agora expõe o estado real do rádio: `staConectado`, `staIp`, `staRssi`, `apAtivo`, `apIp` (além de `mode`, `ssid`, `staSsid`, `apSsid`). Antes mostrava apenas o salvo no NVS.
- `connectGeoServerWiFi()` salva a rede que funcionou no NVS (`msa-wifi` namespace, modo/ssid/pass) para o próximo boot conectar direto.
- `retryStaConnection()` cancela o `begin` pendente e reinicia a conexão quando o IDF recusa ("sta is connecting"); usado pelo `checkWifiLink()` no loop.
- `checkWifiLink()` reescrito: não derruba o STA para AP apenas por perda momentânea; mantém AP `msgeo` sempre ativo e tenta reconectar o STA a cada 20 s se nunca conectou, ou a cada 15 s após perda.
- `msa.ino`: boot imprime o SSID real que está tentando conectar (`Falha Wi-Fi cfg em <ssid>`); `WiFi.setSleep(false)` e `WiFi.setTxPower(WIFI_POWER_11dBm)` mantidos antes do AP.

**Validado**
- Compila: `1319424 bytes (41%) flash`, `56080 bytes (17%) RAM` (`PartitionScheme=huge_app`).
- Upload na `COM5` com `Hash of data verified`.
- Boot serial: `Wi-Fi conectado. IP: 10.126.251.51`, NTP sincronizado, MQTT CONNECTED + CONNACK ok, `mqttConectado=1`, `mqttPublicacoes=1`.
- `http://10.126.251.51/api/wifi` → `{"mode":"sta","ssid":"geoserver","staConectado":true,"staIp":"10.126.251.51","staRssi":-55,"apSsid":"msgeo","apAtivo":true,"apIp":"192.168.4.1","configured":true}` — 85 ms.
- `http://10.126.251.51/api/system/info` → 200, ~29 ms, `wifiMode:"sta"`, `wifiApAtivo:true`, `ip:"10.126.251.51"`.
- `http://10.126.251.51/api/sensors` → `fishing:{trend:"sem dados",activity:"ruim",recommendation:"Pressao baixa (tempestade). Peixes menos ativos."}` com pressão 949 hPa (sem histórico ainda).
- `http://10.126.251.51/api/mqtt` → 200, `wsConectado:true`, `mqttConectado:true`, `publicacoes:1`, `acks:3`, `ntpSincronizado:true`.
- OLED: `STA M+` no cabeçalho; pressão e sensores nas linhas; quando não há alerta, linha de avisos mostra recomendação de pescaria.

**Pendente**
- Queda periódica do WebSocket/MQTT após muito tempo (já visto ~514 pubs / 1512 acks). O watchdog cobre a recuperação; falta confirmar a causa com o log de `WS: DISCONNECTED ... uptime=... heap=...`.
- ESP32 ainda tenta primeiro o SSID salvo no NVS (`pmt-geral`) e só depois cai para `geoserver`; o comando `G` resolve em campo.

### 2026-12-18 - Codex (PC local / COM12) - fissurômetro: implementação inicial + flash

- Feito:
  - git fetch origin + git pull --ff-only origin main (fast-forward para 72dbdb0, já sincronizado antes das mudanças).
  - Criado módulo issurometro/ (ESP32): encoder linear 4-20 mA no GPIO34 (ADC1_CH6, shunt 150R, 0-1000 mm, resolução publicação 0,01 mm) + vibração Var1.5 no GPIO4 (ISR/contagem) + regra tivo (vibração no intervalo ou |Δmm| >= 0,02 mm; inativa após janela estável, default 60000 ms).
  - Calibração de zero pelo navegador/API/serial (Z define offset = leitura atual; R reseta). Offset persiste em NVS (iss/iss_cfg).
  - MQTT (WSS + CF Access headers, QoS 1, evento_id/metadata) com 3 canais: bertura_mm (1efacc32-35c5-43ab-a2a1-4f9c9bb36d6a, mm), ibracao (24a274a9-a522-4c58-a2d3-707dc31f298a, pulsos delta/intervalo), tivo (631e6354-f4ff-4a66-af40-47f4af2d506b, 0/1). Slug default geometrica-construtora (confirmar no Geofissura).
  - Web/dashboard (issurometro/web/*) + WebAssets.h gerado; scripts locais: scripts/generate-fissurometro-web-assets.ps1, scripts/sync-fissurometro-secrets.ps1, scripts/apply-mqtt-serial-fissurometro.ps1, scripts/check-mqtt-externo-fissurometro.js.
  - Ajuste de build: MqttService.cpp compatível com WebSocketsClient do ambiente (sem setInsecure() no ESP32; eginSSL com fingerprint "").
  - .gitignore: ignorar issurometro/local_secrets.h e uild_*.log. .env.mqtt local recebeu chaves FISSURO/UUIDs (não versionado).

- Validado:
  - Compilação OK (rduino-cli, FQBN esp32:esp32:esp32:PartitionScheme=huge_app, -j 1): 1320488 bytes (41%) flash, 55832 bytes (17%) RAM.
  - Upload OK em COM12 (hash verificado).
  - Config MQTT aplicada por serial (CFG A/B/P/S/1/2/3 ok, CFG MQTT SALVA).
  - Boot serial: firmware iniciou, NVS carregado, MqttService: habilitado, dashboard porta 80; encoder reportou sem loop/fora de faixa (sem sensor conectado no teste) — esperado sem loop 4-20 mA.

- Pendente:
  - Confirmar/cadastrar no Geofissura: cliente **Geométrica Construtora** (geometricaconstrutora@gmail.com), edificação, slug real e os 3 sensores com os UUIDs acima; alinhar .env.mqtt local se o slug/UUIDs diferirem.
  - Wi-Fi no teste local falhou (Falha ao conectar em geoserver (WiFi.status=6)) e ficou em AP issurometro — validar no local com rede geoserver disponível.
  - Validar leitura real do encoder (loop 4-20 mA) e vibração, calibração Z/R persistindo após reboot, e publicação MQTT ponta a ponta (WS CONNECTED/CONNACK/PUBACK + sensor-writer.log/Neon). 
ode scripts/check-mqtt-externo-fissurometro.js retornou HTTP 530 no endpoint público neste momento (não confirma gravação; investigar Cloudflare/endpoint/credenciais).
  - msa/docs/dados_modem_wifi_4g.md segue untracked (não incluído neste commit).

- Atenção:
  - Não versionar .env.mqtt, issurometro/local_secrets.h, tokens/senhas. Senha do Geofissura informada pelo usuário não foi registrada.

### 2026-12-18 - Codex (PC local) - docs modem 4G

- Feito:
  - Adicionado msa/docs/dados_modem_wifi_4g.md (notas do modem Kapbom KA-37 / APN).

- Validado:
  - Conteudo documental; sem segredos/tokens.

- Pendente:
  - Validacao em campo do fissurômetro (Wi-Fi geoserver, leitura encoder/vibracao, calibracao Z/R apos reboot, MQTT ponta a ponta WS/CONNACK/PUBACK + sensor-writer.log/Neon).
  - Confirmar no Geofissura o cadastro de cliente/edificação/slug/UUIDs do fissurômetro (Geométrica Construtora).
