# MSA — Módulo de Sensores Ambientais

Firmware ESP32 para monitoramento de temperatura, umidade e pressão atmosférica,
com leitura no OLED onboard, dashboard responsivo embarcado, API REST, alertas e
configuração persistida em NVS.
A estrutura segue o mesmo padrão do firmware `irobot`: `*.ino` com setup/loop,
serviços em arquivos separados, `WebAssets.h` gerado a partir de `web/` e
detecção de porta COM por `tools/flash.ps1`.

## Hardware

| Item | Especificação |
|---|---|
| Placa | ESP32 clássico, 4 MB de flash; testado em LILYGO `ESP32 OLED V3.0` / `G511` |
| Display | OLED 0,96" 128×64 SSD1306, I2C `0x3C` ou `0x3D` |
| Sensor de temperatura/umidade | AHT20, endereço I2C `0x38` |
| Sensor de pressão | BMP280, endereço I2C `0x76` ou `0x77` |
| Barramento | I2C, `SDA = GPIO21` (`D1` na G511), `SCL = GPIO22` (`D0` na G511), 100 kHz |
| Alimentação | 3,3 V e GND comum com o ESP32 |

Ligação na LILYGO `ESP32 OLED V3.0` / `G511`:

```text
Sensor VIN -> ESP32 3V3
Sensor GND -> ESP32 GND
Sensor SDA -> GPIO21 (D1)
Sensor SCL -> GPIO22 (D0)
```

O OLED já está no barramento I2C da placa; o firmware detecta automaticamente
`0x3C` ou `0x3D` e não exibe nada se o display não responder.

Não alimentar os módulos com 5 V: os pinos I2C do ESP32 não toleram 5 V.
Módulos que já trazem resistores pull-up não precisam de resistores externos.

## Display OLED

O `DisplayService` atualiza a tela a cada 1 s com temperatura, umidade, pressão,
estado dos sensores e aviso prioritário. A prioridade dos avisos no OLED é:
incêndio, chuva provável, calor, frio, ar seco; quando não há avisos, exibe
`SEM AVISOS`. O cabeçalho mostra `AP` ou `STA` conforme o modo Wi-Fi atual.

## Leituras e alertas

- Cadência padrão: uma leitura a cada 2 s, configurável de 500 ms a 60 s.
- Temperatura exibida: AHT20, com fallback para BMP280 se o AHT20 faltar.
- A BMP280 fornece também pressão em hPa e sua própria temperatura.
- Leituras fora da faixa física são descartadas antes de entrar no dashboard.

Avisos calculados em `EnvironmentAdvisor`:

| Aviso | Regra |
|---|---|
| Calor | temperatura acima do limite configurado (padrão 26 °C) |
| Frio | temperatura abaixo do limite configurado (padrão 17 °C) |
| Ar seco | umidade abaixo do limite configurado (padrão 30%) |
| Chuva provável | pressão caindo e umidade alta, usando histórico de 30 min/3 h |
| Incêndio | temperatura ≥ 45 °C ou subida ≥ 4 °C em 1 min |

Os avisos de conforto têm histerese para não piscar no limite. O histórico de
pressão guarda 180 amostras (1/min) e o de temperatura 12 amostras (1/5 s).

## Rede

- AP de configuração: `msgeo`, **sem senha** (rede aberta) — IP `192.168.4.1`.
  O nome é fixo e não aparece mais como campo editável na aba Config.
  Antes do AP, o firmware procura a rede `geoserver` e tenta conectá-la.
  A senha dessa rede vem de `WIFI_GEOSERVER_PASS` em `.env.mqtt` (raiz do
  repositório, arquivo local e não versionado). Gere `msa/local_secrets.h` com
  `powershell -ExecutionPolicy RemoteSigned -File scripts/sync-local-secrets.ps1`.
  O script não imprime a senha. Sem esse arquivo, o firmware pula a tentativa
  e sobe o AP `msgeo` direto. O `msgeo` continua **sem senha sempre**.
  Se nenhuma conexão der certo, o firmware volta automaticamente para o AP.
  A sequência completa aparece na linha de avisos do OLED nos primeiros
  segundos após o boot (`CFG:...`, `CFG FALHOU`, `TENTANDO GEOSERVER`,
  `GEOSERVER OK/SEM SENHA/FALHOU`, `AP MSGEO ABERTO`), 3 s por aviso.
  A conexão com `geoserver` é direta ao SSID, então funciona com SSID oculto.
  No serial (115200) são impressos apenas o tamanho da senha local e o
  `WiFi.status()` em caso de falha — nunca a senha.
