#!/usr/bin/env node
"use strict";
// Verificacao MQTT ponta a ponta pelo dominio publico.
// Sem dependencias npm: usa apenas Node.js + TLS e MQTT WebSocket manual.
// Le .env.mqtt na raiz do msgeo (arquivo local, nunca versionado).
// Opcional: DATABASE_URL (process.env ou mqtt-web/.env) + modulo postgres
// para confirmar a gravacao no Neon e remover a leitura de teste.

const fs = require("node:fs");
const path = require("node:path");
const tls = require("node:tls");
const crypto = require("node:crypto");

const raiz = path.resolve(__dirname, "..");
const arquivoEnv = path.join(raiz, ".env.mqtt");
if (!fs.existsSync(arquivoEnv)) {
  console.error(JSON.stringify({ erro: ".env.mqtt nao encontrado na raiz do msgeo" }));
  process.exit(1);
}

const cfg = {};
for (const linha of fs.readFileSync(arquivoEnv, "utf8").split(/\r?\n/)) {
  const m = linha.match(/^\s*([A-Z0-9_]+)\s*=\s*(.*)$/);
  if (m && !linha.trim().startsWith("#")) cfg[m[1]] = m[2].trim();
}
const obrigatorias = [
  "MQTT_HOST", "MQTT_PORT", "MQTT_PATH", "MQTT_USER", "MQTT_SLUG",
  "TEMPERATURA_UUID", "TEMPERATURA_UNIDADE",
  "CF_ACCESS_CLIENT_ID", "CF_ACCESS_CLIENT_SECRET", "MQTT_DEVICE_PASSWORD",
];
const faltando = obrigatorias.filter((chave) => !cfg[chave]);
if (faltando.length) {
  console.error(JSON.stringify({ erro: "chaves ausentes em .env.mqtt", faltando }));
  process.exit(1);
}

const host = cfg.MQTT_HOST;
const port = Number(cfg.MQTT_PORT || 443);
const pathWs = cfg.MQTT_PATH || "/device/mqtt";
const topico = `geofissura/${cfg.MQTT_SLUG}/sensors/${cfg.TEMPERATURA_UUID}`;
const eventoId = `check-msgeo-${Date.now()}`;
const resultado = {
  host,
  path: pathWs,
  wss: false,
  connack: false,
  puback: false,
  gravado: null,
};

function encodeLen(tamanho) {
  const bytes = [];
  let n = tamanho;
  do {
    let digito = n % 128;
    n = Math.floor(n / 128);
    if (n) digito |= 0x80;
    bytes.push(digito);
  } while (n);
  return Buffer.from(bytes);
}

function strBuf(valor) {
  const conteudo = Buffer.from(String(valor), "utf8");
  const cabecalho = Buffer.alloc(2);
  cabecalho.writeUInt16BE(conteudo.length);
  return Buffer.concat([cabecalho, conteudo]);
}

function frameWs(opcode, payload) {
  const mascara = crypto.randomBytes(4);
  const tamanho = payload.length;
  let cabecalho;
  if (tamanho < 126) {
    cabecalho = Buffer.alloc(2);
    cabecalho[0] = 0x80 | opcode;
    cabecalho[1] = 0x80 | tamanho;
  } else if (tamanho < 65536) {
    cabecalho = Buffer.alloc(4);
    cabecalho[0] = 0x80 | opcode;
    cabecalho[1] = 0x80 | 126;
    cabecalho.writeUInt16BE(tamanho, 2);
  } else {
    cabecalho = Buffer.alloc(10);
    cabecalho[0] = 0x80 | opcode;
    cabecalho[1] = 0x80 | 127;
    cabecalho.writeBigUInt64BE(BigInt(tamanho), 2);
  }
  const mascarado = Buffer.alloc(tamanho);
  for (let i = 0; i < tamanho; i++) mascarado[i] = payload[i] ^ mascara[i % 4];
  return Buffer.concat([cabecalho, mascara, mascarado]);
}

function lerFrames(buffer) {
  const frames = [];
  let atual = buffer;
  while (atual.length >= 2) {
    const b0 = atual[0];
    const b1 = atual[1];
    const opcode = b0 & 0x0f;
    const temMascara = (b1 & 0x80) !== 0;
    let tamanho = b1 & 0x7f;
    let offset = 2;
    if (tamanho === 126) {
      if (atual.length < 4) break;
      tamanho = atual.readUInt16BE(2);
      offset = 4;
    } else if (tamanho === 127) {
      if (atual.length < 10) break;
      tamanho = Number(atual.readBigUInt64BE(2));
      offset = 10;
    }
    let mascara;
    if (temMascara) {
      if (atual.length < offset + 4) break;
      mascara = atual.subarray(offset, offset + 4);
      offset += 4;
    }
    if (atual.length < offset + tamanho) break;
    const dados = Buffer.from(atual.subarray(offset, offset + tamanho));
    if (mascara) {
      for (let i = 0; i < dados.length; i++) dados[i] ^= mascara[i % 4];
    }
    frames.push({ opcode, dados });
    atual = atual.subarray(offset + tamanho);
  }
  return { frames, resto: atual };
}

function enviarConnect(socket) {
  const clientId = `msa-check-${Date.now()}`;
  const corpo = Buffer.concat([
    strBuf("MQTT"),
    Buffer.from([0x04, 0xc2, 0x00, 0x3c]),
    strBuf(clientId),
    strBuf(cfg.MQTT_USER),
    strBuf(cfg.MQTT_DEVICE_PASSWORD),
  ]);
  socket.write(frameWs(2, Buffer.concat([Buffer.from([0x10]), encodeLen(corpo.length), corpo])));
}

