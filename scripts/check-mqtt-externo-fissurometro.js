#!/usr/bin/env node
"use strict";
// Verificacao MQTT ponta a ponta (fissurometro) pelo dominio publico.
// Sem dependencias npm. Le .env.mqtt (local, nunca versionado).
// Nao imprime segredos.
const fs = require("node:fs");
const path = require("node:path");
const tls = require("node:tls");
const crypto = require("node:crypto");

const raiz = path.resolve(__dirname, "..");
const arquivoEnv = path.join(raiz, ".env.mqtt");
if (!fs.existsSync(arquivoEnv)) {
  console.error(JSON.stringify({ erro: ".env.mqtt nao encontrado" }));
  process.exit(1);
}
const cfg = {};
for (const linha of fs.readFileSync(arquivoEnv, "utf8").split(/\r?\n/)) {
  const m = linha.match(/^\s*([A-Z0-9_]+)\s*=\s*(.*)$/);
  if (m && !linha.trim().startsWith("#")) cfg[m[1]] = m[2].trim();
}
const obrigatorias = [
  "MQTT_HOST","MQTT_PORT","MQTT_PATH","MQTT_USER","FISSURO_MQTT_SLUG",
  "ABERTURA_UUID","CF_ACCESS_CLIENT_ID","CF_ACCESS_CLIENT_SECRET","MQTT_DEVICE_PASSWORD",
];
const faltando = obrigatorias.filter((k) => !cfg[k]);
if (faltando.length) { console.error(JSON.stringify({ erro: "chaves ausentes em .env.mqtt", faltando })); process.exit(1); }

const host = cfg.MQTT_HOST;
const port = Number(cfg.MQTT_PORT || 443);
const pathWs = cfg.MQTT_PATH || "/device/mqtt";
const topico = `geofissura/${cfg.FISSURO_MQTT_SLUG}/sensors/${cfg.ABERTURA_UUID}`;
const eventoId = `check-fissurometro-${Date.now()}`;
const resultado = { host, path: pathWs, topico, wss: false, connack: false, puback: false, gravado: null };

function encodeLen(n0){ const b=[]; let n=n0; do{ let d=n%128; n=Math.floor(n/128); if(n) d|=0x80; b.push(d);}while(n); return Buffer.from(b);} 
function strBuf(v){ const c=Buffer.from(String(v),"utf8"); const h=Buffer.alloc(2); h.writeUInt16BE(c.length); return Buffer.concat([h,c]); }
function frameWs(opcode,payload){ const mask=crypto.randomBytes(4); const len=payload.length; let h; if(len<126){h=Buffer.alloc(2);h[0]=0x80|opcode;h[1]=0x80|len;} else if(len<65536){h=Buffer.alloc(4);h[0]=0x80|opcode;h[1]=0x80|126;h.writeUInt16BE(len,2);} else {h=Buffer.alloc(10);h[0]=0x80|opcode;h[1]=0x80|127;h.writeBigUInt64BE(BigInt(len),2);} const m=Buffer.alloc(len); for(let i=0;i<len;i++) m[i]=payload[i]^mask[i%4]; return Buffer.concat([h,mask,m]); }
function lerFrames(buffer){ const frames=[]; let cur=buffer; while(cur.length>=2){ const b0=cur[0], b1=cur[1]; const opcode=b0&0x0f; const masked=(b1&0x80)!==0; let len=b1&0x7f; let off=2; if(len===126){ if(cur.length<4) break; len=cur.readUInt16BE(2); off=4;} else if(len===127){ if(cur.length<10) break; len=Number(cur.readBigUInt64BE(2)); off=10;} let mask; if(masked){ if(cur.length<off+4) break; mask=cur.subarray(off,off+4); off+=4;} if(cur.length<off+len) break; const data=Buffer.from(cur.subarray(off,off+len)); if(mask){ for(let i=0;i<data.length;i++) data[i]^=mask[i%4]; } frames.push({opcode,data}); cur=cur.subarray(off+len);} return {frames,resto:cur}; }
function enviarConnect(socket){ const clientId=`fiss-check-${Date.now()}`; const corpo=Buffer.concat([strBuf("MQTT"),Buffer.from([0x04,0xc2,0x00,0x3c]),strBuf(clientId),strBuf(cfg.MQTT_USER),strBuf(cfg.MQTT_DEVICE_PASSWORD)]); socket.write(frameWs(2,Buffer.concat([Buffer.from([0x10]),encodeLen(corpo.length),corpo]))); }
function enviarPublish(socket){ const payload=JSON.stringify({valor:0.01,unidade:"mm",evento_id:eventoId,metadata:{origem:"fissurometro",campo:"abertura_mm",uptimeMs:1}}); const corpo=Buffer.concat([strBuf(topico),Buffer.from([0x00,0x01]),Buffer.from(payload,"utf8")]); socket.write(frameWs(2,Buffer.concat([Buffer.from([0x32]),encodeLen(corpo.length),corpo]))); }

let finalizado=false;
function finalizar(socket, code=0){ if(finalizado) return; finalizado=true; console.log(JSON.stringify(resultado,null,2)); try{socket.end();}catch{} process.exit(code); }

const socket=tls.connect({host,port,servername:host}, ()=>{ const chave=crypto.randomBytes(16).toString("base64"); const req=[`GET ${pathWs} HTTP/1.1`,`Host: ${host}:${port}`,"Upgrade: websocket","Connection: Upgrade",`Sec-WebSocket-Key: ${chave}`,"Sec-WebSocket-Version: 13","Sec-WebSocket-Protocol: mqtt",`CF-Access-Client-Id: ${cfg.CF_ACCESS_CLIENT_ID}`,`CF-Access-Client-Secret: ${cfg.CF_ACCESS_CLIENT_SECRET}`,"",""].join("\r\n"); socket.write(req); });
let buffer=Buffer.alloc(0); let atualizado=false;
socket.on('data',(chunk)=>{ buffer=Buffer.concat([buffer,chunk]); if(!atualizado){ const fim=buffer.indexOf("\r\n\r\n"); if(fim<0) return; const cab=buffer.subarray(0,fim).toString('latin1'); const status=(cab.split("\r\n")[0].match(/\s(\d{3})/)||[])[1]; if(status!=="101"){ resultado.erroHttp=Number(status); finalizar(socket,1); return; } resultado.wss=true; atualizado=true; buffer=buffer.subarray(fim+4); enviarConnect(socket); }
  const {frames,resto}=lerFrames(buffer); buffer=resto; for(const fr of frames){ if(fr.opcode===2){ const p=fr.data; if(p.length>=4 && p[0]===0x20 && p[3]===0x00){ resultado.connack=true; enviarPublish(socket);} if(p.length>=4 && p[0]===0x40){ resultado.puback=true; finalizar(socket, (resultado.wss&&resultado.connack&&resultado.puback)?0:1);} } if(fr.opcode===8){ finalizar(socket,1);} } });
socket.on('error',(e)=>{ resultado.erro=e.message; finalizar(socket,1); });
setTimeout(()=>{ resultado.timeout=true; finalizar(socket,1); }, 15000);