- No OLED: o canto superior direito mostra `AP`/`STA` e `M+`/`M-` (MQTT
  conectado/desconectado); a linha dos sensores termina com `P<n>`, o número
  de publicações MQTT enviadas. O comando serial `q` mostra conexão,
  publicações, acks e último erro.
- STA: configure SSID/senha em `/api/wifi` ou na aba Config do dashboard;
  ao selecionar o modo cliente, a aba Config busca e lista as redes próximas em
  ordem de sinal (até 24 SSIDs únicos), com opção para digitar outro SSID.
  Se a conexão falhar, o firmware tenta `geoserver` e, se ainda falhar,
  volta para o AP `msgeo`. Após salvar, o ESP32 reinicia.
- Se o Wi-Fi cair durante a operação, o firmware espera 15 s e sobe o AP
  `msgeo` aberto para configurar outro SSID. No OLED: `WIFI PERDIDO` →
  `AP MSGEO CONFIG`. Se a conexão voltar nesse intervalo, segue normal
  (`WIFI RECONECTADO`) e não troca para AP.
- mDNS: `http://msa.local` quando o roteador suporta mDNS.

## API REST

| Rota | Método | Descrição |
|---|---|---|
| `/api/sensors` | GET | leituras, estado dos sensores, avisos e tendências |
| `/api/config` | GET/POST | intervalo de leitura e limites de alerta |
| `/api/mqtt` | GET/POST | configuracao de publicacao e status (segredos nunca sao devolvidos) |
| `/api/system/info` | GET | uptime, heap, Wi-Fi, OLED e hora do dispositivo (NTP) |
| `/api/wifi` | GET/POST | modo, SSID/senha STA ou SSID/senha do AP salvos |
| `/api/wifi/scan` | GET | SSIDs próximos com RSSI, canal e criptografia |
| `/api/system/restart` | POST | reinicia o ESP32 |

Exemplo de resposta de `/api/sensors`:

```json
{
  "aht": true,
  "bmp": true,
  "temperature": 24.1,
  "humidity": 86.7,
  "pressure": 945.9,
  "bmpTemperature": 24.3,
  "ageMs": 812,
  "uptime": 48213,
  "alerts": {
    "trendReady": false,
    "trend3h": 0.0,
    "trend30m": 0.0,
    "tempRise": 0.07,
    "rain": false,
    "hot": false,
    "cold": false,
    "dry": false,
    "fire": false
  }
}
```

Exemplo de POST em `/api/config`:

```json
{
  "readIntervalMs": 2000,
  "hotC": 26,
  "coldC": 17,
  "dryHumidityPct": 30,
  "rainHumidityPct": 65
}
```

Corpos POST são lidos de `arg("plain")` (o `WebServer` já bufferiza o corpo).
Todas as rotas `/api/` respondem com CORS e aceitam `OPTIONS`.

## Hora: NTP e banco de dados

O `TimeService` sincroniza via NTP (`pool.ntp.org`, `time.google.com`,
`time.cloudflare.com`) usando **America/Sao_Paulo, UTC-3 fixo** (sem horário de
verão desde 2019). A sincronização só acontece se o ESP32 estiver em modo STA
com internet; em AP o status fica `ntpSincronizado: false`.

A hora do dispositivo aparece:

- no painel, em `Hora (Brasilia)`;
- em `/api/system/info` (`deviceTime` em `-03:00`, `deviceTimeUtc` em `Z`);
- no monitor serial com a tecla `t`;
- no payload MQTT como `metadata.hora_dispositivo`,
  `metadata.hora_dispositivo_utc` e `metadata.epoch_ms` (UTC).