function enviarPublish(socket) {
  const payload = JSON.stringify({
    valor: 27.31,
    unidade: cfg.TEMPERATURA_UNIDADE,
    evento_id: eventoId,
    metadata: { origem: "msa", campo: "temperatura", uptimeMs: 1 },
  });
  const corpo = Buffer.concat([
    strBuf(topico),
    Buffer.from([0x00, 0x01]),
    Buffer.from(payload, "utf8"),
  ]);
  socket.write(frameWs(2, Buffer.concat([Buffer.from([0x32]), encodeLen(corpo.length), corpo])));
}

function tratarMqtt(socket, pacote) {
  if (pacote.length >= 4 && pacote[0] === 0x20 && pacote[2] === 0x00 && pacote[3] === 0x00) {
    resultado.connack = true;
    enviarPublish(socket);
    return;
  }
  if (pacote.length >= 4 && pacote[0] === 0x40) {
    resultado.puback = true;
    finalizar(socket);
  }
}

function carregarDatabaseUrl() {
  if (process.env.DATABASE_URL) return process.env.DATABASE_URL;
  const alternativo = path.resolve(raiz, "..", "mqtt-web", ".env");
  if (!fs.existsSync(alternativo)) return null;
  for (const linha of fs.readFileSync(alternativo, "utf8").split(/\r?\n/)) {
    const m = linha.match(/^\s*DATABASE_URL\s*=\s*(.*)$/);
    if (m) return m[1].trim().replace(/^["']|["']$/g, "");
  }
  return null;
}

async function verificarNeon() {
  const url = carregarDatabaseUrl();
  if (!url) return null;
  let postgres;
  try {
    postgres = require("postgres");
  } catch {
    try {
      postgres = require(path.resolve(raiz, "..", "mqtt-web", "node_modules", "postgres"));
    } catch {
      return null;
    }
  }
  const sql = postgres(url, { prepare: false, max: 1, connect_timeout: 10 });
  try {
    for (let i = 0; i < 12; i++) {
      const linhas = await sql`
        SELECT id, cliente_id, sensor_id FROM leituras
        WHERE metadata->>'evento_id' = ${eventoId} LIMIT 1
      `;
      if (linhas.length) {
        resultado.gravado = {
          cliente_id: linhas[0].cliente_id,
          sensor_id: linhas[0].sensor_id,
        };
        await sql`DELETE FROM leituras WHERE metadata->>'evento_id' = ${eventoId}`;
        return resultado.gravado;
      }
      await new Promise((resolve) => setTimeout(resolve, 500));
    }
    resultado.gravado = false;
    return false;
  } finally {
    await sql.end();
  }
}

let finalizado = false;
async function finalizar(socket) {
  if (finalizado) return;
  finalizado = true;
  try {
    await verificarNeon();
  } catch {
    resultado.gravado = "erro_ao_consultar";
  }
  console.log(JSON.stringify(resultado, null, 2));
  socket.end();
  process.exit(resultado.wss && resultado.connack && resultado.puback ? 0 : 1);
}

const socket = tls.connect({ host, port, servername: host }, async () => {
  const chave = crypto.randomBytes(16).toString("base64");
  const pedido = [
    `GET ${pathWs} HTTP/1.1`,
    `Host: ${host}:${port}`,
    "Upgrade: websocket",
    "Connection: Upgrade",
    `Sec-WebSocket-Key: ${chave}`,
    "Sec-WebSocket-Version: 13",
    "Sec-WebSocket-Protocol: mqtt",
    `CF-Access-Client-Id: ${cfg.CF_ACCESS_CLIENT_ID}`,
    `CF-Access-Client-Secret: ${cfg.CF_ACCESS_CLIENT_SECRET}`,
    "",
    "",
  ].join("\r\n");
  socket.write(pedido);
});

let buffer = Buffer.alloc(0);
let atualizado = false;
socket.on("data", (chunk) => {
  buffer = Buffer.concat([buffer, chunk]);
  if (!atualizado) {
    const fim = buffer.indexOf("\r\n\r\n");
    if (fim < 0) return;
    const cabecalho = buffer.subarray(0, fim).toString("latin1");
    const linhaStatus = cabecalho.split("\r\n")[0];
    const codigo = Number((linhaStatus.match(/\s(\d{3})/) || [])[1]);
    if (codigo !== 101) {
      resultado.erroHttp = codigo;
      console.log(JSON.stringify(resultado, null, 2));
      socket.destroy();
      process.exit(1);
    }
    resultado.wss = true;
    atualizado = true;
    buffer = buffer.subarray(fim + 4);
    enviarConnect(socket);
  }
  const lido = lerFrames(buffer);
  buffer = lido.resto;
  for (const quadro of lido.frames) {
    if (quadro.opcode === 2) tratarMqtt(socket, quadro.dados);
  }
});

socket.on("error", (erro) => {
  resultado.erro = String(erro.message).slice(0, 160);
  console.log(JSON.stringify(resultado, null, 2));
  process.exit(1);
});

setTimeout(() => {
  resultado.timeout = true;
  console.log(JSON.stringify(resultado, null, 2));
  process.exit(1);
}, 25000);
