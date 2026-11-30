# MSA ESP32 — instruções locais

Antes de configurar, compilar ou gravar o firmware MSA, leia `.env.mqtt` na
raiz do repositório. Esse arquivo é local (ignorado pelo git) e é a fonte
única da verdade para:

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
- Após gravar, conferir com `node check-mqtt-externo.js` em `mqtt-web` e com
  o log do writer antes de declarar concluído.
