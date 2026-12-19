# Gera fissurometro/WebAssets.h a partir de fissurometro/web/
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..\fissurometro')
try {
  & "$PSScriptRoot\..\fissurometro\tools\generate_web_assets.ps1"
} finally {
  Pop-Location
}
