# Gera fissurometro/local_secrets.h a partir de .env.mqtt (arquivo local, nao versionado).
# Nunca imprime o valor da senha.
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$envFile = Join-Path $repo '.env.mqtt'
$outFile = Join-Path $repo 'fissurometro\local_secrets.h'
if (-not (Test-Path $envFile)) { throw '.env.mqtt nao encontrado na raiz do repositorio' }
$senha = $null
foreach ($linha in [System.IO.File]::ReadAllLines($envFile)) {
  $l = $linha.Trim()
  if (-not $l -or $l.StartsWith('#')) { continue }
  $i = $l.IndexOf('=')
  if ($i -lt 1) { continue }
  if ($l.Substring(0, $i).Trim() -eq 'WIFI_GEOSERVER_PASS') { $senha = $l.Substring($i + 1).Trim(); break }
}
if ([string]::IsNullOrEmpty($senha)) { throw 'WIFI_GEOSERVER_PASS vazio ou ausente em .env.mqtt' }
$escaped = $senha.Replace('\', '\\').Replace('"', '\"')
$define = '#define FISS_GEO_WIFI_PASS "' + $escaped + '"'
$conteudo = @(
  '// Arquivo LOCAL gerado por scripts/sync-fissurometro-secrets.ps1.',
  '// Nao editar manualmente e nunca versionar.',
  '#ifndef FISS_LOCAL_SECRETS_H',
  '#define FISS_LOCAL_SECRETS_H',
  '',
  $define,
  '',
  '#endif',
  ''
) -join "`n"
[System.IO.File]::WriteAllText($outFile, $conteudo, (New-Object System.Text.UTF8Encoding($false)))
Write-Output 'fissurometro/local_secrets.h sincronizado de .env.mqtt (senha nao exibida).'
