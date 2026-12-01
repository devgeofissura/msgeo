# Implantação em outro computador — MSA ESP32

Guia passo a passo para dar `pull` no fork `devgeofissura/msgeo` em outro
computador, compilar, gravar o firmware e colocar em produção.

## Pré-requisitos

- Arduino CLI instalado (`arduino-cli.exe`)
- Core ESP32 instalado: `esp32:esp32@3.3.11` (validado; se usar 3.3.12,
  verifique que compila sem erros)
- Bibliotecas: ArduinoJson 6.21.5, WebSockets 2.6.1, AHTX0 2.0.6,
  BMP280 3.0.0, SSD1306 2.5.17, GFX 1.13.0
- PowerShell com `ExecutionPolicy = RemoteSigned` (nunca `Bypass`)
- Porta COM da ESP32 (geralmente `COM5`, detectar na hora)

## Regras obrigatórias

- Nunca commitar `.env.mqtt`, `msa/local_secrets.h`, senhas, tokens ou
  `DATABASE_URL`. Esses arquivos são locais e ignorados pelo git.
- Não usar `--force` nem rebase em `main`. Sempre `pull --ff-only`.
- Expor somente `:8080` na Vercel (projeto `geofissura`); nunca `:28894`,
  `:5050` ou `:5432`.
- Vercel não executa migrations; `0015` já aplicada no Neon.
- Roles fixas: `SUPER`, `ADMIN`, `USER`, `VIEWER`. `areareversa@gmail.com` é
  `ADMIN`; `USER`/`VIEWER` não escrevem.
- Firmware: "só adicionar MQTT/NTP/Wi-Fi". Manter `SensorService`,
  `EnvironmentAdvisor`, `DisplayService` e alertas intactos.
- AP de configuração fixo `msgeo`, aberto, sem senha.

---

## Passo 1 — Sincronizar com o repositório remoto

No PowerShell, dentro da pasta do clone local do `msgeo`:

```powershell
git fetch origin
git status --short --branch
```

Se estiver atrás de `origin/main`:

```powershell
git pull --ff-only origin main
```

Confirme que o commit mais recente traz as mudanças de pesca/Wi-Fi
(commit `12c2215` ou mais recente):

```powershell
git log -1 --oneline
```

## Passo 2 — Trazer os segredos locais (não versionados)

Copie manualmente do outro computador / servidor:

- `.env.mqtt` → raiz do repo `msgeo/`
- `msa/local_secrets.h` → `msgeo/msa/` (contém a senha do Wi-Fi `geoserver`)

Esses arquivos **não** estão no git. Se não tiver o `.env.mqtt`, peça para
quem tem acesso ao servidor ou gere novamente com os valores do tenant
`pro-moda-textil`.

Gere o `local_secrets.h`:

```powershell
$env:ExecutionPolicy='RemoteSigned'
powershell -ExecutionPolicy RemoteSigned -File scripts/sync-local-secrets.ps1
```

Confirme que `msa/local_secrets.h` existe e tem a senha de 17 caracteres do
Wi-Fi `geoserver`. Nunca exiba a senha.

## Passo 3 — Compilar e gravar o firmware

Defina as variáveis de ambiente do Arduino CLI:

```powershell
$env:ARDUINO_DIRECTORIES_DATA="C:\Users\promo\AppData\Local\Temp\opencode\msgeo-arduino\data"
$env:ARDUINO_DIRECTORIES_USER="C:\Users\promo\AppData\Local\Temp\opencode\msgeo-arduino\user"
$cli="C:\Users\promo\AppData\Local\Temp\opencode\msgeo-tools\arduino-cli.exe"
```

Compile:

```powershell
& $cli compile --fqbn "esp32:esp32:esp32:PartitionScheme=huge_app" .\msa
```

Resultado esperado: cerca de `1.319.424 bytes (41%)` de flash e
`56.080 bytes (17%)` de RAM.

Detecte a porta COM da ESP32 (USB-SERIAL CH340, 115200 8N1) e grave:

```powershell
& $cli upload -p COM5 --fqbn "esp32:esp32:esp32:PartitionScheme=huge_app" .\msa
```

Confirme `Hash of data verified`.

## Passo 4 — Aplicar a configuração MQTT pela serial

Com o ESP32 conectado na serial, rode:

```powershell
$env:MSA_SERIAL_PORT='COM5'
powershell -ExecutionPolicy RemoteSigned -File scripts/apply-mqtt-serial.ps1
```

Esperar a saída `CFG MQTT SALVA`.

O script aplica: host, porta, path, slug do cliente, UUIDs dos sensores,
unidades, intervalos/deltas, Client ID e Client Secret do Cloudflare Access,
senha MQTT. Ele **não** ativa a publicação (`ativo=1`).

