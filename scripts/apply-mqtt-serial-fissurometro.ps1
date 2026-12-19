# Aplica a configuracao MQTT do fissurômetro (.env.mqtt) ao ESP32 pela serial.
# Nunca imprime segredos: apenas as confirmacoes enviadas pelo firmware.
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$envFile = Join-Path $repo '.env.mqtt'
if (-not (Test-Path $envFile)) { throw '.env.mqtt nao encontrado na raiz do repositorio' }

$valores = @{}
foreach ($linha in [System.IO.File]::ReadAllLines($envFile)) {
  $l = $linha.Trim()
  if (-not $l -or $l.StartsWith('#')) { continue }
  $i = $l.IndexOf('=')
  if ($i -lt 1) { continue }
  $valores[$l.Substring(0, $i).Trim()] = $l.Substring($i + 1).Trim()
}

$ordem = @(
  @{ Cmd = 'A'; Chave = 'CF_ACCESS_CLIENT_ID' }
  @{ Cmd = 'B'; Chave = 'CF_ACCESS_CLIENT_SECRET' }
  @{ Cmd = 'P'; Chave = 'MQTT_DEVICE_PASSWORD' }
  @{ Cmd = 'S'; Chave = 'FISSURO_MQTT_SLUG' }
  @{ Cmd = '1'; Chave = 'ABERTURA_UUID' }
  @{ Cmd = '2'; Chave = 'VIBRACAO_UUID' }
  @{ Cmd = '3'; Chave = 'ATIVO_UUID' }
)

foreach ($item in $ordem) {
  if ([string]::IsNullOrEmpty($valores[$item.Chave])) {
    throw "Chave vazia ou ausente em .env.mqtt: $($item.Chave)"
  }
}

$porta = 'COM12'
if ($env:FISS_SERIAL_PORT) { $porta = $env:FISS_SERIAL_PORT }
elseif ($env:MSA_SERIAL_PORT) { $porta = $env:MSA_SERIAL_PORT }

$sp = [System.IO.Ports.SerialPort]::new($porta, 115200)
$sp.ReadTimeout = 500
try {
  $sp.Open()
  Start-Sleep -Seconds 8
  $sp.DiscardInBuffer()
  foreach ($item in $ordem) {
    $sp.Write($item.Cmd + $valores[$item.Chave] + "`n")
    Start-Sleep -Milliseconds 300
  }
  $sp.Write("W`n")
  Start-Sleep -Seconds 4
  $resposta = $sp.ReadExisting()
}
finally {
  $sp.Close()
}

$linhas = $resposta -split "`r?`n" | Where-Object { $_ -match '^CFG ' }
foreach ($linha in $linhas) { $linha }
if ($resposta -notmatch 'CFG MQTT SALVA') { throw 'ESP32 nao confirmou CFG MQTT SALVA' }