A hora do banco de dados é independente: o writer grava `leituras.lida_em` com
`now()` do Neon, em UTC. Assim é possível comparar a hora local do equipamento
com a hora de ingestão no banco.

## Publicação MQTT

A aba MQTT configura host/path WSS, credenciais do Cloudflare Access, usuário e
senha MQTT, slug do cliente e os UUIDs dos três sensores lógicos. Campos de
segredo em branco mantêm o valor anterior; as respostas GET trazem apenas
booleanos (`accessClientIdDefinido`, `passwordDefinido`, etc.).

O firmware publica, a cada ciclo de leitura, três mensagens QoS 1:

```text
geofissura/<slug>/sensors/<uuid-pressao>
geofissura/<slug>/sensors/<uuid-temperatura>
geofissura/<slug>/sensors/<uuid-umidade>
```

Payload de exemplo:

```json
{
  "valor": 24.1,
  "unidade": "C",
  "evento_id": "msa-12345-3-temperatura",
  "metadata": {
    "origem": "msa",
    "campo": "temperatura",
    "uptimeMs": 12345,
    "hora_dispositivo": "2026-11-30T10:45:12-03:00",
    "hora_dispositivo_utc": "2026-11-30T13:45:12Z",
    "epoch_ms": "1796035112000"
  }
}
```

A pressão é convertida de hPa para mmHg quando a unidade configurada é `mm`
ou `mmHg`; com `hPa` o valor é enviado sem conversão. `evento_id` é a chave de
dedupe usada pelo writer no Neon.

Dependência: biblioteca **WebSockets** de Markus Sattler (Links2004),
instalada pelo Library Manager. `PubSubClient` não envia os headers extras
exigidos pelo Cloudflare Access e não serve aqui.

## Comandos seriais

Abrir monitor serial a 115200 baud:

| Tecla | Ação |
|---|---|
| `m` | imprime leituras e avisos atuais |
| `i` | imprime estado dos sensores e endereços I2C encontrados |
| `t` | imprime hora local (Brasilia) e UTC, se NTP estiver sincronizado |
| `r` | reinicia o ESP32 |

## Compilar e gravar

Sempre detecte a porta na hora; a porta COM muda quando o cabo é replugado:

```text
powershell -ExecutionPolicy RemoteSigned -File tools/flash.ps1 -Sketch msa -DetectOnly
powershell -ExecutionPolicy RemoteSigned -File tools/flash.ps1 -Sketch msa
```

Se a detecção listar mais de uma porta serial, informe `-Port` com a porta do
ESP32 indicada pela detecção atual. O script confere o chip com esptool e bloqueia
a gravação se a placa não for um ESP32 clássico.

O `WebAssets.h` é gerado. Após editar qualquer arquivo em `web/`, rode a partir
de `firmware/msa`:

```text
powershell -ExecutionPolicy RemoteSigned -File tools/generate_web_assets.ps1
```

## Arquivos

| Arquivo | Papel |
|---|---|
| `msa.ino` | setup/loop, Wi-Fi AP/STA, mDNS, comandos seriais |
| `HardwareConfig.h` | pinos I2C, limites e estrutura `MsaConfig` |
| `ConfigManager.*` | persistência NVS da configuração |
| `SensorService.*` | leitura e validação de AHT20 + BMP280 |
| `EnvironmentAdvisor.*` | histórico, tendências e avisos |
| `DisplayService.*` | OLED SSD1306, detecção de endereço e renderização |
| `TimeService.*` | NTP, hora local de Brasília (UTC-3) e UTC |
| `MqttService.*` | MQTT sobre WSS com headers do Access e publicação QoS 1 |
| `DashboardService.*` | servidor web, rotas REST e assets |
| `WebAssets.h` | gerado a partir de `web/` |
| `web/` | HTML, CSS, JS, manifesto e ícones da interface |
| `tools/generate_web_assets.ps1` | gera `WebAssets.h` |