## Passo 5 — Ativar a publicação no painel web

Abra o painel do ESP32 no navegador:

- Via IP: `http://<ip-do-esp32>/` (ex.: `http://10.126.251.51/`)
- Via mDNS: `http://msa.local/` (se funcionar na rede)

Vá na aba **MQTT** e marque a caixa **Publicar leituras** (ativa `ativo=1`).

Confirme na aba **MQTT** que aparece:
- `ativo: true`
- `wsConectado: true`
- `mqttConectado: true`
- `publicacoes` aumentando
- `acks` aumentando (3 por ciclo)

## Passo 6 — Validar no aparelho

Abra o monitor serial (115200) e rode os comandos:

| Comando | O que esperar |
|---------|---------------|
| `q` | `wsConectado: true`, `mqttConectado: true`, `publicacoes` aumentando, `erro: ""` |
| `t` | Hora de Brasília (UTC−3) e UTC; `ntpSincronizado: true` |
| `m` | Leitura ambiente: temp, umidade, pressão, avisos |
| `i` | Status e dispositivos I2C (AHT20, BMP280, OLED) |
| `r` | Reinicia o ESP32 |

No **OLED** deve aparecer:
- Cabeçalho: `STA M+` (ou `AP` se estiver apenas no AP de config)
- Temperatura e umidade
- Pressão em hPa
- Quando não há alerta ativo: recomendação de pescaria na linha de avisos

## Passo 7 — Validar as APIs web

No navegador ou `curl`, confirme os endpoints:

```powershell
curl.exe -s --max-time 10 http://10.126.251.51/api/system/info
curl.exe -s --max-time 10 http://10.126.251.51/api/wifi
curl.exe -s --max-time 10 http://10.126.251.51/api/mqtt
curl.exe -s --max-time 10 http://10.126.251.51/api/sensors
curl.exe -s --max-time 10 http://10.126.251.51/api/config
```

`/api/sensors` deve retornar o objeto `fishing` preenchido:

```json
"fishing":{"trend":"sem dados","activity":"ruim","recommendation":"Pressao baixa (tempestade). Peixes menos ativos."}
```

O campo `activity` pode ser: `otimo`, `bom`, `regular`, `dificil`, `ruim`, `sem dados`.
A recomendação varia conforme pressão absoluta e tendência barométrica.

## Passo 8 — Validar na rede externa (opcional)

```powershell
node scripts/check-mqtt-externo.js
```

Esperado: `wss: true`, `connack: true`, `puback: true`. O `gravado` pode ser
`null` se não houver `DATABASE_URL` nesta máquina — é o esperado.

Confira o `sensor-writer.log` no servidor para ver `status inserted`.

## Passo 9 — Registrar no HANDOFF.md e commitar (se houver mudanças locais)

Se fez alterações locais próprias neste computador:

1. Atualize `HANDOFF.md` com **Feito / Validado / Pendente**.
2. `git add` dos arquivos alterados.
3. Commit com mensagem convencional:

```powershell
git commit -m "feat(impl): resumo da alteração"
```

4. `git push origin main` (sem `--force`, sem rebase).
5. Nunca incluir `.env*`, `msa/local_secrets.h`, tokens ou senhas.

## Solução de problemas conhecida

| Sintoma | Causa provável | Ação |
|---------|---------------|------|
| `msa.local` não resolve | mDNS caiu após reflash | Use o IP direto (`10.126.251.51` ou o que o serial imprimir) |
| Painel mostra rede antiga no `/api/wifi` | NVS ainda aponta para SSID antigo | Conecte via `G` no serial ou salve a rede funcionando no NVS (já feito no firmware atual) |
| Pesca mostra "sem dados" | Firmware antigo sem a correção | Reflashe com o commit `12c2215` ou mais recente |
| OLED mostra `M-` | MQTT desconectado | Verifique `/api/mqtt`, rode comando `q`, confira nuvem/Wi-Fi |
| HTTP lento ou timeout | Servidor HTTP atende 1 req por vez; TLS bloqueia | Aguarde, não envie requisições em paralelo |

## Arquivos alterados nesta sessão (produção)

- `msa/EnvironmentAdvisor.cpp` — recomendação de pesca imediata por pressão absoluta
- `msa/DisplayService.cpp` — OLED mostra recomendação de pescaria sem alerta ativo
- `msa/DashboardService.cpp` — `/api/wifi` expõe estado real do rádio
- `msa/msa.ino` — retry Wi-Fi, salva rede no NVS, imprime IP no boot
- `HANDOFF.md` — entrada de produção adicionada
- `DEPLOY_OUTRO_PC.md` — este guia
